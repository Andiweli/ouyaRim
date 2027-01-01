#include "asset/pak_native.h"
#include "asset/stream.h"

#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "asset/asset_shim.h"
#include "asset/pak_internal.h"

#if !defined(OSK_DEVICE)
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
/* T-R2 host IO trace: OSK_STREAM_TRACE=path writes one CSV line per request at osk_stream_shutdown (kept in memory
 * during the run so tracing does not add file IO): read id (requests served by one coalesced read share it), times,
 * pak, key, absolute offset, size, priority, queue depth at issue, merged read span. bench/tools/stream_trace.py
 * summarises it (reads, sizes, seek distances, sequential share, coalescing). */
typedef struct TraceRec {
    u64 key, offset, t_req, t_start, t_end, span_off;
    u32 pak;
    u32 read_id, size, prio, span_size;
    u16 queued, members;
} TraceRec;
static TraceRec *s_trace;
static u32 s_trace_n, s_trace_cap;
static void trace_init(void) {
    s_trace_n = 0;
    if (!getenv("OSK_STREAM_TRACE")) return;
    s_trace_cap = 1u << 20;
    s_trace = (TraceRec *)malloc(sizeof(TraceRec) * s_trace_cap);
    if (!s_trace) s_trace_cap = 0;
}
static TraceRec *trace_add(void) { return s_trace && s_trace_n < s_trace_cap ? &s_trace[s_trace_n++] : NULL; }
/* pak names interned while the request is outstanding (its pak is mounted); the dump runs after unmounts */
static const void *s_trace_files[32];
static char s_trace_names[32][48];
static u32 trace_pak(const void *file) {
    for (u32 i = 0; i < 32; i++) {
        if (s_trace_files[i] == file) return i;
        if (!s_trace_files[i]) {
            const char *pp = osk_pak_path((const OskPak *)file); /* OskShimFile is OskPak's first member */
            const char *b = pp ? strrchr(pp, '/') : NULL;
            snprintf(s_trace_names[i], sizeof s_trace_names[i], "%s", b ? b + 1 : pp ? pp : "?");
            s_trace_files[i] = file;
            return i;
        }
    }
    return 31;
}
static void trace_dump(void);
#else
#define prof_add(fn, us) ((void)0)
#define prof_dump() ((void)0)
#define trace_init() ((void)0)
#define trace_dump() ((void)0)
#endif

enum { REQ_FREE = 0, REQ_QUEUED, REQ_READING, REQ_DONE };

typedef struct StreamReq {
    u64 offset;           /* absolute file offset */
    u64 key;              /* pak key (trace / diagnostics) */
    u64 seq;
    u64 t_request;
    u64 t_start, t_done;  /* T-P5: device read start / end (storage model included), for osk_stream_callback_times */
    OskShimFile *file;
    void *dst;
    OskStreamCallback cb;
    void *user;
    OskStreamIoHook io_hook;
    void *io_user;
    u32 size;
    u32 priority;
    s32 result;
    s32 heap_pos;
    u16 gen;
    u8 state;
    atomic_uchar cancelled;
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
    u8 *bounce;             /* coalesce_max bytes (T-R2), NULL when coalescing is off */
    u32 frame_us;           /* what readings may take between two pumps, 0 = no limit */
    volatile u32 frame_used;
    const void *last_file;  /* IO thread only: end of the previous read (sequential detection) */
    u64 last_end;
    u64 sim_clock;          /* IO thread only: storage-model device clock (end of the last modelled read) */
    u32 read_seq;
    u64 cb_t[3];            /* T-P5: request / read start / read end of the callback being run (main thread) */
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
/* Modelled cost of one separate read of `size` bytes (benefit test for coalescing, T-R2). */
static u64 sep_cost_us(u32 size) {
    u64 t = S.cfg.cost_rand_us + (((u64)size * S.cfg.cost_us_per_kib) >> 10);
    return t > S.cfg.cost_fixed_us ? t : S.cfg.cost_fixed_us;
}

/* A hook changes the bytes it is shown: what another request of the run wants of them has to be read again for that one (the
 * lock and the claw of a claw door are one entry of the pak, and so is a body in two skins). */
static int hook_clash(const StreamReq *c, const u16 *members, u32 n) {
    for (u32 i = 0; i < n; i++) {
        const StreamReq *m = &S.reqs[members[i]];
        if ((c->io_hook || m->io_hook) && c->offset < m->offset + m->size && m->offset < c->offset + c->size) return 1;
    }
    return 0;
}

/* T-R2: with the head request already removed from the heap, add queued requests of the same file whose ranges lie
 * near [*lo, *hi). Greedy: each step takes the candidate with the smallest gap (then the smallest extension) as long
 * as the merged span stays <= coalesce_max, the gap <= coalesce_gap, and reading the bytes the run grows by (gap +
 * candidate) inline is cheaper than the candidate's own read. Members leave the heap. Lock held. Returns the member
 * count (>= 1). */
static u32 gather_members(u16 *members, u64 *lo, u64 *hi, u64 *gap_bytes) {
    u32 n = 1, max_n = S.cfg.coalesce_max_members;
    if (max_n > OSK_STREAM_COALESCE_MAX_MEMBERS) max_n = OSK_STREAM_COALESCE_MAX_MEMBERS;
    const StreamReq *h = &S.reqs[members[0]];
    u64 cmax = S.cfg.coalesce_max;
    if (!S.bounce || h->size >= cmax || max_n < 2) return 1;
    u16 cand[OSK_STREAM_COALESCE_MAX_MEMBERS * 4];
    u32 nc = 0;
    for (u32 i = 0; i < S.heap_count && nc < OSK_ARRAY_COUNT(cand); i++) {
        const StreamReq *c = &S.reqs[S.heap[i]];
        if (c->file != h->file || c->size >= cmax) continue;
        if (c->offset + c->size + cmax <= *lo || c->offset >= *hi + cmax) continue;
        cand[nc++] = S.heap[i];
    }
    while (nc && n < max_n) {
        u32 best = nc;
        u64 best_gap = ~0ull, best_ext = ~0ull;
        for (u32 k = 0; k < nc; k++) {
            const StreamReq *c = &S.reqs[cand[k]];
            /* g = bytes between the run and the candidate, ext = bytes the run grows by (gap included) */
            u64 c0 = c->offset, c1 = c->offset + c->size, g, ext;
            if (c0 >= *hi) g = c0 - *hi, ext = c1 - *hi;
            else if (c1 <= *lo) g = *lo - c1, ext = *lo - c0;
            else g = 0, ext = (c1 > *hi ? c1 - *hi : 0) + (c0 < *lo ? *lo - c0 : 0);
            u64 n0 = c0 < *lo ? c0 : *lo, n1 = c1 > *hi ? c1 : *hi;
            if (g > S.cfg.coalesce_gap || n1 - n0 > cmax || hook_clash(c, members, n)) continue;
            if (((ext * S.cfg.cost_us_per_kib) >> 10) >= sep_cost_us(c->size)) continue;
            if (g < best_gap || (g == best_gap && ext < best_ext)) best = k, best_gap = g, best_ext = ext;
        }
        if (best == nc) break;
        StreamReq *c = &S.reqs[cand[best]];
        if (c->offset < *lo) *lo = c->offset;
        if (c->offset + c->size > *hi) *hi = c->offset + c->size;
        *gap_bytes += best_gap;
        heap_remove((u32)c->heap_pos);
        members[n++] = cand[best];
        cand[best] = cand[--nc];
    }
    return n;
}

static void io_thread(void *arg) {
    (void)arg;
    u16 members[OSK_STREAM_COALESCE_MAX_MEMBERS];
    for (;;) {
        oskshim_mutex_lock(&S.lock);
        while (!S.shutdown && (S.paused || S.heap_count == 0 || (S.frame_us && S.frame_used >= S.frame_us + (S.heap_count < 60u ? S.heap_count : 60u) * 250u))) {
            oskshim_mutex_unlock(&S.lock);
            oskshim_sema_wait(&S.wake);
            oskshim_mutex_lock(&S.lock);
        }
        if (S.shutdown) {
            oskshim_mutex_unlock(&S.lock);
            break;
        }
        u16 idx = S.heap[0];
#if !defined(OSK_DEVICE)
        u32 queued_at_issue = S.heap_count;
#endif
        heap_remove(0);
        StreamReq *r = &S.reqs[idx];
        members[0] = idx;
        u64 lo = r->offset, hi = r->offset + r->size, gap = 0;
        u32 n = gather_members(members, &lo, &hi, &gap);
        u64 t_ready = 0; /* storage model: the read could start once every member was requested */
        for (u32 m = 0; m < n; m++) {
            S.reqs[members[m]].state = REQ_READING;
            if (S.reqs[members[m]].t_request > t_ready) t_ready = S.reqs[members[m]].t_request;
        }
        S.in_flight = n;
        OskShimFile *file = r->file;
        u32 span = (u32)(hi - lo);
        const int use_bounce = (n > 1) || (r->io_hook != NULL && S.bounce != NULL && span <= S.cfg.coalesce_max);
        /* Stage >coalesce_max hooked single reads (e.g. 512..2048 KB meshes) through a temporary cached buffer on the
         * IO thread so io_hook still runs in cached RAM instead of falling back to uncached CDRAM on Core 0. */
        const int want_tmp_stage = !use_bounce && n == 1 && r->io_hook != NULL && span <= (2u << 20);
        u8 *dst = use_bounce ? S.bounce : (u8 *)r->dst;
        u32 delay = S.cfg.debug_read_delay_us;
        int seq = S.last_file == (const void *)file && S.last_end == lo;
        u64 kib_us = ((u64)span * S.cfg.sim_us_per_kib) >> 10, sim_us = 0;
        if (S.cfg.sim_seq_us) {
            sim_us = seq ? S.cfg.sim_seq_us + kib_us : S.cfg.sim_rand_us + kib_us;
            if (!seq && sim_us < S.cfg.sim_fixed_us) sim_us = S.cfg.sim_fixed_us;
        } else if (S.cfg.sim_fixed_us || S.cfg.sim_us_per_kib) {
            sim_us = S.cfg.sim_fixed_us + kib_us;
        }
        oskshim_mutex_unlock(&S.lock);

        u8 *tmp_stage = want_tmp_stage ? (u8 *)oskshim_alloc(span) : NULL;
        if (tmp_stage) dst = tmp_stage;

        u64 t0 = oskshim_time_us();
        if (delay) oskshim_sleep_us(delay);
        s64 got = oskshim_file_read_at(file, dst, span, lo);
        if ((use_bounce || tmp_stage) && got == (s64)span) {
            /* split the staged read back to the requests (and run optional cached-RAM IO hooks before writing CDRAM);
             * a request cancelled meanwhile gets no hook and no copy, its callback says CANCELLED */
            u8 *stage_base = use_bounce ? S.bounce : tmp_stage;
            for (u32 m = 0; m < n; m++) {
                StreamReq *q = &S.reqs[members[m]];
                if (!atomic_load_explicit(&q->cancelled, memory_order_acquire)) {
                    u8 *src = stage_base + (q->offset - lo);
#if OSK_BIG_ENDIAN /* (turned where it goes to: two requests may share bytes of the staged read) */
                    memcpy(q->dst, src, q->size);
                    osk_payload_native(q->dst, q->size);
                    if (q->io_hook) q->io_hook(q->io_user, q->dst, q->size);
                    continue;
#endif
                    if (q->io_hook) q->io_hook(q->io_user, src, q->size);
                    memcpy(q->dst, src, q->size);
                }
            }
        }
        else if (got == (s64)span) osk_payload_native(dst, span);
        if (tmp_stage) oskshim_free(tmp_stage);
        u64 t1 = oskshim_time_us();
        if (sim_us) {
            /* storage model: pad the read to the modelled media time. T-R2: on a deadline clock, so sleep overshoot
             * (macOS: 1.8 ms p50, 4.2 ms p90 per read) is absorbed by the next read while the device stays busy
             * instead of adding to every read: the modelled read starts when the device finished the previous one or
             * when its last member was requested, whichever is later (an idle device restarts the clock). */
            if (S.sim_clock < t_ready) S.sim_clock = t_ready;
            S.sim_clock += sim_us;
            if (t1 < S.sim_clock) {
                oskshim_sleep_us((u32)(S.sim_clock - t1));
                t1 = oskshim_time_us();
            }
        }

        oskshim_mutex_lock(&S.lock);
        S.last_file = file;
        S.last_end = hi;
        S.in_flight = 0;
        S.stats.io_busy_us += t1 - t0;
        S.frame_used += (u32)(t1 - t0);
        S.stats.reads_total++;
        S.stats.seq_reads += (u64)seq;
        if (got == (s64)span) {
            S.stats.device_bytes_total += span;
            S.stats.gap_bytes_total += gap;
        }
        if (n > 1) {
            S.stats.coalesced_reads++;
            S.stats.coalesced_members += n;
        }
        u32 rid = ++S.read_seq;
        for (u32 m = 2; m < n; m++) { /* callbacks of a merged read pump in priority order (the head stays first) */
            u16 x = members[m];
            u32 j = m;
            for (; j > 1 && req_before(&S.reqs[x], &S.reqs[members[j - 1]]); j--) members[j] = members[j - 1];
            members[j] = x;
        }
        for (u32 m = 0; m < n; m++) {
            StreamReq *q = &S.reqs[members[m]];
            q->result = (got == (s64)span) ? OSK_OK : OSK_ERR_IO;
            q->state = REQ_DONE;
            if (q->result == OSK_OK) S.stats.bytes_total += q->size;
            else S.stats.failed_total++;
            S.stats.latency_hist[lat_bucket(t1 - q->t_request)]++;
            q->t_start = t0;
            q->t_done = t1;
            u32 tail = (S.ring_head + S.ring_count) % S.cfg.max_requests;
            S.ring[tail] = members[m];
            S.ring_count++;
#if !defined(OSK_DEVICE)
            TraceRec *tr = trace_add();
            if (tr) {
                tr->key = q->key;
                tr->offset = q->offset;
                tr->t_req = q->t_request;
                tr->t_start = t0;
                tr->t_end = t1;
                tr->span_off = lo;
                tr->pak = trace_pak(file);
                tr->read_id = rid;
                tr->size = q->size;
                tr->prio = q->priority;
                tr->span_size = span;
                tr->queued = (u16)(m == 0 ? queued_at_issue : 0);
                tr->members = (u16)n;
            }
#else
            (void)rid;
#endif
        }
        oskshim_mutex_unlock(&S.lock);
    }
}

#if !defined(OSK_DEVICE)
static void trace_dump(void) {
    const char *path = getenv("OSK_STREAM_TRACE");
    if (!s_trace || !path) return;
    FILE *f = fopen(path, "w");
    if (f) {
        fprintf(f, "read_id,t_req_us,t_start_us,t_end_us,pak,key,offset,size,prio,queued,members,span_off,span_size\n");
        for (u32 i = 0; i < s_trace_n; i++) {
            const TraceRec *t = &s_trace[i];
            fprintf(f, "%u,%llu,%llu,%llu,%s,%016llx,%llu,%u,%u,%u,%u,%llu,%u\n", t->read_id,
                    (unsigned long long)t->t_req, (unsigned long long)t->t_start, (unsigned long long)t->t_end,
                    s_trace_names[t->pak], (unsigned long long)t->key, (unsigned long long)t->offset,
                    t->size, t->prio, t->queued, t->members, (unsigned long long)t->span_off, t->span_size);
        }
        fclose(f);
        fprintf(stderr, "[stream_trace] %u requests -> %s\n", s_trace_n, path);
    }
    free(s_trace);
    s_trace = NULL;
    memset(s_trace_files, 0, sizeof s_trace_files);
}
#endif

/* ---------------- public API ---------------- */
void osk_stream_default_config(OskStreamConfig *cfg) {
    memset(cfg, 0, sizeof *cfg);
    cfg->max_requests = 256;
    /* Keep IO + IO-thread occluder builds off core 1 (owned by osk_render at prio -8) and below job workers (0),
     * while staying above async occlusion (+31), so streaming bursts never preempt frame submission. */
    cfg->io_priority = 8;
    cfg->io_core_mask = 1u << 2;
    cfg->io_stack_size = 16 * 1024;
    /* T-R2 coalescing defaults (HOST card-model sweep 8/256, 32/256, 64/512: 64/512 best on every streaming route):
     * gap <= 64 KiB (the cost rule admits ~37 KiB for a small request: a skipped KiB costs ~85 us on the card, a
     * separate random read >= 3.3 ms), reads <= 512 KiB (~44 ms on the card: bounds the delay a merge adds to the
     * leading request) */
    cfg->coalesce_gap = 64u << 10;
    cfg->coalesce_max = 512u << 10;
    cfg->coalesce_max_members = OSK_STREAM_COALESCE_MAX_MEMBERS;
    cfg->cost_fixed_us = 3300;
    cfg->cost_rand_us = 900;
    cfg->cost_us_per_kib = 85;
#ifndef OSK_DEVICE
    const char *sim = getenv("OSK_STREAM_SIM");
    if (sim && *sim) {
        unsigned a = 0, b = 0, c = 0, d = 0;
        if (!strcmp(sim, "card")) a = 3300, b = 82;
        else if (!strcmp(sim, "cardseq")) a = 3300, b = 85, c = 300, d = 900;
        else if (sscanf(sim, "%u,%u,%u,%u", &a, &b, &c, &d) < 1) a = b = c = d = 0;
        cfg->sim_fixed_us = a;
        cfg->sim_us_per_kib = b;
        cfg->sim_seq_us = c;
        cfg->sim_rand_us = d;
    }
    const char *co = getenv("OSK_STREAM_COALESCE");
    if (co && *co) {
        unsigned g = 0, m = 512;
        if (sscanf(co, "%u,%u", &g, &m) >= 1) {
            cfg->coalesce_gap = g << 10;
            cfg->coalesce_max = m << 10;
        }
    }
#else
    /* EMULATOR testing: Vita3K reads from the host disk; ux0:data/opensk/stream_sim.txt ("fixed_us us_per_kib",
     * e.g. "3300 82") applies the memory-card model so streaming looks like hardware. Delete it after the run. */
    FILE *f = fopen("ux0:data/opensk/stream_sim.txt", "r");
    if (f) {
        unsigned a = 0, b = 0, c = 0, d = 0;
        if (fscanf(f, "%u %u %u %u", &a, &b, &c, &d) >= 1) {
            cfg->sim_fixed_us = a;
            cfg->sim_us_per_kib = b;
            cfg->sim_seq_us = c;
            cfg->sim_rand_us = d;
            OSK_LOGW("stream: storage model %u us + %u us/KiB per read, seq %u rand %u (stream_sim.txt)", a, b, c, d);
        }
        fclose(f);
    }
    /* T-R2 A/B: ux0:data/opensk/stream_coalesce.txt = "gap_kib [max_kib]" ("0" = coalescing off) */
    f = fopen("ux0:data/opensk/stream_coalesce.txt", "r");
    if (f) {
        unsigned g = 0, m = 512;
        if (fscanf(f, "%u %u", &g, &m) >= 1) {
            cfg->coalesce_gap = g << 10;
            cfg->coalesce_max = m << 10;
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
    if (S.cfg.coalesce_gap && S.cfg.coalesce_max >= 4096) {
        S.bounce = (u8 *)oskshim_alloc(S.cfg.coalesce_max);
        if (!S.bounce) OSK_LOGW("stream: no memory for the %u KiB coalescing buffer: coalescing off", S.cfg.coalesce_max >> 10);
    }
    OSK_LOGI("stream: coalescing %s (gap %u KiB, max %u KiB)", S.bounce ? "on" : "off", S.cfg.coalesce_gap >> 10,
             S.cfg.coalesce_max >> 10);
    trace_init();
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
        oskshim_free(S.bounce);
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
    oskshim_free(S.bounce);
    trace_dump();
    memset(&S, 0, sizeof S);
}

OskStreamId osk_stream_request_entry_hook(const OskPak *pak, const OskPakEntry *e, u32 offset, void *dst, u32 size,
                                          u32 priority, OskStreamCallback cb, void *user, OskStreamIoHook io_hook,
                                          void *io_user) {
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
    r->key = e->key;
    r->seq = S.seq++;
    r->t_request = oskshim_time_us();
    r->file = (OskShimFile *)&pak->file;
    r->dst = dst;
    r->cb = cb;
    r->user = user;
    r->io_hook = io_hook;
    r->io_user = io_user;
    r->size = size;
    r->priority = priority;
    r->result = 0;
    atomic_store_explicit(&r->cancelled, 0, memory_order_relaxed);
    r->state = REQ_QUEUED;
    heap_push(idx);
    S.stats.requests_total++;
    if (S.heap_count > S.stats.max_queue_depth) S.stats.max_queue_depth = S.heap_count;
    OskStreamId id = make_id(idx);
    oskshim_mutex_unlock(&S.lock);
    oskshim_sema_signal(&S.wake);
    return id;
}

OskStreamId osk_stream_request_entry(const OskPak *pak, const OskPakEntry *e, u32 offset, void *dst, u32 size,
                                     u32 priority, OskStreamCallback cb, void *user) {
    return osk_stream_request_entry_hook(pak, e, offset, dst, size, priority, cb, user, NULL, NULL);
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
            atomic_store_explicit(&r->cancelled, 1, memory_order_release);
            ret = 0;
        }
        S.stats.cancelled_total++;
    }
    oskshim_mutex_unlock(&S.lock);
    return ret;
}

int osk_stream_cancel_queued(OskStreamId id) {
    if (!S.initialized) return -1;
    oskshim_mutex_lock(&S.lock);
    u16 idx;
    StreamReq *r = lookup(id, &idx);
    int ret = -1;
    if (r) {
        ret = 0;
        if (r->state == REQ_QUEUED) {
            heap_remove((u32)r->heap_pos);
            req_free(idx);
            S.stats.cancelled_total++;
            ret = 1;
        }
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

void osk_stream_set_frame_budget(u32 us) { S.frame_us = us; }
u32 osk_stream_pump(u32 budget_us) {
    if (!S.initialized) return 0;
    u64 t0 = oskshim_time_us();
    if (S.frame_used) {
        oskshim_mutex_lock(&S.lock);
        const int waits = S.heap_count != 0; /* (whatever the limit is now: it may wait at the one before) */
        S.frame_used = 0;
        oskshim_mutex_unlock(&S.lock);
        if (waits) oskshim_sema_signal(&S.wake);
    }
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
        OskResult res = atomic_load_explicit(&r->cancelled, memory_order_acquire) ? OSK_STREAM_CANCELLED : (OskResult)r->result;
        S.cb_t[0] = r->t_request;
        S.cb_t[1] = r->t_start;
        S.cb_t[2] = r->t_done;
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
    S.cb_t[0] = S.cb_t[1] = S.cb_t[2] = 0;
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

void osk_stream_callback_times(u64 *t_request, u64 *t_start, u64 *t_done) {
    if (t_request) *t_request = S.cb_t[0];
    if (t_start) *t_start = S.cb_t[1];
    if (t_done) *t_done = S.cb_t[2];
}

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
