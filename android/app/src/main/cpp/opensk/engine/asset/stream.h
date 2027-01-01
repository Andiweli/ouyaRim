/* Asynchronous payload streaming (engine/asset, owner D).
 *
 * One dedicated IO thread serves a bounded priority queue (fixed request pool, no allocation after
 * init). Each request is ONE positional read of a pak payload (or a byte range of it) directly into
 * a caller-provided destination - typically GPU-visible memory from OskGpuApi *_alloc - so there
 * is no bounce buffer and no copy. Completion callbacks never run on the IO thread: they are queued
 * and executed on the main thread by osk_stream_pump(budget_us), which stops once the time budget
 * is used (at least one callback runs per call if any are ready, guaranteeing progress).
 *
 * Priority: HIGHER value = served first; FIFO among equal priorities.
 * All functions except the IO thread itself are MAIN-THREAD ONLY.
 */
#ifndef OSK_ASSET_STREAM_H
#define OSK_ASSET_STREAM_H

#include "asset/pak.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef u32 OskStreamId; /* 0 = invalid */

/* Result passed to a callback whose request was cancelled after the read had started (or finished
 * but not yet been pumped). The destination is no longer touched by the IO thread; free it. */
#define OSK_STREAM_CANCELLED ((OskResult)-100)

typedef void (*OskStreamCallback)(void *user, OskStreamId id, OskResult result, void *dst, u32 size);
/* Optional IO-thread post-read hook invoked on writable cached staging memory (S.bounce) before copying to uncached GPU dst. */
typedef void (*OskStreamIoHook)(void *user, void *cached_data, u32 size);

#define OSK_STREAM_LAT_BUCKETS 12 /* [0] <1 ms, [i] <2^i ms, [11] >= 1024 ms */

typedef struct OskStreamConfig {
    u32 max_requests;        /* request pool size (<= 65534); default 256 */
    int io_priority;         /* shim thread priority (<0 = higher than default) */
    u32 io_core_mask;        /* default: core 1 */
    u32 io_stack_size;
    u32 debug_read_delay_us; /* tests: simulated media latency per read */
    /* T-S1 storage model (HOST simulation of the Vita memory card): each read takes at least
     * sim_fixed_us + size_KiB * sim_us_per_kib (the IO thread sleeps the difference). HARDWARE hwcal 0.3.0 random
     * reads fit ~3300 us + ~82 us/KiB (4 KiB 3.3 ms, 64 KiB 6.8 ms, 256 KiB 22.7 ms, 1 MiB 87.9 ms). Host builds read
     * the env var OSK_STREAM_SIM="fixed_us,us_per_kib" (or "card" = 3300,82) in osk_stream_default_config. 0 = off. */
    u32 sim_fixed_us;
    u32 sim_us_per_kib;
    /* T-R2 sequential-aware storage model (0 = off: every read costs sim_fixed_us + size * sim_us_per_kib). When
     * sim_seq_us != 0 a read that starts exactly where the previous read of the same file ended costs
     * sim_seq_us + size * sim_us_per_kib, any other read max(sim_fixed_us, sim_rand_us + size * sim_us_per_kib).
     * OSK_STREAM_SIM=cardseq = 3300,85,300,900 fits both hwcal 0.3.0 series (sequential 4 KiB..1 MiB requests
     * 0.59/1.82/6.0/22.0/87.4 ms, random 3.3/3.4/6.8/22.7/87.9 ms) within ~6%. */
    u32 sim_seq_us;
    u32 sim_rand_us;
    /* T-R2 read coalescing: the IO thread merges queued requests of the same pak whose byte ranges lie within
     * coalesce_gap bytes of the run being built into ONE read of at most coalesce_max bytes (into a bounce buffer,
     * then copied to each destination). The highest-priority request always leads; a neighbour joins only when
     * reading it (plus the gap) inline is cheaper than its own read under the cost model below. coalesce_gap 0 =
     * off. Host: OSK_STREAM_COALESCE="gap_kib,max_kib" ("0" = off); Vita: ux0:data/opensk/stream_coalesce.txt. */
    u32 coalesce_gap;
    u32 coalesce_max;
    u32 coalesce_max_members; /* <= OSK_STREAM_COALESCE_MAX_MEMBERS */
    u32 cost_fixed_us;        /* benefit test: a separate read costs max(cost_fixed_us, cost_rand_us + KiB * us) */
    u32 cost_rand_us;
    u32 cost_us_per_kib;
} OskStreamConfig;

#define OSK_STREAM_COALESCE_MAX_MEMBERS 32

typedef struct OskStreamStats {
    u32 queued;              /* waiting in the priority queue */
    u32 in_flight;           /* being read by the IO thread (0, 1, or the members of a coalesced read) */
    u32 completed_pending;   /* read done, callback not yet pumped */
    u32 free_requests;
    u32 max_queue_depth;
    u64 requests_total;
    u64 completed_total;
    u64 cancelled_total;
    u64 failed_total;
    u64 bytes_total;
    u64 io_busy_us;          /* time spent inside read calls */
    f32 bytes_per_sec;       /* delivered throughput over the last >= 1 s window (pump-updated) */
    f32 busy_bytes_per_sec;  /* bytes_total / io_busy_us: raw device throughput while reading */
    u32 latency_hist[OSK_STREAM_LAT_BUCKETS]; /* request -> read complete */
    u32 last_pump_callbacks;
    u32 last_pump_us;
    u32 last_pump_max_cb_us; /* T-P4: slowest single completion callback of the last pump / of the session */
    u32 max_cb_us;
    u32 last_pump_lock_us;   /* T-P4: longest wait for the queue lock in the last pump / of the session (IO thread
                                held it: preempted or slow queue work) */
    u32 max_lock_us;
    u32 slow_events;         /* callbacks or lock waits >= OSK_STREAM_SLOW_US (each logged, first 64) */
    /* T-R2: physical reads (a coalesced read counts once), reads that merged >= 2 requests, the requests they served,
     * bytes read from the device (requested bytes + gaps; bytes_total counts requested bytes only), gap bytes, and
     * reads that started exactly where the previous read of the same pak ended. */
    u64 reads_total;
    u64 coalesced_reads;
    u64 coalesced_members;
    u64 device_bytes_total;
    u64 gap_bytes_total;
    u64 seq_reads;
} OskStreamStats;

/* T-P4: a completion callback or queue-lock wait this long is logged as "stream: slow ..." with the callback address
 * and a reference address (osk_stream_pump) for offline symbolisation against the ELF. */
#define OSK_STREAM_SLOW_US 3000u

void osk_stream_default_config(OskStreamConfig *cfg);
OskResult osk_stream_init(const OskStreamConfig *cfg);
/* Owners must have cancelled/drained their requests; leftover callbacks are dropped. */
void osk_stream_shutdown(void);

/* Read the whole payload of `key` (size 0 = entry size; otherwise must be <= entry size) into dst.
 * Returns 0 if the key is missing, the pool is full or the payload is compressed (unsupported). */
OskStreamId osk_stream_request(u64 key, void *dst, u32 size, u32 priority, OskStreamCallback cb, void *user);
/* Read bytes [offset, offset+size) of the payload. */
OskStreamId osk_stream_request_range(u64 key, u32 offset, void *dst, u32 size, u32 priority, OskStreamCallback cb,
                                     void *user);
/* Same with an already looked-up entry (avoids a second TOC search). */
OskStreamId osk_stream_request_entry(const OskPak *pak, const OskPakEntry *e, u32 offset, void *dst, u32 size,
                                     u32 priority, OskStreamCallback cb, void *user);
/* Same as osk_stream_request_entry, with an optional IO-thread hook on cached staging memory (when <= coalesce_max). */
OskStreamId osk_stream_request_entry_hook(const OskPak *pak, const OskPakEntry *e, u32 offset, void *dst, u32 size,
                                          u32 priority, OskStreamCallback cb, void *user, OskStreamIoHook io_hook,
                                          void *io_user);

/* 1  = removed before the read started: no callback will run, dst is untouched (free it now).
 * 0  = read started/finished: the callback WILL run with OSK_STREAM_CANCELLED; free dst there.
 * -1 = unknown/stale id. */
int osk_stream_cancel(OskStreamId id);
/* Like osk_stream_cancel, but a read that already started is left alone (not flagged): 1 = removed (no callback),
 * 0 = in flight or done (the callback runs with the real result), -1 = unknown/stale id. */
int osk_stream_cancel_queued(OskStreamId id);
void osk_stream_set_priority(OskStreamId id, u32 priority);

/* Runs completion callbacks on the calling (main) thread until budget_us is spent. Returns count. */
u32 osk_stream_pump(u32 budget_us);
/* On a machine with one processor every reading is time taken from the frame: from now on readings may take about so many us
 * between two pumps, more while many wait. 0 = no limit (loading screens). */
void osk_stream_set_frame_budget(u32 us);

/* Test/loading-screen control: while paused the IO thread starts no new reads. */
void osk_stream_pause(int paused);
/* T-P5: inside a completion callback run by osk_stream_pump: the request's issue time, device read start and read end
 * (oskshim_time_us; with the HOST storage model the end includes the modelled media time). 0 outside a callback. */
void osk_stream_callback_times(u64 *t_request, u64 *t_start, u64 *t_done);
/* T-P4: 1 after osk_stream_init (and before shutdown): callers with a synchronous fallback (tools, tests) check it. */
int osk_stream_initialized(void);
/* 1 when nothing is queued, in flight or awaiting pump. */
int osk_stream_idle(void);
const OskStreamStats *osk_stream_stats(void);

#ifdef __cplusplus
}
#endif
#endif
