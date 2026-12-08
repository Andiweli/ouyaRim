#include "asset/stream.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "asset/asset_shim.h"
#include "asset/pak_internal.h"

#if !defined(__vita__)
#include <dlfcn.h>
/* T-P4 host profiling: OSK_STREAM_PROFILE=1 keeps per-callback-function count / total / max on the main thread and
 * prints them at osk_stream_shutdown (find which completion handler costs the stream zone). */
typedef struct CbProf { OskStreamCallback fn; u32 n; u64 us; u32 max_us; } CbProf;
static CbProf s_prof[32];
static int s_prof_on = -1;
static void prof_add(OskStreamCallback fn, u32 us) {
    if (s_prof_on < 0) s_prof_on = getenv("OSK_STREAM_PROFILE") != NULL;
    if (!s_prof_on) return;
    for (int i = 0; i < 32; i++) {
        if (s_prof[i].fn && s_prof[i].fn != fn) continue;
        s_prof[i].fn = fn;
        s_prof[i].n++;
        s_prof[i].us += us;
        if (us > s_prof[i].max_us) s_prof[i].max_us = us;
        return;
    }
}
static void prof_dump(void) {
    if (s_prof_on <= 0) return;
    for (int i = 0; i < 32 && s_prof[i].fn; i++) {
        Dl_info di;
        const char *nm = dladdr((void *)(uintptr_t)s_prof[i].fn, &di) && di.dli_sname ? di.dli_sname : "?";
        fprintf(stderr, "[stream_profile] %-28s %6u calls  total %8.2f ms  avg %7.1f us  max %6u us\n", nm, s_prof[i].n,
                (double)s_prof[i].us / 1000.0, s_prof[i].n ? (double)s_prof[i].us / s_prof[i].n : 0.0, s_prof[i].max_us);
    }
    memset(s_prof, 0, sizeof s_prof);
}
#else
#define prof_add(fn, us) ((void)0)
#define prof_dump() ((void)0)
#endif

enum { REQ_FREE = 0, REQ_QUEUED, REQ_READING, REQ_DONE };

typedef struct StreamReq {
    u64 offset;           /* absolute file offset */
    u64 seq;
    u64 t_request;
    OskShimFile *file;
    void *dst;
    OskStreamCallback cb;
    void *user;
    u32 size;
    u32 priority;
    s32 result;
    s32 heap_pos;
    u16 gen;
    u8 state;
    u8 cancelled;
    u16 next_free;
} StreamReq;

typedef struct StreamState {
    int initialized;
    OskStreamConfig cfg;
    StreamReq *reqs;
    u16 *heap;
    u16 *ring;
    u32 heap_count;
    u32 ring_head, ring_count;
    u16 free_head;  /* index+1, 0 = none */
    u64 seq;
    OskShimMutex lock;
    OskShimSema wake;
    OskShimThread thread;
    volatile int shutdown;
    volatile int paused;
    u32 in_flight;
    OskStreamStats stats;
    u64 window_start_us;
    u64 window_bytes;
} StreamState;

static StreamState S;

/* ---------------- priority heap (max-heap on priority, then min seq) ---------------- */
static int req_before(const StreamReq *a, const StreamReq *b) {
    if (a->priority != b->priority) return a->priority > b->priority;
    return a->seq < b->seq;
}

static void heap_set(u32 pos, u16 idx) {
    S.heap[pos] = idx;
    S.reqs[idx].heap_pos = (s32)pos;
}

static void heap_up(u32 pos) {
    u16 idx = S.heap[pos];
    while (pos > 0) {
        u32 parent = (pos - 1) >> 1;
        if (!req_before(&S.reqs[idx], &S.reqs[S.heap[parent]])) break;
        heap_set(pos, S.heap[parent]);
        pos = parent;
    }
    heap_set(pos, idx);
}

static void heap_down(u32 pos) {
    u16 idx = S.heap[pos];
    for (;;) {
        u32 l = pos * 2 + 1, best = pos;
        u16 best_idx = idx;
        if (l < S.heap_count && req_before(&S.reqs[S.heap[l]], &S.reqs[best_idx])) best = l, best_idx = S.heap[l];
        if (l + 1 < S.heap_count && req_before(&S.reqs[S.heap[l + 1]], &S.reqs[best_idx]))
            best = l + 1, best_idx = S.heap[l + 1];
        if (best == pos) break;
        heap_set(pos, best_idx);
        pos = best;
    }
    heap_set(pos, idx);
}

static void heap_push(u16 idx) {
    heap_set(S.heap_count++, idx);
    heap_up(S.heap_count - 1);
}

static void heap_remove(u32 pos) {
    S.reqs[S.heap[pos]].heap_pos = -1;
    S.heap_count--;
    if (pos == S.heap_count) return;
    heap_set(pos, S.heap[S.heap_count]);
    heap_down(pos);
    heap_up((u32)S.reqs[S.heap[pos]].heap_pos);
}

/* ---------------- request pool ---------------- */
static void req_free(u16 idx) {
    StreamReq *r = &S.reqs[idx];
    r->state = REQ_FREE;
    r->gen = (u16)(r->gen + 1);
    if (r->gen == 0) r->gen = 1;
    r->next_free = S.free_head;
    S.free_head = (u16)(idx + 1);
    S.stats.free_requests++;
}

static OskStreamId make_id(u16 idx) { return ((u32)S.reqs[idx].gen << 16) | (u32)(idx + 1); }

static StreamReq *lookup(OskStreamId id, u16 *out_idx) {
    u32 idx1 = id & 0xFFFFu;
    if (!S.initialized || idx1 == 0 || idx1 > S.cfg.max_requests) return NULL;
    StreamReq *r = &S.reqs[idx1 - 1];
    if (r->state == REQ_FREE || r->gen != (u16)(id >> 16)) return NULL;
    *out_idx = (u16)(idx1 - 1);
    return r;
}

static u32 lat_bucket(u64 us) {
    u64 ms = us / 1000u;
    u32 b = 0;
    while (b < OSK_STREAM_LAT_BUCKETS - 1 && ms >= (1ull << b)) b++;
    return b;
}

/* ---------------- IO thread ---------------- */
static void io_thread(void *arg) {
    (void)arg;
    for (;;) {
        oskshim_mutex_lock(&S.lock);
        while (!S.shutdown && (S.paused || S.heap_count == 0)) {
            oskshim_mutex_unlock(&S.lock);
            oskshim_sema_wait(&S.wake);
            oskshim_mutex_lock(&S.lock);
        }
        if (S.shutdown) {
            oskshim_mutex_unlock(&S.lock);
            break;
        }
        u16 idx = S.heap[0];
        heap_remove(0);
        StreamReq *r = &S.reqs[idx];
        r->state = REQ_READING;
        S.in_flight = 1;
        OskShimFile *file = r->file;
        void *dst = r->dst;
        u32 size = r->size;
        u64 off = r->offset;
        u32 delay = S.cfg.debug_read_delay_us;
        u64 sim_us = S.cfg.sim_fixed_us || S.cfg.sim_us_per_kib
                         ? S.cfg.sim_fixed_us + (((u64)size * S.cfg.sim_us_per_kib) >> 10) : 0;
        oskshim_mutex_unlock(&S.lock);

        u64 t0 = oskshim_time_us();
        if (delay) oskshim_sleep_us(delay);
        s64 got = oskshim_file_read_at(file, dst, size, off);
        u64 t1 = oskshim_time_us();
        if (sim_us && t1 - t0 < sim_us) { /* storage model: pad the read to the modelled media time */
            oskshim_sleep_us((u32)(sim_us - (t1 - t0)));
            t1 = oskshim_time_us();
        }

        oskshim_mutex_lock(&S.lock);
        r->result = (got == (s64)size) ? OSK_OK : OSK_ERR_IO;
        r->state = REQ_DONE;
        S.in_flight = 0;
        S.stats.io_busy_us += t1 - t0;
        if (r->result == OSK_OK) S.stats.bytes_total += size;
        else S.stats.failed_total++;
        S.stats.latency_hist[lat_bucket(t1 - r->t_request)]++;
        u32 tail = (S.ring_head + S.ring_count) % S.cfg.max_requests;
        S.ring[tail] = idx;
        S.ring_count++;
        oskshim_mutex_unlock(&S.lock);
    }
}

/* ---------------- public API ---------------- */
void osk_stream_default_config(OskStreamConfig *cfg) {
    memset(cfg, 0, sizeof *cfg);
    cfg->max_requests = 256;
    cfg->io_priority = -16;
    cfg->io_core_mask = 1u << 1;
    cfg->io_stack_size = 16 * 1024;
#ifndef __vita__
    const char *sim = getenv("OSK_STREAM_SIM");
    if (sim && *sim) {
        unsigned a = 0, b = 0;
        if (!strcmp(sim, "card")) a = 3300, b = 82;
        else if (sscanf(sim, "%u,%u", &a, &b) < 1) a = b = 0;
        cfg->sim_fixed_us = a;
        cfg->sim_us_per_kib = b;
    }
#else
    /* EMULATOR testing: Vita3K reads from the host disk; ux0:data/opensk/stream_sim.txt ("fixed_us us_per_kib",
     * e.g. "3300 82") applies the memory-card model so streaming looks like hardware. Delete it after the run. */
    FILE *f = fopen("ux0:data/opensk/stream_sim.txt", "r");
    if (f) {
        unsigned a = 0, b = 0;
        if (fscanf(f, "%u %u", &a, &b) >= 1) {
            cfg->sim_fixed_us = a;
            cfg->sim_us_per_kib = b;
            OSK_LOGW("stream: storage model %u us + %u us/KiB per read (stream_sim.txt)", a, b);
        }
        fclose(f);
    }
#endif
}

OskResult osk_stream_init(const OskStreamConfig *cfg) {
    if (S.initialized) return OSK_ERR_BUSY;
    memset(&S, 0, sizeof S);
    if (cfg) S.cfg = *cfg;
    else osk_stream_default_config(&S.cfg);
    if (S.cfg.max_requests == 0 || S.cfg.max_requests > 65534) S.cfg.max_requests = 256;
    u32 n = S.cfg.max_requests;
    u8 *mem = (u8 *)oskshim_alloc(n * sizeof(StreamReq) + 2 * n * sizeof(u16));
    if (!mem) return OSK_ERR_NOMEM;
    S.reqs = (StreamReq *)mem;
    S.heap = (u16 *)(mem + n * sizeof(StreamReq));
    S.ring = S.heap + n;
    for (u32 i = n; i-- > 0;) {
        S.reqs[i].gen = 1;
        S.reqs[i].heap_pos = -1;
        S.reqs[i].next_free = S.free_head;
        S.free_head = (u16)(i + 1);
    }
    S.stats.free_requests = n;
    oskshim_mutex_init(&S.lock);
    oskshim_sema_init(&S.wake, 0);
    S.window_start_us = oskshim_time_us();
    S.initialized = 1;
    if (oskshim_thread_create(&S.thread, "osk_io", io_thread, NULL, S.cfg.io_priority, S.cfg.io_core_mask,
                              S.cfg.io_stack_size) != OSK_OK) {
        OSK_LOGE("stream: IO thread creation failed");
        oskshim_sema_destroy(&S.wake);
        oskshim_mutex_destroy(&S.lock);
        oskshim_free(S.reqs);
        S.initialized = 0;
        return OSK_ERR_GENERIC;
    }
    return OSK_OK;
}

void osk_stream_shutdown(void) {
    if (!S.initialized) return;
    prof_dump();
    oskshim_mutex_lock(&S.lock);
    S.shutdown = 1;
    oskshim_mutex_unlock(&S.lock);
    oskshim_sema_signal(&S.wake);
    oskshim_thread_join(&S.thread);
    oskshim_sema_destroy(&S.wake);
    oskshim_mutex_destroy(&S.lock);
    oskshim_free(S.reqs);
    memset(&S, 0, sizeof S);
}

OskStreamId osk_stream_request_entry(const OskPak *pak, const OskPakEntry *e, u32 offset, void *dst, u32 size,
                                     u32 priority, OskStreamCallback cb, void *user) {
    if (!S.initialized || !pak || !e || !dst) return 0;
    if (e->flags & OSK_PAK_F_LZ4) {
        OSK_LOGE("stream: compressed payloads unsupported (key %016llx)", (unsigned long long)e->key);
        return 0;
    }
    if (size == 0) size = e->size - (offset < e->size ? offset : e->size);
    if ((u64)offset + size > e->size || size == 0) {
        OSK_LOGE("stream: range %u+%u outside payload of %u (key %016llx)", offset, size, e->size,
                 (unsigned long long)e->key);
        return 0;
    }
    oskshim_mutex_lock(&S.lock);
    if (!S.free_head) {
        oskshim_mutex_unlock(&S.lock);
        return 0;
    }
    u16 idx = (u16)(S.free_head - 1);
    StreamReq *r = &S.reqs[idx];
    S.free_head = r->next_free;
    S.stats.free_requests--;
    r->offset = e->offset + offset;
    r->seq = S.seq++;
    r->t_request = oskshim_time_us();
    r->file = (OskShimFile *)&pak->file;
    r->dst = dst;
    r->cb = cb;
    r->user = user;
    r->size = size;
    r->priority = priority;
    r->result = 0;
    r->cancelled = 0;
    r->state = REQ_QUEUED;
    heap_push(idx);
    S.stats.requests_total++;
    if (S.heap_count > S.stats.max_queue_depth) S.stats.max_queue_depth = S.heap_count;
    OskStreamId id = make_id(idx);
    oskshim_mutex_unlock(&S.lock);
    oskshim_sema_signal(&S.wake);
    return id;
}

OskStreamId osk_stream_request_range(u64 key, u32 offset, void *dst, u32 size, u32 priority, OskStreamCallback cb,
                                     void *user) {
    OskPak *pak;
    const OskPakEntry *e = osk_assets_find(key, &pak);
    if (!e) return 0;
    return osk_stream_request_entry(pak, e, offset, dst, size, priority, cb, user);
}

OskStreamId osk_stream_request(u64 key, void *dst, u32 size, u32 priority, OskStreamCallback cb, void *user) {
    return osk_stream_request_range(key, 0, dst, size, priority, cb, user);
}

int osk_stream_cancel(OskStreamId id) {
    if (!S.initialized) return -1;
    oskshim_mutex_lock(&S.lock);
    u16 idx;
    StreamReq *r = lookup(id, &idx);
    int ret = -1;
    if (r) {
        if (r->state == REQ_QUEUED) {
            heap_remove((u32)r->heap_pos);
            req_free(idx);
            ret = 1;
        } else {
            r->cancelled = 1;
            ret = 0;
        }
        S.stats.cancelled_total++;
    }
    oskshim_mutex_unlock(&S.lock);
    return ret;
}

void osk_stream_set_priority(OskStreamId id, u32 priority) {
    if (!S.initialized) return;
    oskshim_mutex_lock(&S.lock);
    u16 idx;
    StreamReq *r = lookup(id, &idx);
    if (r && r->state == REQ_QUEUED && r->priority != priority) {
        r->priority = priority;
        u32 pos = (u32)r->heap_pos;
        heap_up(pos);
        heap_down((u32)r->heap_pos);
    }
    oskshim_mutex_unlock(&S.lock);
}

/* T-P4: HARDWARE stream-zone spikes (8-18 ms in runs 2/3) are not visible on HOST or EMULATOR: log the slow
 * callback (address + reference address of osk_stream_pump, symbolise offline: addr - ref + nm(osk_stream_pump)) or
 * the slow lock wait, so the next hardware run names the culprit. Main thread only. */
static void slow_event(const char *what, OskStreamCallback cb, u32 us, u32 size, int res) {
    if (++S.stats.slow_events > 64) return;
    OSK_LOGW("stream: slow %s %u us (cb %p ref %p, %u B, result %d)", what, us, (void *)(uintptr_t)cb,
             (void *)(uintptr_t)&osk_stream_pump, size, res);
}

u32 osk_stream_pump(u32 budget_us) {
    if (!S.initialized) return 0;
    u64 t0 = oskshim_time_us();
    u32 ran = 0, max_cb = 0, max_lock = 0;
    for (;;) {
        u64 tl = oskshim_time_us();
        oskshim_mutex_lock(&S.lock);
        u32 lus = (u32)(oskshim_time_us() - tl);
        if (lus > max_lock) max_lock = lus;
        if (lus >= OSK_STREAM_SLOW_US) slow_event("lock wait", NULL, lus, 0, 0);
        if (S.ring_count == 0) {
            oskshim_mutex_unlock(&S.lock);
            break;
        }
        u16 idx = S.ring[S.ring_head];
        S.ring_head = (S.ring_head + 1) % S.cfg.max_requests;
        S.ring_count--;
        StreamReq *r = &S.reqs[idx];
        OskStreamId id = make_id(idx);
        OskStreamCallback cb = r->cb;
        void *user = r->user, *dst = r->dst;
        u32 size = r->size;
        OskResult res = r->cancelled ? OSK_STREAM_CANCELLED : (OskResult)r->result;
        req_free(idx);
        S.stats.completed_total++;
        oskshim_mutex_unlock(&S.lock);
        u64 tc = oskshim_time_us();
        if (cb) cb(user, id, res, dst, size);
        u64 te = oskshim_time_us();
        u32 cus = (u32)(te - tc);
        if (cus > max_cb) max_cb = cus;
        if (cus >= OSK_STREAM_SLOW_US) slow_event("callback", cb, cus, size, (int)res);
        prof_add(cb, cus);
        ran++;
        if (te - t0 >= budget_us) break;
    }
    u64 now = oskshim_time_us();
    oskshim_mutex_lock(&S.lock);
    if (now - S.window_start_us >= 1000000u) {
        S.stats.bytes_per_sec = (f32)((double)(S.stats.bytes_total - S.window_bytes) * 1e6 /
                                      (double)(now - S.window_start_us));
        S.window_bytes = S.stats.bytes_total;
        S.window_start_us = now;
    }
    if (S.stats.io_busy_us)
        S.stats.busy_bytes_per_sec = (f32)((double)S.stats.bytes_total * 1e6 / (double)S.stats.io_busy_us);
    oskshim_mutex_unlock(&S.lock);
    S.stats.last_pump_callbacks = ran;
    S.stats.last_pump_us = (u32)(now - t0);
    S.stats.last_pump_max_cb_us = max_cb;
    if (max_cb > S.stats.max_cb_us) S.stats.max_cb_us = max_cb;
    S.stats.last_pump_lock_us = max_lock;
    if (max_lock > S.stats.max_lock_us) S.stats.max_lock_us = max_lock;
    return ran;
}

void osk_stream_pause(int paused) {
    if (!S.initialized) return;
    oskshim_mutex_lock(&S.lock);
    S.paused = paused;
    oskshim_mutex_unlock(&S.lock);
    if (!paused) oskshim_sema_signal(&S.wake);
}

int osk_stream_initialized(void) { return S.initialized; }

int osk_stream_idle(void) {
    if (!S.initialized) return 1;
    oskshim_mutex_lock(&S.lock);
    int idle = S.heap_count == 0 && S.in_flight == 0 && S.ring_count == 0;
    oskshim_mutex_unlock(&S.lock);
    return idle;
}

const OskStreamStats *osk_stream_stats(void) {
    if (S.initialized) {
        oskshim_mutex_lock(&S.lock);
        S.stats.queued = S.heap_count;
        S.stats.in_flight = S.in_flight;
        S.stats.completed_pending = S.ring_count;
        oskshim_mutex_unlock(&S.lock);
    }
    return &S.stats;
}
