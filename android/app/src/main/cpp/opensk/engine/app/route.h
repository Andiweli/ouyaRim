/* Benchmark route playback (owner: perf agent P0). Drives the integration app through scripted
 * camera/player routes and records one row per frame, then writes
 *   <out>bench_<route>_frames.csv     one row per recorded frame (bench/host/README.md CSV schema)
 *   <out>bench_<route>_summary.json   summary (bench/host/README.md JSON schema + route extras)
 * Route files: bench/routes/README.md. Results are labelled automatically:
 *   HOST (osk-sim), EMULATOR (Vita3K: marker file written by scripts/bench_slice.sh), PREDICTED (hwsim
 *   fork marker), HARDWARE (a Vita with taiHEN config present), UNVERIFIED (a Vita build that could not
 *   tell; never quote these as hardware numbers).
 *
 * Where routes come from:
 *   host: $OSK_ROUTE (file), output folder $OSK_ROUTE_OUT (default ./), $OSK_ROUTE_ONLY (one name).
 *   Vita: <data root>route.txt (ux0:data/opensk/route.txt); output into the data root. No file = off.
 * A route file may hold several routes; they run one after another (a playlist).
 *
 * Integration: call once per frame, after the input poll and BEFORE osk_prof_frame_begin /
 * osk_app_frame. `prev` is the frame returned by the previous osk_app_frame (NULL on the first call).
 * While a route runs, *in is replaced and *dt is set to the route's fixed step (if it has one).
 * Main thread only. No allocation while recording (rows are allocated when a route starts). */
#ifndef OSK_APP_ROUTE_H
#define OSK_APP_ROUTE_H

#include "app/app.h"
#include "gfx/gfx_governor.h"

typedef enum OskRouteState {
    OSK_ROUTE_OFF = 0,      /* no route file, or all routes finished earlier */
    OSK_ROUTE_RUNNING = 1,  /* a route owns the input this frame */
    OSK_ROUTE_FINISHED = 2  /* returned once, on the call after the last route completed */
} OskRouteState;

OskRouteState osk_route_tick(const OskAppFrame *prev, OskInput *in, f32 *dt);

/* T-SPIKE, HOST only (osk-sim): the mock submit's draw calls, triangles and frame-cost governor stats for the frame just
 * built (call after mock_submit_frame). Fills the draw_calls / triangles / gov_* columns the Vita build takes from gfx. */
void osk_route_set_host_submit(u32 draws, u32 tris, const OskGovStats *gov);
/* T-V3b / T-M2, HOST only: the mock submit's per-draw block builds, instanced draws and the items they drew for the
 * frame (blk_builds / inst_draws / inst_items columns; call after osk_route_set_host_submit). */
void osk_route_set_host_blocks(u32 blk_builds, u32 inst_draws, u32 inst_items);
/* T-VMEM, HOST only: GPU pool use of the osk-sim pool model (OSK_GPU_POOLS) -> the gpu_mem_used_kb column (0 = model off). */
void osk_route_set_host_gpu_kb(u32 kb);
/* T-LODHOLE: HOST mock submit draws with the cell-cut program twin and their triangles (lod_cut_gfx / lod_cut_tris). */
void osk_route_set_host_lod_ranges(u32 draws, u32 skipped);
void osk_route_set_host_lod_cut(u32 draws, u32 tris);
/* T-M3: the quality profile of the run (app/quality.h), before the first osk_route_tick: name and frame budget go into
 * every summary ("quality" block); routes with the default fixed step (1/30 s) step by frame_dt instead, so a route
 * covers the same seconds at the profile's frame rate (m1: 1/30 = unchanged). */
void osk_route_set_quality(const char *name, f32 budget_ms, f32 frame_dt);
/* Index of the recorded route frame the app is about to build (0 = the first recorded frame of the current route), or
 * -1 when no route is recording (approach / warm-up / off). Call after osk_route_tick. Used by the Vita build's
 * route_shots.txt screenshot bursts (flicker / pop-in checks along a fixed-step route). */
int osk_route_record_frame(void);

#endif
