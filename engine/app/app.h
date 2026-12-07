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
} OskAppConfig;

typedef struct OskAppFrame {
    OskFrameView view;
    OskDrawList draws;         /* frame-allocator memory: valid until the next osk_app_frame */
    f32 player_pos[3];
    f32 dt;
    u32 collision_cells;
} OskAppFrame;

void osk_app_default_config(OskAppConfig *cfg);
OskResult osk_app_init(const OskAppConfig *cfg);
/* One frame of simulation + visibility. dt in seconds (clamped). */
const OskAppFrame *osk_app_frame(const OskInput *input, f32 dt);
/* Teleport (feet position); z <= -1e9 snaps to terrain once it is loaded. */
void osk_app_teleport(const f32 pos[3], f32 heading);
void osk_app_set_free_camera(int on);
/* Short multi-line HUD text (stats), valid until the next call. */
const char *osk_app_hud_text(void);
void osk_app_shutdown(void);

#endif
