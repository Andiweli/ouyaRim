/* Horse Riding, Mounted Combat, Furniture Sitting & Object Grab/Carry / Telekinesis (Skyrim LE).
 * Pure game logic: zero heap allocation, deterministic fixed-struct state, Skyrim units (Z-up, heading 0 = +Y cw). */
#ifndef OSK_GAME_MOUNT_H
#define OSK_GAME_MOUNT_H

#include <stddef.h>

#include <osk/types.h>

#include "game/collision.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ============================================================================
 * 1. HORSE RIDING & MOUNTED COMBAT
 * ============================================================================ */

/* Skyrim LE horse movement speeds (world units/s; 1 unit ~= 1.428 cm) */
#define OSK_HORSE_SPEED_WALK      135.0f
#define OSK_HORSE_SPEED_TROT      260.0f
#define OSK_HORSE_SPEED_GALLOP    440.0f
#define OSK_HORSE_SPEED_SPRINT    610.0f
#define OSK_HORSE_SPEED_BACK      95.0f
#define OSK_HORSE_SPEED_SWIM      180.0f
#define OSK_HORSE_SWIM_DEPTH      75.0f  /* water depth above feet where horse transitions to swimming */
#define OSK_HORSE_TRAMPLE_SPEED   380.0f /* minimum gallop/sprint speed to trample small targets */
#define OSK_HORSE_TURN_RATE       2.2f   /* rad/s */
#define OSK_HORSE_JUMP_VEL        430.0f /* units/s upward impulse */
#define OSK_HORSE_GRAVITY         980.0f /* units/s^2 */
#define OSK_HORSE_MAX_SLOPE_DEG   70.0f  /* Skyrim steep-slope horse climbing (vs ~47 deg on foot) */
#define OSK_HORSE_CAPSULE_RADIUS  31.8f  /* the horse skeleton's BSBound (game/collision.h osk_body_shape) */
#define OSK_HORSE_CAPSULE_HEIGHT  169.0f
#define OSK_HORSE_SADDLE_HEIGHT   96.0f
#define OSK_HORSE_DISMOUNT_OFFSET 72.0f
#define OSK_HORSE_STAMINA_MAX     100.0f
#define OSK_HORSE_SPRINT_DRAIN    12.0f  /* stamina/s while sprinting */
#define OSK_HORSE_JUMP_STAMINA    10.0f
#define OSK_HORSE_STAMINA_REGEN   14.0f  /* stamina/s */
#define OSK_HORSE_REGEN_DELAY_S   1.0f

typedef enum OskHorseGait {
    OSK_HORSE_GAIT_IDLE = 0,
    OSK_HORSE_GAIT_BACK,
    OSK_HORSE_GAIT_WALK,
    OSK_HORSE_GAIT_TROT,
    OSK_HORSE_GAIT_GALLOP,
    OSK_HORSE_GAIT_SPRINT
} OskHorseGait;

typedef enum OskMountCombatMode {
    OSK_MOUNT_COMBAT_NONE = 0,
    OSK_MOUNT_COMBAT_MELEE = 1,
    OSK_MOUNT_COMBAT_BOW = 2
} OskMountCombatMode;

typedef enum OskMountSwingSide {
    OSK_MOUNT_SIDE_RIGHT = 0,
    OSK_MOUNT_SIDE_LEFT = 1
} OskMountSwingSide;

typedef struct OskMountInput {
    f32 throttle;        /* -1..+1 forward/back stick */
    f32 steer;           /* -1..+1 left/right turn stick */
    f32 aim_yaw;         /* camera/rider world yaw (radians, 0 = +Y cw) */
    f32 aim_pitch;       /* camera/rider pitch (radians) */
    u8 walk_toggle;      /* 1 = cap gait at walk */
    u8 sprint_held;      /* 1 = request gallop sprint */
    u8 jump_pressed;     /* 1 = edge-triggered horse jump */
    u8 attack_pressed;   /* 1 = melee swing / bow draw start */
    u8 attack_held;      /* 1 = hold for power melee swing or hold bow draw */
    u8 power_attack;     /* 1 = explicit power attack trigger */
    u8 combat_mode;      /* OskMountCombatMode */
    u8 has_ammo;         /* 1 = arrows available for mounted bow */
} OskMountInput;

typedef struct OskMountState {
    u8 active;           /* 1 = currently riding horse_ref */
    u8 grounded;
    u8 sprinting;
    u8 stamina_exhausted;
    u8 gait;             /* OskHorseGait */
    u8 combat_mode;      /* OskMountCombatMode */
    u8 jumped;           /* 1 = jumped during last update */
    u8 swimming;         /* 1 = horse is swimming in deep water (no jump/sprint/dismount) */

    u32 horse_ref;       /* currently mounted horse RefID */
    f32 pos[3];          /* horse feet position */
    f32 prev_pos[3];
    f32 vel[3];
    f32 heading;         /* radians, 0 = +Y clockwise */
    f32 ground_normal[3];

    f32 stamina;
    f32 max_stamina;
    f32 stamina_regen_delay;

    /* Owned horse tracking (persisted for fast-travel stable/destination transfer) */
    u32 owned_horse_ref;
    f32 owned_horse_pos[3];
    f32 owned_horse_heading;

    /* Mounted melee swing state */
    u8 swinging;
    u8 swing_side;       /* OskMountSwingSide (left or right of saddle) */
    u8 swing_power;      /* 1 = power swing (2x damage + gallop momentum bonus) */
    u8 swing_hit_done;
    f32 swing_t;
    f32 swing_len;
    f32 swing_hit_t;
    f32 attack_hold_t;

    /* Mounted bow aim/draw state */
    u8 bow_drawn;
    u8 bow_shot;         /* event flag (clear or read after update): arrow loosed */
    u8 bow_no_ammo;
    u8 pad1;
    f32 bow_aim_yaw;     /* clamped within mounted firing arc around horse heading */
    f32 bow_draw_t;
    f32 bow_shot_power;  /* Skyrim LE 0.35..1.0 curve */
    u32 rev;
    u32 resume_ref;      /* a loaded save was made riding this horse: osk_mount_resume */
} OskMountState;

void osk_mount_init(OskMountState *m);
/* Mounts `horse_ref` at `pos` / `heading`. Returns 1 on success. */
int osk_mount_enter(OskMountState *m, u32 horse_ref, const f32 pos[3], f32 heading);
/* Dismounts and writes safe dismount feet position to `out_dismount_pos` (optional). Returns 1 if was mounted. */
int osk_mount_exit(OskMountState *m, f32 out_dismount_pos[3]);
/* Registers or updates the player's owned horse (for fast travel). */
void osk_mount_set_owned_horse(OskMountState *m, u32 horse_ref, const f32 pos[3], f32 heading);
/* Returns the player's owned horse RefID (0 if none). */
u32 osk_mount_owned_horse(const OskMountState *m);
/* Transfers the player's owned horse to `dest_pos` / `dest_heading` on fast travel. Returns 1 if an owned horse moved. */
int osk_mount_fast_travel_transfer(OskMountState *m, const f32 dest_pos[3], f32 dest_heading);
/* Advances horse movement, stamina, jump, steep-slope climbing, and mounted combat by `dt` seconds.
 * `world` may be NULL (flat ground plane at initial Z). */
void osk_mount_update(OskMountState *m, const OskMountInput *in, f32 dt, const OskCollisionWorld *world);
/* Returns 1 if a surface normal is climbable by a horse (up to OSK_HORSE_MAX_SLOPE_DEG = 70 deg). */
int osk_mount_can_climb_slope(const f32 normal[3]);
/* Writes saddle/rider world position. */
void osk_mount_rider_pos(const OskMountState *m, f32 out_pos[3]);
/* Returns 1 while a mounted melee swing's hit window is open, reporting side and power flag. */
int osk_mount_combat_swing_window(const OskMountState *m, int *out_side, int *out_power);
void osk_mount_combat_swing_done(OskMountState *m);
/* Skyrim LE: mounted melee power/gallop damage multiplier (1.0 walk/idle, 1.5 gallop, 2.0 power/sprint). */
f32 osk_mount_melee_damage_mult(const OskMountState *m);
/* Skyrim LE: spellcasting is disabled while riding a horse. */
static inline int osk_mount_can_cast_magic(const OskMountState *m) { return !m || !m->active; }
/* Skyrim LE dismount rule: cannot dismount while swimming or mid-air falling. */
int osk_mount_can_dismount(const OskMountState *m);
/* Safe dismount checking collision on left/right sides; returns 0 if dismount is disallowed (swimming/mid-air). */
int osk_mount_exit_safe(OskMountState *m, const OskCollisionWorld *world, f32 out_dismount_pos[3]);
/* Horse trampling check at gallop/sprint speed (>= OSK_HORSE_TRAMPLE_SPEED). Returns 1 on trample hit. */
int osk_mount_trample_check(const OskMountState *m, const f32 victim_pos[3], f32 victim_radius,
                            f32 *out_damage, f32 *out_knockback);

/* Unmounted horse flee / combat AI (wild/normal horses flee threats; Shadowmere/brave mounts fight). */
typedef enum OskHorseAiMode {
    OSK_HORSE_AI_IDLE = 0,
    OSK_HORSE_AI_FLEE = 1,
    OSK_HORSE_AI_FIGHT = 2,
    OSK_HORSE_AI_RETURN = 3
} OskHorseAiMode;

typedef struct OskHorseAiState {
    u8 mode;        /* OskHorseAiMode */
    u8 brave;       /* 1 = combat mount (Shadowmere/Frost): kicks enemies instead of fleeing */
    u8 pad[2];
    f32 pos[3];
    f32 home_pos[3];
    f32 heading;
    f32 timer;
} OskHorseAiState;

void osk_mount_horse_ai_update(OskHorseAiState *h, const f32 threat_pos[3], int under_attack, f32 dt);

/* Optional OSKV save chunk 'MNTS': the owned horse, and the horse being ridden */
#define OSK_SAVE_CHUNK_MOUNT OSK_FOURCC('M', 'N', 'T', 'S')
#define OSK_MOUNT_SAVE_VERSION 2u
typedef struct OskMountSave {
    u32 version;
    u32 owned_horse_ref;
    f32 owned_horse_pos[3];
    f32 owned_horse_heading;
    /* v2 (a v1 chunk ends above) */
    u32 ridden_ref;                 /* 0 = on foot */
    f32 ridden_pos[3], ridden_heading;
    f32 stamina, max_stamina;
    u32 stamina_exhausted;
} OskMountSave;
#define OSK_MOUNT_SAVE_V1 ((u32)offsetof(OskMountSave, ridden_ref))
void osk_mount_save_fill(const OskMountState *m, OskMountSave *out);
int osk_mount_save_apply(OskMountState *m, const void *chunk, u32 size);
/* After osk_mount_save_apply: the horse the save was made on (0 = on foot). The player is on foot until the caller has
 * that horse in the world and calls osk_mount_resume: in the saddle again where it stood, with the stamina it had (0 and no
 * more offer when the player is not there any more). Getting on any horse, or a fast travel, ends the offer. A save made
 * before that still says the player rides. */
static inline u32 osk_mount_pending(const OskMountState *m) { return m && !m->active ? m->resume_ref : 0u; }
int osk_mount_resume(OskMountState *m, const f32 player_pos[3]);

/* ============================================================================
 * 2. FURNITURE SITTING (CHAIRS, BENCHES, THRONES, BEDS)
 * ============================================================================ */

typedef enum OskFurnKind {
    OSK_SIT_FURN_NONE = 0,
    OSK_SIT_FURN_CHAIR = 1,
    OSK_SIT_FURN_BENCH = 2,
    OSK_SIT_FURN_THRONE = 3,
    OSK_SIT_FURN_BED = 4
} OskFurnKind;

typedef struct OskSitState {
    u8 active;
    u8 kind;            /* OskFurnKind */
    u8 settled;         /* 1 = sit-down blend finished; move stick now exits */
    u8 has_entry_pos;
    u32 furn_ref;
    f32 seat_pos[3];    /* locked player feet/seat anchor */
    f32 entry_pos[3];   /* stand-up return position */
    f32 seat_yaw;       /* furniture facing yaw (radians, 0 = +Y cw) */
    f32 look_yaw_offset;/* free-look camera yaw relative to seat_yaw */
    f32 look_pitch;     /* free-look camera pitch (radians) */
    f32 enter_t;        /* elapsed blend time since sitting */
    u32 rev;
} OskSitState;

void osk_sit_init(OskSitState *s);
/* Enters furniture at `seat_pos` / `seat_yaw`. Locks player feet to `seat_pos` and unlocks free-look camera. */
int osk_sit_enter(OskSitState *s, u32 furn_ref, const f32 seat_pos[3], f32 seat_yaw, OskFurnKind kind);
/* Optional: record pre-sit standing position so exiting restores the exact spot the player stood at. */
void osk_sit_set_entry_pos(OskSitState *s, const f32 player_pos[3]);
/* Updates free-look camera and checks move/jump/cancel exit triggers. Writes locked feet pos (or stand pos on exit)
 * to `out_player_pos` (optional). Returns 1 while still seated, 0 if exited / inactive. */
int osk_sit_update(OskSitState *s, f32 look_dyaw, f32 look_dpitch, f32 move_mag, int jump_or_cancel, f32 dt,
                   f32 out_player_pos[3]);
/* Immediately exits furniture, writing standing feet position to `out_stand_pos` (optional). Returns 1 if was seated. */
int osk_sit_exit(OskSitState *s, f32 out_stand_pos[3]);
/* Returns world-space free-look camera yaw (seat_yaw + look_yaw_offset). */
static inline f32 osk_sit_camera_yaw(const OskSitState *s) { return s ? s->seat_yaw + s->look_yaw_offset : 0.f; }

/* ============================================================================
 * 3. HOLD-ACTIVATE OBJECT GRAB / CARRY & TELEKINESIS
 * ============================================================================ */

#define OSK_GRAB_HAND_HOLD_DIST       110.0f  /* ~1.57 m in front of player eyes */
#define OSK_GRAB_HAND_MAX_MASS        35.0f   /* kg; heavier clutter cannot be lifted by hand */
#define OSK_GRAB_HAND_BREAK_DIST      320.0f  /* auto-drop if pulled/stuck far from target */
#define OSK_GRAB_HAND_MAX_SPEED       750.0f
#define OSK_GRAB_TK_HOLD_DIST         220.0f  /* Telekinesis default hold distance */
#define OSK_GRAB_TK_MAX_MASS          150.0f
#define OSK_GRAB_TK_BREAK_DIST        1500.0f
#define OSK_GRAB_TK_MAX_SPEED         1800.0f
#define OSK_GRAB_TK_THROW_SPEED       1400.0f

typedef enum OskGrabMode {
    OSK_GRAB_MODE_NONE = 0,
    OSK_GRAB_MODE_HAND = 1,        /* Hold-Activate short-range carry */
    OSK_GRAB_MODE_TELEKINESIS = 2  /* Long-range Telekinesis spell */
} OskGrabMode;

typedef struct OskGrabState {
    u8 active;
    u8 mode;            /* OskGrabMode */
    u8 is_ragdoll;      /* 1 = dragging a ragdoll limb */
    s8 ragdoll_body_idx;/* dragged ragdoll body index (-1 if rigid body) */
    u32 ref_id;         /* grabbed world object RefID (or actor RefID for ragdoll) */
    f32 mass;
    f32 hold_dist;
    f32 break_dist;
    f32 max_speed;
    f32 spring_omega;   /* critically damped natural frequency (rad/s) */
    f32 obj_pos[3];
    f32 obj_vel[3];
    f32 obj_ang_vel[3]; /* off-center torque angular velocity (rad/s) */
    f32 grab_offset[3]; /* off-center grab lever arm from body COM */
    f32 target_pos[3];
    f32 last_fwd[3];
    u32 rev;
} OskGrabState;

void osk_grab_init(OskGrabState *g);
/* Hold-Activate short-range grab. Returns 1 on success, 0 if invalid or heavier than OSK_GRAB_HAND_MAX_MASS. */
int osk_grab_start(OskGrabState *g, u32 ref_id, const f32 pos[3], f32 mass);
/* Off-center grab at `grab_point` on a body whose center of mass is `body_com` (produces realistic swing torque!). */
int osk_grab_start_at(OskGrabState *g, u32 ref_id, const f32 body_com[3], const f32 grab_point[3], f32 mass);
/* Ragdoll-limb drag grab on actor `actor_ref`, ragdoll body `body_idx` at `limb_pos`. */
int osk_grab_start_ragdoll(OskGrabState *g, u32 actor_ref, int body_idx, const f32 limb_pos[3], f32 mass);
/* Long-range Telekinesis grab (`hold_dist <= 0` uses OSK_GRAB_TK_HOLD_DIST). Returns 1 on success. */
int osk_grab_start_telekinesis(OskGrabState *g, u32 ref_id, const f32 pos[3], f32 mass, f32 hold_dist);
/* Optional: sync current physics body position & velocity before calling osk_grab_update(). */
void osk_grab_sync_body(OskGrabState *g, const f32 pos[3], const f32 vel[3]);
/* Advances the critically-damped spring-damper carry controller by `dt` seconds.
 * Writes desired object velocity to `out_vel` (optional) and advances internal obj_pos/obj_vel.
 * Returns 1 while held, 0 if inactive or auto-released by exceeding break_dist. */
int osk_grab_update(OskGrabState *g, const f32 eye[3], const f32 fwd[3], f32 dt, f32 out_vel[3]);
/* Extended grab update that also outputs off-center torque angular velocity `out_ang_vel` (rad/s). */
int osk_grab_update_ex(OskGrabState *g, const f32 eye[3], const f32 fwd[3], f32 dt, f32 out_vel[3], f32 out_ang_vel[3]);
/* Releases the grabbed object. If `throw_speed > 0`, launches along the last look direction (`last_fwd`) at
 * `throw_speed` (Telekinesis throw); if `throw_speed <= 0`, drops gently with current damped velocity.
 * Writes release velocity to `out_vel` (optional). Returns released RefID (0 if nothing was held). */
u32 osk_grab_release(OskGrabState *g, f32 throw_speed, f32 out_vel[3]);

/* ============================================================================
 * 4. DRAGON RIDING (BEND WILL FLIGHT / ORBIT / TARGET / LAND / FAST-TRAVEL)
 *    Grounded in exe_defaults.json:
 *      fDragonLandingForPlayerSearchDist = 3000.0
 *      fDragonLandingForPlayerNavMeshSize = 250.0
 *      fFlyingMountLandingRequestTimer = 3.0
 * ============================================================================ */
#define OSK_DRIDE_LAND_SEARCH_DIST 3000.0f
#define OSK_DRIDE_LAND_NAVMESH_MIN 250.0f
#define OSK_DRIDE_LAND_REQ_TIMER   3.0f
#define OSK_DRIDE_ORBIT_RADIUS     1400.0f
#define OSK_DRIDE_ORBIT_ALT        900.0f

typedef enum OskDragonRidePhase {
    OSK_DRIDE_NONE = 0,
    OSK_DRIDE_MOUNTING = 1,
    OSK_DRIDE_TAKEOFF = 2,
    OSK_DRIDE_ORBIT = 3,
    OSK_DRIDE_ATTACK_TARGET = 4,
    OSK_DRIDE_LANDING = 5,
    OSK_DRIDE_FAST_TRAVEL = 6
} OskDragonRidePhase;

typedef struct OskDragonRideState {
    u8 active;
    u8 phase;            /* OskDragonRidePhase */
    u8 attack_ordered;
    u8 land_requested;
    u32 dragon_ref;
    u32 target_ref;
    f32 pos[3];
    f32 orbit_center[3];
    f32 target_pos[3];
    f32 land_pos[3];
    f32 heading;
    f32 orbit_angle;
    f32 phase_t;
    f32 land_req_timer;  /* counts down from fFlyingMountLandingRequestTimer (3.0 s) */
    u32 rev;
} OskDragonRideState;

void osk_dragon_ride_init(OskDragonRideState *d);
int osk_dragon_ride_mount(OskDragonRideState *d, u32 dragon_ref, const f32 pos[3], f32 heading);
void osk_dragon_ride_lock_target(OskDragonRideState *d, u32 target_ref, const f32 target_pos[3]);
int osk_dragon_ride_command_attack(OskDragonRideState *d);
/* Requests landing at `land_pos` with walkable navmesh area `nav_area` (requires nav_area >= 250 and dist <= 3000). */
int osk_dragon_ride_request_land(OskDragonRideState *d, const f32 land_pos[3], f32 nav_area);
int osk_dragon_ride_fast_travel(OskDragonRideState *d, const f32 dest_pos[3], f32 dest_heading);
void osk_dragon_ride_update(OskDragonRideState *d, f32 dt, f32 out_rider_pos[3]);
int osk_dragon_ride_dismount(OskDragonRideState *d, f32 out_pos[3]);

#ifdef __cplusplus
}
#endif

#endif
