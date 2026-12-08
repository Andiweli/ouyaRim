/* engine/game/stealth: how close the sneaking player is to being detected (drives the HUD sneak eye).
 *
 * Skyrim's detection code is not public; this is an approximation built from the stealth game settings Skyrim.esm
 * sets (values in stealth.c): observers within fSneakMaxDistance (x fSneakExteriorDistanceMult outdoors) score
 * 100 x distance factor x line of sight (in the view cone, else fSneakSoundLosMult: heard only) x light x movement
 * (fSneakRunningMult when sprinting) x skill (1 - sneak x fSneakSkillMult / 100) + fSneakBaseValue; the highest
 * observer wins. Platform-free, no allocation. */
#ifndef OSK_GAME_STEALTH_H
#define OSK_GAME_STEALTH_H

#include <osk/types.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct OskStealthIn {
    f32 player[3];     /* feet */
    f32 speed;         /* ground speed, units/s */
    u8 sprinting;
    u8 exterior;
    u8 in_combat;      /* a combat target: detected */
    u8 pad;
    f32 daylight;      /* 0 night .. 1 day (exteriors); interiors use a fixed dim level */
    f32 sneak_skill;   /* 0..100 */
} OskStealthIn;

typedef struct OskStealthObserver {
    f32 pos[3];        /* feet */
    f32 heading;       /* radians, 0 = +Y, clockwise */
} OskStealthObserver;

/* Detection level 0..1 (0 hidden, 1 detected). */
f32 osk_stealth_detection(const OskStealthIn *in, const OskStealthObserver *obs, u32 count);

/* HUD text for a level: "[HIDDEN]" (< 0.4), "[CAUTION]" (< 0.8), "[DETECTED]" (GMST sSneakHidden / sSneakCaution /
 * sSneakDetected). */
const char *osk_stealth_label(f32 level);

#ifdef __cplusplus
}
#endif

#endif
