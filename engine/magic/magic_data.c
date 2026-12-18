/* engine/magic records loader: see magic_data.h (Agent M1). */
#include "magic/magic_data.h"

#include <math.h>
#include <string.h>

/* issue #4: the models the game shows for an effect (records.osk ARTO / PROJ / IPDS / EXPL; tables that are missing
 * leave 0). The explosion's own impact set stands in when the effect has none. */
static void art_of(OskMagicData *d, const OskRecMgef *m, OskMagicSpell *out) {
    OskRecArto a;
    if (m->casting_art && osk_rec_lookup_row(&d->arto, m->casting_art, &a, sizeof a)) out->art_hand = a.model_key;
    if (m->hit_art && osk_rec_lookup_row(&d->arto, m->hit_art, &a, sizeof a)) out->art_hit = a.model_key;
    out->dual_scale = m->dual_cast_scale > 0.01f ? m->dual_cast_scale : 1.f;
    OskRecProj p;
    if (m->projectile && osk_rec_lookup_row(&d->proj, m->projectile, &p, sizeof p)) out->art_proj = p.model_key;
    OskRecExpl e;
    u32 ip = m->impact_data;
    if (m->explosion && osk_rec_lookup_row(&d->expl, m->explosion, &e, sizeof e)) {
        out->art_expl = e.model_key;
        if (!ip) ip = e.impact_data;
    }
    OskRecIpds i;
    if (ip && osk_rec_lookup_row(&d->ipds, ip, &i, sizeof i)) out->art_impact = i.model_key;
}

int osk_magic_data_open(OskMagicData *d) {
    memset(d, 0, sizeof *d);
    osk_rec_lookup_open(&d->spel, OSK_FOURCC('S', 'P', 'E', 'L'));
    osk_rec_lookup_open(&d->mgef, OSK_FOURCC('M', 'G', 'E', 'F'));
    osk_rec_lookup_open(&d->proj, OSK_FOURCC('P', 'R', 'O', 'J'));
    osk_rec_lookup_open(&d->ligh, OSK_FOURCC('L', 'I', 'G', 'H'));
    osk_rec_lookup_open(&d->shou, OSK_FOURCC('S', 'H', 'O', 'U'));
    osk_rec_lookup_open(&d->woop, OSK_FOURCC('W', 'O', 'O', 'P'));
    osk_rec_lookup_open(&d->strp, OSK_FOURCC('S', 'T', 'R', 'P'));
    osk_rec_lookup_open(&d->arto, OSK_FOURCC('A', 'R', 'T', 'O'));
    osk_rec_lookup_open(&d->expl, OSK_FOURCC('E', 'X', 'P', 'L'));
    osk_rec_lookup_open(&d->ipds, OSK_FOURCC('I', 'P', 'D', 'S'));
    d->ok = d->spel.ok && d->mgef.ok;
    return d->ok;
}

void osk_magic_data_close(OskMagicData *d) {
    osk_rec_lookup_close(&d->spel);
    osk_rec_lookup_close(&d->mgef);
    osk_rec_lookup_close(&d->proj);
    osk_rec_lookup_close(&d->ligh);
    osk_rec_lookup_close(&d->shou);
    osk_rec_lookup_close(&d->woop);
    osk_rec_lookup_close(&d->strp);
    osk_rec_lookup_close(&d->arto);
    osk_rec_lookup_close(&d->expl);
    osk_rec_lookup_close(&d->ipds);
    d->ok = 0;
}

int osk_magic_load_light(OskMagicData *d, u32 form, OskMagicLightDef *out) {
    memset(out, 0, sizeof *out);
    OskRecLigh l;
    if (!form || !osk_rec_lookup_row(&d->ligh, form, &l, sizeof l)) return 0;
    f32 fade = l.fade > 0.f ? l.fade : 1.f;
    out->form = form;
    out->radius = (f32)l.radius;
    for (int i = 0; i < 3; i++) out->rgb[i] = (f32)l.color[i] * (fade / 255.f); /* as osk_world_light_candidates */
    return 1;
}

static u8 fx_family(const OskRecMgef *m) {
    if (m->archetype == OSK_MGEF_ARCH_LIGHT) return OSK_MAGIC_FX_LIGHT;
    if (m->archetype == OSK_MGEF_ARCH_STAGGER) return OSK_MAGIC_FX_FORCE;
    if (m->archetype == OSK_MGEF_ARCH_ACCUMULATE_MAGNITUDE) return OSK_MAGIC_FX_WARD;
    switch (m->resist_av) {
    case 41: return OSK_MAGIC_FX_FIRE;
    case 42: return OSK_MAGIC_FX_SHOCK;
    case 43: return OSK_MAGIC_FX_FROST;
    default: break;
    }
    if (!(m->flags & OSK_MGEF_F_DETRIMENTAL) && m->actor_value == OSK_AVI_HEALTH) return OSK_MAGIC_FX_HEAL;
    if (m->skill == OSK_AVI_ALTERATION) return OSK_MAGIC_FX_ALTERATION;
    if (m->skill == OSK_AVI_ALTERATION + 1) return OSK_MAGIC_FX_CONJURE;
    if (m->skill == OSK_AVI_ALTERATION + 3) return OSK_MAGIC_FX_ILLUSION;
    if (m->skill == OSK_AVI_RESTORATION) return OSK_MAGIC_FX_HEAL;
    return OSK_MAGIC_FX_GENERIC;
}

int osk_magic_load_spell(OskMagicData *d, u32 form, OskMagicSpell *out) {
    memset(out, 0, sizeof *out);
    OskRecSpel s;
    if (!d->ok || !osk_rec_lookup_row(&d->spel, form, &s, sizeof s)) return 0;
    out->form_id = form;
    osk_rec_lookup_str(&d->strp, s.name, out->name, sizeof out->name);
    out->type = s.type;
    out->cast_type = s.cast_type;
    out->delivery = s.delivery;
    out->equip = s.equip_type;
    out->flags = s.flags;
    out->charge_time = s.charge_time;
    out->skill = -1;
    u32 e[OSK_MAGIC_MAX_EFFECTS * 4];
    u32 n = osk_rec_lookup_list(&d->spel, s.effects, 4, e, OSK_MAGIC_MAX_EFFECTS);
    f32 formula = 0.f;
    int first = -1;
    for (u32 i = 0; i < n; i++) {
        OskMagicEffect *fx = &out->effects[out->effect_count++];
        OskRecMgef m;
        memset(fx, 0, sizeof *fx);
        fx->mgef = e[i * 4];
        memcpy(&fx->magnitude, &e[i * 4 + 1], 4);
        fx->area = e[i * 4 + 2];
        fx->duration = (f32)e[i * 4 + 3];
        fx->av = fx->second_av = fx->resist_av = fx->skill = -1;
        if (!osk_rec_lookup_row(&d->mgef, fx->mgef, &m, sizeof m)) { fx->skipped = 1; continue; }
        fx->flags = m.flags;
        fx->archetype = (u8)m.archetype;
        fx->cast_type = m.cast_type;
        fx->delivery = m.delivery;
        fx->av = (s16)m.actor_value;
        fx->second_av = (s16)m.second_av;
        fx->resist_av = (s16)m.resist_av;
        fx->skill = (s16)m.skill;
        fx->base_cost = m.base_cost;
        fx->second_av_weight = m.second_av_weight;
        fx->taper_weight = m.taper_weight;
        fx->taper_duration = m.taper_duration;
        fx->assoc = m.assoc_item;
        fx->projectile = m.projectile;
        fx->casting_light = m.casting_light;
        memcpy(fx->sounds, m.sounds, sizeof fx->sounds);
        /* conditioned effects (MGEF CTDA or the spell's per-effect CTDA): in spells these are the perk-gated extras,
         * skipped (no perks yet). Voice spells use conditions to pick a per-target variant of the same effect
         * (Unrelenting Force 3: two Stagger effects, both conditioned): the first effect of each archetype is kept
         * [ASSUMED: the condition functions are not converted]. */
        int cond = m.conditions > 0 || (i < 32 && (s.cond_mask & (1u << i)));
        if (cond && s.type == OSK_SPEL_VOICE) {
            int dup = 0;
            for (u32 k = 0; k + 1 < out->effect_count; k++)
                dup |= !out->effects[k].skipped && out->effects[k].archetype == fx->archetype;
            cond = dup;
        }
        fx->skipped = (u8)cond;
        formula += osk_magic_effect_cost(m.base_cost, fx->magnitude, fx->duration, s.cast_type == OSK_CAST_CONCENTRATION);
        if (fx->skipped) continue;
        if (m.archetype == OSK_MGEF_ARCH_ACCUMULATE_MAGNITUDE) out->is_ward = 1;
        if (first < 0) { /* skill, visuals, sounds, lights: first applied effect */
            first = (int)out->effect_count - 1;
            out->skill = fx->skill;
            out->min_skill = m.min_skill;
            out->fx = fx_family(&m);
            memcpy(out->sounds, m.sounds, sizeof out->sounds);
            osk_magic_load_light(d, m.casting_light, &out->hand_light);
            if (m.archetype == OSK_MGEF_ARCH_LIGHT) osk_magic_load_light(d, m.assoc_item, &out->effect_light);
            art_of(d, &m, out);
        }
        OskRecProj p; /* projectile: first applied effect that has one */
        if (!out->proj.form && m.projectile && osk_rec_lookup_row(&d->proj, m.projectile, &p, sizeof p)) {
            out->proj.form = m.projectile;
            out->proj.flags = p.flags;
            out->proj.type = p.type;
            out->proj.speed = p.speed;
            out->proj.range = p.range;
            out->proj.gravity = p.gravity;
            out->proj.radius = p.collision_radius;
            out->proj.cone_spread = p.cone_spread;
            out->proj.impact_force = p.impact_force;
            out->proj.sound = p.sound;
            osk_magic_load_light(d, p.light, &out->proj.light);
        }
    }
    /* Spells whose every effect carries target-level/type conditions (Fury, Calm, Fear, Turn Undead, etc.) still need
     * their primary MGEF's art, sounds, visual family, light, and projectile so hand/cast visuals render authentically. */
    if (first < 0 && out->effect_count > 0) {
        OskRecMgef m;
        if (osk_rec_lookup_row(&d->mgef, out->effects[0].mgef, &m, sizeof m)) {
            if (m.archetype == OSK_MGEF_ARCH_ACCUMULATE_MAGNITUDE) out->is_ward = 1;
            out->skill = m.skill;
            out->min_skill = m.min_skill;
            out->fx = fx_family(&m);
            memcpy(out->sounds, m.sounds, sizeof out->sounds);
            osk_magic_load_light(d, m.casting_light, &out->hand_light);
            if (m.archetype == OSK_MGEF_ARCH_LIGHT) osk_magic_load_light(d, m.assoc_item, &out->effect_light);
            art_of(d, &m, out);
            OskRecProj p;
            if (!out->proj.form && m.projectile && osk_rec_lookup_row(&d->proj, m.projectile, &p, sizeof p)) {
                out->proj.form = m.projectile;
                out->proj.flags = p.flags;
                out->proj.type = p.type;
                out->proj.speed = p.speed;
                out->proj.range = p.range;
                out->proj.gravity = p.gravity;
                out->proj.radius = p.collision_radius;
                out->proj.cone_spread = p.cone_spread;
                out->proj.impact_force = p.impact_force;
                out->proj.sound = p.sound;
                osk_magic_load_light(d, p.light, &out->proj.light);
            }
        }
    }
    out->base_cost = s.base_cost > 0 ? (f32)s.base_cost : formula;
    if (!out->name[0]) osk_rec_lookup_str(&d->strp, 0, out->name, sizeof out->name);
    return 1;
}

int osk_magic_load_shout(OskMagicData *d, u32 form, OskMagicShout *out) {
    memset(out, 0, sizeof *out);
    OskRecShou s;
    if (!d->ok || !osk_rec_lookup_row(&d->shou, form, &s, sizeof s)) return 0;
    out->form_id = form;
    osk_rec_lookup_str(&d->strp, s.name, out->name, sizeof out->name);
    for (int k = 0; k < 3; k++) {
        OskRecWoop w;
        if (s.words[k] && osk_rec_lookup_row(&d->woop, s.words[k], &w, sizeof w)) {
            char raw[16];
            osk_rec_lookup_str(&d->strp, w.name, raw, sizeof raw);
            /* WOOP FULL is written for the dragon-script font, which draws digraphs as digits: WordDah is "D4".
             * Only 4 = "ah" is confirmed by the data; other digits are left as they are. */
            u32 o = 0;
            for (const char *c = raw; *c && o + 3 < sizeof out->words[k]; c++) {
                if (*c == '4') out->words[k][o++] = 'a', out->words[k][o++] = 'h';
                else out->words[k][o++] = *c;
            }
            out->words[k][o] = 0;
        }
        out->recovery[k] = s.recovery[k];
        if (s.spells[k] && osk_magic_load_spell(d, s.spells[k], &out->spells[k])) out->word_count = (u32)k + 1;
        else break;
    }
    return out->word_count > 0;
}

u32 osk_magic_resist_from_spells(OskMagicData *d, const u32 *spells, u32 n, f32 resist[OSK_MAGIC_RES_COUNT]) {
    u32 used = 0;
    for (u32 i = 0; i < n; i++) {
        OskRecSpel s;
        if (!spells[i] || !osk_rec_lookup_row(&d->spel, spells[i], &s, sizeof s) || s.type != OSK_SPEL_ABILITY) continue;
        u32 e[8 * 4];
        u32 k = osk_rec_lookup_list(&d->spel, s.effects, 4, e, 8);
        for (u32 j = 0; j < k; j++) {
            OskRecMgef m;
            if (!osk_rec_lookup_row(&d->mgef, e[j * 4], &m, sizeof m) || m.conditions) continue;
            if (m.archetype != OSK_MGEF_ARCH_VALUE_MOD && m.archetype != OSK_MGEF_ARCH_PEAK_VALUE_MOD) continue;
            int r = osk_magic_resist_index(m.actor_value);
            if (r < 0 || (m.flags & OSK_MGEF_F_DETRIMENTAL)) continue;
            f32 mag;
            memcpy(&mag, &e[j * 4 + 1], 4);
            resist[r] += mag;
            used++;
        }
    }
    return used;
}
