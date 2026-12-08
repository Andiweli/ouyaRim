/* Integration layer shared by the Vita executable and the host simulation driver. Owner: lead.
 * Wires platform input -> game (player, camera, collision) -> world/asset streaming -> draw list.
 * The renderer is reached only through OskGpuApi (passed in) and the returned draw list/view. */
#ifndef OSK_APP_H
#define OSK_APP_H

#include "common/draw.h"
#include "platform/input.h"

typedef struct OskAppConfig {
    const OskGpuApi *gpu;      /* gfx (Vita) or mock (host) */
    const char *data_root;     /* directory containing the .osk paks */
    u32 world_form_id;         /* 0x3C Tamriel */
    f32 spawn[3];              /* feet position; z <= -1e9 => snap to terrain */
    f32 spawn_heading;         /* radians, 0 = north, clockwise */
    u32 detail_radius;         /* cells with refs around the camera (default 2) */
    u32 terrain_radius;        /* terrain-only ring (default 4) */
    u32 budget_mesh_mb, budget_texture_mb, budget_terrain_mb;
    u32 max_draws;             /* draw list capacity */
    int free_camera;           /* start in free-fly mode */
    f32 start_hour;            /* game time of day at start (default 12) */
    f32 timescale;             /* game seconds per real second (Skyrim default 20) */
    int no_audio;              /* skip engine/audio init */
    u32 budget_collision_mb;   /* static (Havok-converted) collision payload heap (default 6) */
} OskAppConfig;

typedef struct OskAppFrame {
    OskFrameView view;
    OskDrawList draws;         /* frame-allocator memory: valid until the next osk_app_frame */
    f32 player_pos[3];
    f32 dt;
    u32 collision_cells;
    u32 env_active;            /* 1 when env.osk drives lighting (else placeholder clear day) */
    u32 weather_form_id;
    f32 hour;
    /* R1: locations, doors, static collision, lights */
    u32 interior;              /* 1 inside an interior cell */
    u32 location_form;         /* exterior: world form id; interior: cell form id */
    u32 door_target;           /* REFR form id of the door under the crosshair (0 none) */
    u32 door_dest_cell;        /* its destination CELL form id */
    u32 transition;            /* OSK_APP_TRANSITION_* */
    f32 fade;                  /* 0 clear .. 1 black; already applied to the view's colours */
    u32 transitions_done;      /* completed location changes */
    u32 last_load_ms;          /* wall time of the last loading phase (platform clock) */
    u32 static_instances;      /* static collision instances in the collision world */
    u32 static_cells_pending;  /* collision-active cells still waiting for payloads */
    OskGpuTexture sky_tex[2];  /* current weather's 2 most opaque cloud layers (0 = not resident / none) */
} OskAppFrame;

enum {
    OSK_APP_TRANSITION_NONE = 0,
    OSK_APP_TRANSITION_FADE_OUT = 1,
    OSK_APP_TRANSITION_LOADING = 2, /* player frozen until destination cell + collision are ready */
    OSK_APP_TRANSITION_FADE_IN = 3
};

void osk_app_default_config(OskAppConfig *cfg);
OskResult osk_app_init(const OskAppConfig *cfg);
/* One frame of simulation + visibility. dt in seconds (clamped). */
const OskAppFrame *osk_app_frame(const OskInput *input, f32 dt);
/* Teleport (feet position); z <= -1e9 snaps to terrain once it is loaded. */
void osk_app_teleport(const f32 pos[3], f32 heading);
void osk_app_set_free_camera(int on);
/* Time of day / weather controls (no-ops without env.osk). */
void osk_app_set_time(f32 hour);
void osk_app_force_weather(u32 weather_form_id); /* 0 releases */
/* Activates the door under the crosshair (same as pressing CROSS). Returns 1 if a transition started. */
int osk_app_activate(void);
/* Travel to a location through the loading state (fade, stream, place): interior_cell != 0 opens that
 * interior, else the exterior world `world_form_id` (0 = the current/default world). */
OskResult osk_app_travel(u32 world_form_id, u32 interior_cell, const f32 pos[3], f32 heading);
/* Short multi-line HUD text (stats), valid until the next call. */
const char *osk_app_hud_text(void);
void osk_app_shutdown(void);

#endif
