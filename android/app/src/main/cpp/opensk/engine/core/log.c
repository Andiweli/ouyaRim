#include "core/log.h"
#include "core/os.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define LOG_LINE_MAX 512
#define LOG_BUF_SIZE (16 * 1024)
#define LOG_FLUSH_US 1000000u
#define LOG_WRITER_POLL_US 20000u
#define g_log_hold 0

/* Two buffers: lines go into bufs[cur]. A flush either writes it on the calling thread (sync mode) or, in async
 * mode (T-P3), hands it to the writer thread and continues in the other buffer. HARDWARE run 2: a synchronous
 * flush to the memory card blocked the game thread 12-16 ms (gaps between consecutive log lines). */
static struct {
    OskOsLock lock;
    int min_level;
    int fd;
    int sink_chosen; /* 0 = default path not tried yet */
    u32 used;
    u64 last_flush_us;
    int cur;
    int async;                 /* writer thread running */
    atomic_int wpending;       /* 1 = bufs[cur ^ 1] holds wused bytes for the writer */
    u32 wused;
    OskLogStats stats;
    char bufs[2][LOG_BUF_SIZE];
} g_log = { .min_level = OSK_LOG_INFO, .fd = -1 };

static void drain_writer_locked(void);

/* Writes on the calling thread (after any handed-off buffer, so lines stay in order); the wait counts as blocking. */
static void write_blocking(const char *data, u32 n)
{
    u64 t0 = osk_os_time_us();
    drain_writer_locked();
    osk_os_file_write(g_log.fd, data, n);
    u32 us = (u32)(osk_os_time_us() - t0);
    g_log.stats.blocking_flushes++;
    g_log.stats.blocking_us += us;
    if (us > g_log.stats.max_blocking_us)
        g_log.stats.max_blocking_us = us;
}

/* `must` = the buffer has to be emptied now (it is full, an error line, or the caller drains): if the writer is
 * still busy with the other buffer, wait for it and write on this thread. Otherwise a busy writer defers the flush. */
static void flush_locked_ex(int must)
{
    if (g_log.fd >= 0 && g_log.used) {
        if (g_log.async) {
            if (!atomic_load_explicit(&g_log.wpending, memory_order_acquire)) {
                g_log.wused = g_log.used;
                g_log.cur ^= 1;
                atomic_store_explicit(&g_log.wpending, 1, memory_order_release);
                g_log.stats.handoffs++;
            } else if (must) {
                write_blocking(g_log.bufs[g_log.cur], g_log.used);
            } else {
                return; /* writer busy: keep accumulating, try again later */
            }
        } else {
            write_blocking(g_log.bufs[g_log.cur], g_log.used);
        }
        g_log.stats.flushes++;
    }
    g_log.used = 0;
    g_log.last_flush_us = osk_os_time_us();
}

static void flush_locked(void) { flush_locked_ex(1); }

/* Waits (lock held) until the writer has written the handed-off buffer. */
static void drain_writer_locked(void)
{
    const u64 t0 = osk_os_time_us();
    while (g_log.async && atomic_load_explicit(&g_log.wpending, memory_order_acquire)) {
        osk_os_sleep_us(1000);
        /* Seen once in the Amiga emulator: the writer never ran again, and the game waited for it for ever. A log is not worth
         * that: from here on lines are written directly, and what the writer still held is lost. */
        if (osk_os_time_us() - t0 > 3000000u) {
            g_log.async = 0;
            atomic_store_explicit(&g_log.wpending, 0, memory_order_release);
        }
    }
}

static int writer_main(void *arg)
{
    (void)arg;
    for (;;) {
        if (atomic_load_explicit(&g_log.wpending, memory_order_acquire)) {
            /* bufs[cur ^ 1] belongs to the writer until wpending drops; fd changes only after a drain */
            int b = g_log.cur ^ 1;
            if (g_log.fd >= 0)
                osk_os_file_write(g_log.fd, g_log.bufs[b], g_log.wused);
            atomic_store_explicit(&g_log.wpending, 0, memory_order_release);
        } else {
            osk_os_sleep_us(LOG_WRITER_POLL_US);
        }
    }
    return 0;
}

static void open_locked(const char *path)
{
    flush_locked();
    drain_writer_locked();
    if (g_log.fd >= 0)
        osk_os_file_close(g_log.fd);
    g_log.fd = path ? osk_os_file_create(path) : -1;
    g_log.sink_chosen = 1;
}

unsigned g_osk_stats_period = 3600;

void osk_log(int level, const char *fmt, ...)
{
    if (level < g_log.min_level)
        return;
    static const char tags[] = "DIWEF";
    char line[LOG_LINE_MAX];
    u64 now = osk_os_time_us();
    int n = snprintf(line, sizeof line, "[%6u.%03u] %c ", (unsigned)(now / 1000000u),
                     (unsigned)((now / 1000u) % 1000u),
                     tags[level < 0 ? 0 : (level > 4 ? 4 : level)]);
    va_list ap;
    va_start(ap, fmt);
    int m = vsnprintf(line + n, sizeof line - (size_t)n - 1, fmt, ap);
    va_end(ap);
    if (m > 0)
        n += m;
    if (n > (int)sizeof line - 2)
        n = (int)sizeof line - 2; /* truncated */
    line[n++] = '\n';
    line[n] = 0;

    osk_os_lock(&g_log.lock);
    if (!g_log.sink_chosen)
        open_locked(osk_os_default_log_path());
    osk_os_console(level, line);
    if (g_log.fd >= 0) {
        if (g_log.used + (u32)n > LOG_BUF_SIZE)
            flush_locked();
        memcpy(g_log.bufs[g_log.cur] + g_log.used, line, (size_t)n);
        g_log.used += (u32)n;
        if (level >= OSK_LOG_ERROR || (!g_log_hold && now - g_log.last_flush_us >= LOG_FLUSH_US))
            flush_locked_ex(level >= OSK_LOG_ERROR);
    }
    osk_os_unlock(&g_log.lock);
}

void osk_log_set_level(int level)
{
    g_log.min_level = level;
}

void osk_log_set_file(const char *path)
{
    osk_os_lock(&g_log.lock);
    open_locked(path);
    osk_os_unlock(&g_log.lock);
}

void osk_log_flush(void)
{
    osk_os_lock(&g_log.lock);
    flush_locked();
    drain_writer_locked();
    osk_os_unlock(&g_log.lock);
}

void osk_log_tick(void)
{
    osk_os_lock(&g_log.lock);
    if (g_log.used && !g_log_hold && osk_os_time_us() - g_log.last_flush_us >= LOG_FLUSH_US)
        flush_locked_ex(0);
    osk_os_unlock(&g_log.lock);
}


void osk_log_set_async(int on)
{
    osk_os_lock(&g_log.lock);
    if (on && !g_log.async) {
        flush_locked();
        if (osk_os_thread_start("osk_log_writer", writer_main, NULL) == 0)
            g_log.async = 1;
    }
    osk_os_unlock(&g_log.lock);
}

const OskLogStats *osk_log_stats(void)
{
    return &g_log.stats;
}

void osk_log_shutdown(void)
{
    osk_os_lock(&g_log.lock);
    open_locked(NULL);
    osk_os_unlock(&g_log.lock);
}

void osk_assert_fail(const char *expr, const char *file, int line)
{
    osk_log(OSK_LOG_FATAL, "ASSERT FAILED: %s (%s:%d)", expr, file, line);
    osk_log_flush();
    abort();
}
