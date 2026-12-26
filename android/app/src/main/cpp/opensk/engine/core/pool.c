#include "core/pool.h"
#include "core/log.h"

u32 osk_pool_init(OskPool *p, void *mem, size_t mem_size, u32 block_size, u32 align)
{
    if (!align)
        align = 8;
    if (align < sizeof(void *))
        align = sizeof(void *);
    if (block_size < sizeof(void *))
        block_size = sizeof(void *);
    block_size = OSK_ALIGN_UP(block_size, align);
    uintptr_t start = ((uintptr_t)mem + (align - 1)) & ~(uintptr_t)(align - 1);
    size_t lost = (size_t)(start - (uintptr_t)mem);
    p->base = (u8 *)start;
    p->block_size = block_size;
    p->capacity = (mem && mem_size > lost) ? (u32)((mem_size - lost) / block_size) : 0;
    osk_pool_reset(p);
    p->peak = 0;
    return p->capacity;
}

void *osk_pool_alloc(OskPool *p)
{
    void *block = p->free_head;
    if (block)
        p->free_head = *(void **)block;
    else if (p->fresh < p->capacity)
        block = p->base + (size_t)p->fresh++ * p->block_size;
    else
        return NULL;
    if (++p->used > p->peak)
        p->peak = p->used;
    return block;
}

int osk_pool_owns(const OskPool *p, const void *ptr)
{
    const u8 *b = ptr;
    if (b < p->base || b >= p->base + (size_t)p->capacity * p->block_size)
        return 0;
    return (size_t)(b - p->base) % p->block_size == 0;
}

void osk_pool_free(OskPool *p, void *block)
{
    if (!block)
        return;
    OSK_ASSERT(osk_pool_owns(p, block) && p->used);
    *(void **)block = p->free_head;
    p->free_head = block;
    p->used--;
}

void osk_pool_reset(OskPool *p)
{
    p->free_head = NULL;
    p->fresh = 0;
    p->used = 0;
}
