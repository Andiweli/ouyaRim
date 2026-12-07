/* Implementation of core/jobs.h. Bounded MPMC queue after D. Vyukov. */
#include "core/jobs.h"
#include "core/log.h"
#include "platform/thread.h"

#define MASK (OSK_JOBS_QUEUE_SIZE - 1u)
#define CACHE_LINE 64

typedef struct Cell {
    atomic_uint seq;
    OskJobFn fn;
    void *arg;
    OskJobCounter *counter;
} Cell;

static struct {
    _Alignas(CACHE_LINE) atomic_uint enqueue_pos;
    _Alignas(CACHE_LINE) atomic_uint dequeue_pos;
    _Alignas(CACHE_LINE) Cell cells[OSK_JOBS_QUEUE_SIZE];
    OskSemaphore wake;
    OskThread *workers[OSK_JOBS_MAX_WORKERS];
    u32 worker_count;
    atomic_int quit;
    atomic_int running;
    atomic_uint overflow;
} g_jobs;

static int queue_push(OskJobFn fn, void *arg, OskJobCounter *counter)
{
    u32 pos = atomic_load_explicit(&g_jobs.enqueue_pos, memory_order_relaxed);
    Cell *cell;
    for (;;) {
        cell = &g_jobs.cells[pos & MASK];
        u32 seq = atomic_load_explicit(&cell->seq, memory_order_acquire);
        s32 diff = (s32)(seq - pos);
        if (diff == 0) {
            if (atomic_compare_exchange_weak_explicit(&g_jobs.enqueue_pos, &pos, pos + 1,
                                                      memory_order_relaxed, memory_order_relaxed))
                break;
        } else if (diff < 0) {
            return 0; /* full */
        } else {
            pos = atomic_load_explicit(&g_jobs.enqueue_pos, memory_order_relaxed);
        }
    }
    cell->fn = fn;
    cell->arg = arg;
    cell->counter = counter;
    atomic_store_explicit(&cell->seq, pos + 1, memory_order_release);
    return 1;
}

static void finish(OskJobFn fn, void *arg, OskJobCounter *counter)
{
    fn(arg);
    if (counter)
        atomic_fetch_sub_explicit(&counter->pending, 1, memory_order_release);
}

static int run_one(void)
{
    u32 pos = atomic_load_explicit(&g_jobs.dequeue_pos, memory_order_relaxed);
    Cell *cell;
    for (;;) {
        cell = &g_jobs.cells[pos & MASK];
        u32 seq = atomic_load_explicit(&cell->seq, memory_order_acquire);
        s32 diff = (s32)(seq - (pos + 1));
        if (diff == 0) {
            if (atomic_compare_exchange_weak_explicit(&g_jobs.dequeue_pos, &pos, pos + 1,
                                                      memory_order_relaxed, memory_order_relaxed))
                break;
        } else if (diff < 0) {
            return 0; /* empty (or the producer has not published yet) */
        } else {
            pos = atomic_load_explicit(&g_jobs.dequeue_pos, memory_order_relaxed);
        }
    }
    OskJobFn fn = cell->fn;
    void *arg = cell->arg;
    OskJobCounter *counter = cell->counter;
    atomic_store_explicit(&cell->seq, pos + OSK_JOBS_QUEUE_SIZE, memory_order_release);
    finish(fn, arg, counter);
    return 1;
}

static int worker_main(void *arg)
{
    (void)arg;
    for (;;) {
        osk_sem_wait(&g_jobs.wake);
        /* Drain: a wake-up may arrive before an earlier slot is published. */
        while (run_one()) {
        }
        if (atomic_load_explicit(&g_jobs.quit, memory_order_acquire))
            return 0;
    }
}

OskResult osk_jobs_init(u32 workers)
{
    if (atomic_load(&g_jobs.running))
        return OSK_ERR_BUSY;
    if (workers > OSK_JOBS_MAX_WORKERS)
        workers = OSK_JOBS_MAX_WORKERS;
    for (u32 i = 0; i < OSK_JOBS_QUEUE_SIZE; i++)
        atomic_store(&g_jobs.cells[i].seq, i);
    atomic_store(&g_jobs.enqueue_pos, 0);
    atomic_store(&g_jobs.dequeue_pos, 0);
    atomic_store(&g_jobs.quit, 0);
    atomic_store(&g_jobs.overflow, 0);
    osk_sem_init(&g_jobs.wake, 0);
    atomic_store(&g_jobs.running, 1);
    g_jobs.worker_count = 0;
    for (u32 i = 0; i < workers; i++) {
        char name[] = "osk_job0";
        name[7] = (char)('0' + i);
        OskThread *t = osk_thread_create(name, worker_main, NULL, OSK_PRIO_NORMAL,
                                         (i & 1u) ? OSK_CORE_2 : OSK_CORE_1, 0);
        if (!t) {
            osk_jobs_shutdown();
            return OSK_ERR_GENERIC;
        }
        g_jobs.workers[g_jobs.worker_count++] = t;
    }
    return OSK_OK;
}

void osk_jobs_shutdown(void)
{
    if (!atomic_load(&g_jobs.running))
        return;
    while (run_one()) {
    }
    atomic_store_explicit(&g_jobs.quit, 1, memory_order_release);
    if (g_jobs.worker_count)
        osk_sem_signal(&g_jobs.wake, g_jobs.worker_count);
    for (u32 i = 0; i < g_jobs.worker_count; i++)
        osk_thread_join(g_jobs.workers[i]);
    while (run_one()) {
    }
    g_jobs.worker_count = 0;
    atomic_store(&g_jobs.running, 0);
    osk_sem_destroy(&g_jobs.wake);
}

void osk_jobs_submit(OskJobFn fn, void *arg, OskJobCounter *counter)
{
    if (counter)
        atomic_fetch_add_explicit(&counter->pending, 1, memory_order_relaxed);
    if (!atomic_load_explicit(&g_jobs.running, memory_order_acquire)) {
        finish(fn, arg, counter);
        return;
    }
    if (!queue_push(fn, arg, counter)) {
        atomic_fetch_add_explicit(&g_jobs.overflow, 1, memory_order_relaxed);
        finish(fn, arg, counter);
        return;
    }
    if (g_jobs.worker_count)
        osk_sem_signal(&g_jobs.wake, 1);
}

void osk_jobs_wait(OskJobCounter *counter)
{
    u32 idle = 0;
    while (atomic_load_explicit(&counter->pending, memory_order_acquire) > 0) {
        if (atomic_load_explicit(&g_jobs.running, memory_order_relaxed) && run_one()) {
            idle = 0;
            continue;
        }
        /* Remaining jobs are executing elsewhere: spin briefly, then sleep. */
        if (++idle > 64)
            osk_thread_sleep_us(50);
    }
}

u32 osk_jobs_worker_count(void) { return g_jobs.worker_count; }
u32 osk_jobs_overflow_count(void) { return atomic_load(&g_jobs.overflow); }
