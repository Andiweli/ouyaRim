/* engine/game/stealth: who notices whom, as Skyrim LE reckons it (TESV.exe 0x598970, 0x6d9990; the game settings are
 * Skyrim.esm's). A watcher's score of somebody who may hide:
 *   base + noise + light on them + (how alert the watcher is - how well they hide) x fSneakSkillMult
 * each term falling with the square of the distance; above 0 the watcher knows of them. One that is an enemy starts a fight
 * at that, but the hider has "stealth points" (the eye on the screen): they drain with the score, and only when they are
 * gone is the hider found. Platform-free, no allocation. */
#ifndef OSK_GAME_STEALTH_H
#define OSK_GAME_STEALTH_H

#include <osk/types.h>

#include "game/perk_engine.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct OskStealthGmst {
    f32 base_value, skill_mult;                       /* fSneakBaseValue, fSneakSkillMult */
    f32 max_distance, exterior_dist_mult, flying_dist_mult, dist_exp; /* fSneakMaxDistance, ..ExteriorDistanceMult, .. */
    f32 player_base, player_mult;                     /* fPlayerDetectionSneakBase, ..Mult: of the player's skill */
    f32 perception_min, perception_max;               /* fSneakPerceptionSkillMin, Max */
    f32 alert_mod, sleep_mod, combat_mod, sleep_bonus; /* fSneakAlertMod, SleepMod, CombatMod, SleepBonus */
    f32 sounds_mult, sound_los_mult, action_mult, running_mult; /* fSneakSoundsMult, .. */
    f32 weight_base, weight_mult;                     /* fSneakEquippedWeightBase, Mult */
    f32 light_mult, light_exterior_mult, light_mod;   /* fSneakLightMult, ..ExteriorMult, fDetectionSneakLightMod */
    f32 light_move_mult, light_run_mult;              /* fSneakLightMoveMult, RunMult */
    f32 light_max, light_interior_mod, light_exterior_mod, night_eye; /* iLightLevelMax, .., fDetectionNightEyeBonus */
    f32 size[4], size_mult;                           /* fSneakDetectionSizeSmall .. VeryLarge, fDetectionLargeActorSizeMult */
    f32 view_cone, los_angle, los_exterior, los_interior; /* fDetectionViewCone, fDetectionLOSDistanceAngle, ..Mult.. */
    f32 sound_level[4];                               /* iSoundLevelLoud, Normal, Silent, VeryLoud (WEAP VNAM, MGEF) */
    f32 action_s;                                     /* fDetectionActionTimer: how long a blow or a spell is heard */
    f32 update_min, update_max;                       /* fDetectionUpdateTimeMin, Max */
    f32 points, drain, regen_mult, regen_min, regen_wait; /* fCombatStealthPointMax, DrainMult, RegenMult, RegenMin, RegenLostWaitTime */
    f32 struck_points, struck_wait;                   /* fCombatStealthPointAttackedMaxValue, RegenAttackedWaitTime */
    f32 event_points, event_wait, event_s;            /* .. DetectedEventMaxValue, .. DetectedEventWaitTime, fDetectionEventExpireTime */
    f32 event_loud, event_light[2];                   /* fDetectEventSneakDistanceVeryLoud, iDetectEventLightLevelInterior, Exterior */
    f32 found_sneaking, found;                        /* iCombatStealthPointSneakDetectionThreshold, iCombatStealthPointDetectionThreshold */
} OskStealthGmst;
void osk_stealth_gmst_defaults(OskStealthGmst *g);
int osk_stealth_gmst_set(OskStealthGmst *g, const char *name, f32 value); /* 1 = known */
const char *osk_stealth_gmst_name(u32 i);                                 /* NULL after the last */

typedef struct OskStealthHider {
    f32 pos[3], eye_z;           /* feet; the head above them */
    f32 skill;                   /* Sneak */
    f32 light, ambient;          /* light on them (osk_stealth_light) and of the place, both x 100 */
    f32 noise;                   /* actor value MovementNoiseMult, 1 - what muffles */
    f32 weight;                  /* of all that is worn and held */
    f32 action;                  /* sound level of what they just did, 0 none */
    const OskPerkOwner *perks;   /* entries 15, 47, 48, 57; may be NULL */
    u32 size;                    /* RACE DATA: 0 small .. 3 extra large */
    u8 player, sneaking, moving, running, flying, invisible, exterior, pad;
} OskStealthHider;

typedef struct OskStealthWatcher {
    u32 ref;
    f32 pos[3], heading;         /* feet; radians, 0 = +Y, clockwise */
    f32 skill;                   /* Sneak: what they notice */
    f32 blindness;               /* actor value 84, % */
    f32 eye[3];                  /* where the eyes are; 0 0 0: 110 above the feet */
    u8 player, sleeping, alert, other_fight, flying, night_eye, pad[2]; /* other_fight: fights somebody else */
} OskStealthWatcher;

/* 1 = nothing of the world between the two points. */
typedef int (*OskStealthLosFn)(void *user, const f32 from[3], const f32 to[3]);

f32 osk_stealth_range(const OskStealthGmst *g, const OskStealthHider *h, const OskStealthWatcher *w); /* beyond it: nothing */
/* 1 = a clear line (rays only where one could matter; NULL fn: clear). view: and within the view cone. */
int osk_stealth_line(const OskStealthGmst *g, const OskStealthHider *h, const OskStealthWatcher *w, OskStealthLosFn fn, void *user, int *view);
/* The score of a hider `dist` away; OSK_STEALTH_FAR beyond the range. parts (may be NULL): noise, light, skill. */
#define OSK_STEALTH_FAR (-1000.f)
f32 osk_stealth_score(const OskStealthGmst *g, const OskStealthHider *h, const OskStealthWatcher *w, f32 dist, int line, int view, f32 parts[3]);

/* A noise somewhere (an arrow strikes, a script's CreateDetectionEvent), `dist` from the watcher: over 0 they go to look
 * (0x5985d0; asked only where the hider's own score is not above 0). */
f32 osk_stealth_event_score(const OskStealthGmst *g, const OskStealthHider *h, const OskStealthWatcher *w, f32 level, f32 dist, int line, int view);

/* The light on somebody x 100 (0x720b80): the place's light and the sun's, each the mean of its colours, and the lamps'
 * with the square of the distance taken off. lamps: {x, y, z, radius, r, g, b, ..} of stride floats. */
f32 osk_stealth_light(const f32 pos[3], const f32 ambient[3], const f32 sun[3], const f32 *lamps, u32 stride, u32 count);

/* ---- what each watcher knows of the player */
#define OSK_DETECT_MAX 64u
typedef struct OskDetected {
    u32 ref;                     /* 0 = free */
    f32 score, points;           /* points: only an enemy's count */
    f32 next_s, wait_s;          /* until it looks again; until points come back */
    u8 foe, stamp, line, pad;    /* line: nothing stood between when it looked */
} OskDetected;
typedef struct OskDetection {
    OskStealthGmst gmst;
    OskDetected e[OSK_DETECT_MAX];
    u32 rnd;
    u8 stamp;
} OskDetection;
void osk_detection_init(OskDetection *t);
/* Once a frame: begin, step each watcher there is, end (those not stepped are forgotten). step returns the entry; when its
 * next_s is 0 the caller works out the score and gives it to osk_detection_set. NULL = the table is full. */
void osk_detection_begin(OskDetection *t);
OskDetected *osk_detection_step(OskDetection *t, u32 ref, int foe, int sneaking, f32 dt);
void osk_detection_set(OskDetection *t, OskDetected *d, f32 score, int sneaking);
void osk_detection_end(OskDetection *t);
/* One struck by the hider, or who heard something: it is on its guard, but does not know where the hider is for that. */
void osk_detection_struck(OskDetection *t, u32 ref);
void osk_detection_heard(OskDetection *t, OskDetected *d);
const OskDetected *osk_detection_of(const OskDetection *t, u32 ref);
int osk_detected_knows(const OskDetected *d);      /* it knows where the hider is (an enemy: the points are gone too) */
/* The same of one who is an enemy: one who becomes it (just loaded, switched on, angry) has yet to make him out. */
int osk_detected_foe_knows(const OskDetected *d);
f32 osk_detection_eye(const OskDetection *t);      /* 0 hidden .. 1 found, as the HUD's eye opens */

/* Skyrim LE sneak attack multiplier (fCombatSneak<weapon>Mult) by WEAP animation type. */
f32 osk_stealth_sneak_attack_mult(u32 weapon_anim, int is_arrow);
/* With the attacker's perk entries ("Modify Sneak Attack Mult", conditions on the weapon and the target). */
f32 osk_stealth_sneak_attack_mult_perks(const OskPerkOwner *attacker, u32 weapon_form, u32 target_ref, u32 weapon_anim,
                                        int is_arrow);
/* HUD text for the eye: "[HIDDEN]" when it is shut, "[DETECTED]" when it is open, in between what it said before (0x85f530). */
const char *osk_stealth_label(f32 eye, const char *before);

#ifdef __cplusplus
}
#endif
#endif
