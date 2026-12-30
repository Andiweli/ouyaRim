/* Procedural grass (engine/grass, W2): expands the OSKG description (osk/landscape.h, contract v1.4) near the camera.
 *
 * Unit of work = a sixteenth of a cell (1024 x 1024 units) listed in the OSKG table ("chunk"). A chunk is planted once
 * when it enters the grass radius, by Skyrim's own rule (expand() in grass.c: each ground texture sows its first three
 * kinds, each kind on its own grid; random numbers are fixed by the place), and baked into ONE synthetic OSKM mesh
 * (world/synth_mesh.h, OSK_SYNTH_GRASS) with one submesh per (grass type, source submesh): world positions
 * quantised to the chunk, so a chunk costs one draw per grass type and no per-frame CPU work besides culling.
 * grass_v fades blades into the alpha test over the last `fade_band` units of the radius.
 *
 * Inputs: OSKG table and GRAS meshes (T-P4: streamed at open, ~10 KB + 26 small meshes, drawing starts when all have
 * arrived; kept while the player is in an interior so the way back out reads nothing), the cell's OSKL terrain
 * payload (async read into a staging heap) for layer weights, heights, normals
 * and the land's own colour. Budgets: max_chunks resident, max_instances / max_verts per chunk, max_builds_per_frame, max_tris_drawn
 * per frame (nearest whole chunks win). Main thread only.
 */
#ifndef OSK_GRASS_GRASS_H
#define OSK_GRASS_GRASS_H

#include "common/draw.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct OskGrassConfig {
    const OskGpuApi *gpu;         /* NULL disables grass */
    u32 enabled;                  /* default 1 */
    f32 radius;                   /* grass radius (units); default 1280; 0 = OSKG recommended (2048) */
    f32 fade_band;                /* alpha fade over the last N units of the radius; default 256 (narrow: alpha-tested
                                   * fill costs ~15x opaque on hardware, distance thinning is done by density LOD) */
    f32 far_density;              /* density LOD: fraction of blades kept in far chunks (hashed per blade); 0.35 */
    f32 density_lod_distance;     /* chunks whose nearest point is beyond this draw only those blades; 384 */
    f32 density_scale;            /* times the plants of Skyrim (1) */
    u32 max_chunks;               /* resident chunks (<= 96); default 48 */
    u32 max_instances_per_chunk;  /* default 768: the most Tamriel has in one is 679 */
    u32 max_verts_per_chunk;      /* default 32768 */
    u32 max_builds_per_frame;     /* default 1 */
    u32 max_tris_drawn;           /* per-frame cap, nearest chunks first (whole chunks); default 60000; 0 = none */
    u32 staging_bytes;            /* terrain read staging heap; default 256 KB */
    u32 build_slice_us;           /* T-SPIKE: a chunk build (placement expand rows, then vertex generation) runs at most
                                   * about this long per frame and resumes the next frame; the payload is identical
                                   * (HARDWARE: whole-chunk builds took up to 10.4 ms on the game thread);
                                   * default 1500; 0 = whole chunk in one frame (pre-T-SPIKE). A/B: host env
                                   * OSK_GRASS_SLICE_US, Vita ux0:data/opensk/grass_slice.txt (microseconds, 0 = off) */
} OskGrassConfig;

typedef struct OskGrassStats {
    u32 types, cells;             /* OSKG table of the open world */
    u32 chunks_resident, chunks_drawn, chunks_built, chunks_empty;
    u32 instances_drawn, tris_drawn, draws;
    u32 last_build_us, max_build_us; /* whole chunk build (T-SPIKE: summed over its frames when sliced) */
    u32 last_build_steps;         /* T-SPIKE: frames the last build took */
    u32 max_step_us, max_begin_us; /* T-SPIKE: longest single-frame step / longest expand+layout phase (summed) */
    u32 gpu_bytes;                /* synthetic mesh payloads resident */
    u32 skipped_water, skipped_budget;
    u32 chunks_over_budget;       /* visible chunks dropped this frame by max_tris_drawn */
    u32 chunks_far;               /* chunks drawn at far density this frame */
    u32 chunks_hidden;            /* chunks in view behind a wall, a rock or a hill: not drawn */
} OskGrassStats;

void osk_grass_default_config(OskGrassConfig *cfg);
OskResult osk_grass_init(const OskGrassConfig *cfg);
void osk_grass_shutdown(void);
/* How far it is seen and how far it stands as dense as near, from now on (the radius up to 4096). */
void osk_grass_set_reach(f32 radius, f32 full, u32 max_tris);
/* Is all of a box behind something? (osk_world_occ_neon_test_aabb; NULL = not asked) */
void osk_grass_set_occ_test(int (*hidden)(const f32 mn[3], const f32 mx[3]));
/* One frame: (re)opens the OSKG table when world_form changes (0 = interior: no grass, chunks freed, table kept), builds chunks that
 * entered the radius, releases far ones, appends draws to out. */
void osk_grass_frame(const OskFrameView *view, OskDrawList *out, u32 world_form);
void osk_grass_idle(void); /* T-RTIDLE: after osk_render_sync, once a frame (no-op without a render thread) */
const OskGrassStats *osk_grass_stats(void);

#ifdef __cplusplus
}
#endif
#endif
