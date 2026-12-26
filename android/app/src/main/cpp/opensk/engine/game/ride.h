/* The clips of a ridden horse and of whoever sits on it.
 *
 * Skyrim plays both from the same behaviour graph (actors/horse/behaviors/horsebehavior.hkx; the rider's copy is
 * actors/character/behaviors/horsebehavior.hkx) with clips of the same names, so one state here gives both their pose: a few
 * clips with their times and shares. The horse takes them from actors/horse/animations, the rider from
 * actors/character/animations/horse_rider (with a weapon out from its folder patch); the rider's root is the horse's bone
 * SaddleBone. Speeds, lengths and event times are those of the clips and the graph. */
#ifndef OSK_GAME_RIDE_H
#define OSK_GAME_RIDE_H

#include <osk/types.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum OskRideClip {
    OSK_RIDE_IDLE = 0, OSK_RIDE_WALK, OSK_RIDE_TROT, OSK_RIDE_TROT_L, OSK_RIDE_TROT_R, OSK_RIDE_RUN, OSK_RIDE_RUN_L, OSK_RIDE_RUN_R,
    OSK_RIDE_SPRINT, OSK_RIDE_TURN_L, OSK_RIDE_TURN_R, OSK_RIDE_JUMP, OSK_RIDE_FALL, OSK_RIDE_LAND, OSK_RIDE_JUMP_SPRINT, OSK_RIDE_FALL_SPRINT,
    OSK_RIDE_LAND_SPRINT, OSK_RIDE_REAR, OSK_RIDE_STAGGER_SMALL, OSK_RIDE_STAGGER_LARGE, OSK_RIDE_STAGGER_FWD, OSK_RIDE_SWIM,
    OSK_RIDE_HEAD1, OSK_RIDE_HEAD2, OSK_RIDE_HEAD3, OSK_RIDE_HEAD4, OSK_RIDE_HEADSHAKE, OSK_RIDE_TAIL1, OSK_RIDE_TAIL2, OSK_RIDE_TAIL3,
    OSK_RIDE_TAIL4, OSK_RIDE_TAIL5, OSK_RIDE_TAIL6, OSK_RIDE_MOUNT, OSK_RIDE_DISMOUNT, OSK_RIDE_CLIPS
} OskRideClip;
extern const char *const osk_ride_clip_name[OSK_RIDE_CLIPS]; /* the file, below either folder, without .hkx */
extern const f32 osk_ride_clip_len[OSK_RIDE_CLIPS];          /* seconds */

#define OSK_RIDE_LAYERS 10
typedef struct OskRideLayer { u8 clip; f32 t, w; } OskRideLayer; /* the shares add up to 1 */
typedef struct OskRidePose { u32 n; OskRideLayer l[OSK_RIDE_LAYERS]; } OskRidePose;

typedef enum OskRideState {
    OSK_RIDE_ST_STAND = 0, OSK_RIDE_ST_TURN, OSK_RIDE_ST_MOVE, OSK_RIDE_ST_SPRINT, OSK_RIDE_ST_JUMP, OSK_RIDE_ST_FALL, OSK_RIDE_ST_LAND,
    OSK_RIDE_ST_REAR, OSK_RIDE_ST_STAGGER, OSK_RIDE_ST_SWIM, OSK_RIDE_ST_MOUNT, OSK_RIDE_ST_DISMOUNT
} OskRideState;

/* What the horse does this frame. */
typedef struct OskRideIn {
    f32 speed;      /* over the ground, units/s */
    f32 turn;       /* radians/s, clockwise */
    u8 sprint, swim;
    u8 jump;        /* it gathers itself: until it leaves the ground (OSK_RIDE_JUMP_S) */
    u8 air, fall;   /* off the ground; ... and not by a jump */
    u8 rear;        /* standingRearUp, this frame */
    u8 stagger;     /* this frame: 1 back a little, 2 back a lot, 3 forward */
    u8 mount;       /* 1 the rider gets on, 2 gets off: for as long as that takes */
} OskRideIn;

typedef struct OskRideAnim {
    u8 state, sprint, idle, clip, loops;
    f32 t;               /* seconds in the state */
    f32 phase, speed, turn;
    f32 fade;            /* 0..1: how far from `from` to the state's own pose */
    u32 rnd;
    OskRidePose from, pose; /* pose: what osk_ride_step made */
} OskRideAnim;

/* Behaviour events with a time in a clip: hooves (FootFront, FootBack). */
typedef void (*OskRideEventFn)(void *user, const char *event);

#define OSK_RIDE_JUMP_S 0.467f        /* JumpStart: the horse leaves the ground at its jumpBegin */
#define OSK_RIDE_JUMP_SPRINT_S 0.333f /* JumpStart_Sprint */
#define OSK_RIDE_REAR_S 1.4f          /* rearUpEnd */
#define OSK_RIDE_MOUNT_S 1.6667f
#define OSK_RIDE_DISMOUNT_S 2.1333f

void osk_ride_begin(OskRideAnim *a, u32 seed);
/* One frame. The pose is in a->pose; fn (may be NULL) hears the hooves. */
void osk_ride_step(OskRideAnim *a, const OskRideIn *in, f32 dt, OskRideEventFn fn, void *user);
int osk_ride_loops(u32 clip);
/* Where the root of the rider's clip stands on the horse (3x4, x right, y forward, z up): the two clips of getting on and off have
 * the horse's place in them; NULL = in the saddle, at the horse's bone SaddleBone. */
const f32 *osk_ride_root(u32 clip);
/* Where on the horse's left whoever got off stands, facing as it does. */
#define OSK_RIDE_OFF_X (-111.6f)
#define OSK_RIDE_OFF_Y 3.f
/* ... and where the clip of getting on begins, facing the horse (a quarter turn to the right of it). */
#define OSK_RIDE_ON_X (-63.479f)

#ifdef __cplusplus
}
#endif
#endif
