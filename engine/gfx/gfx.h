/* engine/gfx public API (owner: Agent A). Vita only; main-thread only.
 *
 * Frame protocol (one display scene per frame, no sceGxmFinish in the loop):
 *   osk_gfx_begin_frame();                      // retires finished frames, begins the display scene
 *   osk_gfx_submit(&view, &list);               // sorts + draws (may be called more than once)
 *   osk_gfx_debug_text(8, 8, 0xffffffff, ...);  // queued; drawn on top in end_frame
 *   osk_gfx_end_frame();                        // ends the scene, queues the flip
 *
 * Clip space convention: projection matrices produce GL-style clip coordinates (NDC z in [-1, 1],
 * y up); the viewport maps z to [0, 1] and flips y. Matrices are row-major acting on column vectors
 * (see common/draw.h).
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
    OSK_GFX_F_FRONT_CW = 1u << 2         /* front faces are clockwise in NDC (default: counter-clockwise) */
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
