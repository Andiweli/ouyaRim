/* World streaming, spatial database, visibility, LOD and draw-list building (engine/world, owner D).
 *
 * Exterior: a grid of cells around the camera. Cells within detail_radius (Chebyshev, in cells) load
 * their OSKC (refs, CPU memory) and terrain; cells within terrain_radius load terrain only (OSKL via
 * the residency manager). With lod_align_terrain the terrain region is expanded to whole 4x4-cell LOD
 * blocks so distant LOD blocks are either fully replaced by real terrain (hidden) or fully drawn.
 * A predicted camera position (pos + vel * prefetch_seconds) extends both regions (prefetch) and
 * cells ahead of the motion get higher priority. Regions unload with `hysteresis` cells of slack.
 * Beyond the terrain region, Skyrim LOD blocks (OskWorldLodEntry, levels 4/8/16/32) are selected
 * quadtree-style by distance.
 *
 * Spatial DB: per loaded cell, renderable refs in SoA (x/y/z/r padded to 4, mesh index, source ref
 * index for the converter's 3x4 matrix). Visibility: frustum vs cell AABB, then 4-wide sphere culling
 * with a projected-size threshold. Draws reference matrices inside the cell payload, which stays
 * valid until the next osk_world_update() (i.e. past this frame's osk_gfx_submit).
 *
 * Requires osk_stream_init() and osk_res_init() first. Main thread only. No heap allocation outside
 * init/open/close; cell payloads and SoA arrays come from a fixed cell heap.
 */
#ifndef OSK_WORLD_WORLD_H
#define OSK_WORLD_WORLD_H

#include "asset/resource.h"
#include "asset/stream.h"
#include "common/draw.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct OskWorldConfig {
    u32 detail_radius;        /* default 2 -> 5x5 cells with refs */
    u32 terrain_radius;       /* default 4 -> terrain-only ring */
    u32 hysteresis;           /* default 1 */
    f32 prefetch_seconds;     /* default 1.5 */
    f32 prefetch_max_cells;   /* clamp of the prediction distance, default 1.5 */
    u32 lod_align_terrain;    /* default 1 */
    u32 lod_enabled;          /* default 1 */
    f32 lod_switch_cells[3];  /* recurse into level 4/8/16 children when the block is closer than this
                                 (cells, xy distance); default {8, 16, 32} */
    u32 lod_linger_frames;    /* unselected LOD blocks are released after this many updates */
    u32 max_lod_active;       /* default 512 */
    u32 max_cells;            /* cell slots; 0 = derived from radii */
    u32 cell_heap_bytes;      /* CPU memory for OSKC payloads + SoA; default 12 MB */
    u32 max_cell_requests;    /* concurrent OSKC reads; default 4 */
    u32 max_refs_per_cell;    /* scratch size; default 8192 (<= 65532) */
    f32 min_screen_px;        /* size culling: projected radius threshold in pixels; default 1.0 */
    f32 viewport_height;      /* default 544 */
    u32 cell_stream_priority; /* stream priority for OSKC reads (above res stream_priority_base) */
} OskWorldConfig;

typedef struct OskWorldStats {
    u32 cells_active;         /* slots in use */
    u32 cells_detail_ready;
    u32 cells_detail_queued;
    u32 cells_terrain;        /* terrain acquired */
    u32 cells_terrain_resident;
    u32 cell_loads;           /* total OSKC loads completed */
    u32 cell_unloads;
    u32 cell_heap_used;
    u32 cell_heap_stalls;     /* OSKC loads deferred: heap full */
    u32 pending_cell_requests;
    /* last build_draws */
    u32 cells_tested, cells_culled, cells_inside;
    u32 refs_tested, refs_visible, refs_culled_frustum, refs_culled_size, refs_pending;
    u32 draws, draws_overflow, draws_terrain, draws_lod;
    u32 lod_active, lod_selected, lod_hidden, lod_culled;
    u32 build_us, update_us;  /* measured with the platform clock on the running device */
    const OskResStats *res;
    const OskStreamStats *stream;
} OskWorldStats;

void osk_world_default_config(OskWorldConfig *cfg);
OskResult osk_world_init(const OskWorldConfig *cfg);
void osk_world_shutdown(void);

/* Load-time: reads the OSKW index synchronously and starts grid streaming at the next update. */
OskResult osk_world_open(u64 world_key);
/* Switches to a single interior cell (key osk_synth_key(OSK_ASSET_CELL, 0, form_id, 0)); no terrain/LOD. */
OskResult osk_world_open_interior(u32 cell_form_id);
/* Releases every cell/LOD reference (resources stay cached in the residency manager until evicted). */
void osk_world_close(void);

/* Streaming decisions for this frame. cam_vel in units/second (may be NULL). */
void osk_world_update(const f32 cam_pos[3], const f32 cam_vel[3]);
/* Visibility + LOD + sort keys. Appends to out (items[count..capacity)). Returns items appended. */
u32 osk_world_build_draws(const OskFrameView *view, OskDrawList *out);
const OskWorldStats *osk_world_stats(void);

/* Debug/test: 0 = not loaded, bit0 = terrain acquired, bit1 = detail (refs) ready. */
u32 osk_world_cell_state(s32 gx, s32 gy);

#ifdef __cplusplus
}
#endif
#endif
