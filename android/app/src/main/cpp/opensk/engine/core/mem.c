#include "core/mem.h"
#include "core/log.h"

#include <stdatomic.h>

static struct {
    atomic_size_t used;
    atomic_size_t peak;
    atomic_size_t budget;
    atomic_int warned;
} g_tags[OSK_MEM_COUNT];

static const char *const k_names[OSK_MEM_COUNT] = {
    "core", "render", "geometry", "texture", "anim", "audio",
    "world", "actors", "physics", "script", "stream", "temp"
};

static void raise_peak(OskMemTag tag, size_t value)
{
    size_t peak = atomic_load_explicit(&g_tags[tag].peak, memory_order_relaxed);
    while (value > peak &&
           !atomic_compare_exchange_weak_explicit(&g_tags[tag].peak, &peak, value,
                                                  memory_order_relaxed, memory_order_relaxed)) {
    }
}

void osk_mem_set_budget(OskMemTag tag, size_t bytes)
{
    OSK_ASSERT((unsigned)tag < OSK_MEM_COUNT);
    atomic_store(&g_tags[tag].budget, bytes);
    atomic_store(&g_tags[tag].warned, 0);
}

OskResult osk_mem_track(OskMemTag tag, ptrdiff_t delta)
{
    OSK_ASSERT((unsigned)tag < OSK_MEM_COUNT);
    size_t prev = atomic_fetch_add(&g_tags[tag].used, (size_t)delta);
    size_t now = prev + (size_t)delta;
    OSK_ASSERT(delta >= 0 || prev >= (size_t)-delta); /* freed more than allocated */
    raise_peak(tag, now);
    size_t budget = atomic_load(&g_tags[tag].budget);
    if (budget && delta > 0 && now > budget) {
        if (!atomic_exchange(&g_tags[tag].warned, 1))
            OSK_LOGW("mem: tag %s over budget: %lu > %lu bytes", k_names[tag],
                     (unsigned long)now, (unsigned long)budget);
        return OSK_ERR_NOMEM;
    }
    return OSK_OK;
}

OskResult osk_mem_try_reserve(OskMemTag tag, size_t bytes)
{
    OSK_ASSERT((unsigned)tag < OSK_MEM_COUNT);
    size_t budget = atomic_load(&g_tags[tag].budget);
    size_t used = atomic_load(&g_tags[tag].used);
    do {
        if (budget && (used > budget || bytes > budget - used))
            return OSK_ERR_NOMEM;
    } while (!atomic_compare_exchange_weak(&g_tags[tag].used, &used, used + bytes));
    raise_peak(tag, used + bytes);
    return OSK_OK;
}

size_t osk_mem_used(OskMemTag tag) { return atomic_load(&g_tags[tag].used); }
size_t osk_mem_peak(OskMemTag tag) { return atomic_load(&g_tags[tag].peak); }
size_t osk_mem_budget(OskMemTag tag) { return atomic_load(&g_tags[tag].budget); }

size_t osk_mem_total_used(void)
{
    size_t total = 0;
    for (int i = 0; i < OSK_MEM_COUNT; i++)
        total += osk_mem_used((OskMemTag)i);
    return total;
}

const char *osk_mem_tag_name(OskMemTag tag)
{
    return (unsigned)tag < OSK_MEM_COUNT ? k_names[tag] : "?";
}

void osk_mem_report(void)
{
    OSK_LOGI("mem: %-9s %10s %10s %10s (KiB)", "tag", "used", "peak", "budget");
    for (int i = 0; i < OSK_MEM_COUNT; i++) {
        OskMemTag t = (OskMemTag)i;
        if (!osk_mem_peak(t) && !osk_mem_budget(t))
            continue;
        OSK_LOGI("mem: %-9s %10lu %10lu %10lu", k_names[i],
                 (unsigned long)(osk_mem_used(t) / 1024), (unsigned long)(osk_mem_peak(t) / 1024),
                 (unsigned long)(osk_mem_budget(t) / 1024));
    }
    OSK_LOGI("mem: total used %lu KiB", (unsigned long)(osk_mem_total_used() / 1024));
}

void osk_mem_reset(void)
{
    for (int i = 0; i < OSK_MEM_COUNT; i++) {
        atomic_store(&g_tags[i].used, 0);
        atomic_store(&g_tags[i].peak, 0);
        atomic_store(&g_tags[i].budget, 0);
        atomic_store(&g_tags[i].warned, 0);
    }
}
