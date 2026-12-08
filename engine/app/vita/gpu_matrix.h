/* GPU attribution matrix (E5): a self-running hardware experiment. If ux0:data/opensk/gpu_matrix.txt exists the app
 * skips the title, (after any route.txt routes) flies a pinned camera to a few fixed poses, waits for streaming to
 * settle, freezes the simulation (dt 0) and cycles renderer debug variants (gfx.h OSK_GFX_DBG_*), holding each until
 * it has enough GPU-timed frames, then writes ux0:data/opensk/gpu_matrix.csv (+ gpu_matrix_meta.json) and one log
 * line per row. File format, variants and the analysis script: docs/perf/E5_GPU_MATRIX.md. Vita only. */
#ifndef OSK_APP_GPU_MATRIX_H
#define OSK_APP_GPU_MATRIX_H

#include "app/app.h"

/* Reads gpu_matrix.txt; returns 1 when the mode is configured (the caller skips the title screen). */
int osk_gpu_matrix_init(void);
/* 1 while the matrix owns camera, time, input and renderer flags (between its first pre() and the end). */
int osk_gpu_matrix_running(void);
/* 1 once every pose/variant has been measured and gpu_matrix.csv / gpu_matrix_meta.json are written. */
int osk_gpu_matrix_done(void);
/* Before osk_app_frame, once routes are finished: pins pose/time/weather, clears input, sets *dt (0 while measuring:
 * frozen scene). Returns 1 when the matrix owns this frame. */
int osk_gpu_matrix_pre(const OskAppFrame *prev, OskInput *in, f32 *dt);
/* Between osk_gfx_begin_frame and osk_gfx_end_frame: one status line. */
void osk_gpu_matrix_overlay(void);
/* After osk_gfx_end_frame: collects that frame's GPU sample. */
void osk_gpu_matrix_post(void);

#endif
