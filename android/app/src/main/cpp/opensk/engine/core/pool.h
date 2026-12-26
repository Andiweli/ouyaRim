/* Fixed-size block pool over caller-provided memory. O(1) alloc/free. Not thread safe. */
#ifndef OSK_CORE_POOL_H
#define OSK_CORE_POOL_H

#include <osk/types.h>

typedef struct OskPool {
    u8 *base;        /* first block (aligned) */
    void *free_head; /* intrusive list of freed blocks */
    u32 block_size;  /* rounded to alignment */
    u32 capacity;
    u32 fresh; /* blocks below this index have been handed out at least once */
    u32 used;
    u32 peak;
} OskPool;

/* `align` is a power of two (0 means 8). Returns the number of blocks that fit. */
u32 osk_pool_init(OskPool *p, void *mem, size_t mem_size, u32 block_size, u32 align);
void *osk_pool_alloc(OskPool *p); /* NULL when exhausted */
void osk_pool_free(OskPool *p, void *block);
void osk_pool_reset(OskPool *p);
int osk_pool_owns(const OskPool *p, const void *ptr);

#endif
