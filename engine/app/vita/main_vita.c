/* OpenSK Vita entry point (owner: lead). Riverwood vertical slice:
 * platform -> gfx (SceGxm) -> app (world streaming, player, camera) -> draw list -> gfx submit.
 * Controls: left stick move, right stick look, SELECT toggles free camera, START toggles HUD,
 *           L/R in free camera = down/up (game settings), TRIANGLE toggles 1st/3rd person.
 * Paks are read from ux0:data/opensk/ (world_tamriel.osk, meshes.osk, textures.osk).
 * Benchmark: if ux0:data/opensk/route.txt exists its routes auto-run first (route.h, PERFORMANCE_BASELINE.md). */
#include "app/app.h"
#include "app/route.h"
#include "core/log.h"
#include "core/mem.h"
#include "core/profile.h"
#include "dialogue/dialogue.h"
#include "gfx/gfx.h"
#include "gfx/gfx_bench.h"
#include "platform/input.h"
#include "platform/platform.h"

#include <stdio.h>

/* newlib heap for engine CPU-side allocations (pools, metadata, collision, audio, env). GPU memory is
 * separate (gfx pools). Extended memory mode (ATTRIBUTE2=12) leaves room; see HARDWARE_CONSTRAINTS.md. */
int _newlib_heap_size_user = 160 * 1024 * 1024;

static void gfx_log(const char *msg) { OSK_LOGI("%s", msg); }

int main(void) {
    if (osk_platform_init() != OSK_OK) return 1;
    osk_log_set_file("ux0:data/opensk/log.txt");
    OSK_LOGI("OpenSK Vita starting");
    osk_platform_set_clocks(444, 222, 222);

    OskGfxConfig gc = {0};
    gc.vblank_interval = 2; /* 30 Hz target; pacing beats peak FPS (directive 3.7) */
    gc.clear_rgba = 0xFFCCB39Eu; /* sky-ish until the sky pass lands */
    gc.log_fn = gfx_log;
    if (osk_gfx_init(&gc) != OSK_OK) {
        OSK_LOGE("gfx init failed");
        osk_log_flush();
        return 1;
    }

    OskAppConfig ac;
    osk_app_default_config(&ac);
    ac.gpu = osk_gfx_gpu_api();
    ac.data_root = osk_data_root();
    if (osk_app_init(&ac) != OSK_OK) {
        OSK_LOGE("app init failed (are the paks in %s?)", ac.data_root);
        for (int i = 0; i < 300; i++) {
            osk_gfx_begin_frame();
            osk_gfx_debug_text(16, 16, 0xff4040ffu, "OpenSK: app init failed - copy paks to %s", ac.data_root);
            osk_gfx_end_frame();
        }
        osk_log_flush();
        return 1;
    }

    int hud = 1, free_cam = 0;
    u64 last = osk_time_us();
    u32 frame = 0;
    const OskAppFrame *F = NULL;
    for (;;) {
        u64 now = osk_time_us();
        f32 dt = (f32)(now - last) * 1e-6f;
        last = now;

        OskInput in;
        osk_input_poll(&in);
        OskRouteState route = osk_route_tick(F, &in, &dt);
        if (in.pressed & OSK_BTN_SELECT) { free_cam = !free_cam; osk_app_set_free_camera(free_cam); }
        if (in.pressed & OSK_BTN_START) hud = !hud;

        osk_prof_frame_begin();
        OSK_ZONE_BEGIN("frame_sim");
        if (frame == 600) { /* Q2 demo (opt-in): talk to the ACHR named in dialogue_demo.txt */
            FILE *df = fopen("ux0:data/opensk/dialogue_demo.txt", "r");
            unsigned demo_ref = 0;
            if (df) { if (fscanf(df, "%x", &demo_ref) != 1) demo_ref = 0; fclose(df); }
            if (demo_ref) OSK_LOGI("dialogue demo: talk to %08x -> %d", demo_ref, osk_dialogue_begin(demo_ref));
        }
        if (frame > 600 && osk_dialogue_active() && frame % 240 == 0) { /* demo: confirm (next line / first topic) */
            in.pressed |= OSK_BTN_CROSS;
            const OskDialogueView *dv = osk_dialogue_view();
            if (!dv->speaking && dv->nchoices > 1 && (frame / 240) % 2) in.pressed |= OSK_BTN_DOWN;
        }
        F = osk_app_frame(&in, dt);
        OSK_ZONE_END();

        OSK_ZONE_BEGIN("gfx");
        osk_gfx_begin_frame();
        osk_gfx_set_sky_textures(F->sky_tex[0], F->sky_tex[1]); /* weather cloud layers (0 = dome only) */
        osk_gfx_submit(&F->view, (OskDrawList *)&F->draws);
        osk_gfx_fade(F->fade); /* door / loading transitions: black overlay under the HUD */
        if (hud) {
            /* gfx debug text: 12x16 px glyphs (6x8 cells at 2x), 18 px per line, <= 255 chars per call:
             * draw the HUD one line per call so long HUDs are not truncated. */
            const OskRenderStats *rs = osk_gfx_stats();
            const char *ht = osk_app_hud_text();
            int y = 8;
            while (*ht) {
                const char *nl = ht;
                while (*nl && *nl != '\n') nl++;
                int n = (int)(nl - ht);
                if (n > 78) n = 78; /* 960 px / 12 px */
                osk_gfx_debug_text(8, y, 0xffffffffu, "%.*s", n, ht);
                y += 18;
                ht = *nl ? nl + 1 : nl;
            }
            osk_gfx_debug_text(8, y + 4, 0xff80ffffu, "gpu: draws %u tris %u prog %u tex %u", rs->draw_calls,
                               rs->triangles, rs->program_changes, rs->texture_changes);
            osk_gfx_debug_text(8, y + 22, 0xff80ffffu, "submit %.2f ms  gpu %.2f ms  vram %u/%u KB",
                               (double)rs->cpu_submit_ms, (double)rs->gpu_frame_ms, rs->gpu_mem_used_kb, rs->gpu_mem_total_kb);
        }
        if (F->door_target && F->transition == OSK_APP_TRANSITION_NONE)
            osk_gfx_debug_text(408, 420, 0xffffffffu, "X  Open door");
        { /* Q2: conversation panel (speaker, line wrapped at 76 chars, topic list with D-pad selection) / scene subtitle */
            const OskDialogueView *dv = osk_dialogue_view();
            if (dv->active) {
                int y = 330;
                osk_gfx_debug_text(16, y, 0xff40e0ffu, "%s", dv->speaker_name);
                const char *t = dv->line;
                for (y += 20; *t && y < 520; y += 18) {
                    int n = 0, cut = 0;
                    while (t[n] && n < 76) { if (t[n] == ' ') cut = n; n++; }
                    if (t[n] && cut) n = cut;
                    osk_gfx_debug_text(16, y, 0xffffffffu, "%.*s", n, t);
                    t += n;
                    while (*t == ' ') t++;
                }
                for (u32 i = 0; !dv->speaking && i < dv->nchoices && y < 530; i++, y += 18)
                    osk_gfx_debug_text(16, y, (int)i == dv->selected ? 0xff40ffffu : 0xffc0c0c0u, "%s %s",
                                       (int)i == dv->selected ? ">" : " ", dv->choices[i]);
            } else if (dv->subtitle) {
                osk_gfx_debug_text(16, 500, 0xffffffffu, "%s: %.70s", dv->subtitle_speaker, dv->subtitle);
            }
        }
        osk_gfx_end_frame();
        OSK_ZONE_END();
        osk_prof_frame_end();

        osk_log_tick();
        if (++frame % 300 == 0) {
            OSK_LOGI("%s", osk_app_hud_text());
            osk_prof_report();
            osk_platform_keep_awake();
        }
        if (route != OSK_ROUTE_RUNNING && (frame == 150 || frame == 900 || frame == 1800)) { /* verification captures (front buffer) */
            char shot[96];
            snprintf(shot, sizeof shot, "ux0:data/opensk/shot_%04u.bmp", (unsigned)frame);
            OSK_LOGI("screenshot %s: %s", shot, gfx_bench_screenshot(shot) == 0 ? "ok" : "failed");
        }
        if (route != OSK_ROUTE_RUNNING && frame == 1800) { /* one minute in: export the profile for regression tooling */
            osk_prof_export_csv("ux0:data/opensk/frames.csv");
            osk_prof_export_json("ux0:data/opensk/frames.json");
            osk_mem_report();
        }
    }
    return 0;
}
