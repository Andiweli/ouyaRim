#include "core_check.h"
#include "core/log.h"
#include "core/profile.h"

#include <math.h>
#include <string.h>

#define NEAR(a, b) (fabsf((a) - (b)) < 0.002f)

static u64 g_now = 1000;
static u64 fake_clock(void) { return g_now; }

static void frame(u32 total_us, u32 sim_us, u32 draw_us)
{
    u64 start = g_now;
    osk_prof_frame_begin();
    OSK_ZONE_BEGIN("sim");
    g_now += sim_us / 2;
    OSK_ZONE_BEGIN("draw");
    g_now += draw_us;
    OSK_ZONE_END();
    g_now += sim_us - sim_us / 2;
    OSK_ZONE_END();
    osk_prof_counter("draw_calls", 123);
    g_now = start + total_us;
    osk_prof_frame_end();
}

static void test_stats_math(void)
{
    u32 us[200], scratch[200];
    /* 1..200 ms, shuffled */
    for (u32 i = 0; i < 200; i++)
        us[i] = (i + 1) * 1000;
    for (u32 i = 199; i > 0; i--) {
        u32 j = rnd_below(i + 1), t = us[i];
        us[i] = us[j];
        us[j] = t;
    }
    OskFrameStats s;
    osk_prof_stats_compute(us, 200, scratch, &s);
    CHECK(s.frames == 200);
    CHECK(NEAR(s.avg_ms, 100.5f) && NEAR(s.median_ms, 100.5f));
    CHECK(NEAR(s.p95_ms, 190.0f) && NEAR(s.p99_ms, 198.0f));
    CHECK(NEAR(s.min_ms, 1.0f) && NEAR(s.max_ms, 200.0f));
    CHECK(NEAR(s.low1_ms, 199.5f)); /* slowest 2 frames */
    CHECK(NEAR(s.low1_fps, 1000.0f / 199.5f));
    CHECK(s.hitches == 50); /* > 150.75 ms: 151..200 */

    u32 one = 16000;
    osk_prof_stats_compute(&one, 1, scratch, &s);
    CHECK(NEAR(s.median_ms, 16.0f) && NEAR(s.p99_ms, 16.0f) && NEAR(s.low1_ms, 16.0f) && s.hitches == 0);
    osk_prof_stats_compute(&one, 0, scratch, &s);
    CHECK(s.frames == 0 && s.avg_ms == 0);
}

static char *slurp(const char *path)
{
    static char buf[1 << 16];
    FILE *f = fopen(path, "rb");
    CHECK(f);
    size_t n = fread(buf, 1, sizeof buf - 1, f);
    buf[n] = 0;
    fclose(f);
    return buf;
}

int main(void)
{
    test_stats_math();

    static u8 history[100 * 280];
    osk_prof_set_clock(fake_clock);
    u32 cap = osk_prof_init(history, sizeof history);
    CHECK(cap >= 90);
    CHECK(osk_prof_last_cpu_ms() == 0.0f);

    for (int i = 0; i < 60; i++)
        frame(33333, 5000, 2000);
    CHECK(osk_prof_total_frames() == 60 && osk_prof_total_hitches() == 0);
    CHECK(NEAR(osk_prof_zone_last_ms("sim"), 7.0f)); /* inclusive */
    CHECK(NEAR(osk_prof_zone_last_ms("draw"), 2.0f));

    frame(60000, 30000, 1000); /* > 1.5 x median */
    CHECK(osk_prof_last_was_hitch() && osk_prof_total_hitches() == 1);
    CHECK(NEAR(osk_prof_last_frame_ms(), 60.0f));
    CHECK(NEAR(osk_prof_last_cpu_ms(), 60.0f)); /* frame() ends the frame at start + total */
    frame(45000, 100, 100); /* 1.35 x: not a hitch */
    CHECK(!osk_prof_last_was_hitch());

    /* cpu = begin..end, frame = end..end: 10 ms idle before begin, 4 ms of work */
    g_now += 10000;
    osk_prof_frame_begin();
    g_now += 4000;
    osk_prof_frame_end();
    CHECK(NEAR(osk_prof_last_cpu_ms(), 4.0f) && NEAR(osk_prof_last_frame_ms(), 14.0f));

    OskFrameStats s;
    osk_prof_get_stats(&s);
    CHECK(s.frames == 63 && NEAR(s.median_ms, 33.333f) && NEAR(s.max_ms, 60.0f) && s.hitches == 1);

    /* unbalanced / deep zones do not crash */
    osk_prof_frame_begin();
    OSK_ZONE_END();
    for (int i = 0; i < 40; i++)
        OSK_ZONE_BEGIN("deep");
    for (int i = 0; i < 40; i++)
        OSK_ZONE_END();
    osk_prof_frame_end();

    CHECK(osk_prof_export_csv("core_profile_test.csv") == OSK_OK);
    CHECK(osk_prof_export_json("core_profile_test.json") == OSK_OK);
    char *csv = slurp("core_profile_test.csv");
    CHECK(strncmp(csv, "frame,frame_ms,cpu_ms,hitch,sim_ms,draw_ms,deep_ms,draw_calls\n", 40) == 0);
    u32 lines = 0;
    for (char *p = csv; *p; p++)
        lines += *p == '\n';
    CHECK(lines == 1 + osk_prof_total_frames()); /* one row per frame */
    CHECK(strstr(csv, "\n60,60.000,60.000,0") == NULL);
    CHECK(strstr(csv, ",1,31.000,1.000,0.000,123\n") != NULL); /* the hitch row */
    char *json = slurp("core_profile_test.json");
    CHECK(strstr(json, "\"total_hitches\": 1") && strstr(json, "\"draw\""));
    osk_prof_report();

    /* history ring keeps the newest frames; the rolling window slides */
    osk_prof_init(history, sizeof history);
    for (u32 i = 0; i < OSK_PROF_WINDOW + 50; i++)
        frame(i < 50 ? 100000 : 10000 + rnd_below(100), 10, 10);
    osk_prof_get_stats(&s);
    CHECK(s.frames == OSK_PROF_WINDOW && s.max_ms < 10.2f); /* the slow frames left the window */
    CHECK(osk_prof_export_csv("core_profile_test.csv") == OSK_OK);
    csv = slurp("core_profile_test.csv");
    char *second = strchr(csv, '\n') + 1;
    CHECK((u32)atoi(second) == OSK_PROF_WINDOW + 50 - cap);

    osk_prof_set_clock(NULL);
    u64 a = osk_time_us(), b = osk_time_us();
    CHECK(b >= a);
    remove("core_profile_test.csv");
    remove("core_profile_test.json");
    puts("core_profile: OK");
    return 0;
}
