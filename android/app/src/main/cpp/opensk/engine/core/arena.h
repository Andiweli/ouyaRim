/* Linear allocator over caller-provided memory. Not thread safe. Never frees individually. */
#ifndef OSK_CORE_ARENA_H
#define OSK_CORE_ARENA_H

#include <osk/types.h>

typedef struct OskArena {
    u8 *base;
    size_t size;
    size_t used;
    size_t peak;
} OskArena;

static inline void osk_arena_init(OskArena *a, void *mem, size_t size)
{
    a->base = (u8 *)mem;
    a->size = mem ? size : 0;
    a->used = 0;
    a->peak = 0;
}

/* `align` is a power of two (0 means 8). Returns NULL when the arena is full. */
static inline void *osk_arena_alloc(OskArena *a, size_t size, size_t align)
{
    if (!align)
        align = 8;
    uintptr_t cur = (uintptr_t)a->base + a->used;
    size_t pad = (size_t)(((cur + (align - 1)) & ~(uintptr_t)(align - 1)) - cur);
    size_t avail = a->size - a->used;
    if (pad > avail || size > avail - pad)
        return NULL;
    void *p = a->base + a->used + pad;
    a->used += pad + size;
    if (a->used > a->peak)
        a->peak = a->used;
    return p;
}

static inline size_t osk_arena_mark(const OskArena *a) { return a->used; }

static inline void osk_arena_rewind(OskArena *a, size_t mark)
{
    if (mark < a->used)
        a->used = mark;
}

static inline void osk_arena_reset(OskArena *a) { a->used = 0; }

#endif
