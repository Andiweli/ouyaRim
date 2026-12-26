/* Frame profiler: named nested zones, counters, rolling frame-time statistics, hitch detection,
 * CSV (one row per frame) and JSON (summary) export. No allocation: per-frame history goes into
 * memory the caller provides to osk_prof_init.
 *
 * Zones and counters are main-thread only: calls from other threads are ignored (the thread that
 * calls osk_prof_frame_begin owns the profiler). Zone times are inclusive.
 * frame_ms = time between consecutive osk_prof_frame_end calls (includes vsync wait);
 * cpu_ms   = osk_prof_frame_begin .. osk_prof_frame_end. */
#ifndef OSK_CORE_PROFILE_H
#define OSK_CORE_PROFILE_H

#include <osk/types.h>

#define OSK_PROF_MAX_ZONES 32
#define OSK_PROF_MAX_COUNTERS 32
#define OSK_PROF_MAX_DEPTH 16
#define OSK_PROF_WINDOW 600       /* frames in the rolling statistics window */
#define OSK_PROF_HITCH_FACTOR 1.5f /* hitch: frame > factor * rolling median */
#define OSK_PROF_FREEZE_US 60000u  /* a frame this slow is logged with the zones that took the time */
#define OSK_PROF_HITCH_WARMUP 30   /* frames before hitches are reported */

typedef struct OskFrameStats {
    u32 frames;
    f32 avg_ms, median_ms, p95_ms, p99_ms, min_ms, max_ms;
    f32 low1_ms; /* mean of the slowest 1% of frames (at least one frame) */
    f32 avg_fps, low1_fps;
    u32 hitches; /* frames > 1.5 * median of the same set */
} OskFrameStats;

/* Monotonic microseconds. */
u64 osk_time_us(void);

/* `mem` (may be NULL) keeps the most recent frames for CSV export; about 270 bytes per frame.
 * Returns the number of frames that fit. Also resets all data. */
u32 osk_prof_init(void *mem, size_t size);
void osk_prof_reset(void);
/* Replaces the clock used for zones and frames (tests). NULL restores osk_time_us. */
void osk_prof_set_clock(u64 (*clock_us)(void));

void osk_prof_frame_begin(void);
void osk_prof_frame_end(void);

/* `name` must stay valid for the process lifetime. Returns 0 if the table is full. */
u32 osk_prof_zone_id(const char *name);
void osk_prof_zone_begin(u32 id);
void osk_prof_zone_end(void);

/* `name` must be a string literal (the id is cached per call site). */
#define OSK_ZONE_BEGIN(name)                           \
    do {                                               \
        static u32 osk_zone_id_;                       \
        if (!osk_zone_id_)                             \
            osk_zone_id_ = osk_prof_zone_id(name);     \
        osk_prof_zone_begin(osk_zone_id_);             \
    } while (0)
#define OSK_ZONE_END() osk_prof_zone_end()

/* Sets the value of a counter for the current frame. */
void osk_prof_counter(const char *name, double value);

/* Statistics over an arbitrary set of frame times. `sorted_us` must be ascending. */
void osk_prof_stats_from_sorted(const u32 *sorted_us, u32 n, OskFrameStats *out);
/* Same, for unsorted input; `scratch` holds n entries. */
void osk_prof_stats_compute(const u32 *us, u32 n, u32 *scratch, OskFrameStats *out);

/* Rolling window statistics. */
void osk_prof_get_stats(OskFrameStats *out);
u32 osk_prof_total_frames(void);
u32 osk_prof_total_hitches(void);
int osk_prof_last_was_hitch(void);
f32 osk_prof_last_frame_ms(void);
/* cpu_ms of the last completed frame: osk_prof_frame_begin .. osk_prof_frame_end (0 before the first
 * frame). Includes any wait the caller does between those calls (e.g. a display-buffer/vsync wait inside
 * the gfx zone on the Vita); exclude such waits with zones if they matter. */
f32 osk_prof_last_cpu_ms(void);
/* Time of a zone in the last completed frame, 0 if unknown. */
f32 osk_prof_zone_last_ms(const char *name);

OskResult osk_prof_export_csv(const char *path);
OskResult osk_prof_export_json(const char *path);
/* Logs a short summary. */
void osk_prof_report(void);

#endif
