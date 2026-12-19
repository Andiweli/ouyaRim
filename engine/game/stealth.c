#include "game/stealth.h"

#include <math.h>
#include <string.h>

/* Skyrim.esm GMST values (osk-records dump --gmst <name>). */
#define SNEAK_MAX_DISTANCE 2500.f       /* fSneakMaxDistance */
#define SNEAK_EXTERIOR_DIST_MULT 2.1f   /* fSneakExteriorDistanceMult */
#define SNEAK_SOUND_LOS_MULT 0.3f       /* fSneakSoundLosMult: outside the view cone the observer only hears */
#define SNEAK_RUNNING_MULT 2.0f         /* fSneakRunningMult */
#define SNEAK_SKILL_MULT 0.5f           /* fSneakSkillMult */
#define SNEAK_BASE_VALUE -15.f          /* fSneakBaseValue */
#define SNEAK_LIGHT_EXTERIOR_MULT 0.5f  /* fSneakLightExteriorMult: night outdoors */
#define SNEAK_DIST_ATTEN_EXP 2.0f       /* fSneakDistanceAttenuationExponent (TESV.exe FUN_00598970) */
/* Forward hemisphere view cone: 90 deg half-angle (cos 90 = 0.0), never seeing behind shoulders. */
#define VIEW_HALF_ANGLE_COS 0.0f
#define INTERIOR_LIGHT 0.6f
#define STILL_MULT 0.5f

static f32 st_clamp(f32 v, f32 lo, f32 hi) { return v < lo ? lo : v > hi ? hi : v; }

void osk_stealth_gmst_defaults(OskStealthGmst *g) {
    if (!g) return;
    memset(g, 0, sizeof *g);
    g->max_distance         = SNEAK_MAX_DISTANCE;        /* 2500.0 Skyrim.esm */
    g->exterior_dist_mult   = SNEAK_EXTERIOR_DIST_MULT;  /* 2.1 Skyrim.esm */
    g->sound_los_mult       = SNEAK_SOUND_LOS_MULT;      /* 0.3 Skyrim.esm */
    g->running_mult         = SNEAK_RUNNING_MULT;        /* 2.0 */
    g->skill_mult           = SNEAK_SKILL_MULT;          /* 0.5 */
    g->base_value           = SNEAK_BASE_VALUE;          /* -15.0 */
    g->light_exterior_mult  = SNEAK_LIGHT_EXTERIOR_MULT; /* 0.5 */
    g->light_mult           = 1.4f;                      /* fSneakLightMult (TESV.exe) */
    g->light_move_mult      = 0.01f;                     /* fSneakLightMoveMult */
    g->light_run_mult       = 0.2f;                      /* fSneakLightRunMult */
    g->equipped_weight_base = 12.0f;                     /* fSneakEquippedWeightBase */
    g->equipped_weight_mult = 0.5f;                      /* fSneakEquippedWeightMult */
    g->dist_atten_exp       = SNEAK_DIST_ATTEN_EXP;      /* 2.0 */
    g->alert_mod            = 0.2f;                      /* fSneakAlertMod */
    g->sleep_mod            = -0.2f;                     /* fSneakSleepMod */
    g->sounds_mult          = 1.6f;                      /* fSneakSoundsMult */
    g->view_cone_deg        = 190.0f;                    /* fDetectionViewCone */
    g->action_timer         = 1.2f;                      /* fDetectionActionTimer */
}

int osk_stealth_gmst_set(OskStealthGmst *g, const char *name, f32 value) {
    if (!g || !name) return 0;
    if (!strcmp(name, "fSneakMaxDistance"))                { g->max_distance = value; g->loaded++; return 1; }
    if (!strcmp(name, "fSneakExteriorDistanceMult"))       { g->exterior_dist_mult = value; g->loaded++; return 1; }
    if (!strcmp(name, "fSneakSoundLosMult"))               { g->sound_los_mult = value; g->loaded++; return 1; }
    if (!strcmp(name, "fSneakRunningMult"))                { g->running_mult = value; g->loaded++; return 1; }
    if (!strcmp(name, "fSneakSkillMult"))                  { g->skill_mult = value; g->loaded++; return 1; }
    if (!strcmp(name, "fSneakBaseValue"))                  { g->base_value = value; g->loaded++; return 1; }
    if (!strcmp(name, "fSneakLightExteriorMult"))          { g->light_exterior_mult = value; g->loaded++; return 1; }
    if (!strcmp(name, "fSneakLightMult"))                  { g->light_mult = value; g->loaded++; return 1; }
    if (!strcmp(name, "fSneakLightMoveMult"))              { g->light_move_mult = value; g->loaded++; return 1; }
    if (!strcmp(name, "fSneakLightRunMult"))               { g->light_run_mult = value; g->loaded++; return 1; }
    if (!strcmp(name, "fSneakEquippedWeightBase"))         { g->equipped_weight_base = value; g->loaded++; return 1; }
    if (!strcmp(name, "fSneakEquippedWeightMult"))         { g->equipped_weight_mult = value; g->loaded++; return 1; }
    if (!strcmp(name, "fSneakDistanceAttenuationExponent")){ g->dist_atten_exp = value; g->loaded++; return 1; }
    if (!strcmp(name, "fSneakAlertMod"))                   { g->alert_mod = value; g->loaded++; return 1; }
    if (!strcmp(name, "fSneakSleepMod"))                   { g->sleep_mod = value; g->loaded++; return 1; }
    if (!strcmp(name, "fSneakSoundsMult"))                 { g->sounds_mult = value; g->loaded++; return 1; }
    if (!strcmp(name, "fDetectionViewCone"))               { g->view_cone_deg = value; g->loaded++; return 1; }
    if (!strcmp(name, "fDetectionActionTimer"))            { g->action_timer = value; g->loaded++; return 1; }
    return 0;
}

f32 osk_stealth_detection(const OskStealthIn *in, const OskStealthObserver *obs, u32 count) {
    if (!in) return 0.f;
    if (in->in_combat) return 1.f;
    const f32 maxd = SNEAK_MAX_DISTANCE * (in->exterior ? SNEAK_EXTERIOR_DIST_MULT : 1.f);
    f32 light;
    if (in->has_light_level) {
        light = st_clamp(in->light_level, 0.05f, 1.f);
    } else {
        f32 day = st_clamp(in->daylight, 0.f, 1.f);
        light = in->exterior ? SNEAK_LIGHT_EXTERIOR_MULT + (1.f - SNEAK_LIGHT_EXTERIOR_MULT) * day : INTERIOR_LIGHT;
    }
    const int moving = in->sprinting || in->speed > 10.f;
    const f32 move_base = in->sprinting ? SNEAK_RUNNING_MULT : (in->speed > 10.f ? 1.f : STILL_MULT);
    const f32 eff_muffle = in->silence_perk ? 1.f : st_clamp(in->muffle, 0.f, 1.f);
    const f32 weight_noise = moving ? (1.f + st_clamp(in->armor_weight, 0.f, 100.f) * 0.01f) : 1.f;
    /* Muffled Movement / Muffle / Silence scale the movement noise term directly rather than halving speed before > 10. */
    const f32 sound_move = moving ? (move_base * weight_noise * (1.f - eff_muffle) + STILL_MULT * eff_muffle) : STILL_MULT;
    const f32 vis_move = in->invisible ? 0.f : (0.7f * move_base + 0.3f * sound_move);
    f32 skill = 1.f - in->sneak_skill * SNEAK_SKILL_MULT / 100.f;
    if (skill < 0.f) skill = 0.f;
    const f32 p_eye_z = in->player_eye_z > 0.f ? in->player_eye_z : 80.f;
    const f32 p_eye[3] = {in->player[0], in->player[1], in->player[2] + p_eye_z};

    f32 best = 0.f;
    for (u32 i = 0; i < count; i++) {
        f32 dx = in->player[0] - obs[i].pos[0], dy = in->player[1] - obs[i].pos[1], dz = in->player[2] - obs[i].pos[2];
        f32 d = sqrtf(dx * dx + dy * dy + dz * dz);
        if (d >= maxd) continue;

        int in_cone = 0;
        if (d > 1.f) {
            f32 c = (sinf(obs[i].heading) * dx + cosf(obs[i].heading) * dy) / sqrtf(dx * dx + dy * dy + 1e-6f);
            if (c > VIEW_HALF_ANGLE_COS) in_cone = 1;
        } else {
            in_cone = 1;
        }
        int has_los = in_cone;
        if (has_los && in->los_fn) {
            const f32 o_eye[3] = {obs[i].pos[0], obs[i].pos[1], obs[i].pos[2] + 110.f};
            has_los = in->los_fn(in->los_user, o_eye, p_eye) != 0;
        }

        f32 dist_lin = 1.f - d / maxd;
        if (dist_lin < 0.f) dist_lin = 0.f;
        f32 dist_f = powf(dist_lin, SNEAK_DIST_ATTEN_EXP);
        f32 pts;
        if (has_los && !in->invisible) {
            pts = 100.f * dist_f * 1.0f * light * vis_move * skill + SNEAK_BASE_VALUE;
        } else {
            /* Occluded, behind observer, or invisible: pure audio detection (independent of light level). */
            pts = 100.f * dist_f * SNEAK_SOUND_LOS_MULT * sound_move * skill + SNEAK_BASE_VALUE;
        }

        /* Sound event impulses (weapon swings, footsteps, spells, shouts, Throw Voice lures) */
        if (in->sounds && in->sound_count) {
            for (u32 s = 0; s < in->sound_count; s++) {
                const OskStealthSoundEvent *ev = &in->sounds[s];
                if (ev->is_spell && in->quiet_casting) continue;
                f32 loud = ev->loudness > 0.f ? ev->loudness : 0.f;
                if (loud <= 0.f) continue;
                f32 rad = ev->radius > 0.f ? ev->radius : loud * 25.f;
                f32 ex = ev->pos[0] - obs[i].pos[0], ey = ev->pos[1] - obs[i].pos[1], ez = ev->pos[2] - obs[i].pos[2];
                f32 ed = sqrtf(ex * ex + ey * ey + ez * ez);
                if (ed >= rad) continue;
                if (ev->is_lure) {
                    /* Distraction (e.g. Throw Voice): draws observer's attention away if lure is nearer than player */
                    if (ed < d) pts *= 0.65f;
                } else {
                    f32 impulse = loud * (1.f - ed / rad) * (1.f - 0.5f * eff_muffle) * skill;
                    pts += impulse;
                }
            }
        }

        if (pts > best) best = pts;
    }
    return best <= 0.f ? 0.f : best >= 100.f ? 1.f : best / 100.f;
}

f32 osk_stealth_sneak_attack_mult(u32 weapon_anim, int is_arrow, int has_backstab, int has_deadly_aim,
                                  int has_assassins_blade) {
    if (is_arrow || weapon_anim == 7 || weapon_anim == 9) return has_deadly_aim ? 3.0f : 2.0f;
    if (weapon_anim == 2) { /* dagger */
        if (has_assassins_blade) return 15.0f;
        if (has_backstab) return 6.0f;
        return 3.0f;
    }
    if (weapon_anim >= 1 && weapon_anim <= 4) return has_backstab ? 6.0f : 2.0f; /* 1H base is 2.0x */
    return 2.0f; /* 2H / unarmed */
}

int osk_stealth_can_sneak_attack(int sneaking, f32 detection) {
    return sneaking && detection < 0.4f;
}

const char *osk_stealth_label(f32 level) {
    return level < 0.4f ? "[HIDDEN]" : level < 0.8f ? "[CAUTION]" : "[DETECTED]";
}

/* ============================================================================
 * Stateful DetectionState Meters, Alert Sharing, NPC-vs-NPC & Light Sampler
 * ============================================================================ */

void osk_stealth_state_init(OskDetectionTable *tbl) {
    if (!tbl) return;
    memset(tbl, 0, sizeof *tbl);
    osk_stealth_gmst_defaults(&tbl->gmst);
}

static OskDetectionEntry *det_find(OskDetectionTable *tbl, u32 observer_ref, u32 target_ref, int create) {
    OskDetectionEntry *free_s = NULL;
    OskDetectionEntry *lowest = NULL;
    for (u32 i = 0; i < OSK_DETECT_MAX_ENTRIES; i++) {
        OskDetectionEntry *e = &tbl->entries[i];
        if (e->used && e->observer_ref == observer_ref && e->target_ref == target_ref) return e;
        if (!e->used && !free_s) free_s = e;
        if (e->used && (!lowest || e->level < lowest->level)) lowest = e;
    }
    if (!create || !observer_ref) return NULL;
    OskDetectionEntry *dst = free_s ? free_s : lowest;
    if (!dst) return NULL;
    const int was_free = !dst->used;
    memset(dst, 0, sizeof *dst);
    dst->used = 1;
    dst->observer_ref = observer_ref;
    dst->target_ref = target_ref;
    if (was_free) tbl->count++;
    return dst;
}

static u8 det_band(f32 level, u8 prev_state) {
    if (level >= 100.f) return OSK_DETECT_DETECTED;
    if (level >= 65.f) return OSK_DETECT_SEARCHING;
    if (prev_state >= OSK_DETECT_SEARCHING && level >= 40.f) return OSK_DETECT_SEARCHING; /* hysteresis */
    if (level >= 25.f) return OSK_DETECT_CAUTION;
    return OSK_DETECT_HIDDEN;
}

static f32 score_observer_gmst(const OskStealthGmst *g, const OskStealthIn *in, const OskStealthObserverEx *o,
                               int *out_los, int *out_heard_sound) {
    if (out_los) *out_los = 0;
    if (out_heard_sound) *out_heard_sound = 0;
    const f32 maxd = g->max_distance * (in->exterior ? g->exterior_dist_mult : 1.f);
    f32 light;
    if (in->has_light_level) {
        light = st_clamp(in->light_level, 0.05f, 1.f);
    } else {
        const f32 day = st_clamp(in->daylight, 0.f, 1.f);
        light = in->exterior ? g->light_exterior_mult + (1.f - g->light_exterior_mult) * day : INTERIOR_LIGHT;
    }
    const int moving = in->sprinting || in->speed > 10.f;
    const f32 move_base = in->sprinting ? g->running_mult : (moving ? 1.f : STILL_MULT);
    const f32 eff_muffle = in->silence_perk ? 1.f : st_clamp(in->muffle, 0.f, 1.f);
    const f32 wt_term = moving
                            ? (1.f + st_clamp(in->armor_weight, 0.f, 100.f) * (g->equipped_weight_mult * 0.02f) +
                               g->equipped_weight_base * 0.005f)
                            : 1.f;
    const f32 sound_move = moving ? (move_base * wt_term * (1.f - eff_muffle) + STILL_MULT * eff_muffle) : STILL_MULT;
    const f32 vis_move = in->invisible
                             ? 0.f
                             : (0.7f * move_base + 0.3f * sound_move +
                                (in->sprinting ? g->light_run_mult : (moving ? g->light_move_mult * in->speed * 0.1f : 0.f)));
    const f32 perc = o->perception_skill > 0.f ? st_clamp(o->perception_skill, 0.f, 100.f) : 15.f;
    const f32 skill = st_clamp(1.f - (in->sneak_skill - (perc - 15.f) * 0.25f) * g->skill_mult / 100.f, 0.08f, 1.5f);

    const f32 dx = in->player[0] - o->pos[0], dy = in->player[1] - o->pos[1], dz = in->player[2] - o->pos[2];
    const f32 d = sqrtf(dx * dx + dy * dy + dz * dz);
    if (d >= maxd) return 0.f;

    /* View cone driven by fDetectionViewCone (default 190 deg -> 95 deg half-angle) */
    const f32 half_rad = st_clamp(g->view_cone_deg, 60.f, 360.f) * (0.5f * 3.14159265f / 180.f);
    const f32 cone_cos = cosf(half_rad);
    int in_cone = 0;
    if (d > 1.f) {
        const f32 c = (sinf(o->heading) * dx + cosf(o->heading) * dy) / sqrtf(dx * dx + dy * dy + 1e-6f);
        if (c > cone_cos) in_cone = 1;
    } else {
        in_cone = 1;
    }
    int has_los = in_cone && !o->sleeping;
    if (has_los && in->los_fn) {
        const f32 p_eye_z = in->player_eye_z > 0.f ? in->player_eye_z : 80.f;
        const f32 p_eye[3] = {in->player[0], in->player[1], in->player[2] + p_eye_z};
        const f32 o_eye[3] = {o->pos[0], o->pos[1], o->pos[2] + 110.f};
        has_los = in->los_fn(in->los_user, o_eye, p_eye) != 0;
    }
    if (out_los) *out_los = (has_los && !in->invisible) ? 1 : 0;

    f32 dist_lin = 1.f - d / maxd;
    if (dist_lin < 0.f) dist_lin = 0.f;
    const f32 dist_f = powf(dist_lin, g->dist_atten_exp > 0.1f ? g->dist_atten_exp : 2.0f);

    f32 pts;
    if (has_los && !in->invisible) {
        pts = 100.f * dist_f * light * (g->light_mult * 0.72f) * vis_move * skill + g->base_value;
    } else {
        pts = 100.f * dist_f * g->sound_los_mult * sound_move * skill + g->base_value;
    }
    if (o->alert) pts *= (1.f + g->alert_mod);
    if (o->sleeping) pts *= st_clamp(1.f + g->sleep_mod, 0.1f, 1.f);

    /* Sound event impulses */
    if (in->sounds && in->sound_count) {
        for (u32 s = 0; s < in->sound_count; s++) {
            const OskStealthSoundEvent *ev = &in->sounds[s];
            if (ev->is_spell && in->quiet_casting) continue;
            const f32 loud = ev->loudness > 0.f ? ev->loudness : 0.f;
            if (loud <= 0.f) continue;
            const f32 rad = ev->radius > 0.f ? ev->radius : loud * 25.f;
            const f32 ex = ev->pos[0] - o->pos[0], ey = ev->pos[1] - o->pos[1], ez = ev->pos[2] - o->pos[2];
            const f32 ed = sqrtf(ex * ex + ey * ey + ez * ez);
            if (ed >= rad) continue;
            if (ev->is_lure) {
                if (ed < d) pts *= 0.65f;
            } else {
                const f32 impulse = loud * (1.f - ed / rad) * (1.f - 0.5f * eff_muffle) * skill * (g->sounds_mult * 0.625f);
                pts += impulse;
                if (out_heard_sound) *out_heard_sound = 1;
            }
        }
    }
    return st_clamp(pts, 0.f, 100.f);
}

static f32 step_entry(OskDetectionEntry *e, const OskStealthGmst *g, f32 target_score, int has_los, int heard_sound,
                      const f32 target_pos[3], f32 dt) {
    if (dt < 0.f || !isfinite(dt)) dt = 0.f;
    e->has_los = (u8)(has_los ? 1 : 0);
    if (has_los || heard_sound) {
        memcpy(e->last_seen_pos, target_pos, 12);
        e->has_last_seen = 1;
    }
    if (target_score > e->level) {
        /* Rise toward instantaneous detection score (faster with direct LOS than sound-only). */
        const f32 rate = has_los ? 75.f : 40.f;
        e->level += fminf(target_score - e->level, rate * dt);
        e->decay_timer = g->action_timer > 0.f ? g->action_timer * 2.5f : 3.0f;
    } else {
        if (e->decay_timer > 0.f) {
            e->decay_timer -= dt;
            if (e->decay_timer < 0.f) e->decay_timer = 0.f;
        } else {
            /* Decay down through SEARCHING -> CAUTION -> HIDDEN */
            const f32 decay_rate = e->state >= OSK_DETECT_SEARCHING ? 12.f : 20.f;
            e->level -= decay_rate * dt;
            if (e->level < target_score) e->level = target_score;
        }
    }
    e->level = st_clamp(e->level, 0.f, 100.f);
    e->state = det_band(e->level, e->state);
    return e->level;
}

f32 osk_stealth_state_update(OskDetectionTable *tbl, const OskStealthIn *in, const OskStealthObserverEx *obs,
                             u32 count, f32 dt) {
    if (!tbl || !in) return 0.f;
    if (in->in_combat) {
        for (u32 i = 0; i < count && obs; i++) {
            OskDetectionEntry *e = det_find(tbl, obs[i].ref_id, 0x14u, 1);
            if (!e) continue;
            e->faction_group = obs[i].faction_group;
            e->level = 100.f;
            e->state = OSK_DETECT_DETECTED;
            e->decay_timer = tbl->gmst.action_timer * 4.f;
            memcpy(e->last_seen_pos, in->player, 12);
            e->has_last_seen = 1;
        }
        return 1.f;
    }

    f32 best = 0.f;
    for (u32 i = 0; i < count && obs; i++) {
        OskDetectionEntry *e = det_find(tbl, obs[i].ref_id, 0x14u, 1);
        if (!e) continue;
        e->faction_group = obs[i].faction_group;
        OskStealthObserverEx o_eff = obs[i];
        if (e->state >= OSK_DETECT_SEARCHING) o_eff.alert = 1;
        int los = 0, heard = 0;
        const f32 raw = score_observer_gmst(&tbl->gmst, in, &o_eff, &los, &heard);
        const f32 lvl = step_entry(e, &tbl->gmst, raw, los, heard, in->player, dt);
        if (lvl > best) best = lvl;
    }

    /* Alert sharing across nearby faction/combat-group allies (within 1500 u).
     * Only propagate from an active fresh sighting (has_los) or full DETECTED state while its decay timer is hot,
     * and never refresh an ally past the sharer's own decay timer so searches decay cleanly once target leaves. */
    for (u32 i = 0; i < count && obs; i++) {
        if (!obs[i].faction_group) continue;
        const OskDetectionEntry *src = osk_stealth_state_get(tbl, obs[i].ref_id, 0x14u);
        if (!src || !src->has_last_seen) continue;
        if (!(src->has_los && src->state >= OSK_DETECT_SEARCHING) &&
            !(src->state == OSK_DETECT_DETECTED && src->decay_timer > 0.f)) {
            continue;
        }
        const f32 share_floor = src->state == OSK_DETECT_DETECTED ? 75.f : 50.f;
        for (u32 j = 0; j < count; j++) {
            if (j == i || obs[j].faction_group != obs[i].faction_group || obs[j].sleeping) continue;
            const f32 dx = obs[j].pos[0] - obs[i].pos[0], dy = obs[j].pos[1] - obs[i].pos[1];
            if (dx * dx + dy * dy > 1500.f * 1500.f) continue;
            OskDetectionEntry *ally = det_find(tbl, obs[j].ref_id, 0x14u, 1);
            if (!ally) continue;
            if (ally->level < share_floor) {
                ally->level = share_floor;
                ally->state = det_band(ally->level, ally->state);
                if (ally->decay_timer < src->decay_timer) ally->decay_timer = src->decay_timer;
                memcpy(ally->last_seen_pos, src->last_seen_pos, 12);
                ally->has_last_seen = 1;
            }
            if (ally->level > best) best = ally->level;
        }
    }
    return best <= 0.f ? 0.f : best >= 100.f ? 1.f : best / 100.f;
}

f32 osk_stealth_npc_detect(OskDetectionTable *tbl, const OskStealthObserverEx *observer,
                           const OskStealthTarget *target, OskStealthLosFn los_fn, void *los_user, f32 dt) {
    if (!tbl || !observer || !target || !observer->ref_id || !target->ref_id) return 0.f;
    OskStealthIn in;
    memset(&in, 0, sizeof in);
    memcpy(in.player, target->pos, 12);
    in.speed = target->speed;
    in.sprinting = target->sprinting;
    in.exterior = target->exterior;
    in.sneak_skill = target->sneak_skill;
    in.light_level = target->light_level;
    in.has_light_level = 1;
    in.muffle = target->muffle;
    in.armor_weight = target->armor_weight;
    in.invisible = target->invisible;
    in.silence_perk = target->silence_perk;
    in.los_fn = los_fn;
    in.los_user = los_user;

    OskDetectionEntry *e = det_find(tbl, observer->ref_id, target->ref_id, 1);
    if (!e) return 0.f;
    e->faction_group = observer->faction_group;
    int los = 0, heard = 0;
    const f32 raw = score_observer_gmst(&tbl->gmst, &in, observer, &los, &heard);
    return step_entry(e, &tbl->gmst, raw, los, heard, target->pos, dt);
}

const OskDetectionEntry *osk_stealth_state_get(const OskDetectionTable *tbl, u32 observer_ref, u32 target_ref) {
    if (!tbl || !observer_ref) return NULL;
    for (u32 i = 0; i < OSK_DETECT_MAX_ENTRIES; i++) {
        if (tbl->entries[i].used && tbl->entries[i].observer_ref == observer_ref &&
            tbl->entries[i].target_ref == target_ref)
            return &tbl->entries[i];
    }
    return NULL;
}

f32 osk_stealth_sample_light(const f32 pos[3], int exterior, f32 daylight, f32 sun_vis, f32 moon_light,
                             const OskStealthLight *lights, u32 light_count) {
    if (!pos) return 0.5f;
    f32 lum;
    if (exterior) {
        const f32 day = st_clamp(daylight, 0.f, 1.f);
        const f32 sv = st_clamp(sun_vis, 0.f, 1.f);
        const f32 moon = st_clamp(moon_light, 0.f, 1.f);
        /* Sunlit exterior reaches ~0.95; standing under a roof/tree shadow (sun_vis=0) drops to shaded ambient (~0.25) */
        const f32 sun_term = day * (0.18f + 0.77f * sv);
        const f32 night_term = (1.f - day) * (0.08f + 0.22f * moon * (0.3f + 0.7f * sv));
        lum = sun_term + night_term;
    } else {
        lum = 0.15f; /* dim interior baseline without nearby lights */
    }
    if (lights && light_count > 0u) {
        for (u32 i = 0; i < light_count; i++) {
            const f32 r = lights[i].radius;
            if (r <= 1e-3f || lights[i].intensity <= 0.f) continue;
            const f32 dx = pos[0] - lights[i].pos[0];
            const f32 dy = pos[1] - lights[i].pos[1];
            const f32 dz = pos[2] - lights[i].pos[2];
            const f32 d2 = dx * dx + dy * dy + dz * dz;
            if (d2 >= r * r) continue;
            const f32 att = 1.f - sqrtf(d2) / r;
            lum += lights[i].intensity * att * att;
        }
    }
    return st_clamp(lum, 0.05f, 1.0f);
}
