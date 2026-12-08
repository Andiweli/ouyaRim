/* engine/gfx public API (owner: Agent A). Vita only; main-thread only.
 *
 * Frame protocol (one display scene per frame, no sceGxmFinish in the loop):
 *   osk_gfx_begin_frame();                      // retires finished frames, begins the display scene
 *   osk_gfx_submit(&view, &list);               // sorts + draws (may be called more than once)
 *   osk_gfx_debug_text(8, 8, 0xffffffff, ...);  // queued; drawn on top in end_frame
 *   osk_gfx_end_frame();                        // ends the scene, queues the flip
 *
 * Clip space convention (decision D-007): D3D-style clip coordinates, z_clip in [0, w] (NDC z in
 * [0, 1], 0 = near), y up, x right. The app's camera must be built with depth_zero_to_one = 1. The
 * viewport maps NDC z 1:1 to depth (scale 1, offset 0; depth cleared to 1.0, test LESS_EQUAL) and
 * flips y for window space. Front faces are counter-clockwise in NDC (converted meshes and terrain
 * wind CCW around outward normals); the y flip is accounted for in the cull mode (verified in
 * Vita3K: back faces of cubes and the underside of single-sided terrain are culled). Matrices are
 * row-major acting on column vectors (see common/draw.h). Agent E's shader programs additionally
 * use camera-relative world space: gfx uploads view_proj * translate(cam_pos) per frame and
 * world - cam_pos per draw, so OskFrameView.cam_pos must be the eye position used for view.
 */
#ifndef OSK_GFX_H
#define OSK_GFX_H

#include "common/draw.h"

#ifdef __cplusplus
extern "C" {
#endif

enum {
    OSK_GFX_F_GPU_SYNC_TIMING = 1u << 0, /* wait for each frame's GPU completion to measure gpu_frame_ms
                                            (serialises CPU/GPU: benchmarks/diagnostics only) */
    OSK_GFX_F_NO_CLEAR = 1u << 1,        /* skip the colour clear (sky covers the screen) */
    OSK_GFX_F_FRONT_CW = 1u << 2,        /* front faces are clockwise in NDC (default: counter-clockwise) */
    OSK_GFX_F_BRINGUP_SHADERS = 1u << 3, /* ignore Agent E's material programs; draw everything with the
                                            bring-up shaders (debug / A-B comparisons) */
    OSK_GFX_F_WORLD_ORDER = 1u << 4      /* use the producer's sort keys verbatim (default: opaque, terrain and
                                            alpha-test passes are re-keyed by program/texture/mesh, see submit) */
};

typedef struct OskGfxConfig {
    u32 cdram_bytes;       /* CDRAM pool for display buffers + static meshes/textures (0 = default 64 MB) */
    u32 main_gpu_bytes;    /* uncached main-memory GPU pool: overflow + depth + rings (0 = default 32 MB) */
    u32 frame_ring_bytes;  /* per-frame dynamic data, per frame in flight (0 = default 256 KB) */
    u32 vblank_interval;   /* display callback waits this many vblanks per flip: 1 = 60 Hz cap, 2 = 30 Hz,
                              0 = no wait (benchmarks; may tear on real HW) */
    u32 flags;             /* OSK_GFX_F_* */
    u32 clear_rgba;        /* clear colour, 0xAABBGGRR */
    void (*log_fn)(const char *msg); /* optional sink for gfx log lines (default: sceClibPrintf) */
} OskGfxConfig;

OskResult osk_gfx_init(const OskGfxConfig *cfg);
void osk_gfx_shutdown(void);

/* Function table for the asset layer (engine/asset); see common/gpu_api.h. */
const OskGpuApi *osk_gfx_gpu_api(void);

void osk_gfx_begin_frame(void);
void osk_gfx_submit(const OskFrameView *view, OskDrawList *list);
void osk_gfx_debug_text(int x, int y, u32 rgba, const char *fmt, ...) __attribute__((format(printf, 4, 5)));
void osk_gfx_end_frame(void);

/* Stats of the last completed osk_gfx_end_frame(). */
const OskRenderStats *osk_gfx_stats(void);
/* Renderer counters OskRenderStats has no field for (last completed frame). */
typedef struct OskGfxExtraStats {
    u32 skipped_submeshes;   /* submeshes disabled at mesh creation (refraction/emitter/editor heuristic, total live+dead) */
    u32 sky_draws, skinned_draws, translucent_draws;
    u32 point_lights;        /* point lights bound this frame (0 = no-point-light program variants) */
    u32 ub_binds;            /* material uniform-buffer rebinds */
} OskGfxExtraStats;
const OskGfxExtraStats *osk_gfx_extra_stats(void);

/* Sky: the renderer draws a built-in dome (OskFrameView sky/sun/cloud fields) at the start of OSK_PASS_SKY.
 * Cloud layers are added when both textures are set (e.g. the current WTHR cloud textures, resolved by the
 * asset layer); 0, 0 disables them. Handles must stay alive while set. */
void osk_gfx_set_sky_textures(OskGpuTexture cloud0, OskGpuTexture cloud1);

/* Full-screen black overlay (0 = off .. 1 = fully black), drawn at osk_gfx_end_frame over the scene and
 * under the debug text. Persistent until changed (door / loading transitions: pass OskAppFrame.fade). */
void osk_gfx_fade(f32 alpha);

/* ---- Diagnostics / tooling (bench + loading screens) ---- */
/* Frame counter of the frame being built (starts at 1) and last frame the GPU has finished. */
u32 osk_gfx_frame_index(void);
u32 osk_gfx_completed_frame(void);
/* Blocks until the GPU has finished frame `frame` (never call in the shipping frame loop). */
void osk_gfx_wait_frame(u32 frame);
/* Number of mesh/texture objects alive and pending deferred frees. */
void osk_gfx_resource_counts(u32 *meshes, u32 *textures, u32 *pending_frees);

#ifdef __cplusplus
}
#endif

#endif
