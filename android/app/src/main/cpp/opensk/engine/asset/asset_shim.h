/* Adapter for engine/asset + engine/world onto engine/core + engine/platform (since 2026-12-08 the
 * implementation delegates to core/platform; kept so D's call sites stay unchanged).
 * Original note: PRIVATE SHIM until engine/core + engine/platform (agent C) land.
 *
 * Every symbol here is `oskshim_<name>` where `osk_<name>` is the INTERFACES.md function it stands
 * in for, so the swap is mechanical: replace this header's body with includes of
 *   core/log.h, core/profile.h, core/heap.h, platform/thread.h, platform/file.h
 * and `sed s/oskshim_/osk_/` over engine/asset and engine/world (signatures may need light adapting).
 * Nothing outside engine/asset and engine/world may include this file.
 *
 * Host: pthreads + POSIX pread. Vita: sceKernel threads/LwMutex/Sema + sceIoPread.
 */
#ifndef OSK_ASSET_SHIM_H
#define OSK_ASSET_SHIM_H

#include <osk/types.h>
#include "core/log.h"
#include "platform/file.h"
#include "platform/thread.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ---- log (core/log.h) ---- */
enum { OSKSHIM_LOG_DEBUG = 0, OSKSHIM_LOG_INFO = 1, OSKSHIM_LOG_WARN = 2, OSKSHIM_LOG_ERROR = 3 };
void oskshim_log(int level, const char *fmt, ...)
#if defined(__GNUC__)
    __attribute__((format(printf, 2, 3)))
#endif
    ;
#ifndef OSK_LOGI
#define OSK_LOGI(...) oskshim_log(OSKSHIM_LOG_INFO, __VA_ARGS__)
#define OSK_LOGW(...) oskshim_log(OSKSHIM_LOG_WARN, __VA_ARGS__)
#define OSK_LOGE(...) oskshim_log(OSKSHIM_LOG_ERROR, __VA_ARGS__)
#endif
/* Tests can silence expected warnings. */
void oskshim_log_set_level(int min_level);

/* ---- time (core/profile.h osk_time_us) ---- */
u64 oskshim_time_us(void);

/* ---- system allocation, INIT/SHUTDOWN ONLY (core/mem.h tagged budgets later).
 * Counted so tests can assert that steady-state frames never allocate. ---- */
void *oskshim_alloc(size_t size);   /* zeroed, 64-byte aligned */
void oskshim_free(void *p);
u64 oskshim_alloc_count(void);      /* number of oskshim_alloc + oskshim_heap_alloc calls ever */

/* ---- sub-allocator on a caller-provided block (core/heap.h osk_heap_*).
 * First-fit, 16-byte aligned, coalescing. Not thread-safe (main thread only). ---- */
typedef struct OskShimHeap OskShimHeap;
OskShimHeap *oskshim_heap_create(void *mem, size_t size);
void *oskshim_heap_alloc(OskShimHeap *h, size_t size);
void oskshim_heap_free(OskShimHeap *h, void *p);
size_t oskshim_heap_used(const OskShimHeap *h);
size_t oskshim_heap_largest_free(const OskShimHeap *h);

/* ---- threads (platform/thread.h) ---- */
typedef struct OskShimThread { OskThread *t; } OskShimThread;
typedef struct OskShimMutex { OskMutex m; } OskShimMutex;
typedef struct OskShimSema { OskSemaphore s; } OskShimSema;
typedef void (*OskShimThreadFn)(void *arg);
/* core_mask: 0 = any; bit n = core n. priority: 0 = default, <0 higher, >0 lower (mapped per OS). */
OskResult oskshim_thread_create(OskShimThread *t, const char *name, OskShimThreadFn fn, void *arg, int priority,
                                u32 core_mask, u32 stack_size);
void oskshim_thread_join(OskShimThread *t);
void oskshim_mutex_init(OskShimMutex *m);
void oskshim_mutex_destroy(OskShimMutex *m);
void oskshim_mutex_lock(OskShimMutex *m);
void oskshim_mutex_unlock(OskShimMutex *m);
void oskshim_sema_init(OskShimSema *s, int initial);
void oskshim_sema_destroy(OskShimSema *s);
void oskshim_sema_wait(OskShimSema *s);
void oskshim_sema_signal(OskShimSema *s);
void oskshim_sleep_us(u32 us);

/* ---- files (platform/file.h): synchronous, IO thread (and mount/open at load time) only ---- */
typedef struct OskShimFile { OskFile f; } OskShimFile;
OskResult oskshim_file_open(OskShimFile *f, const char *path);
s64 oskshim_file_size(OskShimFile *f);
/* Returns bytes read (== size on success) or negative OskResult. Thread-safe positional read. */
s64 oskshim_file_read_at(OskShimFile *f, void *dst, u32 size, u64 offset);
void oskshim_file_close(OskShimFile *f);

#ifdef __cplusplus
}
#endif
#endif
