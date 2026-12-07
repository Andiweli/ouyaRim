/* Bench/diagnostic hooks into the GXM renderer (bench/gxm only; not part of the engine API). */
#ifndef OSK_GFX_BENCH_H
#define OSK_GFX_BENCH_H

#include "gfx/gfx.h"

#ifdef __cplusplus
extern "C" {
#endif

void gfx_bench_set_flags(u32 flags);
u32 gfx_bench_flags(void);
/* GPU-visible memory owned by the bench (never freed). */
void *gfx_bench_gpu_alloc(u32 size, u32 align);
/* layout: 1..4 = OskVertexFormat, 8 = f32 test format (pos3 nrm3 uv2 col4u8, 36 B). */
/* dequant = {scale xyz, bias xyz} for quantised positions, NULL for float positions. */
OskGpuMesh gfx_bench_mesh(const void *vb, const u16 *ib, u32 index_count, int layout, const char *vs, const char *fs,
                          OskGpuTexture diffuse, const float *dequant);
/* Renders `count` small off-screen scenes (256x256 colour target, clear + 1 triangle each). Must be called
 * OUTSIDE begin_frame/end_frame (before begin_frame). */
void gfx_bench_offscreen_scenes(int count);
/* Waits for the GPU and writes the last presented frame as a 32-bit BMP. */
int gfx_bench_screenshot(const char *path);

#ifdef __cplusplus
}
#endif

#endif
