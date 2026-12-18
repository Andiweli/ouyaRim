/* Job system correctness under contention (several producers, nested submits, queue overflow). */
#include "core_check.h"
#include "core/jobs.h"
#include "platform/thread.h"

static atomic_uint g_sum;
static atomic_uint g_runs[20000];

static void add_job(void *arg)
{
    u32 i = (u32)(uintptr_t)arg;
    atomic_fetch_add(&g_runs[i], 1);
    atomic_fetch_add(&g_sum, i);
}

static void reset(void)
{
    atomic_store(&g_sum, 0);
    for (u32 i = 0; i < 20000; i++)
        atomic_store(&g_runs[i], 0);
}

static void expect_each_once(u32 n)
{
    for (u32 i = 0; i < n; i++)
        CHECK(atomic_load(&g_runs[i]) == 1);
    CHECK(atomic_load(&g_sum) == n * (n - 1) / 2);
}

typedef struct Producer {
    u32 first, count;
    OskJobCounter *counter;
} Producer;

static int producer_main(void *arg)
{
    Producer *p = arg;
    for (u32 i = 0; i < p->count; i++)
        osk_jobs_submit(add_job, (void *)(uintptr_t)(p->first + i), p->counter);
    return 7;
}

static OskJobCounter g_children;
static void parent_job(void *arg)
{
    u32 base = (u32)(uintptr_t)arg;
    OskJobCounter local = { 0 };
    for (u32 i = 0; i < 100; i++)
        osk_jobs_submit(add_job, (void *)(uintptr_t)(base + i), &local);
    osk_jobs_wait(&local); /* nested wait from inside a job */
}

/* T-CPU60 parallel-for: every item exactly once, outputs complete when par_end returns, overlap between begin / end,
 * many short regions back to back (late helpers of an old region must not run its chunks). */
typedef struct ParCtx {
    atomic_uint *runs;
    u32 *out;
    u32 mul;
} ParCtx;
static void par_body(void *vctx, u32 b, u32 e)
{
    ParCtx *c = vctx;
    for (u32 i = b; i < e; i++) {
        atomic_fetch_add(&c->runs[i], 1);
        c->out[i] = i * c->mul + 1;
    }
}
static u32 g_par_out[20000];
static void run_par(void)
{
    /* count == 0 must skip helper wakeups and invoke body zero times */
    reset();
    ParCtx zctx = { g_runs, g_par_out, 1 };
    osk_jobs_par_for(par_body, &zctx, 0, 16, 4);
    osk_jobs_par_begin(par_body, &zctx, 0, 1, 4);
    osk_jobs_par_end();
    CHECK(atomic_load(&g_runs[0]) == 0);

    for (u32 round = 0; round < 400; round++) {
        u32 n = (round * 37u) % 3000u, grain = 1u + round % 64u;
        reset();
        ParCtx ctx = { g_runs, g_par_out, round + 1 };
        if (round & 1) {
            osk_jobs_par_begin(par_body, &ctx, n, grain, 2);
            volatile u32 spin = 0; /* overlapped caller work */
            for (u32 k = 0; k < 1000; k++) spin += k;
            osk_jobs_par_end();
        } else {
            osk_jobs_par_for(par_body, &ctx, n, grain, 4);
        }
        for (u32 i = 0; i < n; i++) {
            CHECK(atomic_load(&g_runs[i]) == 1);
            CHECK(g_par_out[i] == i * (round + 1) + 1);
        }
        CHECK(atomic_load(&g_runs[n]) == 0);
    }
    OskJobsParStats ps;
    osk_jobs_par_stats(&ps);
    CHECK(ps.regions >= 400 && ps.helper_chunks <= ps.chunks);
}

static void run(u32 workers)
{
    CHECK(osk_jobs_init(workers) == OSK_OK);
    CHECK(osk_jobs_init(workers) == OSK_ERR_BUSY);
    CHECK(osk_jobs_worker_count() == workers);

    for (int round = 0; round < 50; round++) {
        reset();
        OskJobCounter c = { 0 };
        for (u32 i = 0; i < 500; i++)
            osk_jobs_submit(add_job, (void *)(uintptr_t)i, &c);
        osk_jobs_wait(&c);
        CHECK(atomic_load(&c.pending) == 0);
        expect_each_once(500);
    }

    /* overflow: more than the queue holds still runs everything exactly once */
    reset();
    OskJobCounter c = { 0 };
    for (u32 i = 0; i < 5000; i++)
        osk_jobs_submit(add_job, (void *)(uintptr_t)i, &c);
    osk_jobs_wait(&c);
    expect_each_once(5000);

    /* multiple producers */
    reset();
    OskJobCounter mc = { 0 };
    Producer prod[3];
    OskThread *t[3];
    for (u32 i = 0; i < 3; i++) {
        prod[i] = (Producer){ i * 5000, 5000, &mc };
        t[i] = osk_thread_create("producer", producer_main, &prod[i], 0, OSK_CORE_ANY, 0);
        CHECK(t[i]);
    }
    for (u32 i = 0; i < 3; i++)
        CHECK(osk_thread_join(t[i]) == 7);
    osk_jobs_wait(&mc);
    expect_each_once(15000);

    /* jobs submitting and waiting on jobs */
    reset();
    for (u32 i = 0; i < 20; i++)
        osk_jobs_submit(parent_job, (void *)(uintptr_t)(i * 100), &g_children);
    osk_jobs_wait(&g_children);
    expect_each_once(2000);

    run_par();

    /* fire-and-forget jobs finish by shutdown */
    reset();
    for (u32 i = 0; i < 300; i++)
        osk_jobs_submit(add_job, (void *)(uintptr_t)i, NULL);
    osk_jobs_shutdown();
    expect_each_once(300);
}

int main(void)
{
    /* before init: runs inline */
    reset();
    OskJobCounter c = { 0 };
    osk_jobs_submit(add_job, (void *)(uintptr_t)5, &c);
    CHECK(atomic_load(&c.pending) == 0 && atomic_load(&g_sum) == 5);

    run_par(); /* not initialised: inline */
    run(0);
    run(1);
    run(2);
    run(4);
    puts("core_jobs: OK");
    return 0;
}
