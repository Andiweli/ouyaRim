/* T-VMEM: osk-sim model of the Vita renderer's GPU pools (engine/gfx/vita/gfx_gxm.c), HOST only.
 *
 * The mock GPU (main_host.c) mallocs every payload. With OSK_GPU_POOLS="cdram_mb main_mb [cdram2_mb]" each mesh /
 * texture / terrain allocation is also placed in simulated pools with the renderer's own allocator (GfxRange, best fit,
 * 128-byte payload alignment) and order: CDRAM -> CDRAM2 -> main. An allocation that fits no pool fails exactly as on
 * the Vita (the residency manager counts a gpu_alloc_failure and retries). Frees are deferred by GFX_FRAMES_IN_FLIGHT - 1
 * frames like the renderer's fence-tagged frees; cancelled reads free at once.
 *
 * Fixed allocations mirror the HARDWARE init log of 334f6c3 (gfx-held CDRAM 6198 KB = 3 display buffers + 78 KB of
 * built-ins; main 8312 KB = rings 5248 + depth 2040 + frame ring 768 + patcher 256), plus the UI images
 * (OSK_GPU_POOLS_UI_KB, default 1536 = hud.osk's two images; placed in main, OSK_GPU_POOLS_UI_CDRAM=1 = the pre-T-VMEM
 * CDRAM placement) and the material block pages (OSK_GPU_POOLS_MATPAGES_KB, default 136, HARDWARE audit).
 * W2 synthetic meshes (grass / water / tree LOD) come through the mesh API and are placed like payloads.
 *
 * Residency budgets: when OSK_BUDGETS is unset, osk-sim derives them from these pools with gfx_budgets_from_pools,
 * the formula main_vita uses (80 + 32 MB -> 31 / 52 / 5 MB). CDRAM2 is headroom and not counted, as on the Vita
 * (OSK_GPU_POOLS_CDRAM2_BUDGET=1 counts it, like ux0:data/opensk/gfx_cdram2_budget). */
#ifndef OSK_HOST_GPU_POOLS_H
#define OSK_HOST_GPU_POOLS_H

#include <osk/types.h>

enum { HGP_MESH = 0, HGP_TEX = 1, HGP_TERRAIN = 2, HGP_KINDS = 3 };

/* Reads OSK_GPU_POOLS; returns 1 when the model is on. */
int hgp_init(void);
int hgp_enabled(void);
/* 0 = placed (*id receives the block id), -1 = no pool can hold it. */
int hgp_alloc(u32 size, int kind, u32 *id);
/* deferred = 1: freed GFX_FRAMES_IN_FLIGHT - 1 frames later (GPU fence); 0: at once. */
void hgp_free(u32 id, int deferred);
/* Once per simulated frame (retires deferred frees, samples peaks). */
void hgp_frame(void);
/* Budgets the Vita would derive from these pools (MB). */
void hgp_budgets(u32 *mesh_mb, u32 *texture_mb, u32 *terrain_mb);
u32 hgp_used_kb(void);
/* Prints the "T-VMEM pools:" summary lines (peaks per pool and category, failures, fragmentation). */
void hgp_report(void);

#endif
