/* General-purpose TLSF (two-level segregated fit) heap inside one caller-provided block.
 * O(1) alloc and free, immediate coalescing, 16-byte minimum alignment, 16 bytes of header per
 * allocation. The control structure lives at the start of the block (about 2 KiB on Vita).
 * Not thread safe. For load/streaming-time allocations, not for the frame loop. */
#ifndef OSK_CORE_HEAP_H
#define OSK_CORE_HEAP_H

#include <osk/types.h>

typedef struct OskHeap OskHeap;

typedef struct OskHeapStats {
    size_t capacity;     /* allocatable bytes when empty */
    size_t used;         /* bytes taken, headers included */
    size_t peak_used;
    size_t free;         /* sum of free block payloads */
    size_t largest_free; /* largest single free payload */
    u32 alloc_count;
    u32 free_blocks;
    u32 failed_allocs;
    f32 fragmentation;   /* 1 - largest_free / free; 0 = one contiguous free block */
} OskHeapStats;

/* Returns NULL if `size` is too small. */
OskHeap *osk_heap_create(void *mem, size_t size);
/* `align` is a power of two (0 means 16). Returns NULL if no block fits. */
void *osk_heap_alloc(OskHeap *h, size_t size, size_t align);
void osk_heap_free(OskHeap *h, void *ptr);
/* Usable size of an allocation (>= requested). */
size_t osk_heap_block_size(const void *ptr);
void osk_heap_stats(const OskHeap *h, OskHeapStats *out);
/* Walks every block and verifies invariants. Returns 1 if consistent (tests/debug). */
int osk_heap_check(const OskHeap *h);

#endif
