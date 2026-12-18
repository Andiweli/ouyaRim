/* Tunable gameplay values. Defaults are in settings.c with their source; converted GMST / MOVT /
 * RACE records overwrite them at load through the setters below. Units: Skyrim units, seconds,
 * radians. */
#ifndef OSK_GAME_SETTINGS_H
#define OSK_GAME_SETTINGS_H

#include <osk/types.h>

/* One movement type, in the order of the MOVT SPED floats. */
typedef struct OskMoveSpeeds {
    f32 left_walk, left_run;
    f32 right_walk, right_run;
    f32 forward_walk, forward_run;
    f32 back_walk, back_run;
} OskMoveSpeeds;

typedef enum OskMoveType {
    OSK_MOVE_DEFAULT = 0, /* MOVT NPC_Default_MT */
    OSK_MOVE_SPRINT,      /* MOVT NPC_Sprinting_MT */
    OSK_MOVE_SNEAK,       /* MOVT NPC_Sneaking_MT */
    OSK_MOVE_SWIM,        /* MOVT NPC_Swimming_MT */
    OSK_MOVE_TYPE_COUNT
} OskMoveType;

typedef struct OskGameSettings {
    /* movement */
    OskMoveSpeeds move[OSK_MOVE_TYPE_COUNT];
    f32 speed_mult;
    f32 walk_tilt;            /* stick magnitude below this walks */
    f32 stick_deadzone;
    f32 ground_accel, ground_decel, air_accel;
    /* vertical */
    f32 jump_height;          /* GMST fJumpHeightMin */
    f32 gravity;
    f32 max_fall_speed;
    f32 fall_damage_min;      /* GMST fJumpFallHeightMin */
    /* character shape */
    f32 radius, height, sneak_height;
    f32 eye_height, sneak_eye_height;
    f32 step_height;
    f32 max_slope;            /* radians from horizontal */
    f32 skin;
    /* swimming */
    f32 swim_depth;           /* water above the feet at which the actor floats */
    f32 swim_rise_speed;
    /* camera */
    f32 fov_4_3;              /* horizontal FOV at 4:3, radians (INI fDefaultWorldFOV) */
    f32 aspect;
    f32 z_near, z_far;
    f32 shoulder_x, shoulder_z;
    f32 third_dist_default, third_dist_min, third_dist_max;
    f32 camera_radius;
    f32 camera_ease_out;      /* 1/s */
    f32 step_smooth_rate;     /* 1/s */
    f32 zoom_speed;           /* units/s while a zoom button is held */
    f32 look_speed_x, look_speed_y; /* rad/s at full stick */
    f32 look_response;        /* stick exponent */
    f32 pitch_limit;
    f32 free_speed, free_fast_mult;
    f32 activate_length;      /* INI fActivatePickLength */
    u8 invert_y;
    u8 stick_y_down_positive; /* SceCtrl convention: ly/ry > 0 means pushed down */
    /* button masks (defaults are SceCtrl bits) */
    u32 btn_jump, btn_sprint, btn_sneak, btn_walk, btn_view;
    u32 btn_zoom_in, btn_zoom_out, btn_free_up, btn_free_down, btn_free_fast;
    u32 btn_attack, btn_block, btn_ready; /* G1 combat: R, L, square (the Vita app also moves sprint to circle and the
                                             view toggle to d-pad left, see main_vita.c) */
    /* Extended Skyrim LE parity settings */
    f32 fall_gravity_mult;    /* GMST fInAirFallingCharGravityMult (1.35) */
    f32 breath_max;           /* underwater breath seconds before drowning (default 20 s) */
    f32 drown_dps;            /* HP/s lost once underwater breath hits 0 (default 15 HP/s) */
    f32 fov_1st_4_3;          /* optional separate 1st-person 4:3 horizontal FOV (0 => inherit fov_4_3) */
    f32 vanity_delay;         /* idle seconds before vanity orbit camera starts (INI fAutoVanityModeDelay 120 s) */
    f32 vanity_speed;         /* vanity orbit angular speed rad/s (default 0.25) */
    u32 btn_shout;            /* dedicated Shout/Power bit (0x0800 = Vita rear top-right / DS4 R2) */
    /* Skyrim LE Havok / Camera parity settings (additive; 0 => disabled / safe default) */
    f32 jump_delay;           /* INI fJumpAnimDelay:HAVOK (0.75 s cooldown after landing/jump) */
    f32 unsupport_cast_length;/* INI fUnsupportCastLength:HAVOK (~70.0 game units = 1.0 Havok unit) */
    f32 unsupported_grav_mult;/* INI fUnsupportedGravMult:HAVOK (4.0x gravity when stepping off steep slopes/ledges) */
    f32 actor_fade_limit;     /* INI fActorFadeOutLimit:Camera (30.0 units) */
    f32 actor_fade_sitting;   /* INI fCameraCasterFadeSittingRadius:HAVOK (45.0 units) */
} OskGameSettings;

/* Extended Vita rear-touchpad / PSTV DS4 button bits (non-overlapping with OSK_BTN_* 0x0001..0x8000): */
#define OSK_BTN_EXT_L3 0x0002u /* rear bottom-left / DS4 L3 (Sneak) */
#define OSK_BTN_EXT_R3 0x0004u /* rear bottom-right / DS4 R3 (View toggle) */
#define OSK_BTN_EXT_L2 0x0400u /* rear top-left / DS4 L2 (Sprint) */
#define OSK_BTN_EXT_R2 0x0800u /* rear top-right / DS4 R2 (Shout / Power) */

void osk_game_settings_defaults(OskGameSettings *s);
/* Apply a converted float GMST by editor id. Returns 1 if the name is used by the game module. */
int osk_game_settings_set_gmst(OskGameSettings *s, const char *editor_id, f32 value);
/* Apply a converted MOVT record (first 8 floats of SPED). */
void osk_game_settings_set_movt(OskGameSettings *s, OskMoveType type, const f32 sped[8]);

#endif
