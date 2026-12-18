/* First/third person and free-fly cameras.
 * World: Z up. yaw 0 looks +Y, positive turns towards +X (Skyrim heading); pitch > 0 looks up.
 * Matrices are row-major acting on column vectors. View space is right-handed, looking down -Z.
 * Clip depth defaults to -w..w (GXM default viewport z = 0.5*ndc + 0.5); set depth_zero_to_one for 0..w.
 * Depth precision assumes a 24-bit or float depth buffer (z_near 15, z_far 131072). */
#ifndef OSK_GAME_CAMERA_H
#define OSK_GAME_CAMERA_H

#include "common/draw.h"
#include "game/player.h"

typedef enum OskCameraMode {
    OSK_CAMERA_FIRST = 0,
    OSK_CAMERA_THIRD,
    OSK_CAMERA_FREE
} OskCameraMode;

typedef struct OskCamera {
    const OskGameSettings *settings;
    OskCameraMode mode;
    f32 yaw, pitch;
    f32 roll;          /* head on its side: > 0 leans to the right */
    f32 pos[3];        /* result of the last update; the free camera's state */
    f32 zoom;          /* wanted third-person distance */
    f32 distance;      /* current third-person distance (pulled in by collision) */
    f32 smooth_z;      /* smoothed feet height */
    u8 has_smooth;
    u8 depth_zero_to_one;
    u8 vanity_active;      /* 1 while idle vanity orbit camera is active */
    u8 vanity_saved_mode;  /* OskCameraMode saved before entering vanity orbit */
    f32 fov_mult;          /* FOV multiplier (0 => 1.0; e.g. Eagle Eye zoom 0.55) */
    f32 idle_t;            /* seconds elapsed without player input */
    f32 vanity_yaw;        /* orbit yaw offset (radians) while vanity_active != 0 */
    /* Close-proximity 3rd-person player actor fade (Skyrim fActorFadeOutLimit / fCameraCasterFadeSittingRadius) */
    f32 actor_fade;        /* 0..1 visibility (1.0 = opaque, 0.0 = hidden when pulled close to head) */
    u8 sitting;            /* 1 when player is sitting/mounted (uses 45 u fade radius instead of 30 u) */
    u8 cam_pad[3];
} OskCamera;

void osk_camera_init(OskCamera *c, const OskGameSettings *s, f32 yaw);
/* Right-stick look + zoom + view toggle. Call before osk_player_update and copy c->yaw into
 * player->view_yaw (not while in free mode). */
void osk_camera_look(OskCamera *c, const OskInput *input, f32 dt);
/* Advances idle timer and enters/exits Skyrim LE vanity orbit camera mode. */
void osk_camera_vanity_tick(OskCamera *c, const OskInput *input, f32 dt);
/* Cancel idle timer / vanity orbit (cutscenes, dialogue, race menu, free-cam overrides). */
void osk_camera_vanity_reset(OskCamera *c, int restore_mode);
/* Place the camera relative to the player. world may be NULL (no collision). */
void osk_camera_update(OskCamera *c, const OskPlayer *player, const OskCollisionWorld *w, f32 dt);
/* Free-fly debug camera movement (mode == OSK_CAMERA_FREE). */
void osk_camera_free_move(OskCamera *c, const OskInput *input, f32 dt);

void osk_camera_basis(const OskCamera *c, f32 forward[3], f32 right[3], f32 up[3]);
/* Fills view, proj, view_proj, cam_pos, fov_y, z_near, z_far. Lighting/fog fields are untouched. */
void osk_camera_frame_view(const OskCamera *c, OskFrameView *view);
/* What the player is looking at, within activate_length of the eye. Returns 1 on hit. */
int osk_camera_activate_ray(const OskCamera *c, const OskPlayer *p, const OskCollisionWorld *w, OskRayHit *hit);

#endif
