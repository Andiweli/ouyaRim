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

    run(0);
    run(1);
    run(2);
    run(4);
    puts("core_jobs: OK");
    return 0;
}
