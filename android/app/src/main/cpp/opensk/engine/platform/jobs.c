/* Implementation of core/jobs.h. Bounded MPMC queue after D. Vyukov. */
#include "core/jobs.h"
#include "core/log.h"
#include "platform/thread.h"
#include "core/profile.h"

#include <string.h>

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

u32 g_osk_jobs_cores;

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
                                         g_osk_jobs_cores ? g_osk_jobs_cores : (i & 1u) ? OSK_CORE_2 : OSK_CORE_1, 0);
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
    u64 t0 = 0;
    while (atomic_load_explicit(&counter->pending, memory_order_acquire) > 0) {
        if (atomic_load_explicit(&g_jobs.running, memory_order_relaxed) && run_one()) {
            idle = 0;
            continue;
        }
        /* Remaining jobs are executing elsewhere: spin, then sleep. T-CPU60: spin up to 2 ms of wall time first. On
         * the Vita any sceKernelDelayThread below ~100 us sleeps ~390 us (HARDWARE calibration run hw-20261208,
         * thr.delay_thread.*), so the old "64 spins, then 50 us" turned every short wait into a 0.4 ms one. */
        if (++idle > 64) {
            if (!t0)
                t0 = osk_time_us();
            else if (osk_time_us() - t0 > 2000u)
                osk_thread_sleep_us(50);
        }
    }
}

u32 osk_jobs_worker_count(void) { return g_jobs.worker_count; }
u32 osk_jobs_overflow_count(void) { return atomic_load(&g_jobs.overflow); }

/* ---- T-CPU60 parallel-for regions ------------------------------------------------------------------------------
 * state = generation (16) | closed (bit 15) | helpers inside (15). A helper job carries the generation it was queued for
 * and joins (active + 1) only while that generation is open; the caller closes the region once the chunks are gone and
 * waits for active == 0, so a helper never sees a stale fn / ctx. */
#define PAR_CLOSED 0x8000u
#define PAR_ACTIVE 0x7FFFu

typedef struct ParRegion {
    _Alignas(CACHE_LINE) atomic_uint state;
    _Alignas(CACHE_LINE) atomic_uint next;
    _Alignas(CACHE_LINE) OskParForFn fn;
    void *ctx;
    u32 count, grain, chunks, gen;
    int open;
    atomic_uint helper_chunks;
    u32 regions, chunks_total, wait_us;
} ParRegion;
/* region 0: game thread, region 1: render thread (T-RT): each is owned by one thread */
static ParRegion s_par[2];

static u32 par_run(ParRegion *R, int helper)
{
    u32 done = 0;
    for (;;) {
        u32 c = atomic_fetch_add_explicit(&R->next, 1, memory_order_relaxed);
        if (c >= R->chunks)
            break;
        u32 b = c * R->grain, e = b + R->grain;
        R->fn(R->ctx, b, e < R->count ? e : R->count);
        done++;
    }
    if (helper && done)
        atomic_fetch_add_explicit(&R->helper_chunks, done, memory_order_relaxed);
    return done;
}

static void par_helper(void *arg)
{
    ParRegion *R = &s_par[((uintptr_t)arg >> 16) & 1u];
    u32 gen = (u32)((uintptr_t)arg & 0xFFFFu);
    u32 s = atomic_load_explicit(&R->state, memory_order_acquire);
    for (;;) {
        if ((s >> 16) != gen || (s & PAR_CLOSED))
            return; /* late: the region is over (or a newer one is open) */
        if (atomic_compare_exchange_weak_explicit(&R->state, &s, s + 1, memory_order_acq_rel,
                                                  memory_order_acquire))
            break;
    }
    par_run(R, 1);
    atomic_fetch_sub_explicit(&R->state, 1, memory_order_release);
}

void osk_jobs_par_begin_r(u32 region, OskParForFn fn, void *ctx, u32 count, u32 grain, u32 max_helpers)
{
    ParRegion *R = &s_par[region & 1u];
    if (R->open)
        osk_jobs_par_end_r(region); /* misuse guard: never two regions at once */
    if (!grain)
        grain = 1;
    R->fn = fn;
    R->ctx = ctx;
    R->count = count;
    R->grain = grain;
    R->chunks = count ? 1u + (count - 1u) / grain : 0u;
    R->gen = (R->gen + 1u) & 0xFFFFu;
    if (!R->gen)
        R->gen = 1;
    R->open = 1;
    R->regions++;
    R->chunks_total += R->chunks;
    atomic_store_explicit(&R->next, 0, memory_order_relaxed);
    atomic_store_explicit(&R->state, R->gen << 16, memory_order_release);
    u32 helpers = atomic_load_explicit(&g_jobs.running, memory_order_acquire) ? g_jobs.worker_count : 0;
    if (helpers > max_helpers)
        helpers = max_helpers;
    if (R->chunks <= 1)
        helpers = 0;
    else if (helpers > R->chunks - 1)
        helpers = R->chunks - 1;
    /* one semaphore signal for all helpers (sceKernelSignalSema costs several us on the Vita) */
    u32 queued = 0;
    for (u32 h = 0; h < helpers; h++) {
        if (queue_push(par_helper, (void *)(uintptr_t)(R->gen | ((region & 1u) << 16)), NULL))
            queued++;
        /* queue full: the caller runs the chunks itself */
    }
    if (queued)
        osk_sem_signal(&g_jobs.wake, queued);
}

void osk_jobs_par_end_r(u32 region)
{
    ParRegion *R = &s_par[region & 1u];
    if (!R->open)
        return;
    par_run(R, 0);
    u32 s = atomic_load_explicit(&R->state, memory_order_acquire);
    while (!atomic_compare_exchange_weak_explicit(&R->state, &s, s | PAR_CLOSED, memory_order_acq_rel,
                                                  memory_order_acquire)) {
    }
    if (s & PAR_ACTIVE) { /* helpers still inside their last chunk (chunks are short): spin, then sleep */
        u64 t0 = osk_time_us();
        u32 spins = 0;
        while (atomic_load_explicit(&R->state, memory_order_acquire) & PAR_ACTIVE) {
            if (++spins > 4096u && osk_time_us() - t0 > 2000u)
                osk_thread_sleep_us(20); /* a helper preempted on a shared core: let it run */
        }
        R->wait_us += (u32)(osk_time_us() - t0);
    }
    R->open = 0;
}

void osk_jobs_par_stats(OskJobsParStats *out)
{
    memset(out, 0, sizeof *out);
    for (u32 r = 0; r < 2; r++) {
        out->regions += s_par[r].regions;
        out->chunks += s_par[r].chunks_total;
        out->helper_chunks += atomic_load_explicit(&s_par[r].helper_chunks, memory_order_relaxed);
        out->wait_us += s_par[r].wait_us;
    }
}
