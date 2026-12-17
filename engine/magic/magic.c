/* engine/magic runtime: see magic.h (Agent M1). */
#include "magic/magic.h"

#include "core/profile.h"

#include <math.h>
#include <stddef.h>
#include <string.h>

/* ------------------------------------------------------------------ GMST */
void osk_magic_gmst_defaults(OskMagicGmst *g) {
    memset(g, 0, sizeof *g);
    g->skill_cost_base = 0.0025f;
    g->skill_cost_scale = 0.65f;
    g->max_resist = 85.f;
    g->knockback_time = 0.3f;
    g->light_forward = 13.f;
    g->light_side = -28.f;
    g->light_height = -60.f;
    g->magicka_regen_delay = 0.5f;
}

typedef struct { const char *name; size_t off; } MGmstField;
static const MGmstField kFields[] = {
    {"fMagicCasterPCSkillCostBase", offsetof(OskMagicGmst, skill_cost_base)},
    {"fMagicPCSkillCostScale", offsetof(OskMagicGmst, skill_cost_scale)},
    {"fPlayerMaxResistance", offsetof(OskMagicGmst, max_resist)},
    {"fKnockbackTime", offsetof(OskMagicGmst, knockback_time)},
    {"fMagicLightForwardOffset", offsetof(OskMagicGmst, light_forward)},
    {"fMagicLightSideOffset", offsetof(OskMagicGmst, light_side)},
    {"fMagicLightHeightOffset", offsetof(OskMagicGmst, light_height)},
    {"fDamagedMagickaRegenDelay", offsetof(OskMagicGmst, magicka_regen_delay)},
};

int osk_magic_gmst_set(OskMagicGmst *g, const char *name, f32 value) {
    for (u32 i = 0; i < sizeof kFields / sizeof kFields[0]; i++)
        if (strcmp(kFields[i].name, name) == 0) {
            *(f32 *)((u8 *)g + kFields[i].off) = value;
            g->loaded++;
            return 1;
        }
    return 0;
}
u32 osk_magic_gmst_count(void) { return (u32)(sizeof kFields / sizeof kFields[0]); }
const char *osk_magic_gmst_name(u32 i) { return i < osk_magic_gmst_count() ? kFields[i].name : NULL; }

/* ------------------------------------------------------------------ formulas */
f32 osk_magic_effect_cost(f32 base_cost, f32 magnitude, f32 duration, int concentration) {
    f32 m = magnitude < 1.f ? 1.f : magnitude;
    f32 d = concentration ? 1.f : (duration / 10.f < 1.f ? 1.f : duration / 10.f);
    return base_cost * powf(m, 1.1f) * powf(d, 1.1f);
}

f32 osk_magic_skill_cost(f32 base_cost, f32 skill, const OskMagicGmst *g) {
    if (skill < 0.f) skill = 0.f;
    f32 x = skill * g->skill_cost_base;
    f32 k = 1.f - (x > 0.f ? powf(x, g->skill_cost_scale) : 0.f);
    if (k < 0.f) k = 0.f;
    return base_cost * k;
}

int osk_magic_resist_index(s32 av) {
    switch (av) {
    case 41: return OSK_MAGIC_RES_FIRE;
    case 42: return OSK_MAGIC_RES_SHOCK;
    case 43: return OSK_MAGIC_RES_FROST;
    case 44: return OSK_MAGIC_RES_MAGIC;
    default: return -1;
    }
}

static f32 one_res(f32 r, f32 max) {
    if (r > max) r = max;
    return 1.f - r / 100.f; /* negative resistance (weakness) increases damage */
}

f32 osk_magic_resist_mult(const f32 resist[OSK_MAGIC_RES_COUNT], s32 resist_av, const OskMagicGmst *g) {
    if (!resist) return 1.f;
    int i = osk_magic_resist_index(resist_av);
    f32 k = i >= 0 && i != OSK_MAGIC_RES_MAGIC ? one_res(resist[i], g->max_resist) : 1.f;
    /* magic resistance applies to every hostile spell effect (UESP Skyrim:Magic Resistance; from memory, the page
     * refused automated access on 2026-12-08) */
    return k * one_res(resist[OSK_MAGIC_RES_MAGIC], g->max_resist);
}

/* ------------------------------------------------------------------ helpers */
static f32 dot3(const f32 a[3], const f32 b[3]) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
static void madd(f32 o[3], const f32 a[3], const f32 d[3], f32 t) {
    o[0] = a[0] + d[0] * t, o[1] = a[1] + d[1] * t, o[2] = a[2] + d[2] * t;
}
static int av_index(s32 av) {
    return av == OSK_AVI_HEALTH ? OSK_AV_HEALTH : av == OSK_AVI_MAGICKA ? OSK_AV_MAGICKA : av == OSK_AVI_STAMINA ? OSK_AV_STAMINA : -1;
}

void osk_magic_init(OskMagic *m, const OskMagicHooks *hooks, const OskMagicGmst *g) {
    memset(m, 0, sizeof *m);
    if (hooks) m->hooks = *hooks;
    if (g) m->gmst = *g;
    else osk_magic_gmst_defaults(&m->gmst);
    m->words_known = 1;
}

static void stop_loop(OskMagic *m, OskMagicCaster *c) {
    if (c->loop_voice && m->hooks.sound_stop) m->hooks.sound_stop(m->hooks.user, c->loop_voice);
    c->loop_voice = 0;
}

int osk_magic_equip(OskMagic *m, int hand, const OskMagicSpell *s) {
    if (hand < 0 || hand >= OSK_MAGIC_HANDS) return 0;
    if (s) {
        if (s->type == OSK_SPEL_VOICE || s->equip == OSK_EQUP_VOICE) return 0;
        if (s->equip == OSK_EQUP_LEFT_HAND && hand != OSK_MAGIC_HAND_LEFT) return 0;
        if (s->equip == OSK_EQUP_RIGHT_HAND && hand != OSK_MAGIC_HAND_RIGHT) return 0;
    }
    OskMagicCaster *c = &m->hand[hand];
    stop_loop(m, c);
    memset(c, 0, sizeof *c);
    c->spell = s;
    return 1;
}

void osk_magic_set_shout(OskMagic *m, const OskMagicShout *shout, u32 words_known) {
    m->shout = shout;
    m->words_known = words_known > 3 ? 3 : words_known; /* T-QUEST5: 0 = no word unlocked (the shout does not fire) */
    m->shout_hold = 0.f;
}

void osk_magic_set_targets(OskMagic *m, const OskCombatCapsule *caps, const u32 *ids, u32 n) {
    if (n > OSK_MAGIC_MAX_TARGETS) n = OSK_MAGIC_MAX_TARGETS;
    memcpy(m->caps, caps, n * sizeof *caps);
    memcpy(m->cap_ids, ids, n * sizeof *ids);
    m->cap_n = n;
}

void osk_magic_cancel(OskMagic *m) {
    for (int h = 0; h < OSK_MAGIC_HANDS; h++) {
        OskMagicCaster *c = &m->hand[h];
        stop_loop(m, c);
        c->state = OSK_MAGIC_ST_IDLE;
        c->want_cast = 0;
        c->t = c->cast_t = 0.f;
        c->stream_len = 0.f;
        c->last_target = 0;
    }
    m->shout_hold = 0.f;
}

static u32 play(OskMagic *m, u32 sndr, const f32 pos[3], int loop) {
    if (!sndr || !m->hooks.sound) return 0;
    return m->hooks.sound(m->hooks.user, sndr, pos, loop);
}

static void flash(OskMagic *m, const OskMagicSpell *s, const f32 pos[3]) {
    const u8 fx = s->fx;
    if (fx >= OSK_MAGIC_FX_COUNT || (s->art & OSK_MAGIC_ART_ON)) return; /* the app draws the spell's own impact */
    m->flash[fx] = 1;
    memcpy(m->flash_pos[fx], pos, sizeof m->flash_pos[fx]);
}

/* ------------------------------------------------------------------ effect application */
static OskMagicActive *active_find_or_alloc(OskMagic *m, u32 target, u32 mgef, u8 kind) {
    OskMagicActive *free_slot = NULL;
    for (u32 i = 0; i < OSK_MAGIC_MAX_ACTIVE; i++) {
        OskMagicActive *a = &m->active[i];
        if (a->remaining > 0.f && a->target == target && a->mgef == mgef && a->kind == kind) return a;
        if (!free_slot && a->remaining <= 0.f) free_slot = a;
    }
    if (free_slot) memset(free_slot, 0, sizeof *free_slot);
    return free_slot;
}

/* Damage `amount` of AV index `avi` on a target; returns health removed (0 for other AVs) and sets *killed. */
static f32 hurt(OskMagicTargetInfo *ti, int avi, f32 amount, u8 *killed) {
    if (amount <= 0.f || avi < 0) return 0.f;
    f32 before = ti->av->cur[avi];
    f32 after = before - amount;
    if (after < 0.f) after = 0.f;
    if (avi == OSK_AV_HEALTH && ti->essential && after < 1.f) after = before < 1.f ? before : 1.f;
    ti->av->cur[avi] = after;
    if (ti->av->delay[avi] < 0.5f) ti->av->delay[avi] = 0.5f; /* fDamaged<AV>RegenDelay (combat GMST default) */
    if (avi == OSK_AV_HEALTH && before > 0.f && after <= 0.f && killed) *killed = 1;
    return avi == OSK_AV_HEALTH ? before - after : 0.f;
}
static f32 heal(OskMagicTargetInfo *ti, int avi, f32 amount) {
    if (amount <= 0.f || avi < 0) return 0.f;
    f32 before = ti->av->cur[avi], after = before + amount;
    if (after > ti->av->base[avi]) after = ti->av->base[avi];
    ti->av->cur[avi] = after;
    return after - before;
}

u32 osk_magic_apply_spell(OskMagic *m, const OskMagicSpell *s, u32 id, f32 scale, const f32 pos[3], const f32 dir[3],
                          int first) {
    if (!s || !m->hooks.target) return 0;
    OskMagicTargetInfo ti;
    memset(&ti, 0, sizeof ti);
    if (!m->hooks.target(m->hooks.user, id, &ti) || !ti.av || ti.dead) return 0;
    if (first && m->hooks.effect)
        for (u32 k = 0; k < s->effect_count; k++)
            if (!s->effects[k].skipped) m->hooks.effect(m->hooks.user, id, s->form_id, s->effects[k].mgef);
    OskMagicHitEvent ev;
    memset(&ev, 0, sizeof ev);
    ev.spell = s->form_id;
    ev.first = (u8)first;
    if (pos) memcpy(ev.pos, pos, sizeof ev.pos);
    u32 applied = 0;
    for (u32 k = 0; k < s->effect_count; k++) {
        const OskMagicEffect *e = &s->effects[k];
        if (e->skipped) { m->st.effects_skipped++; continue; }
        int fire_forget = s->cast_type != OSK_CAST_CONCENTRATION;
        switch (e->archetype) {
        case OSK_MGEF_ARCH_VALUE_MOD:
        case OSK_MGEF_ARCH_PEAK_VALUE_MOD:
        case OSK_MGEF_ARCH_DUAL_VALUE_MOD:
        case OSK_MGEF_ARCH_ABSORB: {
            int avi = av_index(e->av), avi2 = e->archetype == OSK_MGEF_ARCH_DUAL_VALUE_MOD ? av_index(e->second_av) : -1;
            if (avi < 0) { m->st.unsupported++; continue; }
            if (e->flags & OSK_MGEF_F_RECOVER) { m->st.unsupported++; continue; } /* fortify/drain: not in the starter set */
            if (e->flags & OSK_MGEF_F_DETRIMENTAL) {
                f32 mult = (s->flags & OSK_SPEL_F_IGNORE_RESIST) ? 1.f : osk_magic_resist_mult(ti.resist, e->resist_av, &m->gmst);
                if (fire_forget && e->duration > 0.f) { /* damage over time */
                    OskMagicActive *a = active_find_or_alloc(m, id, e->mgef, OSK_MAGIC_ACT_VALUE);
                    if (a) {
                        a->target = id, a->spell = s->form_id, a->mgef = e->mgef, a->kind = OSK_MAGIC_ACT_VALUE;
                        a->av = (u8)avi, a->second_av = (u8)(avi2 < 0 ? 255 : avi2), a->second_w = e->second_av_weight;
                        a->rate = -e->magnitude * mult, a->remaining = e->duration;
                        a->hostile = (u8)((e->flags & OSK_MGEF_F_HOSTILE) != 0);
                    }
                } else {
                    f32 amt = e->magnitude * scale * mult;
                    ev.damage += hurt(&ti, avi, amt, &ev.killed);
                    if (avi2 >= 0) hurt(&ti, avi2, amt * e->second_av_weight, NULL);
                    if (e->taper_weight > 0.f && e->taper_duration > 0.f && amt > 0.f) { /* lingering "burn" */
                        OskMagicActive *a = active_find_or_alloc(m, id, e->mgef, OSK_MAGIC_ACT_TAPER);
                        if (a) {
                            a->target = id, a->spell = s->form_id, a->mgef = e->mgef, a->kind = OSK_MAGIC_ACT_TAPER;
                            a->av = (u8)avi, a->second_av = 255;
                            a->rate += amt * e->taper_weight;
                            a->remaining = e->taper_duration;
                            a->hostile = 1;
                        }
                    }
                    m->st.damage_dealt += amt;
                }
            } else {
                if (fire_forget && e->duration > 0.f) {
                    OskMagicActive *a = active_find_or_alloc(m, id, e->mgef, OSK_MAGIC_ACT_VALUE);
                    if (a) {
                        a->target = id, a->spell = s->form_id, a->mgef = e->mgef, a->kind = OSK_MAGIC_ACT_VALUE;
                        a->av = (u8)avi, a->second_av = 255, a->rate = e->magnitude, a->remaining = e->duration;
                    }
                } else {
                    f32 h = heal(&ti, avi, e->magnitude * scale);
                    ev.restored += h;
                    if (avi == OSK_AV_HEALTH) m->st.healed += h;
                }
            }
            if (e->flags & OSK_MGEF_F_HOSTILE) ev.hostile = 1;
            if (!ev.mgef) ev.mgef = e->mgef, ev.archetype = e->archetype;
            applied++;
            break;
        }
        case OSK_MGEF_ARCH_LIGHT: {
            OskMagicActive *a = active_find_or_alloc(m, id, e->mgef, OSK_MAGIC_ACT_LIGHT);
            if (a) {
                a->target = id, a->spell = s->form_id, a->mgef = e->mgef, a->kind = OSK_MAGIC_ACT_LIGHT;
                a->av = a->second_av = 255;
                a->remaining = e->duration > 0.f ? e->duration : 60.f;
                a->light = s->effect_light;
                if (id == 0) m->light_pos[0] = m->light_pos[1] = m->light_pos[2] = -1e9f; /* orb snaps next update */
            }
            if (!ev.mgef) ev.mgef = e->mgef, ev.archetype = e->archetype;
            applied++;
            break;
        }
        case OSK_MGEF_ARCH_STAGGER: {
            ev.magnitude = e->magnitude > ev.magnitude ? e->magnitude : ev.magnitude;
            if (dir) { /* knockback [ASSUMED]: magnitude * PROJ impact force * 8 units/s, horizontal, for fKnockbackTime */
                f32 h = sqrtf(dir[0] * dir[0] + dir[1] * dir[1]);
                f32 v = e->magnitude * (s->proj.impact_force > 0.f ? s->proj.impact_force : 10.f) * 8.f;
                if (h > 1e-4f) ev.push[0] = dir[0] / h * v, ev.push[1] = dir[1] / h * v;
            }
            if (e->flags & OSK_MGEF_F_HOSTILE) ev.hostile = 1;
            ev.archetype = OSK_MGEF_ARCH_STAGGER;
            if (!ev.mgef) ev.mgef = e->mgef;
            applied++;
            break;
        }
        default: m->st.unsupported++; break;
        }
    }
    m->st.effects_applied += applied;
    if (applied && m->hooks.hit) m->hooks.hit(m->hooks.user, id, &ev);
    return applied;
}

/* ------------------------------------------------------------------ targeting */
/* Nearest capsule touched by the segment origin + dir * [0, range] with radius r; static world occludes. */
static int ray_target(const OskMagic *m, const f32 o[3], const f32 dir[3], f32 range, f32 r, f32 *dist) {
    f32 b[3];
    madd(b, o, dir, range);
    int best = -1;
    f32 bd = range;
    for (u32 i = 0; i < m->cap_n; i++) {
        const OskCombatCapsule *c = &m->caps[i];
        f32 q0[3] = {c->feet[0], c->feet[1], c->feet[2] + c->radius};
        f32 q1[3] = {c->feet[0], c->feet[1], c->feet[2] + (c->height > 2.f * c->radius ? c->height - c->radius : c->radius)};
        f32 s, t;
        f32 d2 = osk_combat_seg_seg_dist2(o, b, q0, q1, &s, &t);
        f32 rr = r + c->radius;
        if (d2 > rr * rr) continue;
        f32 along = s * range;
        if (along < bd) bd = along, best = (int)i;
    }
    if (best >= 0 && m->hooks.raycast) {
        f32 t;
        if (m->hooks.raycast(m->hooks.user, o, dir, bd, &t) && t < bd - 8.f) { *dist = t; return -2; } /* blocked */
    }
    if (best < 0 && m->hooks.raycast) {
        f32 t;
        if (m->hooks.raycast(m->hooks.user, o, dir, range, &t)) { *dist = t; return -2; }
    }
    *dist = bd;
    return best;
}

/* magicka spent casting: regen pauses fDamagedMagickaRegenDelay (Skyrim.esm 0.5 s) */
static void drain(OskActorValues *av, f32 amount, const OskMagicGmst *g) {
    av->cur[OSK_AV_MAGICKA] -= amount;
    if (av->cur[OSK_AV_MAGICKA] < 0.f) av->cur[OSK_AV_MAGICKA] = 0.f;
    if (av->delay[OSK_AV_MAGICKA] < g->magicka_regen_delay) av->delay[OSK_AV_MAGICKA] = g->magicka_regen_delay;
}

static f32 skill_of(const OskMagicSpell *s, const OskMagicFrameIn *in) {
    int i = s->skill - OSK_AVI_ALTERATION;
    return i >= 0 && i < 5 ? in->skill[i] : 0.f;
}

static void spawn_projectile(OskMagic *m, const OskMagicSpell *s, const f32 o[3], const f32 dir[3], int wave) {
    OskMagicProjectile *p = NULL;
    for (u32 i = 0; i < OSK_MAGIC_MAX_PROJ && !p; i++)
        if (!m->proj[i].live) p = &m->proj[i];
    if (!p) { /* pool full: recycle the oldest */
        p = &m->proj[0];
        for (u32 i = 1; i < OSK_MAGIC_MAX_PROJ; i++)
            if (m->proj[i].age > p->age) p = &m->proj[i];
    }
    memset(p, 0, sizeof *p);
    p->spell = s;
    p->live = 1;
    p->kind = (u8)wave;
    p->fx = s->fx;
    memcpy(p->pos, o, sizeof p->pos);
    memcpy(p->origin, o, sizeof p->origin);
    memcpy(p->dir, dir, sizeof p->dir);
    f32 v = s->proj.speed > 0.f ? s->proj.speed : 1500.f;
    madd(p->vel, (f32[3]){0, 0, 0}, dir, v);
    p->range = s->proj.range > 0.f ? s->proj.range : 4096.f;
    if (!wave && p->range > 6000.f) p->range = 6000.f; /* slice budget: missiles live <= 6000 units */
    m->st.projectiles_fired++;
    play(m, s->proj.sound, o, 0);
}

/* Fire-and-forget release. */
static void cast_release(OskMagic *m, OskMagicCaster *c, const OskMagicFrameIn *in) {
    const OskMagicSpell *s = c->spell;
    f32 cost = osk_magic_skill_cost(s->base_cost, skill_of(s, in), &m->gmst);
    if (in->caster_av) drain(in->caster_av, cost, &m->gmst);
    play(m, s->sounds[OSK_MGEF_SND_RELEASE], c->origin, 0);
    c->casts++;
    m->st.casts++;
    if (m->hooks.skill_use && s->skill >= 0) m->hooks.skill_use(m->hooks.user, s->skill, s->base_cost); /* T-SKILLS */
    if (m->hooks.cast) m->hooks.cast(m->hooks.user, s->form_id); /* T-QUEST5 */
    if (s->delivery == OSK_DELIVERY_SELF) {
        osk_magic_apply_spell(m, s, 0, 1.f, in->caster_pos, NULL, 1);
        flash(m, s, c->origin);
        return;
    }
    u16 t = s->proj.form ? s->proj.type : 0;
    if (t & (OSK_PROJ_MISSILE | OSK_PROJ_LOBBER | OSK_PROJ_ARROW) || s->delivery == OSK_DELIVERY_TARGET_LOCATION) {
        spawn_projectile(m, s, c->origin, c->dir, 0);
    } else if (t & OSK_PROJ_CONE) {
        spawn_projectile(m, s, c->origin, c->dir, 1);
    } else { /* beam / flame / target actor / contact: hitscan */
        f32 range = s->delivery == OSK_DELIVERY_CONTACT ? 192.f : (s->proj.range > 0.f ? s->proj.range : 2048.f), d;
        int i = ray_target(m, c->origin, c->dir, range, s->proj.radius > 0.f ? s->proj.radius : 10.f, &d);
        if (i >= 0) {
            f32 hp[3];
            madd(hp, c->origin, c->dir, d);
            osk_magic_apply_spell(m, s, m->cap_ids[i], 1.f, hp, c->dir, 1);
            flash(m, s, hp);
        }
        c->stream_len = d;
    }
}

/* One concentration frame. */
static void cast_concentrate(OskMagic *m, OskMagicCaster *c, const OskMagicFrameIn *in) {
    const OskMagicSpell *s = c->spell;
    if (m->hooks.cast && c->cast_t <= in->dt) m->hooks.cast(m->hooks.user, s->form_id); /* T-QUEST5: first frame */
    if (s->delivery == OSK_DELIVERY_SELF) {
        osk_magic_apply_spell(m, s, 0, in->dt, in->caster_pos, NULL, c->cast_t <= in->dt);
        return;
    }
    u16 t = s->proj.form ? s->proj.type : 0;
    f32 range = s->delivery == OSK_DELIVERY_CONTACT ? 192.f : (s->proj.range > 0.f ? s->proj.range : 1024.f);
    /* flames: a widening stream ([ASSUMED] radius + 24 units); beams: the projectile radius */
    f32 r = (s->proj.radius > 0.f ? s->proj.radius : 10.f) + ((t & OSK_PROJ_FLAME) ? 24.f : 0.f);
    f32 d;
    int i = ray_target(m, c->origin, c->dir, range, r, &d);
    c->stream_len = d;
    if (i >= 0) {
        f32 hp[3];
        madd(hp, c->origin, c->dir, d);
        u32 id = m->cap_ids[i];
        osk_magic_apply_spell(m, s, id, in->dt, hp, c->dir, id != c->last_target);
        if (id != c->last_target) flash(m, s, hp);
        c->last_target = id;
    } else {
        c->last_target = 0;
    }
}

static void update_hand(OskMagic *m, int h, const OskMagicFrameIn *in) {
    OskMagicCaster *c = &m->hand[h];
    const OskMagicSpell *s = c->spell;
    int held = in->held[h] != 0;
    int pressed = held && !c->held, released = !held && c->held;
    c->held = (u8)held;
    if (pressed) c->want_cast = 1;
    if (!held) c->want_cast = 0;
    c->fizzled = 0;
    memcpy(c->origin, in->hand[h], sizeof c->origin);
    memcpy(c->dir, in->aim_dir, sizeof c->dir);
    if (!s) { c->state = OSK_MAGIC_ST_IDLE; c->want_cast = 0; return; }
    if (s->delivery != OSK_DELIVERY_SELF) { /* aim from the hand to where the camera ray points (1500 u) */
        f32 tgt[3], d[3];
        madd(tgt, in->aim_origin, in->aim_dir, 1500.f);
        d[0] = tgt[0] - c->origin[0], d[1] = tgt[1] - c->origin[1], d[2] = tgt[2] - c->origin[2];
        f32 l = sqrtf(dot3(d, d));
        if (l > 1.f) c->dir[0] = d[0] / l, c->dir[1] = d[1] / l, c->dir[2] = d[2] / l;
    }
    f32 cost = osk_magic_skill_cost(s->base_cost, skill_of(s, in), &m->gmst);
    f32 mp = in->caster_av ? in->caster_av->cur[OSK_AV_MAGICKA] : 1e9f;
    int conc = s->cast_type == OSK_CAST_CONCENTRATION;
    c->t += in->dt;
    switch (c->state) {
    case OSK_MAGIC_ST_IDLE:
    case OSK_MAGIC_ST_RELEASE:
        if (c->state == OSK_MAGIC_ST_RELEASE && c->t < 0.25f) break;
        c->state = OSK_MAGIC_ST_IDLE;
        c->stream_len = 0.f;
        if (!c->want_cast || !in->ready) break;
        c->want_cast = 0;
        if (mp < (conc ? cost * 0.1f : cost) || mp <= 0.f) { /* not enough magicka (Skyrim: the bar flashes) */
            c->fizzled = 1;
            m->st.fizzles++;
            break;
        }
        c->state = OSK_MAGIC_ST_CHARGING;
        c->t = 0.f;
        c->cast_t = 0.f;
        c->last_target = 0;
        if (!conc) play(m, s->sounds[OSK_MGEF_SND_CHARGE], c->origin, 0);
        /* zero charge time casts this frame */
        /* fall through */
    case OSK_MAGIC_ST_CHARGING:
        if (!held || !in->ready) { c->state = OSK_MAGIC_ST_IDLE; break; }
        if (c->t < s->charge_time) break;
        if (conc) {
            c->state = OSK_MAGIC_ST_CASTING;
            c->t = 0.f;
            c->casts++;
            m->st.casts++;
            play(m, s->sounds[OSK_MGEF_SND_RELEASE], c->origin, 0);
            c->loop_voice = play(m, s->sounds[OSK_MGEF_SND_CAST_LOOP], c->origin, 1);
        } else {
            c->state = OSK_MAGIC_ST_READY;
            c->t = 0.f;
            play(m, s->sounds[OSK_MGEF_SND_READY], c->origin, 0);
            break;
        }
        /* fallthrough */
    case OSK_MAGIC_ST_CASTING:
        if (!held || !in->ready || mp < cost * in->dt || (in->caster_av && mp <= 0.f)) {
            stop_loop(m, c);
            c->state = OSK_MAGIC_ST_RELEASE;
            c->t = 0.f;
            c->stream_len = 0.f;
            break;
        }
        if (in->caster_av) drain(in->caster_av, cost * in->dt, &m->gmst);
        if (m->hooks.skill_use && s->skill >= 0 && in->dt > 0.f) m->hooks.skill_use(m->hooks.user, s->skill, s->base_cost * in->dt);
        c->cast_t += in->dt;
        cast_concentrate(m, c, in);
        break;
    case OSK_MAGIC_ST_READY:
        if (!in->ready) { c->state = OSK_MAGIC_ST_IDLE; break; }
        if (released) {
            if (mp >= cost) cast_release(m, c, in);
            else { c->fizzled = 1; m->st.fizzles++; }
            c->state = OSK_MAGIC_ST_RELEASE;
            c->t = 0.f;
        }
        break;
    default: c->state = OSK_MAGIC_ST_IDLE; break;
    }
    (void)released;
}

static void fire_shout(OskMagic *m, u32 level, const OskMagicFrameIn *in) {
    const OskMagicSpell *s = &m->shout->spells[level - 1];
    f32 o[3] = {in->caster_pos[0], in->caster_pos[1], in->caster_pos[2] + (in->caster_height > 0.f ? in->caster_height : 120.f) - 10.f};
    f32 dir[3] = {sinf(in->caster_heading), cosf(in->caster_heading), 0.f};
    if (in->aim_dir[0] * in->aim_dir[0] + in->aim_dir[1] * in->aim_dir[1] > 1e-4f) memcpy(dir, in->aim_dir, sizeof dir);
    m->shout_cooldown = m->shout->recovery[level - 1];
    m->shout_level_last = (u8)level;
    m->shouts++;
    m->st.casts++;
    if (m->hooks.cast) m->hooks.cast(m->hooks.user, s->form_id); /* T-QUEST5 */
    play(m, s->sounds[OSK_MGEF_SND_RELEASE], o, 0);
    if (s->proj.form && (s->proj.type & OSK_PROJ_CONE)) spawn_projectile(m, s, o, dir, 1);
    else if (s->proj.form) spawn_projectile(m, s, o, dir, 0);
    else if (s->delivery == OSK_DELIVERY_SELF) osk_magic_apply_spell(m, s, 0, 1.f, in->caster_pos, NULL, 1);
    else { /* aimed without a projectile: hitscan along the aim, never the caster */
        f32 d;
        int i = ray_target(m, o, dir, s->proj.range > 0.f ? s->proj.range : 1000.f, 32.f, &d);
        if (i >= 0) {
            f32 hp[3];
            madd(hp, o, dir, d);
            osk_magic_apply_spell(m, s, m->cap_ids[i], 1.f, hp, dir, 1);
        }
    }
}

static void update_shout(OskMagic *m, const OskMagicFrameIn *in) {
    if (m->shout_cooldown > 0.f) m->shout_cooldown -= in->dt;
    if (m->shout_cooldown < 0.f) m->shout_cooldown = 0.f;
    if (!m->shout || !m->shout->word_count) return;
    u32 maxl = m->words_known < m->shout->word_count ? m->words_known : m->shout->word_count;
    if (!maxl) { m->shout_hold = 0.f; return; } /* T-QUEST5: no word of it unlocked yet */
    if (in->shout_held) {
        m->shout_hold += in->dt;
        if (m->shout_hold < 1.2f || maxl < 3) return; /* Skyrim: hold longer for more words; full shout fires itself */
    } else if (m->shout_hold <= 0.f) {
        return;
    }
    u32 level = 1 + (m->shout_hold >= OSK_MAGIC_SHOUT_WORD2_S) + (m->shout_hold >= OSK_MAGIC_SHOUT_WORD3_S);
    if (level > maxl) level = maxl;
    m->shout_hold = in->shout_held ? -1e9f : 0.f; /* fired: ignore the rest of this hold */
    if (m->shout_cooldown > 0.f) { m->st.fizzles++; return; }
    fire_shout(m, level, in);
}

/* ------------------------------------------------------------------ projectiles */
static void update_projectiles(OskMagic *m, f32 dt) {
    for (u32 pi = 0; pi < OSK_MAGIC_MAX_PROJ; pi++) {
        OskMagicProjectile *p = &m->proj[pi];
        if (!p->live) continue;
        const OskMagicSpell *s = p->spell;
        p->age += dt;
        f32 v = s->proj.speed > 0.f ? s->proj.speed : 1500.f;
        if (p->kind == 1) { /* cone wave: hits every capsule the front passes inside the cone */
            f32 front = p->travelled + v * dt;
            f32 half = (s->proj.cone_spread > 0.f ? s->proj.cone_spread : 15.f) * 0.0174533f;
            for (u32 i = 0; i < m->cap_n && p->hit_n < OSK_MAGIC_WAVE_HITS; i++) {
                const OskCombatCapsule *c = &m->caps[i];
                f32 to[3] = {c->feet[0] - p->origin[0], c->feet[1] - p->origin[1], c->feet[2] + c->height * 0.5f - p->origin[2]};
                f32 d = sqrtf(dot3(to, to));
                if (d > front || d > p->range || d < 1.f) continue;
                f32 cosang = dot3(to, p->dir) / d, widen = asinf(c->radius < d ? c->radius / d : 1.f);
                if (cosang < cosf(half + widen)) continue;
                int seen = 0;
                for (u32 k = 0; k < p->hit_n; k++) seen |= p->hit_ids[k] == m->cap_ids[i];
                if (seen) continue;
                p->hit_ids[p->hit_n++] = m->cap_ids[i];
                f32 t;
                f32 n[3] = {to[0] / d, to[1] / d, to[2] / d};
                if (m->hooks.raycast && m->hooks.raycast(m->hooks.user, p->origin, n, d - c->radius, &t)) continue; /* behind a wall */
                f32 hp[3] = {c->feet[0], c->feet[1], c->feet[2] + c->height * 0.5f};
                osk_magic_apply_spell(m, s, m->cap_ids[i], 1.f, hp, n, 1);
                m->st.wave_hits++;
                play(m, s->sounds[OSK_MGEF_SND_HIT], hp, 0);
            }
            p->travelled = front;
            madd(p->pos, p->origin, p->dir, front);
            if (front >= p->range) p->live = 0;
            continue;
        }
        /* missile */
        f32 step = v * dt;
        f32 r = s->proj.radius > 0.f ? s->proj.radius : 10.f, d;
        int i = ray_target(m, p->pos, p->dir, step, r, &d);
        if (i != -1) { /* actor (>= 0) or static (-2) */
            f32 hp[3];
            madd(hp, p->pos, p->dir, d);
            if (i >= 0) {
                osk_magic_apply_spell(m, s, m->cap_ids[i], 1.f, hp, p->dir, 1);
                m->st.projectile_hits++;
            }
            play(m, s->sounds[OSK_MGEF_SND_HIT], hp, 0);
            flash(m, s, hp);
            memcpy(p->pos, hp, sizeof p->pos);
            p->live = 0;
            p->struck = 1;
            continue;
        }
        madd(p->pos, p->pos, p->dir, step);
        p->travelled += step;
        if (p->travelled >= p->range || p->age > 8.f) p->live = 0;
    }
}

/* ------------------------------------------------------------------ active effects */
static void update_active(OskMagic *m, const OskMagicFrameIn *in) {
    u32 n = 0;
    for (u32 i = 0; i < OSK_MAGIC_MAX_ACTIVE; i++) {
        OskMagicActive *a = &m->active[i];
        if (a->remaining <= 0.f) continue;
        f32 dt = in->dt < a->remaining ? in->dt : a->remaining;
        if (a->kind == OSK_MAGIC_ACT_LIGHT) {
            a->remaining -= in->dt;
            if (a->target == 0) { /* Candlelight orb: beside and above the caster's head ([ASSUMED] eye + 30 units) */
                f32 fx = sinf(in->caster_heading), fy = cosf(in->caster_heading);
                f32 eye = in->caster_height > 0.f ? in->caster_height : 120.f;
                f32 want[3] = {in->caster_pos[0] + fx * m->gmst.light_forward + fy * m->gmst.light_side,
                               in->caster_pos[1] + fy * m->gmst.light_forward - fx * m->gmst.light_side,
                               in->caster_pos[2] + eye + 30.f};
                f32 k = in->dt * 6.f > 1.f ? 1.f : in->dt * 6.f;
                f32 dx = want[0] - m->light_pos[0], dy = want[1] - m->light_pos[1], dz = want[2] - m->light_pos[2];
                if (dx * dx + dy * dy + dz * dz > 400.f * 400.f) k = 1.f; /* teleport / first frame */
                m->light_pos[0] += dx * k, m->light_pos[1] += dy * k, m->light_pos[2] += dz * k;
            }
            n++;
            continue;
        }
        OskMagicTargetInfo ti;
        memset(&ti, 0, sizeof ti);
        if (!m->hooks.target || !m->hooks.target(m->hooks.user, a->target, &ti) || !ti.av || ti.dead) {
            a->remaining = 0.f;
            continue;
        }
        OskMagicHitEvent ev;
        memset(&ev, 0, sizeof ev);
        ev.spell = a->spell, ev.mgef = a->mgef, ev.hostile = a->hostile;
        if (a->kind == OSK_MAGIC_ACT_TAPER) {
            f32 amt = a->rate * (dt / a->remaining);
            a->rate -= amt;
            ev.damage = hurt(&ti, a->av, amt, &ev.killed);
            m->st.damage_dealt += amt;
        } else if (a->rate < 0.f) {
            f32 amt = -a->rate * dt;
            ev.damage = hurt(&ti, a->av, amt, &ev.killed);
            if (a->second_av != 255) hurt(&ti, a->second_av, amt * a->second_w, NULL);
            m->st.damage_dealt += amt;
        } else {
            ev.restored = heal(&ti, a->av, a->rate * dt);
            if (a->av == OSK_AV_HEALTH) m->st.healed += ev.restored;
        }
        a->remaining -= in->dt;
        if (m->hooks.hit && (ev.damage > 0.f || ev.killed)) m->hooks.hit(m->hooks.user, a->target, &ev);
        if (a->remaining > 0.f) n++;
    }
    m->st.active = n;
}

void osk_magic_update(OskMagic *m, const OskMagicFrameIn *in) {
    u64 t0 = osk_time_us();
    memset(m->flash, 0, sizeof m->flash);
    m->ready = in->ready;
    if (in->dt > 0.f) {
        for (int h = 0; h < OSK_MAGIC_HANDS; h++) update_hand(m, h, in);
        update_shout(m, in);
        update_projectiles(m, in->dt);
        update_active(m, in);
    }
    u32 live = 0;
    for (u32 i = 0; i < OSK_MAGIC_MAX_PROJ; i++) live += m->proj[i].live;
    m->st.live_projectiles = live;
    m->st.update_us = (u32)(osk_time_us() - t0);
}

/* ------------------------------------------------------------------ lights */
static u32 push_light(f32 (*out)[8], u32 n, u32 cap, const f32 p[3], const OskMagicLightDef *l, f32 scale) {
    if (n >= cap || !l || l->radius <= 0.f) return n;
    out[n][0] = p[0], out[n][1] = p[1], out[n][2] = p[2], out[n][3] = l->radius * scale;
    out[n][4] = l->rgb[0], out[n][5] = l->rgb[1], out[n][6] = l->rgb[2], out[n][7] = 0.f;
    return n + 1;
}

u32 osk_magic_lights(const OskMagic *m, f32 (*out)[8], u32 cap) {
    u32 n = 0;
    for (u32 i = 0; i < OSK_MAGIC_MAX_ACTIVE; i++) /* Light effects first (Candlelight lights the scene) */
        if (m->active[i].remaining > 0.f && m->active[i].kind == OSK_MAGIC_ACT_LIGHT && m->active[i].target == 0) {
            n = push_light(out, n, cap, m->light_pos, &m->active[i].light, 1.f);
            break;
        }
    for (u32 i = 0; i < OSK_MAGIC_MAX_PROJ; i++)
        if (m->proj[i].live && m->proj[i].kind == 0) n = push_light(out, n, cap, m->proj[i].pos, &m->proj[i].spell->proj.light, 1.f);
    for (int h = 0; h < OSK_MAGIC_HANDS; h++) {
        const OskMagicCaster *c = &m->hand[h];
        if (!c->spell || c->state == OSK_MAGIC_ST_IDLE) continue;
        if (c->state == OSK_MAGIC_ST_CASTING && c->stream_len > 0.f && c->spell->proj.light.radius > 0.f) {
            f32 mid[3]; /* stream light half way along the flames / beam */
            madd(mid, c->origin, c->dir, c->stream_len * 0.5f);
            n = push_light(out, n, cap, mid, &c->spell->proj.light, 1.f);
        } else {
            n = push_light(out, n, cap, c->origin, &c->spell->hand_light, 2.f); /* hand lights are tiny (30-50 u) */
        }
    }
    return n;
}

f32 osk_magic_light_remaining(const OskMagic *m, u32 *spell) {
    for (u32 i = 0; i < OSK_MAGIC_MAX_ACTIVE; i++)
        if (m->active[i].remaining > 0.f && m->active[i].kind == OSK_MAGIC_ACT_LIGHT && m->active[i].target == 0) {
            if (spell) *spell = m->active[i].spell;
            return m->active[i].remaining;
        }
    if (spell) *spell = 0;
    return 0.f;
}

void osk_magic_restore_light(OskMagic *m, const OskMagicSpell *s, f32 remaining) {
    if (!s || remaining <= 0.f) return;
    for (u32 k = 0; k < s->effect_count; k++) {
        if (s->effects[k].archetype != OSK_MGEF_ARCH_LIGHT) continue;
        OskMagicActive *a = active_find_or_alloc(m, 0, s->effects[k].mgef, OSK_MAGIC_ACT_LIGHT);
        if (!a) return;
        a->target = 0, a->spell = s->form_id, a->mgef = s->effects[k].mgef, a->kind = OSK_MAGIC_ACT_LIGHT;
        a->av = a->second_av = 255;
        a->remaining = remaining;
        a->light = s->effect_light;
        m->light_pos[0] = m->light_pos[1] = m->light_pos[2] = -1e9f; /* snaps next update */
        return;
    }
}

/* ------------------------------------------------------------------ save blob ('MAGC') */
void osk_magic_save_fill(const OskMagic *m, const u32 *known, u32 known_n, OskMagicSave *out) {
    memset(out, 0, sizeof *out);
    out->version = OSK_MAGIC_SAVE_VERSION;
    for (int h = 0; h < OSK_MAGIC_HANDS; h++) out->equipped[h] = m->hand[h].spell ? m->hand[h].spell->form_id : 0;
    out->shout = m->shout ? m->shout->form_id : 0;
    out->words_known = m->shout ? m->words_known : 0;
    out->shout_cooldown = m->shout_cooldown > 0.f ? m->shout_cooldown : 0.f;
    out->shout_level_last = m->shout_level_last;
    out->light_remaining = osk_magic_light_remaining(m, &out->light_spell);
    if (known)
        for (u32 i = 0; i < known_n && out->known_count < OSK_MAGIC_SAVE_KNOWN; i++)
            if (known[i]) out->known[out->known_count++] = known[i];
}

int osk_magic_save_parse(const void *data, u32 size, OskMagicSave *out) {
    if (!data || size < sizeof *out) return 0;
    OskMagicSave s;
    memcpy(&s, data, sizeof s);
    if (s.version != OSK_MAGIC_SAVE_VERSION || s.known_count > OSK_MAGIC_SAVE_KNOWN || s.words_known > 3 ||
        s.shout_level_last > 3)
        return 0;
    if (!(s.shout_cooldown >= 0.f && s.shout_cooldown < 1e5f) || !(s.light_remaining >= 0.f && s.light_remaining < 1e5f)) return 0;
    *out = s;
    return 1;
}

void osk_magic_save_apply(OskMagic *m, const OskMagicSave *s, const OskMagicSpell *light_spell) {
    m->shout_cooldown = 0.f;
    m->shout_level_last = 0;
    m->shout_hold = 0.f;
    if (m->shout && s->shout == m->shout->form_id && s->shout_level_last >= 1 && s->shout_level_last <= 3) {
        f32 rec = m->shout->recovery[s->shout_level_last - 1];
        m->shout_level_last = (u8)s->shout_level_last;
        m->shout_cooldown = s->shout_cooldown < rec ? s->shout_cooldown : rec;
    }
    for (u32 i = 0; i < OSK_MAGIC_MAX_ACTIVE; i++) /* drop any Light on the player, then restore the saved one */
        if (m->active[i].kind == OSK_MAGIC_ACT_LIGHT && m->active[i].target == 0) m->active[i].remaining = 0.f;
    if (light_spell && light_spell->form_id == s->light_spell && s->light_remaining > 0.f)
        osk_magic_restore_light(m, light_spell, s->light_remaining);
}
