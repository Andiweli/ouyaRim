#include "core/log.h"
#include "core/os.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define LOG_LINE_MAX 512
#define LOG_BUF_SIZE (16 * 1024)
#define LOG_FLUSH_US 1000000u

static struct {
    OskOsLock lock;
    int min_level;
    int fd;
    int sink_chosen; /* 0 = default path not tried yet */
    u32 used;
    u64 last_flush_us;
    char buf[LOG_BUF_SIZE];
} g_log = { .min_level = OSK_LOG_INFO, .fd = -1 };

static void flush_locked(void)
{
    if (g_log.fd >= 0 && g_log.used)
        osk_os_file_write(g_log.fd, g_log.buf, g_log.used);
    g_log.used = 0;
    g_log.last_flush_us = osk_os_time_us();
}

static void open_locked(const char *path)
{
    flush_locked();
    if (g_log.fd >= 0)
        osk_os_file_close(g_log.fd);
    g_log.fd = path ? osk_os_file_create(path) : -1;
    g_log.sink_chosen = 1;
}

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
        memcpy(g_log.buf + g_log.used, line, (size_t)n);
        g_log.used += (u32)n;
        if (level >= OSK_LOG_ERROR || now - g_log.last_flush_us >= LOG_FLUSH_US)
            flush_locked();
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
    osk_os_unlock(&g_log.lock);
}

void osk_log_tick(void)
{
    osk_os_lock(&g_log.lock);
    if (g_log.used && osk_os_time_us() - g_log.last_flush_us >= LOG_FLUSH_US)
        flush_locked();
    osk_os_unlock(&g_log.lock);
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
