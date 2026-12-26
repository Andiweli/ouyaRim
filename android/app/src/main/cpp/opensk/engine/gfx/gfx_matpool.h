/* Content-addressed, refcounted pool of fixed-size GPU blocks (Agent E4): the E-ABI material uniform blocks
 * (OskShMaterial, 128 B). Identical blocks are stored once and shared by every submesh that needs them, so
 * draws of different meshes with the same material state bind the same uniform buffer, and the sort can group
 * by block (gfx_submit.c). Portable (host-tested: tests/gfx_test_matpool.c); the Vita renderer supplies GPU
 * memory pages through `page_alloc`.
 *
 * Lifetime: a block whose last reference is released stays findable (a re-streamed mesh gets it back) and is
 * recycled only after the GPU has finished the frame in which it was released (FIFO of zero-ref blocks, stamped
 * with the frame being built). Pages are never returned. Not thread-safe (gfx is main-thread only).
 */
#ifndef OSK_GFX_MATPOOL_H
#define OSK_GFX_MATPOOL_H

#include <osk/types.h>

#ifdef __cplusplus
extern "C" {
#endif

#define GFX_MATPOOL_NONE 0xFFFFFFFFu

typedef struct GfxMatSlot {
    u32 hash;
    u32 refs;
    u32 chain;        /* next slot in the hash bucket, GFX_MATPOOL_NONE = end */
    u32 zprev, znext; /* zero-ref FIFO links (valid while refs == 0 and in_hash) */
    u32 stamp;        /* frame being built when the last reference went away */
    u32 in_hash;
} GfxMatSlot;

typedef struct GfxMatPool {
    u32 block_size, page_blocks, max_pages, page_count;
    u8 **pages;
    u8 **cpu_pages;         /* optional cached-RAM copies of the pages (gfx_matpool_set_cpu_shadow), NULL = none */
    void *(*page_alloc)(void *user, u32 bytes);
    void *user;
    GfxMatSlot *slots;      /* max_pages * page_blocks */
    u32 *buckets;
    u32 bucket_mask;
    u32 fresh;              /* slots [0, fresh) have been handed out at least once */
    u32 zero_head, zero_tail;
    /* counters */
    u32 unique_live;        /* blocks with refs > 0 */
    u32 refs_live;          /* sum of refs (= submeshes using the pool) */
    u32 zero_cached;        /* zero-ref blocks still findable */
    u32 acquires, hits;     /* totals since init: acquire calls, calls satisfied by an existing block */
    u32 failures;
} GfxMatPool;

/* `buckets` must hold `bucket_count` (power of two) entries, `slots` max_pages * page_blocks entries,
 * `pages` max_pages pointers. block_size must be a multiple of 4. */
void gfx_matpool_init(GfxMatPool *p, u32 block_size, u32 page_blocks, u32 max_pages, u8 **pages, GfxMatSlot *slots,
                      u32 *buckets, u32 bucket_count, void *(*page_alloc)(void *user, u32 bytes), void *user);
/* Returns the slot holding a block equal to `data` (refcount + 1), creating it if needed; GFX_MATPOOL_NONE when the
 * pool is full and no zero-ref block is reusable yet (frame `completed` < its stamp). */
u32 gfx_matpool_acquire(GfxMatPool *p, const void *data, u32 frame, u32 completed);
void gfx_matpool_release(GfxMatPool *p, u32 slot, u32 frame);
void *gfx_matpool_ptr(const GfxMatPool *p, u32 slot);
/* Keeps a cached-RAM copy of every page (`cpu_pages`: max_pages pointers, malloc'd as pages are added) so acquire compares
 * and CPU readers never read the GPU pages (uncached CDRAM on the Vita: ~1 bus round trip per 4 B read). Call before the
 * first acquire. A page whose copy cannot be allocated falls back to reading the GPU page. */
void gfx_matpool_set_cpu_shadow(GfxMatPool *p, u8 **cpu_pages);
/* Cached copy of a block (the GPU block when there is no shadow); never write through it. */
const void *gfx_matpool_cpu_ptr(const GfxMatPool *p, u32 slot);
/* Frees the cached copies (the GPU pages belong to the page allocator). */
void gfx_matpool_free_cpu_shadow(GfxMatPool *p);
/* Slot of a pointer returned by gfx_matpool_ptr, GFX_MATPOOL_NONE when it is not a pool block. */
u32 gfx_matpool_slot_of(const GfxMatPool *p, const void *ptr);
u32 gfx_matpool_hash(const void *data, u32 bytes);

#ifdef __cplusplus
}
#endif

#endif
