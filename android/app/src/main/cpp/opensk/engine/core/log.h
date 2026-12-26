/* Logging and assertions. Thread safe. No heap allocation.
 * Vita: buffered file sink ux0:data/opensk/log.txt (flushed about once per second and on errors; async writer
 * thread when osk_log_set_async(1))
 * plus sceClibPrintf. Host: stdout (stderr for warnings and errors). */
#ifndef OSK_CORE_LOG_H
#define OSK_CORE_LOG_H

#include <osk/types.h>

typedef enum OskLogLevel {
    OSK_LOG_DEBUG = 0,
    OSK_LOG_INFO = 1,
    OSK_LOG_WARN = 2,
    OSK_LOG_ERROR = 3,
    OSK_LOG_FATAL = 4
} OskLogLevel;

#if defined(__GNUC__)
#define OSK_PRINTF_FMT(f, a) __attribute__((format(printf, f, a)))
#else
#define OSK_PRINTF_FMT(f, a)
#endif

void osk_log(int level, const char *fmt, ...) OSK_PRINTF_FMT(2, 3);

/* Messages below `level` are dropped. Default OSK_LOG_INFO. */
void osk_log_set_level(int level);

/* Opens (truncates) the file sink. NULL closes it. Without a call, Vita opens
 * ux0:data/opensk/log.txt on first use and host writes no file. */
void osk_log_set_file(const char *path);

/* Writes buffered lines to the file sink. */
void osk_log_flush(void);

/* Flushes if more than a second passed since the last flush (osk_prof_frame_end calls it; call it
 * from any other long-running loop). */
void osk_log_tick(void);

/* Frames between the periodic statistics blocks (profiler zones, renderer / HUD / combat counters). Formatting them costs
 * ~3 ms on HARDWARE, a missed vblank each time in the cities: rare by default (one per minute at 60 fps), 300 with
 * ux0:data/opensk/stats_log.txt. */
extern unsigned g_osk_stats_period;

/* T-P3: async file sink. on = 1 starts a low-priority writer thread: flushes from logging threads hand the
 * buffer over instead of writing the file (a 16 KB write to the Vita memory card blocked the game thread 12-16 ms
 * on HARDWARE). Lines still reach the file within ~1 s; errors are handed over at once; osk_log_flush and
 * osk_log_shutdown drain the writer (synchronous). Only a full buffer while the writer is busy writes on the
 * caller (counted in blocking_flushes). There is no off switch once started. */
void osk_log_set_async(int on);

/* Cumulative; read from the game thread for per-frame deltas (route CSV). */
typedef struct OskLogStats {
    u32 flushes;           /* buffers emptied */
    u32 handoffs;          /* of which handed to the writer thread */
    u32 blocking_flushes;  /* file writes on the logging thread (sync mode, or full buffer + busy writer) */
    u32 max_blocking_us;
    u64 blocking_us;
} OskLogStats;
const OskLogStats *osk_log_stats(void);

/* Flushes and closes the sink. */
void osk_log_shutdown(void);

/* Logs, flushes and aborts. */
void osk_assert_fail(const char *expr, const char *file, int line);

#define OSK_LOGD(...) osk_log(OSK_LOG_DEBUG, __VA_ARGS__)
#define OSK_LOGI(...) osk_log(OSK_LOG_INFO, __VA_ARGS__)
#define OSK_LOGW(...) osk_log(OSK_LOG_WARN, __VA_ARGS__)
#define OSK_LOGE(...) osk_log(OSK_LOG_ERROR, __VA_ARGS__)

#define OSK_ASSERT(c) ((c) ? (void)0 : osk_assert_fail(#c, __FILE__, __LINE__))

#endif
