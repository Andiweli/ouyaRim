/* PRIVATE SHIM implementation, see asset_shim.h. To be deleted when core/platform land. */
#include "asset/asset_shim.h"

#include <stdarg.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(OSK_VITA)
#include <psp2/io/fcntl.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#else
#include <fcntl.h>
#include <pthread.h>
#include <time.h>
#include <unistd.h>
#endif

/* ---------------- log ---------------- */
static int g_log_min = OSKSHIM_LOG_INFO;

void oskshim_log_set_level(int min_level) { g_log_min = min_level; }

void oskshim_log(int level, const char *fmt, ...) {
    if (level < g_log_min) return;
    static const char *tags[] = {"D", "I", "W", "E"};
    char buf[512];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    printf("[%s] %s\n", tags[level & 3], buf);
}

/* ---------------- time ---------------- */
u64 oskshim_time_us(void) {
#if defined(OSK_VITA)
    return (u64)sceKernelGetProcessTimeWide();
#else
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (u64)ts.tv_sec * 1000000ull + (u64)ts.tv_nsec / 1000ull;
#endif
}

void oskshim_sleep_us(u32 us) {
#if defined(OSK_VITA)
    sceKernelDelayThread(us);
#else
    usleep(us);
#endif
}

/* ---------------- allocation ---------------- */
static atomic_uint_fast64_t g_alloc_count;

void *oskshim_alloc(size_t size) {
    atomic_fetch_add(&g_alloc_count, 1);
    size = OSK_ALIGN_UP(size ? size : 1, (size_t)64);
    void *p = aligned_alloc(64, size);
    if (p) memset(p, 0, size);
    return p;
}

void oskshim_free(void *p) { free(p); }

u64 oskshim_alloc_count(void) { return (u64)atomic_load(&g_alloc_count); }

/* ---------------- heap: first-fit, boundary tags via prev_size ---------------- */
typedef struct HeapBlock {
    u32 size;      /* including header */
    u32 prev_size; /* physical predecessor size, 0 = first */
    u32 free;
    u32 pad;
    struct HeapBlock *next_free;
    struct HeapBlock *prev_free;
} HeapBlock;
#define HEAP_HDR 32u
OSK_STATIC_ASSERT(sizeof(HeapBlock) <= HEAP_HDR, "heap header");

struct OskShimHeap {
    u8 *base;
    u32 size;
    u32 used;
    HeapBlock *free_list;
};

static void heap_unlink(OskShimHeap *h, HeapBlock *b) {
    if (b->prev_free) b->prev_free->next_free = b->next_free;
    else h->free_list = b->next_free;
    if (b->next_free) b->next_free->prev_free = b->prev_free;
    b->next_free = b->prev_free = NULL;
}

static void heap_link(OskShimHeap *h, HeapBlock *b) {
    b->prev_free = NULL;
    b->next_free = h->free_list;
    if (h->free_list) h->free_list->prev_free = b;
    h->free_list = b;
}

static HeapBlock *heap_next_phys(OskShimHeap *h, HeapBlock *b) {
    u8 *n = (u8 *)b + b->size;
    return n < h->base + h->size ? (HeapBlock *)n : NULL;
}

OskShimHeap *oskshim_heap_create(void *mem, size_t size) {
    uintptr_t p = OSK_ALIGN_UP((uintptr_t)mem, (uintptr_t)16);
    size -= (size_t)(p - (uintptr_t)mem);
    if (size < sizeof(OskShimHeap) + 2 * HEAP_HDR) return NULL;
    OskShimHeap *h = (OskShimHeap *)p;
    uintptr_t base = OSK_ALIGN_UP(p + sizeof(OskShimHeap), (uintptr_t)16);
    size_t avail = (size - (base - p)) & ~(size_t)15;
    if (avail > 0xFFFFFFF0u) avail = 0xFFFFFFF0u;
    h->base = (u8 *)base;
    h->size = (u32)avail;
    h->used = 0;
    h->free_list = NULL;
    HeapBlock *b = (HeapBlock *)h->base;
    memset(b, 0, sizeof *b);
    b->size = (u32)avail;
    b->free = 1;
    heap_link(h, b);
    return h;
}

void *oskshim_heap_alloc(OskShimHeap *h, size_t size) {
    atomic_fetch_add(&g_alloc_count, 1);
    if (!h || size == 0 || size > 0x7FFFFFFF) return NULL;
    u32 need = (u32)OSK_ALIGN_UP(size, (size_t)16) + HEAP_HDR;
    for (HeapBlock *b = h->free_list; b; b = b->next_free) {
        if (b->size < need) continue;
        heap_unlink(h, b);
        if (b->size - need >= HEAP_HDR + 64) {
            HeapBlock *r = (HeapBlock *)((u8 *)b + need);
            memset(r, 0, sizeof *r);
            r->size = b->size - need;
            r->prev_size = need;
            r->free = 1;
            HeapBlock *n = heap_next_phys(h, r);
            if (n) n->prev_size = r->size;
            b->size = need;
            heap_link(h, r);
        }
        b->free = 0;
        h->used += b->size;
        return (u8 *)b + HEAP_HDR;
    }
    return NULL;
}

void oskshim_heap_free(OskShimHeap *h, void *p) {
    if (!h || !p) return;
    HeapBlock *b = (HeapBlock *)((u8 *)p - HEAP_HDR);
    if (b->free) return;
    h->used -= b->size;
    b->free = 1;
    HeapBlock *n = heap_next_phys(h, b);
    if (n && n->free) {
        heap_unlink(h, n);
        b->size += n->size;
        HeapBlock *nn = heap_next_phys(h, b);
        if (nn) nn->prev_size = b->size;
    }
    if (b->prev_size) {
        HeapBlock *pv = (HeapBlock *)((u8 *)b - b->prev_size);
        if (pv->free) {
            heap_unlink(h, pv);
            pv->size += b->size;
            HeapBlock *nn = heap_next_phys(h, pv);
            if (nn) nn->prev_size = pv->size;
            b = pv;
        }
    }
    heap_link(h, b);
}

size_t oskshim_heap_used(const OskShimHeap *h) { return h ? h->used : 0; }

size_t oskshim_heap_largest_free(const OskShimHeap *h) {
    size_t m = 0;
    for (HeapBlock *b = h ? h->free_list : NULL; b; b = b->next_free)
        if (b->size - HEAP_HDR > m) m = b->size - HEAP_HDR;
    return m;
}

/* ---------------- threads ---------------- */
#if defined(OSK_VITA)
typedef struct ThreadBoot { OskShimThreadFn fn; void *arg; } ThreadBoot;
static int vita_thread_entry(SceSize args, void *argp) {
    ThreadBoot *b = (ThreadBoot *)argp; /* copied by the kernel onto the new thread's stack */
    b->fn(b->arg);
    return 0;
}

OskResult oskshim_thread_create(OskShimThread *t, const char *name, OskShimThreadFn fn, void *arg, int priority,
                                u32 core_mask, u32 stack_size) {
    int affinity = 0;
    if (core_mask & 1u) affinity |= SCE_KERNEL_CPU_MASK_USER_0;
    if (core_mask & 2u) affinity |= SCE_KERNEL_CPU_MASK_USER_1;
    if (core_mask & 4u) affinity |= SCE_KERNEL_CPU_MASK_USER_2;
    SceUID id = sceKernelCreateThread(name, vita_thread_entry, 0x10000100 + priority, stack_size ? stack_size : 0x4000,
                                      0, affinity, NULL);
    if (id < 0) return OSK_ERR_GENERIC;
    ThreadBoot boot = {fn, arg};
    if (sceKernelStartThread(id, sizeof boot, &boot) < 0) {
        sceKernelDeleteThread(id);
        return OSK_ERR_GENERIC;
    }
    t->h = (uintptr_t)id;
    return OSK_OK;
}

void oskshim_thread_join(OskShimThread *t) {
    if (!t->h) return;
    sceKernelWaitThreadEnd((SceUID)t->h, NULL, NULL);
    sceKernelDeleteThread((SceUID)t->h);
    t->h = 0;
}

OSK_STATIC_ASSERT(sizeof(SceKernelLwMutexWork) <= sizeof(OskShimMutex), "lwmutex fits");
void oskshim_mutex_init(OskShimMutex *m) {
    sceKernelCreateLwMutex((SceKernelLwMutexWork *)m->storage, "osk_asset", 0, 0, NULL);
}
void oskshim_mutex_destroy(OskShimMutex *m) { sceKernelDeleteLwMutex((SceKernelLwMutexWork *)m->storage); }
void oskshim_mutex_lock(OskShimMutex *m) { sceKernelLockLwMutex((SceKernelLwMutexWork *)m->storage, 1, NULL); }
void oskshim_mutex_unlock(OskShimMutex *m) { sceKernelUnlockLwMutex((SceKernelLwMutexWork *)m->storage, 1); }

void oskshim_sema_init(OskShimSema *s, int initial) {
    s->h = (uintptr_t)sceKernelCreateSema("osk_asset", 0, initial, 0x7FFFFFFF, NULL);
}
void oskshim_sema_destroy(OskShimSema *s) { sceKernelDeleteSema((SceUID)s->h); }
void oskshim_sema_wait(OskShimSema *s) { sceKernelWaitSema((SceUID)s->h, 1, NULL); }
void oskshim_sema_signal(OskShimSema *s) { sceKernelSignalSema((SceUID)s->h, 1); }

/* ---------------- files ---------------- */
OskResult oskshim_file_open(OskShimFile *f, const char *path) {
    SceUID fd = sceIoOpen(path, SCE_O_RDONLY, 0);
    if (fd < 0) return OSK_ERR_IO;
    f->fd = fd;
    return OSK_OK;
}
s64 oskshim_file_size(OskShimFile *f) {
    SceOff cur = sceIoLseek((SceUID)f->fd, 0, SCE_SEEK_END);
    return cur < 0 ? OSK_ERR_IO : (s64)cur;
}
s64 oskshim_file_read_at(OskShimFile *f, void *dst, u32 size, u64 offset) {
    u32 done = 0;
    while (done < size) {
        int r = sceIoPread((SceUID)f->fd, (u8 *)dst + done, size - done, (SceOff)(offset + done));
        if (r <= 0) return OSK_ERR_IO;
        done += (u32)r;
    }
    return (s64)done;
}
void oskshim_file_close(OskShimFile *f) {
    if (f->fd >= 0) sceIoClose((SceUID)f->fd);
    f->fd = -1;
}

#else /* host */

typedef struct ThreadBoot { OskShimThreadFn fn; void *arg; } ThreadBoot;
static void *host_thread_entry(void *p) {
    ThreadBoot b = *(ThreadBoot *)p;
    free(p);
    b.fn(b.arg);
    return NULL;
}

OskResult oskshim_thread_create(OskShimThread *t, const char *name, OskShimThreadFn fn, void *arg, int priority,
                                u32 core_mask, u32 stack_size) {
    ThreadBoot *b = (ThreadBoot *)malloc(sizeof *b);
    if (!b) return OSK_ERR_NOMEM;
    b->fn = fn;
    b->arg = arg;
    pthread_t th;
    if (pthread_create(&th, NULL, host_thread_entry, b) != 0) {
        free(b);
        return OSK_ERR_GENERIC;
    }
    t->h = (uintptr_t)th;
    return OSK_OK;
}

void oskshim_thread_join(OskShimThread *t) {
    if (!t->h) return;
    pthread_join((pthread_t)t->h, NULL);
    t->h = 0;
}

OSK_STATIC_ASSERT(sizeof(pthread_mutex_t) <= sizeof(OskShimMutex), "mutex fits");
void oskshim_mutex_init(OskShimMutex *m) { pthread_mutex_init((pthread_mutex_t *)m->storage, NULL); }
void oskshim_mutex_destroy(OskShimMutex *m) { pthread_mutex_destroy((pthread_mutex_t *)m->storage); }
void oskshim_mutex_lock(OskShimMutex *m) { pthread_mutex_lock((pthread_mutex_t *)m->storage); }
void oskshim_mutex_unlock(OskShimMutex *m) { pthread_mutex_unlock((pthread_mutex_t *)m->storage); }

/* Counting semaphore from mutex + condvar (macOS lacks unnamed POSIX semaphores). */
typedef struct HostSema { pthread_mutex_t m; pthread_cond_t c; int count; } HostSema;
void oskshim_sema_init(OskShimSema *s, int initial) {
    HostSema *hs = (HostSema *)malloc(sizeof *hs);
    pthread_mutex_init(&hs->m, NULL);
    pthread_cond_init(&hs->c, NULL);
    hs->count = initial;
    s->h = (uintptr_t)hs;
}
void oskshim_sema_destroy(OskShimSema *s) {
    HostSema *hs = (HostSema *)s->h;
    if (!hs) return;
    pthread_mutex_destroy(&hs->m);
    pthread_cond_destroy(&hs->c);
    free(hs);
    s->h = 0;
}
void oskshim_sema_wait(OskShimSema *s) {
    HostSema *hs = (HostSema *)s->h;
    pthread_mutex_lock(&hs->m);
    while (hs->count <= 0) pthread_cond_wait(&hs->c, &hs->m);
    hs->count--;
    pthread_mutex_unlock(&hs->m);
}
void oskshim_sema_signal(OskShimSema *s) {
    HostSema *hs = (HostSema *)s->h;
    pthread_mutex_lock(&hs->m);
    hs->count++;
    pthread_cond_signal(&hs->c);
    pthread_mutex_unlock(&hs->m);
}

OskResult oskshim_file_open(OskShimFile *f, const char *path) {
    int fd = open(path, O_RDONLY);
    if (fd < 0) return OSK_ERR_IO;
    f->fd = fd;
    return OSK_OK;
}
s64 oskshim_file_size(OskShimFile *f) {
    off_t e = lseek((int)f->fd, 0, SEEK_END);
    return e < 0 ? OSK_ERR_IO : (s64)e;
}
s64 oskshim_file_read_at(OskShimFile *f, void *dst, u32 size, u64 offset) {
    u32 done = 0;
    while (done < size) {
        ssize_t r = pread((int)f->fd, (u8 *)dst + done, size - done, (off_t)(offset + done));
        if (r <= 0) return OSK_ERR_IO;
        done += (u32)r;
    }
    return (s64)done;
}
void oskshim_file_close(OskShimFile *f) {
    if (f->fd >= 0) close((int)f->fd);
    f->fd = -1;
}
#endif
