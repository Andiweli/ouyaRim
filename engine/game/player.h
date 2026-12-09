/* Skyrim-like character controller, fixed 60 Hz substeps. Deterministic for a given build:
 * identical dt/input sequences produce bit-identical state. */
#ifndef OSK_GAME_PLAYER_H
#define OSK_GAME_PLAYER_H

#include "game/collision.h"
#include "game/game_input.h"
#include "game/settings.h"

#define OSK_PLAYER_STEP_HZ 60
#define OSK_PLAYER_STEP_DT (1.0f / OSK_PLAYER_STEP_HZ)
#define OSK_PLAYER_MAX_SUBSTEPS 8 /* longer frames slow the game down instead of spiralling */

typedef struct OskPlayer {
    const OskGameSettings *settings; /* owned by the app */
    f32 pos[3];       /* feet */
    f32 prev_pos[3];  /* previous substep, for render interpolation */
    f32 vel[3];
    f32 view_yaw;     /* heading that stick movement is relative to (set from the camera) */
    f32 heading;      /* body facing: radians, 0 = +Y, clockwise (Skyrim rz) */
    f32 height_scale; /* RACE height */
    f32 accumulator;
    f32 fall_peak_z;
    f32 last_fall_height; /* set on landing; fall damage input */
    u32 air_steps, stuck_steps;
    u32 pending_pressed;  /* button edges not yet consumed by a substep */
    u8 grounded, swimming, sneaking, sprinting;
    u8 jumped, landed;    /* events during the last osk_player_update */
    u8 wedged;            /* resting between steep faces; counts as grounded */
    /* Blocked-move cache: a ground move that made no progress (pushing into a prop) is not
     * recomputed while the position, move, capsule and collision world are unchanged. */
    u8 blk_valid, blk_age;
    u32 blk_rev;
    const OskCollisionWorld *blk_world;
    f32 blk_pos[3], blk_move[3], blk_out[3], blk_cap[2];
    /* T-QUEST6: Whirlwind Sprint: horizontal velocity forced for dash_t seconds (collision still slides / stops it) */
    f32 dash_v[2], dash_t;
} OskPlayer;

void osk_player_init(OskPlayer *p, const OskGameSettings *s, const f32 pos[3], f32 heading);
/* Teleport (cell change, door): clears velocity and interpolation. */
void osk_player_place(OskPlayer *p, const f32 pos[3], f32 heading);
/* Advance by frame time dt. input may be NULL (no input). */
void osk_player_update(OskPlayer *p, const OskInput *input, f32 dt, const OskCollisionWorld *w);
/* Interpolated feet position for rendering. */
void osk_player_render_pos(const OskPlayer *p, f32 out[3]);
/* T-QUEST6: dash along `heading` (radians, 0 = +Y) at `speed` units/s for `seconds` (Whirlwind Sprint). */
void osk_player_dash(OskPlayer *p, f32 heading, f32 speed, f32 seconds);
f32 osk_player_eye_height(const OskPlayer *p);
OskCapsule osk_player_capsule(const OskPlayer *p);

#endif
