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
} OskAppFrame;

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
/* Short multi-line HUD text (stats), valid until the next call. */
const char *osk_app_hud_text(void);
void osk_app_shutdown(void);

#endif
