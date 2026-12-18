#include "game/stealth.h"

#include <math.h>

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
