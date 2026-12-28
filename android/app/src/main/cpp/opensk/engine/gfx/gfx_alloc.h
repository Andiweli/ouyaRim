/* Portable allocator building blocks used by the GXM renderer (host-testable, no SceGxm).
 *
 *  - GfxRange   : best-fit offset allocator over [0, size) with EXTERNAL metadata (node table in
 *                 cached CPU memory), so GPU memory (CDRAM / uncached LPDDR) is never touched by the
 *                 allocator itself. Address-ordered coalescing on free.
 *  - GfxDefer   : FIFO of frees tagged with the frame that last could reference the block; entries are
 *                 released once the GPU's completed-frame counter reaches that frame.
 *  - GfxHandles : index:20 | generation:12 handles (never 0) for meshes/textures.
 */
#ifndef OSK_GFX_ALLOC_H
#define OSK_GFX_ALLOC_H

#include <osk/types.h>

#ifdef __cplusplus
extern "C" {
#endif

#define GFX_NONE 0xFFFFFFFFu

typedef struct GfxRangeNode {
    u32 offset, size;
    u32 prev, next;           /* address order (GFX_NONE terminated) */
    u32 free_prev, free_next; /* free list (unused nodes are chained through free_next) */
    u32 used;
} GfxRangeNode;

typedef struct GfxRange {
    GfxRangeNode *nodes;
    u32 node_cap;
    u32 spare;          /* head of unused node records */
    u32 free_heads[32]; /* segregated free lists by floor(log2(size)) */
    u32 free_mask;      /* bit b set iff free_heads[b] != GFX_NONE */
    u32 size;
    u32 used_bytes;
    u32 peak_bytes;
    u32 alloc_count;
} GfxRange;

/* `nodes` must hold node_cap entries (>= 2) and outlive the allocator. */
void gfx_range_init(GfxRange *r, u32 size, GfxRangeNode *nodes, u32 node_cap);
/* Returns the node id (pass to gfx_range_free) or GFX_NONE; *offset receives the aligned offset.
 * `align` must be a power of two. */
u32 gfx_range_alloc(GfxRange *r, u32 size, u32 align, u32 *offset);
void gfx_range_free(GfxRange *r, u32 node);
/* Gives back what a block has beyond its first `size` bytes. */
void gfx_range_trim(GfxRange *r, u32 node, u32 size);
u32 gfx_range_largest_free(const GfxRange *r);
/* Debug consistency check: returns 0 when OK. */
int gfx_range_validate(const GfxRange *r);

typedef struct GfxDeferEntry {
    u32 frame;  /* last frame that may reference the block */
    u32 pool;   /* owner-defined pool id */
    u32 node;   /* GfxRange node id */
} GfxDeferEntry;

typedef struct GfxDefer {
    GfxDeferEntry *e;
    u32 cap, head, count;
} GfxDefer;

void gfx_defer_init(GfxDefer *d, GfxDeferEntry *storage, u32 cap);
/* Returns 0 on success, -1 when full (caller must wait for the GPU and retire). Frames must be
 * pushed in non-decreasing order. */
int gfx_defer_push(GfxDefer *d, u32 frame, u32 pool, u32 node);
/* Pops the oldest entry whose frame <= completed_frame; returns 0 when nothing is releasable. */
int gfx_defer_pop(GfxDefer *d, u32 completed_frame, GfxDeferEntry *out);

typedef struct GfxHandles {
    u16 *gen;
    u32 *free_list;
    u32 cap, free_count, live;
} GfxHandles;

void gfx_handles_init(GfxHandles *h, u16 *gen, u32 *free_list, u32 cap);
u32 gfx_handles_alloc(GfxHandles *h);              /* 0 when full */
int gfx_handles_index(const GfxHandles *h, u32 handle); /* -1 when stale/invalid */
void gfx_handles_free(GfxHandles *h, u32 handle);

/* Residency budgets from the GPU pools (E5; shared by the Vita renderer and the osk-sim pool model, T-VMEM).
 * pools_kb: every GPU pool (CDRAM + secondary CDRAM + main); held_kb: what gfx holds before streaming starts (display
 * buffers, rings, depth, frame ring, patcher, built-ins); matpages_left_kb: material block pages not allocated yet.
 * Reserve = matpages_left + GFX_BUDGET_SYNTH_KB (W2 synthetic meshes, outside the residency budgets) + pools/32
 * (fragmentation headroom) + the secondary-CDRAM shortfall (cdram2_kb = size of the uncounted secondary CDRAM pool; when
 * it is below GFX_BUDGET_CDRAM2_MIN_KB the difference is reserved too: HOST pool model, new data, 80 + 32 MB without
 * it: 31/52 MB budgets 17 GPU alloc failures, 30/49 and 29/47 none). Terrain gets GFX_BUDGET_TERRAIN_MB, the rest is
 * split 3:5 mesh : texture. */
#define GFX_BUDGET_SYNTH_KB (4u << 10)
#define GFX_BUDGET_CDRAM2_MIN_KB (4u << 10)
#define GFX_BUDGET_TERRAIN_MB 5u
typedef struct GfxBudgets {
    u32 mesh_mb, texture_mb, terrain_mb;
    u32 reserve_kb, headroom_kb, cdram2_short_kb, avail_kb;
} GfxBudgets;
void gfx_budgets_from_pools(u32 pools_kb, u32 held_kb, u32 matpages_left_kb, u32 cdram2_kb, GfxBudgets *out);

#ifdef __cplusplus
}
#endif

#endif
