/* Defaults. Source tags:
 *   [ESM]  read from the user's Skyrim.esm (LE) while writing this module (2026-12-08)
 *   [INI]  setting name confirmed in TESV.exe; the default VALUE is from community INI docs
 *          (recalled, not verified against the game)
 *   [ASSUMED] no record found; chosen to feel like Skyrim, needs calibration */
#include "game/settings.h"

#include <string.h>

#include "game/game_math.h"

void osk_game_settings_defaults(OskGameSettings *s) {
    memset(s, 0, sizeof(*s));
    /* [ESM] MOVT SPED: L walk/run, R walk/run, F walk/run, B walk/run */
    s->move[OSK_MOVE_DEFAULT] = (OskMoveSpeeds){ 80.09f, 370, 79.75f, 370, 80.1f, 370, 71.93f, 205.25f };
    s->move[OSK_MOVE_SPRINT] = (OskMoveSpeeds){ 0, 0, 0, 0, 500, 500, 270.84f, 270.84f };
    s->move[OSK_MOVE_SNEAK] = (OskMoveSpeeds){ 41.44f, 200, 41.44f, 200, 47.2f, 222, 43.38f, 150 };
    /* Swimming MOVT NPC_Swimming_MT: distinctly slower than land run speed */
    s->move[OSK_MOVE_SWIM] = (OskMoveSpeeds){ 64.0f, 128.0f, 64.0f, 128.0f, 80.0f, 160.0f, 64.0f, 120.0f };
    s->speed_mult = 1.0f;
    s->walk_tilt = 0.65f;        /* [ASSUMED] */
    s->stick_deadzone = 0.2f;    /* [ASSUMED] */
    s->ground_accel = 2200.0f;   /* [ASSUMED] */
    s->ground_decel = 2800.0f;   /* [ASSUMED] */
    s->air_accel = 300.0f;       /* [ASSUMED] */

    s->jump_height = 76.0f;      /* [ESM] GMST fJumpHeightMin */
    s->gravity = 686.7f;         /* 9.81 m/s^2 at 70 units/m (unified across player, physics, ragdoll) */
    s->fall_gravity_mult = 1.35f;/* [ESM] GMST fInAirFallingCharGravityMult */
    s->jump_delay = 0.75f;       /* [EXE] fJumpAnimDelay:HAVOK */
    s->unsupport_cast_length = 70.0f; /* [EXE] fUnsupportCastLength:HAVOK (1.0 Havok unit = 70 game units) */
    s->unsupported_grav_mult = 4.0f;  /* [EXE] fUnsupportedGravMult:HAVOK */
    s->max_fall_speed = 3000.0f; /* [ASSUMED] */
    s->fall_damage_min = 600.0f; /* [ESM] GMST fJumpFallHeightMin */

    s->radius = 24.0f;           /* [ASSUMED] */
    s->height = 128.0f;          /* [ASSUMED] adult NPC height; RACE height scale is applied on top */
    s->sneak_height = 90.0f;     /* [ASSUMED] */
    s->eye_height = 118.0f;      /* [ASSUMED] */
    s->sneak_eye_height = 80.0f; /* [ASSUMED] */
    s->step_height = 32.0f;      /* [ASSUMED] */
    s->max_slope = GM_DEG(50.0f);/* [ASSUMED] */
    s->skin = 0.5f;

    s->swim_depth = 96.0f;       /* [ASSUMED] */
    s->swim_rise_speed = 80.0f;  /* [ASSUMED] */
    s->breath_max = 20.0f;       /* Skyrim LE underwater breath before drowning */
    s->drown_dps = 15.0f;        /* underwater drowning damage per second */

    s->fov_4_3 = GM_DEG(65.0f);  /* [INI] fDefaultWorldFOV:Display */
    s->fov_1st_4_3 = 0.0f;       /* 0 => inherit fov_4_3; set explicitly for distinct 1st-person FOV */
    s->vanity_delay = 120.0f;    /* [INI] fAutoVanityModeDelay:Camera */
    s->vanity_speed = 0.25f;     /* vanity orbit rad/s */
    s->aspect = 960.0f / 544.0f;
    s->z_near = 15.0f;           /* [INI] fNearDistance:Display */
    s->z_far = 131072.0f;        /* [ASSUMED] 32 cells; needs a 24-bit or float depth buffer */
    s->shoulder_x = 30.0f;       /* [INI] fOverShoulderPosX:Camera */
    s->shoulder_z = -10.0f;      /* [INI] fOverShoulderPosZ:Camera */
    s->third_dist_default = 220.0f; /* [ASSUMED] */
    s->third_dist_min = 80.0f;      /* [ASSUMED] */
    s->third_dist_max = 600.0f;     /* [INI] fVanityModeMaxDist:Camera */
    s->camera_radius = 14.0f;
    s->actor_fade_limit = 30.0f;   /* [EXE] fActorFadeOutLimit:Camera */
    s->actor_fade_sitting = 45.0f; /* [EXE] fCameraCasterFadeSittingRadius:HAVOK */
    s->camera_ease_out = 3.0f;
    s->step_smooth_rate = 14.0f;
    s->zoom_speed = 300.0f;
    s->look_speed_x = GM_DEG(180.0f);
    s->look_speed_y = GM_DEG(120.0f);
    s->look_response = 1.6f;
    s->pitch_limit = GM_DEG(89.0f);
    s->free_speed = 1000.0f;
    s->free_fast_mult = 5.0f;
    s->activate_length = 180.0f; /* [INI] fActivatePickLength:Interface */
    s->invert_y = 0;
    s->stick_y_down_positive = 1;

    s->btn_jump = 0x1000;                      /* triangle */
    s->btn_sprint = 0x0100 | OSK_BTN_EXT_L2;   /* L or rear top-left / DS4 L2 */
    s->btn_sneak = 0x0040 | OSK_BTN_EXT_L3;    /* d-pad down or rear bottom-left / DS4 L3 */
    s->btn_walk = 0;
    s->btn_view = 0x0001 | OSK_BTN_EXT_R3;     /* select or rear bottom-right / DS4 R3 */
    s->btn_zoom_in = 0x0010;                   /* d-pad up */
    s->btn_zoom_out = 0x0020;                  /* d-pad right */
    s->btn_free_up = 0x0200;                   /* R */
    s->btn_free_down = 0x0100;                 /* L */
    s->btn_free_fast = 0x4000;                 /* cross */
    s->btn_attack = 0x0200;                    /* R */
    s->btn_block = 0x0100;                     /* L */
    s->btn_ready = 0x8000;                     /* square (Draw/Sheathe) */
    s->btn_shout = OSK_BTN_EXT_R2;             /* rear top-right / DS4 R2 (dedicated Shout) */
}

int osk_game_settings_set_gmst(OskGameSettings *s, const char *editor_id, f32 value) {
    if (!editor_id || !isfinite(value) || value <= 0.0f) return 0;
    if (strcmp(editor_id, "fJumpHeightMin") == 0) { s->jump_height = value; return 1; }
    if (strcmp(editor_id, "fJumpFallHeightMin") == 0) { s->fall_damage_min = value; return 1; }
    if (strcmp(editor_id, "fInAirFallingCharGravityMult") == 0) { s->fall_gravity_mult = value; return 1; }
    if (strcmp(editor_id, "fAutoVanityModeDelay") == 0) { s->vanity_delay = value; return 1; }
    return 0;
}

void osk_game_settings_set_movt(OskGameSettings *s, OskMoveType type, const f32 sped[8]) {
    if ((unsigned)type >= OSK_MOVE_TYPE_COUNT) return;
    memcpy(&s->move[type], sped, 8 * sizeof(f32));
}
