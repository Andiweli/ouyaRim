/* Threads and blocking primitives. Only engine/platform creates threads. No heap allocation:
 * thread records come from a fixed table, primitives are stored in the caller's struct.
 * Atomics: use C11 <stdatomic.h>. */
#ifndef OSK_PLATFORM_THREAD_H
#define OSK_PLATFORM_THREAD_H

#include <osk/types.h>

#define OSK_THREAD_MAX 16
#define OSK_THREAD_DEFAULT_STACK (64u * 1024u)

/* Core affinity masks. Core 3 belongs to the Vita OS: usable only when osk_core3_probe() says so. */
#define OSK_CORE_ANY 0u
#define OSK_CORE_0 1u
#define OSK_CORE_1 2u
#define OSK_CORE_2 4u
#define OSK_CORE_ALL 7u
#define OSK_CORE_3 8u /* osk_thread_create only, after a successful osk_core3_probe() */

/* Priority is relative to the default user priority; negative = more urgent. Range -32..31.
 * Ignored on host. */
#define OSK_PRIO_HIGH (-16)
#define OSK_PRIO_NORMAL 0
#define OSK_PRIO_LOW 16

typedef struct OskThread OskThread;
typedef int (*OskThreadFn)(void *arg);

/* `stack_size` 0 = default. Returns NULL on failure (bad mask, no slot, out of memory). */
OskThread *osk_thread_create(const char *name, OskThreadFn fn, void *arg, int priority,
                             u32 core_mask, u32 stack_size);
/* Waits for the thread, releases its record and returns the thread function's result. */
int osk_thread_join(OskThread *t);
/* Another thread's state for the log ("running on core 3, 120 ms of CPU time"); empty where the system does not say. */
void osk_thread_describe(const OskThread *t, char *out, u32 cap);
int osk_thread_set_cores(OskThread *t, u32 core_mask); /* moves it; 0 = done */
void osk_thread_sleep_us(u32 us);
void osk_thread_yield(void);
int osk_thread_current_core(void); /* -1 if unknown */
/* T-CPU60: affinity of the calling thread. Returns the previous OSK_CORE_* mask (OSK_CORE_ANY = no restriction),
 * or -1 when not supported / failed (host: no-op, -1). */
int osk_thread_set_current_cores(u32 core_mask);

/* T-CORE3: is the Vita's 4th core open to games (it is when the user has a kernel plugin that removes the affinity check)?
 * Starts a short test thread there: 1 = it ran on core 3 and kept up, 0 = refused / elsewhere / too slow / not a Vita.
 * Blocks for about 20 ms the first time; the answer is kept. `why` (may be NULL) gets one line for the log. */
int osk_core3_probe(char *why, u32 cap);

typedef struct OskMutex { u64 opaque[8]; } OskMutex; /* not recursive */
void osk_mutex_init(OskMutex *m);
void osk_mutex_destroy(OskMutex *m);
void osk_mutex_lock(OskMutex *m);
int osk_mutex_trylock(OskMutex *m); /* 1 = acquired */
void osk_mutex_unlock(OskMutex *m);

typedef struct OskSemaphore { u64 opaque[16]; } OskSemaphore;
void osk_sem_init(OskSemaphore *s, u32 initial);
void osk_sem_destroy(OskSemaphore *s);
void osk_sem_signal(OskSemaphore *s, u32 count);
void osk_sem_wait(OskSemaphore *s);
int osk_sem_wait_timeout(OskSemaphore *s, u32 timeout_us); /* 1 = acquired, 0 = timed out */

/* Manual-reset: set releases all waiters until osk_event_reset. Auto-reset: set releases one. */
typedef struct OskEvent { u64 opaque[16]; } OskEvent;
void osk_event_init(OskEvent *e, int manual_reset);
void osk_event_destroy(OskEvent *e);
void osk_event_set(OskEvent *e);
void osk_event_reset(OskEvent *e);
void osk_event_wait(OskEvent *e);
int osk_event_wait_timeout(OskEvent *e, u32 timeout_us); /* 1 = signalled */

#endif
