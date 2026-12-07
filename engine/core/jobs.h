/* Job system: fixed worker threads, bounded lock-free MPMC queue, completion counters.
 * The implementation lives in engine/platform/jobs.c (only platform creates threads), so link
 * osk_platform to use it.
 *
 * - osk_jobs_submit never blocks and never drops: if the queue is full or the system is not
 *   initialised, the job runs immediately on the calling thread.
 * - osk_jobs_wait runs queued jobs (any counter) on the calling thread while it waits.
 * - Jobs may submit jobs. A job must not wait on its own counter. A wait inside a job runs other
 *   jobs on the same stack (workers have 64 KiB), so keep nesting shallow. */
#ifndef OSK_CORE_JOBS_H
#define OSK_CORE_JOBS_H

#include <osk/types.h>
#include <stdatomic.h>

#define OSK_JOBS_MAX_WORKERS 4
#define OSK_JOBS_QUEUE_SIZE 1024 /* power of two */

typedef void (*OskJobFn)(void *arg);

/* Zero-initialise before first use. Reusable after osk_jobs_wait returns. */
typedef struct OskJobCounter {
    atomic_int pending;
} OskJobCounter;

/* `workers` is clamped to OSK_JOBS_MAX_WORKERS; 0 = everything runs on the waiting thread.
 * Vita: workers are pinned round-robin to cores 1 and 2. */
OskResult osk_jobs_init(u32 workers);
/* Drains the queue, then stops and joins the workers. */
void osk_jobs_shutdown(void);
/* `counter` may be NULL (fire and forget). */
void osk_jobs_submit(OskJobFn fn, void *arg, OskJobCounter *counter);
void osk_jobs_wait(OskJobCounter *counter);
u32 osk_jobs_worker_count(void);
/* Jobs run inline because the queue was full (tuning signal). */
u32 osk_jobs_overflow_count(void);

#endif
