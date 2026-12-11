#include "platform/thread.h"
#include "core/log.h"
#include "core/mem.h"

#include <psp2/kernel/threadmgr.h>
#include <psp2/kernel/processmgr.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>

#define DEFAULT_PRIORITY 0x10000100

struct OskThread {
    atomic_int in_use;
    SceUID id;
    OskThreadFn fn;
    void *arg;
    u32 stack;
};

static OskThread s_threads[OSK_THREAD_MAX];

static int trampoline(SceSize args, void *argp)
{
    (void)args;
    OskThread *t = *(OskThread **)argp;
    return t->fn(t->arg);
}

OskThread *osk_thread_create(const char *name, OskThreadFn fn, void *arg, int priority,
                             u32 core_mask, u32 stack_size)
{
    if (!fn || (core_mask & ~(OSK_CORE_ALL | OSK_CORE_3)) || ((core_mask & OSK_CORE_3) && !osk_core3_probe(NULL, 0)))
        return NULL;
    OskThread *t = NULL;
    for (int i = 0; i < OSK_THREAD_MAX && !t; i++) {
        int expected = 0;
        if (atomic_compare_exchange_strong(&s_threads[i].in_use, &expected, 1))
            t = &s_threads[i];
    }
    if (!t) {
        OSK_LOGE("thread %s: no free record", name);
        return NULL;
    }
    t->fn = fn;
    t->arg = arg;
    t->stack = stack_size ? stack_size : OSK_THREAD_DEFAULT_STACK;
    if (priority < -32)
        priority = -32;
    if (priority > 31)
        priority = 31;
    /* SCE_KERNEL_CPU_MASK_USER_0 is 1 << 16. */
    t->id = sceKernelCreateThread(name, trampoline, DEFAULT_PRIORITY + priority, t->stack, 0,
                                  (int)(core_mask << 16), NULL);
    if (t->id < 0) {
        OSK_LOGE("thread %s: create failed 0x%08x", name, (unsigned)t->id);
        atomic_store(&t->in_use, 0);
        return NULL;
    }
    OskThread *self = t;
    int rc = sceKernelStartThread(t->id, sizeof self, &self);
    if (rc < 0) {
        OSK_LOGE("thread %s: start failed 0x%08x", name, (unsigned)rc);
        sceKernelDeleteThread(t->id);
        atomic_store(&t->in_use, 0);
        return NULL;
    }
    osk_mem_track(OSK_MEM_CORE, (ptrdiff_t)t->stack);
    return t;
}

int osk_thread_join(OskThread *t)
{
    if (!t)
        return 0;
    int status = 0;
    sceKernelWaitThreadEnd(t->id, &status, NULL);
    sceKernelDeleteThread(t->id);
    osk_mem_track(OSK_MEM_CORE, -(ptrdiff_t)t->stack);
    atomic_store(&t->in_use, 0);
    return status;
}

void osk_thread_describe(const OskThread *t, char *out, u32 cap)
{
    SceKernelThreadInfo info;
    memset(&info, 0, sizeof info);
    info.size = sizeof info;
    int rc = t ? sceKernelGetThreadInfo(t->id, &info) : -1;
    if (rc < 0)
        snprintf(out, cap, "no information (0x%08x)", (unsigned)rc);
    else
        snprintf(out, cap, "status %u wait %u priority %d cores 0x%x last on %d, CPU time %llu us", (unsigned)info.status,
                 (unsigned)info.waitType, info.currentPriority, (unsigned)info.currentCpuAffinityMask, info.lastExecutedCpuId,
                 (unsigned long long)info.runClocks);
}

int osk_thread_set_cores(OskThread *t, u32 core_mask)
{
    if (!t || !core_mask || (core_mask & ~OSK_CORE_ALL))
        return -1;
    return sceKernelChangeThreadCpuAffinityMask(t->id, (int)(core_mask << 16)) < 0 ? -1 : 0;
}

void osk_thread_sleep_us(u32 us) { sceKernelDelayThread(us); }
void osk_thread_yield(void) { sceKernelDelayThread(1); }
int osk_thread_current_core(void) { return sceKernelGetCpuId(); }
int osk_thread_set_current_cores(u32 core_mask)
{
    if (core_mask & ~OSK_CORE_ALL)
        return -1;
    SceUID self = sceKernelGetThreadId();
    int prev = sceKernelGetThreadCpuAffinityMask(self);
    if (sceKernelChangeThreadCpuAffinityMask(self, (int)(core_mask << 16)) < 0)
        return -1;
    return prev < 0 ? -1 : (int)(((u32)prev >> 16) & OSK_CORE_ALL);
}

/* ---- T-CORE3 ---- */
static struct {
    volatile int cpu;
    volatile u32 wall_us;
    volatile u32 worst_us;
    SceUID done;
} s_c3;

/* Ten bursts of about 1 ms of arithmetic with a short sleep between: what the system takes from us shows as bursts that
 * last longer than the fastest one. */
static int core3_probe_thread(SceSize args, void *argp)
{
    (void)args;
    (void)argp;
    u32 total = 0, worst = 0;
    s_c3.cpu = sceKernelGetCpuId();
    for (int b = 0; b < 10; b++) {
        u64 t0 = sceKernelGetProcessTimeWide();
        volatile u32 x = 1;
        for (u32 i = 0; i < 40000u; i++)
            x = x * 1664525u + 1013904223u;
        u32 us = (u32)(sceKernelGetProcessTimeWide() - t0);
        total += us;
        if (us > worst)
            worst = us;
        sceKernelDelayThread(200);
    }
    s_c3.wall_us = total;
    s_c3.worst_us = worst;
    sceKernelSignalSema(s_c3.done, 1);
    return 0;
}

int osk_core3_probe(char *why, u32 cap)
{
    static int s_state; /* 0 not asked, 1 usable, 2 not */
    static char s_why[96];
    if (!s_state) {
        s_state = 2;
        s_c3.cpu = -1;
        s_c3.done = sceKernelCreateSema("osk_core3", 0, 0, 1, NULL);
        SceUID id = s_c3.done < 0 ? s_c3.done
                                  : sceKernelCreateThread("osk_core3_probe", core3_probe_thread, DEFAULT_PRIORITY, 0x1000, 0,
                                                          (int)(OSK_CORE_3 << 16), NULL);
        int rc = id < 0 ? id : sceKernelStartThread(id, 0, NULL);
        if (rc < 0) {
            snprintf(s_why, sizeof s_why, "not open to games (0x%08x)", (unsigned)rc);
            if (id >= 0)
                sceKernelDeleteThread(id);
        } else {
            SceUInt timeout = 300000;
            if (sceKernelWaitSema(s_c3.done, 1, &timeout) < 0) {
                /* the thread may still wake up later: its record stays, nothing waits for it */
                snprintf(s_why, sizeof s_why, "test thread on core %d did not finish in 300 ms", s_c3.cpu);
                return 0;
            }
            sceKernelWaitThreadEnd(id, NULL, NULL);
            sceKernelDeleteThread(id);
            if (s_c3.cpu == 3 && s_c3.worst_us < 20000u)
                s_state = 1;
            snprintf(s_why, sizeof s_why, "test ran on core %d: 10 bursts in %u us, slowest %u us", s_c3.cpu,
                     (unsigned)s_c3.wall_us, (unsigned)s_c3.worst_us);
        }
        if (s_c3.done >= 0)
            sceKernelDeleteSema(s_c3.done);
    }
    if (why && cap)
        snprintf(why, cap, "%s", s_why);
    return s_state == 1;
}

/* ---- primitives ---- */
OSK_STATIC_ASSERT(sizeof(SceKernelLwMutexWork) <= sizeof(OskMutex), "mutex storage");

typedef struct Handle {
    SceUID id;
    int manual;
} Handle;

void osk_mutex_init(OskMutex *m)
{
    sceKernelCreateLwMutex((SceKernelLwMutexWork *)m, "osk_mutex", 0, 0, NULL);
}
void osk_mutex_destroy(OskMutex *m) { sceKernelDeleteLwMutex((SceKernelLwMutexWork *)m); }
void osk_mutex_lock(OskMutex *m) { sceKernelLockLwMutex((SceKernelLwMutexWork *)m, 1, NULL); }
int osk_mutex_trylock(OskMutex *m)
{
    return sceKernelTryLockLwMutex((SceKernelLwMutexWork *)m, 1) >= 0;
}
void osk_mutex_unlock(OskMutex *m) { sceKernelUnlockLwMutex((SceKernelLwMutexWork *)m, 1); }

void osk_sem_init(OskSemaphore *s, u32 initial)
{
    Handle *h = (Handle *)s;
    h->id = sceKernelCreateSema("osk_sem", 0, (int)initial, 0x7fffffff, NULL);
}
void osk_sem_destroy(OskSemaphore *s) { sceKernelDeleteSema(((Handle *)s)->id); }
void osk_sem_signal(OskSemaphore *s, u32 count) { sceKernelSignalSema(((Handle *)s)->id, (int)count); }
void osk_sem_wait(OskSemaphore *s) { sceKernelWaitSema(((Handle *)s)->id, 1, NULL); }
int osk_sem_wait_timeout(OskSemaphore *s, u32 timeout_us)
{
    SceUInt t = timeout_us;
    return sceKernelWaitSema(((Handle *)s)->id, 1, &t) >= 0;
}

void osk_event_init(OskEvent *e, int manual_reset)
{
    Handle *h = (Handle *)e;
    h->manual = manual_reset;
    h->id = sceKernelCreateEventFlag("osk_event", SCE_EVENT_WAITMULTIPLE, 0, NULL);
}
void osk_event_destroy(OskEvent *e) { sceKernelDeleteEventFlag(((Handle *)e)->id); }
void osk_event_set(OskEvent *e) { sceKernelSetEventFlag(((Handle *)e)->id, 1); }
void osk_event_reset(OskEvent *e) { sceKernelClearEventFlag(((Handle *)e)->id, ~1u); }

static int event_wait(Handle *h, SceUInt *timeout)
{
    unsigned int out = 0;
    int mode = SCE_EVENT_WAITOR | (h->manual ? 0 : SCE_EVENT_WAITCLEAR_PAT);
    return sceKernelWaitEventFlag(h->id, 1, mode, &out, timeout) >= 0;
}

void osk_event_wait(OskEvent *e) { event_wait((Handle *)e, NULL); }
int osk_event_wait_timeout(OskEvent *e, u32 timeout_us)
{
    SceUInt t = timeout_us;
    return event_wait((Handle *)e, &t);
}
