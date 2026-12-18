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

/* Optional LOS occlusion raycast callback: returns 1 if line of sight from observer eye `from` to player eye `to`
 * is unobstructed, 0 if occluded by world geometry. NULL falls back to view-cone-only sight (backward compatible). */
typedef int (*OskStealthLosFn)(void *user, const f32 from[3], const f32 to[3]);

typedef struct OskStealthSoundEvent {
    f32 pos[3];
    f32 loudness;    /* 0..100+ (footstep ~15, weapon swing ~40, spell ~60, shout ~100) */
    f32 radius;      /* max hearing radius in units (0 => loudness * 25.0f) */
    u8 is_lure;      /* 1 = distraction (e.g. Throw Voice / arrow impact away from player) */
    u8 is_spell;     /* 1 = spellcast (silenced to 0 when OskStealthIn.quiet_casting != 0) */
    u8 pad[2];
} OskStealthSoundEvent;

typedef struct OskStealthIn {
    f32 player[3];     /* feet */
    f32 speed;         /* ground speed, units/s */
    u8 sprinting;
    u8 exterior;
    u8 in_combat;      /* a combat target: detected */
    u8 pad;
    f32 daylight;      /* 0 night .. 1 day (exteriors); interiors use light_level if has_light_level else dim default */
    f32 sneak_skill;   /* 0..100 */
    /* Extended Skyrim LE stealth parameters (zero-initialized = safe backward-compatible defaults): */
    f32 light_level;   /* real sampled illumination 0..1 at the player (used when has_light_level != 0) */
    f32 muffle;        /* 0..1 movement noise reduction (Muffled Movement = 0.5, Muffle spell/enchant = 0.5..1.0) */
    f32 armor_weight;  /* worn armor/boot weight (increases movement noise when moving & not muffled) */
    f32 player_eye_z;  /* player eye height above feet for LOS raycasts (0 => default 80.0f) */
    u8 has_light_level;/* 1 = use light_level instead of daylight / interior constant */
    u8 invisible;      /* 1 = Invisibility active (visual detection disabled; audio still applies) */
    u8 quiet_casting;  /* 1 = Quiet Casting perk (silences spell sound events) */
    u8 silence_perk;   /* 1 = Silence perk (equivalent to muffle = 1.0) */
    OskStealthLosFn los_fn;
    void *los_user;
    const OskStealthSoundEvent *sounds;
    u32 sound_count;
} OskStealthIn;

typedef struct OskStealthObserver {
    f32 pos[3];        /* feet */
    f32 heading;       /* radians, 0 = +Y, clockwise */
} OskStealthObserver;

/* Detection level 0..1 (0 hidden, 1 detected). */
f32 osk_stealth_detection(const OskStealthIn *in, const OskStealthObserver *obs, u32 count);

/* Skyrim LE sneak attack multiplier (1H base = 2.0x, Backstab = 6.0x, Assassin's Blade dagger = 15.0x,
 * Bow/Crossbow = 2.0x base / 3.0x Deadly Aim, 2H/Unarmed = 2.0x). */
f32 osk_stealth_sneak_attack_mult(u32 weapon_anim, int is_arrow, int has_backstab, int has_deadly_aim,
                                  int has_assassins_blade);

/* 1 when a sneaking hit qualifies as a sneak attack ([HIDDEN], i.e. detection < 0.4f).
 * Allowed even if the target currently has IN_COMBAT, matching Skyrim LE re-hiding. */
int osk_stealth_can_sneak_attack(int sneaking, f32 detection);

/* HUD text for a level: "[HIDDEN]" (< 0.4), "[CAUTION]" (< 0.8), "[DETECTED]" (GMST sSneakHidden / sSneakCaution /
 * sSneakDetected). */
const char *osk_stealth_label(f32 level);

#ifdef __cplusplus
}
#endif

#endif
