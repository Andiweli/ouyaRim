/* osk-sim: headless host driver for the integration layer (owner: lead).
 * Runs the real pipeline (paks -> stream -> residency -> world -> game -> draw list) against a mock
 * GPU (heap memory) along a scripted walk/flight, then prints stats and exports profiler CSV/JSON.
 *   osk-sim [--data DIR/] [--frames N] [--free] [--fly] [--x X --y Y] [--csv out.csv] [--json out.json]
 * Benchmark routes: OSK_ROUTE=file [OSK_ROUTE_OUT=dir] [OSK_ROUTE_ONLY=name] osk-sim ... (route.h,
 * scripts/bench_slice.sh); the run then lasts until the routes finish.
 * Timings are HOST numbers (Mac), not Vita. */
#include "app/app.h"
#include "app/route.h"
#include "core/log.h"
#include "core/profile.h"
#include "platform/platform.h"
#include "platform/thread.h"

#include <osk/mesh.h>
#include <osk/texture.h>
#include <osk/world.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_H 65536
static void *g_mem[MAX_H];
static u32 g_next = 1;
static u64 g_bytes, g_peak;
static u32 g_creates[3], g_bad_magic;

static void *m_alloc(void *u, u32 size, void **cookie) {
    void *p = malloc(size ? size : 16);
    *cookie = p;
    g_bytes += size;
    if (g_bytes > g_peak) g_peak = g_bytes;
    return p;
}
static void m_cancel(void *u, void *cookie) { free(cookie); }
static u32 m_take(void *cookie, u32 magic, int kind) {
    if (*(u32 *)cookie != magic) g_bad_magic++;
    u32 h = g_next++ % MAX_H;
    if (!h) h = g_next++;
    g_mem[h] = cookie;
    g_creates[kind]++;
    return h;
}
static void m_destroy(void *u, u32 h) { if (h < MAX_H && g_mem[h]) { free(g_mem[h]); g_mem[h] = NULL; } }
static OskGpuMesh m_mesh_create(void *u, void *c, const OskMaterialTextures *t) { return m_take(c, OSK_MESH_MAGIC, 0); }
static OskGpuTexture m_tex_create(void *u, void *c, u32 first_mip) { return m_take(c, OSK_TEXTURE_MAGIC, 1); }
static OskGpuMesh m_terr_create(void *u, void *c, const OskGpuTexture lt[4][5]) { return m_take(c, OSK_TERRAIN_MAGIC, 2); }
static void m_mesh_set(void *u, OskGpuMesh m, const OskMaterialTextures *t) {}
static void m_terr_set(void *u, OskGpuMesh m, const OskGpuTexture lt[4][5]) {}

int main(int argc, char **argv) {
    const char *data = "/Users/jwalr/OpenSK-Vita-data/", *csv = NULL, *json = NULL;
    int frames = 1800, free_cam = 0, fly = 0, realtime = 1;
    f32 x = 0, y = 0;
    int have_xy = 0;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--data") && i + 1 < argc) data = argv[++i];
        else if (!strcmp(argv[i], "--frames") && i + 1 < argc) frames = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--free")) free_cam = 1;
        else if (!strcmp(argv[i], "--fast")) realtime = 0;
        else if (!strcmp(argv[i], "--fly")) { fly = 1; free_cam = 1; }
        else if (!strcmp(argv[i], "--x") && i + 1 < argc) { x = (f32)atof(argv[++i]); have_xy = 1; }
        else if (!strcmp(argv[i], "--y") && i + 1 < argc) y = (f32)atof(argv[++i]);
        else if (!strcmp(argv[i], "--csv") && i + 1 < argc) csv = argv[++i];
        else if (!strcmp(argv[i], "--json") && i + 1 < argc) json = argv[++i];
    }
    osk_platform_init();
    OskGpuApi api = {0};
    api.mesh_alloc = m_alloc; api.mesh_alloc_cancel = m_cancel; api.mesh_create = m_mesh_create; api.mesh_destroy = m_destroy;
    api.texture_alloc = m_alloc; api.texture_alloc_cancel = m_cancel; api.texture_create = m_tex_create; api.texture_destroy = m_destroy;
    api.terrain_alloc = m_alloc; api.terrain_alloc_cancel = m_cancel; api.terrain_create = m_terr_create; api.terrain_destroy = m_destroy;
    api.mesh_set_textures = m_mesh_set; api.terrain_set_textures = m_terr_set;

    OskAppConfig cfg;
    osk_app_default_config(&cfg);
    cfg.gpu = &api;
    cfg.data_root = data;
    cfg.free_camera = free_cam;
    if (have_xy) { cfg.spawn[0] = x; cfg.spawn[1] = y; }
    if (osk_app_init(&cfg) != OSK_OK) { fprintf(stderr, "init failed\n"); return 1; }

    u64 t0 = osk_time_us();
    u32 max_draws = 0, sum_draws = 0;
    const OskAppFrame *F = NULL;
    OskRouteState route = OSK_ROUTE_OFF;
    for (int f = 0; f < frames || route == OSK_ROUTE_RUNNING; f++) {
        OskInput in = {0};
        in.ly = 1.0f;                       /* push forward */
        if (!fly) in.buttons = (f / 300) % 2 ? 0 : 0; /* walk/run alternate (reserved) */
        in.rx = (f % 600) < 60 ? 0.6f : 0.f; /* periodic turn */
        if (fly) in.ly = 1.0f;
        f32 dt = 1.f / 30.f;
        if ((route = osk_route_tick(F, &in, &dt)) == OSK_ROUTE_FINISHED) break;
        u64 fs = osk_time_us();
        osk_prof_frame_begin();
        F = osk_app_frame(&in, dt);
        osk_prof_frame_end();
        if (realtime) { /* pace to 30 Hz so the IO thread gets realistic wall time */
            u64 el = osk_time_us() - fs;
            if (el < 33333) osk_thread_sleep_us((u32)(33333 - el));
        }
        if (F->draws.count > max_draws) max_draws = F->draws.count;
        sum_draws += F->draws.count;
        if (f % 300 == 0 || f == frames - 1) printf("--- frame %d ---\n%s\n", f, osk_app_hud_text());
    }
    double secs = (double)(osk_time_us() - t0) / 1e6;
    frames = (int)osk_prof_total_frames();
    printf("\nHOST: %d frames in %.2f s (%.3f ms/frame CPU incl. IO pump), draws avg %.0f max %u\n", frames, secs,
           secs * 1000.0 / frames, (double)sum_draws / frames, max_draws);
    printf("mock GPU: creates mesh %u tex %u terrain %u, payload bytes live %.1f MB peak %.1f MB, bad magic %u\n",
           g_creates[0], g_creates[1], g_creates[2], g_bytes / 1048576.0, g_peak / 1048576.0, g_bad_magic);
    osk_prof_report();
    if (csv) osk_prof_export_csv(csv);
    if (json) osk_prof_export_json(json);
    osk_app_shutdown();
    return 0;
}
