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
/* Not set by the ESM (engine defaults, approximations): half view cone, interior light, standing still. */
#define VIEW_HALF_ANGLE_COS -0.0872f    /* 95 degrees */
#define INTERIOR_LIGHT 0.6f
#define STILL_MULT 0.5f

f32 osk_stealth_detection(const OskStealthIn *in, const OskStealthObserver *obs, u32 count) {
    if (!in) return 0.f;
    if (in->in_combat) return 1.f;
    const f32 maxd = SNEAK_MAX_DISTANCE * (in->exterior ? SNEAK_EXTERIOR_DIST_MULT : 1.f);
    f32 day = in->daylight < 0.f ? 0.f : in->daylight > 1.f ? 1.f : in->daylight;
    const f32 light = in->exterior ? SNEAK_LIGHT_EXTERIOR_MULT + (1.f - SNEAK_LIGHT_EXTERIOR_MULT) * day : INTERIOR_LIGHT;
    const f32 move = in->sprinting ? SNEAK_RUNNING_MULT : in->speed > 10.f ? 1.f : STILL_MULT;
    f32 skill = 1.f - in->sneak_skill * SNEAK_SKILL_MULT / 100.f;
    if (skill < 0.f) skill = 0.f;
    f32 best = 0.f;
    for (u32 i = 0; i < count; i++) {
        f32 dx = in->player[0] - obs[i].pos[0], dy = in->player[1] - obs[i].pos[1], dz = in->player[2] - obs[i].pos[2];
        f32 d = sqrtf(dx * dx + dy * dy + dz * dz);
        if (d >= maxd) continue;
        f32 los = SNEAK_SOUND_LOS_MULT;
        if (d > 1.f) {
            f32 c = (sinf(obs[i].heading) * dx + cosf(obs[i].heading) * dy) / sqrtf(dx * dx + dy * dy + 1e-6f);
            if (c > VIEW_HALF_ANGLE_COS) los = 1.f;
        } else {
            los = 1.f;
        }
        f32 pts = 100.f * (1.f - d / maxd) * los * light * move * skill + SNEAK_BASE_VALUE;
        if (pts > best) best = pts;
    }
    return best >= 100.f ? 1.f : best / 100.f;
}

const char *osk_stealth_label(f32 level) {
    return level < 0.4f ? "[HIDDEN]" : level < 0.8f ? "[CAUTION]" : "[DETECTED]";
}
