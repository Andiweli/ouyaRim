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

#include <osk/landscape.h>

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
    /* E4 */
    u32 terrain_draws, terrain_tex_binds;  /* terrain quadrant draws and the texture binds they caused */
    u32 mat_blocks_unique;   /* live shared material blocks (128 B each) */
    u32 mat_block_refs;      /* submeshes referencing them (unique < refs = blocks deduplicated) */
    u32 sort_us, draw_us;    /* osk_gfx_submit split: key build + sort, draw loop (sceKernelGetProcessTimeWide,
                                1 us resolution; per-draw CPU cost = (sort_us + draw_us) / draw_calls on HARDWARE) */
} OskGfxExtraStats;
const OskGfxExtraStats *osk_gfx_extra_stats(void);

/* Sky: the renderer draws a built-in dome (OskFrameView sky/sun/cloud fields) at the start of OSK_PASS_SKY.
 * Cloud layers are added when both textures are set (e.g. the current WTHR cloud textures, resolved by the
 * asset layer); 0, 0 disables them. Handles must stay alive while set. */
void osk_gfx_set_sky_textures(OskGpuTexture cloud0, OskGpuTexture cloud1);

/* Water types (W2, contract v1.4 OSKQ): water materials (cell planes from engine/world and converted .btr water
 * shapes) take shallow/deep/reflection colours, fresnel, opacity, normal scroll and sun specular from this table
 * (osk_world_water_table()). Copied; cheap to call every frame (pointer compare). NULL = built-in defaults. */
void osk_gfx_set_water_types(const OskWaterHeader *table);

/* Full-screen black overlay (0 = off .. 1 = fully black), drawn at osk_gfx_end_frame over the scene and
 * under the debug text. Persistent until changed (door / loading transitions: pass OskAppFrame.fade). */
void osk_gfx_fade(f32 alpha);

/* Sampled GPU frame timing for benchmark routes on hardware (E4): every `period` frames (0 = off) the renderer
 * drains the previous frame before building the sample frame and waits for that frame after its scene ends, so
 * OskRenderStats.gpu_frame_ms (route CSV gpu_us) is set on sample frames only (-1 / 0 elsewhere) and measures
 * sceGxmEndScene -> fragment completion of that frame alone (a lower bound if GXM kicked vertex work mid-scene).
 * Only the sample frames are perturbed (CPU waits); other frames keep the normal pipelining. Also enabled at init
 * by ux0:data/opensk/gfx_gpu_timing (contents = period, empty = 30). OSK_GFX_F_GPU_SYNC_TIMING still times every
 * frame. */
void osk_gfx_set_gpu_timing(u32 period);
/* Filled screen-space rectangle (pixels, 960x544, colour 0xAABBGGRR, alpha blended), queued with the debug text and
 * drawn in call order with it at osk_gfx_end_frame (G1: HUD bars / compass / crosshair). Reuses the text program and the
 * font atlas' solid cell: no new program, no extra draw call. */
void osk_gfx_rect(int x, int y, int w, int h, u32 rgba);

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
