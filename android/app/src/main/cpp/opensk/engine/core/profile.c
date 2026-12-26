#include "core/profile.h"
#include "core/log.h"
#include "core/os.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct Row {
    u32 frame;
    f32 frame_ms, cpu_ms;
    u32 hitch;
    f32 zones[OSK_PROF_MAX_ZONES];
    f32 counters[OSK_PROF_MAX_COUNTERS];
} Row;

static struct {
    /* name registries live for the whole process (call sites cache ids) */
    OskOsLock reg_lock;
    const char *zone_names[OSK_PROF_MAX_ZONES];
    const char *counter_names[OSK_PROF_MAX_COUNTERS];
    u32 zone_count, counter_count;

    u64 (*clock)(void);
    u32 owner; /* thread id */

    u32 stack_id[OSK_PROF_MAX_DEPTH];
    u64 stack_t0[OSK_PROF_MAX_DEPTH];
    u32 depth;

    u32 zone_acc[OSK_PROF_MAX_ZONES]; /* us, current frame */
    f32 zone_last[OSK_PROF_MAX_ZONES];
    f32 counter_cur[OSK_PROF_MAX_COUNTERS];

    u64 frame_t0, prev_end;
    u32 total_frames, total_hitches, freezes;
    int last_hitch;
    f32 last_frame_ms, last_cpu_ms;

    u32 window[OSK_PROF_WINDOW]; /* arrival order */
    u32 sorted[OSK_PROF_WINDOW]; /* ascending */
    u32 win_count, win_pos;

    Row *rows;
    u32 row_capacity, row_count, row_pos;
} g_prof;

u64 osk_time_us(void)
{
    return osk_os_time_us();
}

static u64 now_us(void)
{
    return g_prof.clock ? g_prof.clock() : osk_os_time_us();
}

void osk_prof_set_clock(u64 (*clock_us)(void))
{
    g_prof.clock = clock_us;
}

void osk_prof_reset(void)
{
    g_prof.depth = 0;
    g_prof.owner = 0;
    g_prof.total_frames = g_prof.total_hitches = 0;
    g_prof.last_hitch = 0;
    g_prof.last_frame_ms = 0;
    g_prof.last_cpu_ms = 0;
    g_prof.frame_t0 = g_prof.prev_end = 0;
    g_prof.win_count = g_prof.win_pos = 0;
    g_prof.row_count = g_prof.row_pos = 0;
    memset(g_prof.zone_acc, 0, sizeof g_prof.zone_acc);
    memset(g_prof.zone_last, 0, sizeof g_prof.zone_last);
    memset(g_prof.counter_cur, 0, sizeof g_prof.counter_cur);
}

u32 osk_prof_init(void *mem, size_t size)
{
    uintptr_t p = ((uintptr_t)mem + 7u) & ~(uintptr_t)7;
    size_t lost = (size_t)(p - (uintptr_t)mem);
    g_prof.rows = (mem && size > lost) ? (Row *)p : NULL;
    g_prof.row_capacity = g_prof.rows ? (u32)((size - lost) / sizeof(Row)) : 0;
    osk_prof_reset();
    return g_prof.row_capacity;
}

/* Returns 1-based id, 0 if the table is full. */
static u32 find_or_add(const char **names, u32 *count, u32 max, const char *name)
{
    u32 n = *count;
    for (u32 i = 0; i < n; i++)
        if (names[i] == name)
            return i + 1;
    for (u32 i = 0; i < n; i++)
        if (strcmp(names[i], name) == 0)
            return i + 1;
    u32 id = 0;
    osk_os_lock(&g_prof.reg_lock);
    for (u32 i = 0; i < *count; i++)
        if (strcmp(names[i], name) == 0)
            id = i + 1;
    if (!id && *count < max) {
        names[*count] = name;
        id = ++*count;
    }
    osk_os_unlock(&g_prof.reg_lock);
    return id;
}

u32 osk_prof_zone_id(const char *name)
{
    return find_or_add(g_prof.zone_names, &g_prof.zone_count, OSK_PROF_MAX_ZONES, name);
}

static inline int is_owner(void)
{
    return !g_prof.owner || g_prof.owner == osk_os_thread_id();
}

void osk_prof_zone_begin(u32 id)
{
    if (!is_owner())
        return;
    if (g_prof.depth < OSK_PROF_MAX_DEPTH) {
        g_prof.stack_id[g_prof.depth] = id;
        g_prof.stack_t0[g_prof.depth] = now_us();
    }
    g_prof.depth++;
}

void osk_prof_zone_end(void)
{
    if (!is_owner() || !g_prof.depth)
        return;
    u32 d = --g_prof.depth;
    if (d >= OSK_PROF_MAX_DEPTH)
        return;
    u32 id = g_prof.stack_id[d];
    if (id)
        g_prof.zone_acc[id - 1] += (u32)(now_us() - g_prof.stack_t0[d]);
}

void osk_prof_counter(const char *name, double value)
{
    if (!is_owner())
        return;
    u32 id = find_or_add(g_prof.counter_names, &g_prof.counter_count, OSK_PROF_MAX_COUNTERS, name);
    if (id)
        g_prof.counter_cur[id - 1] = (f32)value;
}

void osk_prof_frame_begin(void)
{
    g_prof.owner = osk_os_thread_id();
    g_prof.depth = 0;
    memset(g_prof.zone_acc, 0, sizeof g_prof.zone_acc);
    memset(g_prof.counter_cur, 0, sizeof g_prof.counter_cur);
    g_prof.frame_t0 = now_us();
}

/* First index in sorted[0..n) not less than v. */
static u32 lower_bound(const u32 *a, u32 n, u32 v)
{
    u32 lo = 0, hi = n;
    while (lo < hi) {
        u32 mid = (lo + hi) / 2;
        if (a[mid] < v)
            lo = mid + 1;
        else
            hi = mid;
    }
    return lo;
}

static f32 median_us(const u32 *s, u32 n)
{
    return (n & 1u) ? (f32)s[n / 2] : 0.5f * ((f32)s[n / 2 - 1] + (f32)s[n / 2]);
}

static void window_push(u32 us)
{
    u32 n = g_prof.win_count;
    u32 *s = g_prof.sorted;
    if (n == OSK_PROF_WINDOW) {
        u32 old = lower_bound(s, n, g_prof.window[g_prof.win_pos]);
        memmove(s + old, s + old + 1, (n - old - 1) * sizeof *s);
        n--;
    }
    u32 at = lower_bound(s, n, us);
    memmove(s + at + 1, s + at, (n - at) * sizeof *s);
    s[at] = us;
    g_prof.window[g_prof.win_pos] = us;
    g_prof.win_pos = (g_prof.win_pos + 1) % OSK_PROF_WINDOW;
    g_prof.win_count = n + 1;
}

void osk_prof_frame_end(void)
{
    u64 end = now_us();
    u32 cpu = (u32)(end - g_prof.frame_t0);
    u32 frame = g_prof.prev_end ? (u32)(end - g_prof.prev_end) : cpu;
    g_prof.prev_end = end;
    g_prof.depth = 0;

    int hitch = 0;
    if (g_prof.win_count >= OSK_PROF_HITCH_WARMUP)
        hitch = (f32)frame > OSK_PROF_HITCH_FACTOR * median_us(g_prof.sorted, g_prof.win_count);
    window_push(frame);

    for (u32 i = 0; i < g_prof.zone_count; i++)
        g_prof.zone_last[i] = (f32)g_prof.zone_acc[i] * 0.001f;

    if (g_prof.row_capacity) {
        Row *r = &g_prof.rows[g_prof.row_pos];
        r->frame = g_prof.total_frames;
        r->frame_ms = (f32)frame * 0.001f;
        r->cpu_ms = (f32)cpu * 0.001f;
        r->hitch = (u32)hitch;
        memcpy(r->zones, g_prof.zone_last, sizeof r->zones);
        memcpy(r->counters, g_prof.counter_cur, sizeof r->counters);
        g_prof.row_pos = (g_prof.row_pos + 1) % g_prof.row_capacity;
        if (g_prof.row_count < g_prof.row_capacity)
            g_prof.row_count++;
    }
    g_prof.total_frames++;
    g_prof.total_hitches += (u32)hitch;
    g_prof.last_hitch = hitch;
    g_prof.last_frame_ms = (f32)frame * 0.001f;
    g_prof.last_cpu_ms = (f32)cpu * 0.001f;
    if (frame >= OSK_PROF_FREEZE_US && g_prof.total_frames > OSK_PROF_HITCH_WARMUP && g_prof.freezes++ < 200) {
        char line[192]; /* which part of a frozen frame took the time */
        int n = 0;
        line[0] = 0;
        for (u32 i = 0; i < g_prof.zone_count && n < (int)sizeof line - 40; i++)
            if (g_prof.zone_last[i] >= 5.f)
                n += snprintf(line + n, sizeof line - (size_t)n, " %s %.0f", g_prof.zone_names[i], (double)g_prof.zone_last[i]);
        OSK_LOGI("prof: frame %u took %.0f ms (in the frame %.0f):%s", (unsigned)(g_prof.total_frames - 1), (double)frame * 0.001,
                 (double)cpu * 0.001, line);
    }
    osk_log_tick(); /* keeps the once-per-second log flush going in a quiet frame loop */
}

void osk_prof_stats_from_sorted(const u32 *s, u32 n, OskFrameStats *out)
{
    memset(out, 0, sizeof *out);
    if (!n)
        return;
    out->frames = n;
    u64 sum = 0;
    for (u32 i = 0; i < n; i++)
        sum += s[i];
    f32 med = median_us(s, n);
    /* nearest-rank percentiles: ceil(p * n / 100), 1-based */
    u32 r95 = (u32)(((u64)n * 95 + 99) / 100);
    u32 r99 = (u32)(((u64)n * 99 + 99) / 100);
    u32 slow = (n + 99) / 100;
    u64 slow_sum = 0;
    for (u32 i = n - slow; i < n; i++)
        slow_sum += s[i];
    for (u32 i = n; i-- > 0 && (f32)s[i] > OSK_PROF_HITCH_FACTOR * med;)
        out->hitches++;
    out->avg_ms = (f32)((double)sum / n * 0.001);
    out->median_ms = med * 0.001f;
    out->p95_ms = (f32)s[r95 - 1] * 0.001f;
    out->p99_ms = (f32)s[r99 - 1] * 0.001f;
    out->min_ms = (f32)s[0] * 0.001f;
    out->max_ms = (f32)s[n - 1] * 0.001f;
    out->low1_ms = (f32)((double)slow_sum / slow * 0.001);
    out->avg_fps = out->avg_ms > 0 ? 1000.0f / out->avg_ms : 0;
    out->low1_fps = out->low1_ms > 0 ? 1000.0f / out->low1_ms : 0;
}

static int cmp_u32(const void *a, const void *b)
{
    u32 x = *(const u32 *)a, y = *(const u32 *)b;
    return (x > y) - (x < y);
}

void osk_prof_stats_compute(const u32 *us, u32 n, u32 *scratch, OskFrameStats *out)
{
    if (n) {
        memcpy(scratch, us, n * sizeof *us);
        qsort(scratch, n, sizeof *scratch, cmp_u32);
    }
    osk_prof_stats_from_sorted(scratch, n, out);
}

void osk_prof_get_stats(OskFrameStats *out)
{
    osk_prof_stats_from_sorted(g_prof.sorted, g_prof.win_count, out);
}

u32 osk_prof_total_frames(void) { return g_prof.total_frames; }
u32 osk_prof_total_hitches(void) { return g_prof.total_hitches; }
int osk_prof_last_was_hitch(void) { return g_prof.last_hitch; }
f32 osk_prof_last_frame_ms(void) { return g_prof.last_frame_ms; }
f32 osk_prof_last_cpu_ms(void) { return g_prof.last_cpu_ms; }

f32 osk_prof_zone_last_ms(const char *name)
{
    for (u32 i = 0; i < g_prof.zone_count; i++)
        if (strcmp(g_prof.zone_names[i], name) == 0)
            return g_prof.zone_last[i];
    return 0;
}

/* ---- export ---------------------------------------------------------------------------------- */

typedef struct Writer {
    int fd;
    int failed;
    u32 used;
    char buf[4096];
} Writer;

static void w_flush(Writer *w)
{
    if (w->used && osk_os_file_write(w->fd, w->buf, w->used) < 0)
        w->failed = 1;
    w->used = 0;
}

static void w_printf(Writer *w, const char *fmt, ...) OSK_PRINTF_FMT(2, 3);
static void w_printf(Writer *w, const char *fmt, ...)
{
    if (w->used > sizeof w->buf - 256)
        w_flush(w);
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(w->buf + w->used, sizeof w->buf - w->used, fmt, ap);
    va_end(ap);
    if (n > 0)
        w->used += (u32)n < sizeof w->buf - w->used ? (u32)n : (u32)(sizeof w->buf - w->used - 1);
}

/* Names go into CSV headers and JSON strings: replace the characters that would break either. */
static const char *clean(const char *s, char out[64])
{
    u32 i = 0;
    for (; s[i] && i < 63; i++) {
        char c = s[i];
        out[i] = (c == ',' || c == '"' || c == '\\' || (unsigned char)c < 32) ? '_' : c;
    }
    out[i] = 0;
    return out;
}

OskResult osk_prof_export_csv(const char *path)
{
    static Writer w;
    char name[64];
    w.fd = osk_os_file_create(path);
    w.used = 0;
    w.failed = 0;
    if (w.fd < 0) {
        OSK_LOGE("prof: cannot create %s", path);
        return OSK_ERR_IO;
    }
    w_printf(&w, "frame,frame_ms,cpu_ms,hitch");
    for (u32 z = 0; z < g_prof.zone_count; z++)
        w_printf(&w, ",%s_ms", clean(g_prof.zone_names[z], name));
    for (u32 c = 0; c < g_prof.counter_count; c++)
        w_printf(&w, ",%s", clean(g_prof.counter_names[c], name));
    w_printf(&w, "\n");
    u32 first = g_prof.row_count == g_prof.row_capacity ? g_prof.row_pos : 0;
    for (u32 i = 0; i < g_prof.row_count; i++) {
        const Row *r = &g_prof.rows[(first + i) % g_prof.row_capacity];
        w_printf(&w, "%u,%.3f,%.3f,%u", (unsigned)r->frame, (double)r->frame_ms,
                 (double)r->cpu_ms, (unsigned)r->hitch);
        for (u32 z = 0; z < g_prof.zone_count; z++)
            w_printf(&w, ",%.3f", (double)r->zones[z]);
        for (u32 c = 0; c < g_prof.counter_count; c++)
            w_printf(&w, ",%.9g", (double)r->counters[c]);
        w_printf(&w, "\n");
    }
    w_flush(&w);
    osk_os_file_close(w.fd);
    return w.failed ? OSK_ERR_IO : OSK_OK;
}

OskResult osk_prof_export_json(const char *path)
{
    static Writer w;
    char name[64];
    w.fd = osk_os_file_create(path);
    w.used = 0;
    w.failed = 0;
    if (w.fd < 0) {
        OSK_LOGE("prof: cannot create %s", path);
        return OSK_ERR_IO;
    }
    OskFrameStats s;
    osk_prof_get_stats(&s);
    w_printf(&w, "{\n  \"total_frames\": %u,\n  \"total_hitches\": %u,\n",
             (unsigned)g_prof.total_frames, (unsigned)g_prof.total_hitches);
    w_printf(&w, "  \"window\": {\"frames\": %u, \"avg_ms\": %.3f, \"median_ms\": %.3f, ",
             (unsigned)s.frames, (double)s.avg_ms, (double)s.median_ms);
    w_printf(&w, "\"p95_ms\": %.3f, \"p99_ms\": %.3f, \"min_ms\": %.3f, \"max_ms\": %.3f, ",
             (double)s.p95_ms, (double)s.p99_ms, (double)s.min_ms, (double)s.max_ms);
    w_printf(&w, "\"low1_ms\": %.3f, \"avg_fps\": %.2f, \"low1_fps\": %.2f, \"hitches\": %u},\n",
             (double)s.low1_ms, (double)s.avg_fps, (double)s.low1_fps, (unsigned)s.hitches);
    /* Per zone / counter mean and max over the recorded history. */
    w_printf(&w, "  \"history_frames\": %u,\n  \"zones\": {", (unsigned)g_prof.row_count);
    for (u32 z = 0; z < g_prof.zone_count; z++) {
        double sum = 0, max = 0;
        for (u32 i = 0; i < g_prof.row_count; i++) {
            double v = g_prof.rows[i].zones[z];
            sum += v;
            if (v > max)
                max = v;
        }
        w_printf(&w, "%s\n    \"%s\": {\"avg_ms\": %.3f, \"max_ms\": %.3f}", z ? "," : "",
                 clean(g_prof.zone_names[z], name),
                 g_prof.row_count ? sum / g_prof.row_count : 0.0, max);
    }
    w_printf(&w, "\n  },\n  \"counters\": {");
    for (u32 c = 0; c < g_prof.counter_count; c++) {
        double sum = 0, max = 0;
        for (u32 i = 0; i < g_prof.row_count; i++) {
            double v = g_prof.rows[i].counters[c];
            sum += v;
            if (!i || v > max)
                max = v;
        }
        w_printf(&w, "%s\n    \"%s\": {\"avg\": %.3f, \"max\": %.3f}", c ? "," : "",
                 clean(g_prof.counter_names[c], name),
                 g_prof.row_count ? sum / g_prof.row_count : 0.0, max);
    }
    w_printf(&w, "\n  }\n}\n");
    w_flush(&w);
    osk_os_file_close(w.fd);
    return w.failed ? OSK_ERR_IO : OSK_OK;
}

void osk_prof_report(void)
{
    OskFrameStats s;
    osk_prof_get_stats(&s);
    OSK_LOGI("prof: %u frames (window %u): avg %.2f ms, median %.2f, p95 %.2f, p99 %.2f, "
             "1%% low %.1f fps, hitches %u",
             (unsigned)g_prof.total_frames, (unsigned)s.frames, (double)s.avg_ms,
             (double)s.median_ms, (double)s.p95_ms, (double)s.p99_ms, (double)s.low1_fps,
             (unsigned)g_prof.total_hitches);
    u32 rows = g_prof.row_count < OSK_PROF_WINDOW ? g_prof.row_count : OSK_PROF_WINDOW;
    for (u32 z = 0; z < g_prof.zone_count; z++) {
        double sum = 0.0;
        f32 top = 0.f;
        for (u32 i = 0; i < rows; i++) {
            const f32 v = g_prof.rows[(g_prof.row_pos + g_prof.row_capacity - 1u - i) % g_prof.row_capacity].zones[z];
            sum += (double)v;
            if (v > top) top = v;
        }
        OSK_LOGI("prof:   zone %-24s last %.3f ms, mean %.3f, most %.3f", g_prof.zone_names[z], (double)g_prof.zone_last[z],
                 rows ? sum / rows : 0.0, (double)top);
    }
}
