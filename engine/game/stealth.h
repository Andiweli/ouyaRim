/* engine/game/stealth: how close the sneaking player is to being detected (drives the HUD sneak eye).
 *
 * The settings are TESV.exe 0x598970's (OskStealthGmst); the score is an approximation on a 0..100 scale: observers
 * within fSneakMaxDistance (x fSneakExteriorDistanceMult outdoors) score 100 x distance factor x movement
 * (fSneakRunningMult when sprinting, the weight worn) x skill (1 - sneak x fSneakSkillMult / 100), x light x
 * fSneakLightMult when they see the player (in the view cone), else x fSneakSoundLosMult (heard only), + fSneakBaseValue;
 * the highest observer wins. Platform-free, no allocation. */
#ifndef OSK_GAME_STEALTH_H
#define OSK_GAME_STEALTH_H

#include <osk/types.h>

#include "game/perk_engine.h"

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

/* Detection level 0..1 (0 hidden, 1 detected), with Skyrim.esm's settings. osk_stealth_detection_gmst takes others. */
f32 osk_stealth_detection(const OskStealthIn *in, const OskStealthObserver *obs, u32 count);

/* Skyrim LE sneak attack multiplier (fCombatSneak<weapon>Mult: 1H = 3.0x, Backstab = 6.0x, Assassin's Blade dagger =
 * 15.0x, Bow/Crossbow = 2.0x base / 3.0x Deadly Aim, 2H/Unarmed = 2.0x, Staff 1.0x). */
f32 osk_stealth_sneak_attack_mult(u32 weapon_anim, int is_arrow, int has_backstab, int has_deadly_aim,
                                  int has_assassins_blade);

/* The same multiplier from the attacker's perk entries ("Modify Sneak Attack Mult", conditions on the weapon and the
 * target) instead of the three perks above. NULL owner: the weapon's own multiplier. */
f32 osk_stealth_sneak_attack_mult_perks(const OskPerkOwner *attacker, u32 weapon_form, u32 target_ref, u32 weapon_anim,
                                        int is_arrow);
/* Applies the sneaker's entries of "Mod Detection Movement" (46, to the noise: muffle), "Modify Detection Sneak Skill" (48),
 * "Mod Detection Light" (47: the light on it) and "Ignore Running During Detection" (15). */
void osk_stealth_apply_perks(OskStealthIn *in, const OskPerkOwner *sneaker, u32 observer_ref);

/* 1 when a sneaking hit qualifies as a sneak attack ([HIDDEN], i.e. detection < 0.4f).
 * Allowed even if the target currently has IN_COMBAT, matching Skyrim LE re-hiding. */
int osk_stealth_can_sneak_attack(int sneaking, f32 detection);

/* HUD text for a level: "[HIDDEN]" (< 0.4), "[CAUTION]" (< 0.8), "[DETECTED]" (GMST sSneakHidden / sSneakCaution /
 * sSneakDetected). */
const char *osk_stealth_label(f32 level);

/* ============================================================================
 * STATEFUL STEALTH: Per-NPC DetectionState Meters, Alert Sharing, NPC-vs-NPC,
 * Skyrim LE GMSTs & Fast O(active_lights) Dynamic Light Sampler
 * ============================================================================ */

typedef struct OskStealthGmst {
    f32 max_distance;          /* fSneakMaxDistance (2500.0 Skyrim.esm) */
    f32 exterior_dist_mult;    /* fSneakExteriorDistanceMult (2.1 Skyrim.esm) */
    f32 sound_los_mult;        /* fSneakSoundLosMult (0.3 Skyrim.esm) */
    f32 running_mult;          /* fSneakRunningMult (2.0) */
    f32 skill_mult;            /* fSneakSkillMult (0.5) */
    f32 base_value;            /* fSneakBaseValue (-15.0) */
    f32 light_exterior_mult;   /* fSneakLightExteriorMult (0.5 Skyrim.esm) */
    f32 light_mult;            /* fSneakLightMult (0.33 Skyrim.esm) */
    f32 light_move_mult;       /* fSneakLightMoveMult (0.01) */
    f32 light_run_mult;        /* fSneakLightRunMult (0.2) */
    f32 equipped_weight_base;  /* fSneakEquippedWeightBase (12.0) */
    f32 equipped_weight_mult;  /* fSneakEquippedWeightMult (0.5) */
    f32 dist_atten_exp;        /* fSneakDistanceAttenuationExponent (2.0) */
    f32 alert_mod;             /* fSneakAlertMod (0.2 TESV.exe) */
    f32 sleep_mod;             /* fSneakSleepMod (-0.2 TESV.exe) */
    f32 sounds_mult;           /* fSneakSoundsMult (1.0 Skyrim.esm) */
    f32 view_cone_deg;         /* fDetectionViewCone (190.0 deg) */
    f32 action_timer;          /* fDetectionActionTimer (1.2 s) */
    f32 action_mult;           /* fSneakActionMult (2.0 Skyrim.esm): how loud blows, shots and spells are */
    u32 loaded;
} OskStealthGmst;

void osk_stealth_gmst_defaults(OskStealthGmst *g);
int osk_stealth_gmst_set(OskStealthGmst *g, const char *name, f32 value);
f32 osk_stealth_detection_gmst(const OskStealthGmst *g, const OskStealthIn *in, const OskStealthObserver *obs, u32 count);

typedef enum OskDetectBand {
    OSK_DETECT_HIDDEN = 0,     /* meter < 25 */
    OSK_DETECT_CAUTION = 1,    /* 25 <= meter < 65 */
    OSK_DETECT_SEARCHING = 2,  /* 65 <= meter < 100 (or decaying from detected) */
    OSK_DETECT_DETECTED = 3    /* meter >= 100 (full detection) */
} OskDetectBand;

typedef struct OskStealthObserverEx {
    u32 ref_id;
    u32 faction_group;         /* non-zero: allies sharing this id propagate alerts within 1500 u */
    f32 pos[3];
    f32 heading;               /* radians, 0 = +Y clockwise */
    f32 perception_skill;      /* observer's Sneak/perception skill (0..100, default 15) */
    u8 sleeping;               /* 1 = observer is asleep (fSneakSleepMod penalty) */
    u8 alert;                  /* 1 = already searching/alert (fSneakAlertMod bonus) */
    u8 pad[2];
    f32 blindness;             /* actor value Blindness, 0..100 %: that much less of what it sees */
} OskStealthObserverEx;

typedef struct OskStealthTarget {
    u32 ref_id;
    f32 pos[3];
    f32 speed;
    f32 sneak_skill;
    f32 light_level;
    f32 muffle;
    f32 armor_weight;
    u8 sprinting;
    u8 exterior;
    u8 invisible;
    u8 silence_perk;
} OskStealthTarget;

#define OSK_DETECT_MAX_ENTRIES 64u

typedef struct OskDetectionEntry {
    u32 observer_ref;
    u32 target_ref;
    u32 faction_group;
    f32 level;                 /* 0..100 persistent DetectionState meter */
    f32 decay_timer;           /* seconds remaining before meter begins decaying */
    f32 last_seen_pos[3];      /* last known target position for investigation */
    u8 state;                  /* OskDetectBand */
    u8 has_los;
    u8 has_last_seen;
    u8 used;
} OskDetectionEntry;

typedef struct OskDetectionTable {
    OskStealthGmst gmst;
    OskDetectionEntry entries[OSK_DETECT_MAX_ENTRIES];
    u32 count;
} OskDetectionTable;

void osk_stealth_state_init(OskDetectionTable *tbl);
/* Updates persistent 0..100 DetectionState meters for all observers, tracks last-known position, decays timers,
 * and shares alerts across nearby faction/combat-group allies. Returns highest detection in [0.0, 1.0]. */
f32 osk_stealth_state_update(OskDetectionTable *tbl, const OskStealthIn *in, const OskStealthObserverEx *obs,
                             u32 count, f32 dt);
/* NPC-vs-NPC stateful detection update. Returns detection level in [0..100]. */
f32 osk_stealth_npc_detect(OskDetectionTable *tbl, const OskStealthObserverEx *observer,
                           const OskStealthTarget *target, OskStealthLosFn los_fn, void *los_user, f32 dt);
const OskDetectionEntry *osk_stealth_state_get(const OskDetectionTable *tbl, u32 observer_ref, u32 target_ref);

/* Fast O(active_lights) dynamic light-level sampler for stealth (torches, spells, campfires, sun/moon shadows). */
enum { OSK_SLIGHT_POINT = 0, OSK_SLIGHT_TORCH = 1, OSK_SLIGHT_SPELL = 2, OSK_SLIGHT_CAMPFIRE = 3 };
typedef struct OskStealthLight {
    f32 pos[3];
    f32 radius;
    f32 intensity;             /* 0..1+ (torch ~0.75, campfire ~0.85, candlelight/magelight ~0.90) */
    u8 kind;                   /* OSK_SLIGHT_* */
    u8 pad[3];
} OskStealthLight;

/* Returns sampled illumination in [0.05, 1.0] at `pos`. sun_vis in [0..1] (0 = in shadow, 1 = sunlit). */
f32 osk_stealth_sample_light(const f32 pos[3], int exterior, f32 daylight, f32 sun_vis, f32 moon_light,
                             const OskStealthLight *lights, u32 light_count);

#ifdef __cplusplus
}
#endif

#endif
