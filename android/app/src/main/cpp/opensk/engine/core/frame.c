#include "core/frame.h"

#include <stdatomic.h>

void (*g_osk_render_sync)(void);
int (*g_osk_render_busy)(void);

static struct {
    u8 *base[2];
    size_t size;
    atomic_size_t used;
    atomic_uint failures;
    size_t peak;
    u32 cur;
} g_frame;

void osk_frame_init(void *mem, size_t size)
{
    g_frame.size = mem ? (size / 2) & ~(size_t)15 : 0;
    g_frame.base[0] = (u8 *)mem;
    g_frame.base[1] = (u8 *)mem + g_frame.size;
    g_frame.cur = 0;
    g_frame.peak = 0;
    atomic_store(&g_frame.used, 0);
    atomic_store(&g_frame.failures, 0);
}

void osk_frame_shutdown(void)
{
    osk_frame_init(NULL, 0);
}

void *osk_frame_alloc(size_t size, size_t align)
{
    if (!align)
        align = 16;
    uintptr_t base = (uintptr_t)g_frame.base[g_frame.cur];
    size_t used = atomic_load_explicit(&g_frame.used, memory_order_relaxed);
    for (;;) {
        size_t start = (size_t)(((base + used + (align - 1)) & ~(uintptr_t)(align - 1)) - base);
        if (start > g_frame.size || size > g_frame.size - start) {
            atomic_fetch_add(&g_frame.failures, 1);
            return NULL;
        }
        if (atomic_compare_exchange_weak_explicit(&g_frame.used, &used, start + size,
                                                  memory_order_relaxed, memory_order_relaxed))
            return (void *)(base + start);
    }
}

void osk_frame_next(void)
{
    size_t used = atomic_load(&g_frame.used);
    if (used > g_frame.peak)
        g_frame.peak = used;
    g_frame.cur ^= 1u;
    atomic_store(&g_frame.used, 0);
}

size_t osk_frame_capacity(void) { return g_frame.size; }
size_t osk_frame_used(void) { return atomic_load(&g_frame.used); }

size_t osk_frame_peak(void)
{
    size_t used = atomic_load(&g_frame.used);
    return used > g_frame.peak ? used : g_frame.peak;
}

u32 osk_frame_failures(void) { return atomic_load(&g_frame.failures); }
