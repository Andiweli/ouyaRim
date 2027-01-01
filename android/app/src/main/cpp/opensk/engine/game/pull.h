/* How Skyrim's hand holds a thing (hold Activate): Havok's mouse spring (TESV.exe 0xd67290) with the game's settings. Every 1/60 s
 * the body's speeds are multiplied by fZKeyObjectDamping, then the held point gets fZKeySpringElasticity of the way to where it is
 * wanted, less fZKeySpringDamping of its speed, by at most fZKeyMaxForce m/s^2. Here the same for any step h. */
#ifndef OSK_GAME_PULL_H
#define OSK_GAME_PULL_H

#include <math.h>
#include <osk/types.h>

#define OSK_PULL_DELAY 0.2f           /* INI fZKeyDelay: held that long it is lifted, not taken */
#define OSK_PULL_ELASTICITY 0.2f      /* fZKeySpringElasticity */
#define OSK_PULL_DAMPING 0.5f         /* fZKeySpringDamping */
#define OSK_PULL_OBJECT_DAMPING 0.75f /* fZKeyObjectDamping */
#define OSK_PULL_FORCE (100.f * 69.99125f) /* fZKeyMaxForce (Skyrim.esm), units/s^2 */
#define OSK_PULL_HEAVY 75.f           /* fZKeyHeavyWeight: more than that (all of a body together) is carried at a walk */
#define OSK_PULL_MOST 100.f           /* fGrabMaxWeightWalking: a thing, a body's trunk, that weighs more is not lifted at all */
#define OSK_PULL_BREAK 96.f           /* (0x10d1eac) farther than this from where it is wanted, it slips out of the hand */

/* Of the force, for a body of this weight: fZKeyMaxForceScaleLow (0.2) at 0 to ScaleHigh (1) at fZKeyMaxForceWeightHigh (150). */
static inline f32 osk_pull_scale(f32 weight) {
    const f32 k = weight / 150.f;
    return 0.2f + 0.8f * (!(k > 0.f) ? 0.f : k > 1.f ? 1.f : k);
}
/* What a body's speeds are multiplied by in a step. */
static inline f32 osk_pull_damp(f32 h) { return expf(logf(OSK_PULL_OBJECT_DAMPING) * 60.f * h); }
/* The change of the held point's speed in a step: d = where it is wanted less where it is, v its speed, most = the force. */
static inline void osk_pull_step(const f32 d[3], const f32 v[3], f32 most, f32 h, f32 dv[3]) {
    f32 l = 0.f;
    for (int k = 0; k < 3; k++) {
        dv[k] = (OSK_PULL_ELASTICITY * 60.f * d[k] - OSK_PULL_DAMPING * v[k]) * 60.f * h;
        l += dv[k] * dv[k];
    }
    const f32 cap = most * h;
    if (l > cap * cap) {
        l = cap / sqrtf(l);
        for (int k = 0; k < 3; k++) dv[k] *= l;
    }
}
#endif
