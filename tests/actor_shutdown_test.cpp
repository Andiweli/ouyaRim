// Regression test for Step 1 memory corruption: osk_actors_shutdown() and osk_nav_shutdown() freeing heap/state
// while async skin header/data, on-demand creature anim set, or navmesh stream reads are queued or in flight.
// Skips (exit 0) when converted data is absent ($OSK_DATA or $HOME/OpenSK-Vita-data/).
#include "asset_mock_gpu.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

extern "C" {
#include "actor/actor.h"
#include "actor/nav.h"
#include "asset/pak.h"
#include "asset/resource.h"
#include "asset/stream.h"
#include "core/frame.h"
#include "platform/platform.h"
}

static int g_fail = 0, g_checks = 0;
#undef CHECK
#define CHECK(c)                                                                          \
    do {                                                                                  \
        g_checks++;                                                                       \
        if (!(c)) { g_fail++; std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } \
    } while (0)

static bool drain_stream_idle(int max_ms) {
    for (int i = 0; i < max_ms * 2; i++) {
        osk_stream_pump(20000);
        if (osk_stream_idle()) return true;
        usleep(500);
    }
    return osk_stream_idle() != 0;
}

static bool wait_for_reads_finished_unpumped(int max_ms) {
    // Wait until at least one read landed in the completion ring AND all submitted reads finished IO
    // (queued==0 && in_flight==0) without pumping callbacks yet. Isolates SKIN_HDR completion before
    // pumping SKIN_DATA submissions into G.heap_mem.
    for (int i = 0; i < max_ms * 2; i++) {
        const OskStreamStats *st = osk_stream_stats();
        if (st->completed_pending > 0 && st->queued == 0 && st->in_flight == 0) return true;
        usleep(500);
    }
    return false;
}

static bool wait_for_in_flight(int max_ms) {
    for (int i = 0; i < max_ms * 2; i++) {
        if (osk_stream_stats()->in_flight > 0) return true;
        usleep(200);
    }
    return false;
}

int main() {
    const char *env = std::getenv("OSK_DATA");
    std::string data = env ? env : (std::string(std::getenv("HOME") ? std::getenv("HOME") : ".") + "/OpenSK-Vita-data/");
    if (!data.empty() && data.back() != '/') data += '/';
    struct stat sb;
    if (stat((data + "records.osk").c_str(), &sb) != 0 || stat((data + "actors_npc.osk").c_str(), &sb) != 0) {
        std::printf("test_actor_shutdown: SKIP (no converted data in %s)\n", data.c_str());
        return 0;
    }

    osk_platform_init();
    std::vector<u8> fmem(16u << 20);
    osk_frame_init(fmem.data(), fmem.size());

    // Use simulated read latency (6 ms) so REQ_READING in-flight drain paths are exercised deterministically
    // and mutations that skip draining fail reliably under host and ASan+UBSan.
    OskStreamConfig sc;
    osk_stream_default_config(&sc);
    sc.debug_read_delay_us = 6000;
    CHECK(osk_stream_init(&sc) == OSK_OK);

    MockGpu gpu;
    OskResConfig rc;
    osk_res_default_config(&rc);
    rc.gpu = &gpu.api;
    rc.budget[OSK_RES_MESH] = 96u << 20;
    rc.budget[OSK_RES_TEXTURE] = 16u << 20;
    rc.budget[OSK_RES_TERRAIN] = 1u << 20;
    CHECK(osk_res_init(&rc) == OSK_OK);
    osk_pak_mount((data + "world_tamriel.osk").c_str());
    const bool has_nav_pak = stat((data + "navmesh.osk").c_str(), &sb) == 0;
    if (has_nav_pak) osk_pak_mount((data + "navmesh.osk").c_str());

    f32 eye[3] = {18560.f, -47700.f, 300.f}, player[3] = {18742.f, -47224.f, -160.f};
    OskFrameView v{};
    std::memcpy(v.cam_pos, eye, 12);
    v.view_proj[0] = v.view_proj[5] = v.view_proj[10] = v.view_proj[15] = 1.f;

    // 1. SkinSlot SKIN_DATA REQ_QUEUED cancellation:
    // Start from an idle stream (no osk_res_update calls so only actor reads exist). Let all SKIN_HDR reads
    // finish on the IO thread without pumping, pause IO, then pump so skin_hdr_done allocates s->raw in
    // G.heap_mem and queues ONLY SKIN_DATA reads. Shut down and verify all queued SKIN_DATA reads are cancelled.
    {
        int queued_observed = 0, cancelled_observed = 0;
        for (int iter = 0; iter < 3; iter++) {
            CHECK(drain_stream_idle(500));
            OskActorConfig ac;
            osk_actors_default_config(&ac);
            ac.data_root = data.c_str();
            CHECK(osk_actors_init(&ac) == OSK_OK);
            osk_frame_next();
            osk_actors_update(&v, player, nullptr, 1.f / 60.f);
            CHECK(wait_for_reads_finished_unpumped(1000));
            osk_stream_pause(1);    /* hold queued SKIN_DATA reads into G.heap_mem across shutdown */
            osk_stream_pump(20000); /* skin_hdr_done allocates s->raw in G.heap_mem and queues SKIN_DATA */
            const u32 q_before = osk_stream_stats()->queued;
            const u64 cancel_before = osk_stream_stats()->cancelled_total;
            if (q_before > 0) queued_observed++;
            osk_actors_shutdown();
            const OskStreamStats *st_after = osk_stream_stats();
            if (st_after->cancelled_total >= cancel_before + q_before && q_before > 0) cancelled_observed++;
            CHECK(st_after->queued == 0 && st_after->in_flight == 0);
            osk_stream_pause(0);
            CHECK(drain_stream_idle(500));
        }
        CHECK(queued_observed == 3);
        CHECK(cancelled_observed == 3);
    }

    // 2. SkinSlot SKIN_DATA REQ_READING in-flight drain into G.heap_mem:
    // Start from an idle stream (no osk_res_update calls). Let ALL SKIN_HDR reads finish on the IO thread
    // without pumping. Then pump ONCE (IO NOT paused) so skin_hdr_done submits ONLY SKIN_DATA reads targeting
    // s->raw in G.heap_mem. Wait until in_flight > 0 (guaranteed active SKIN_DATA pread into G.heap_mem),
    // call osk_actors_shutdown(), and assert osk_stream_idle() immediately before returning.
    {
        int skin_data_inflight = 0;
        for (int iter = 0; iter < 3; iter++) {
            CHECK(drain_stream_idle(500));
            OskActorConfig ac;
            osk_actors_default_config(&ac);
            ac.data_root = data.c_str();
            CHECK(osk_actors_init(&ac) == OSK_OK);
            osk_frame_next();
            osk_actors_update(&v, player, nullptr, 1.f / 60.f);
            CHECK(wait_for_reads_finished_unpumped(1000));
            /* All SKIN_HDR reads are now complete; pumping submits ONLY SKIN_DATA reads into G.heap_mem. */
            osk_stream_pump(20000);
            if (wait_for_in_flight(200)) skin_data_inflight++;
            osk_actors_shutdown();
            CHECK(osk_stream_idle());
        }
        CHECK(skin_data_inflight == 3);
    }

    // 3. Lazy creature AnimSet cancel/drain (set_cancel_pending):
    // Start from an idle stream (no osk_res_update calls). Spawn near a direct (non-leveled) EncMammoth (00033fa6)
    // in exterior 0x3C whose mammoth AnimSet loads asynchronously via set_request(). Shut down while set_loads > 0
    // and reads are active, then immediately assert osk_stream_idle() (catches removing set_cancel_pending()).
    {
        int set_load_observed = 0, pending_at_shutdown = 0;
        for (int iter = 0; iter < 3; iter++) {
            CHECK(drain_stream_idle(500));
            OskActorConfig ac;
            osk_actors_default_config(&ac);
            ac.data_root = data.c_str();
            CHECK(osk_actors_init(&ac) == OSK_OK);
            f32 mammoth_pos[3] = {519.7f, 3950.6f, -5856.0f};
            OskFrameView bv{};
            std::memcpy(bv.cam_pos, mammoth_pos, 12);
            bv.view_proj[0] = bv.view_proj[5] = bv.view_proj[10] = bv.view_proj[15] = 1.f;
            for (int f = 0; f < 6; f++) {
                osk_frame_next();
                osk_stream_pump(20000);
                osk_actors_update(&bv, mammoth_pos, nullptr, 1.f / 60.f);
                if (osk_actors_stats()->set_loads > 0 &&
                    (osk_stream_stats()->queued > 0 || osk_stream_stats()->in_flight > 0)) {
                    break;
                }
            }
            if (osk_actors_stats()->set_loads > 0) set_load_observed++;
            if (osk_stream_stats()->queued > 0 || osk_stream_stats()->in_flight > 0) pending_at_shutdown++;
            osk_actors_shutdown();
            CHECK(osk_stream_idle());
        }
        CHECK(set_load_observed == 3);
        CHECK(pending_at_shutdown == 3);
    }

    // 4. Navmesh osk_nav_shutdown() in-flight drain:
    // Start from an idle stream, issue exterior navmesh cell reads with 6 ms latency, verify a nav read is
    // in flight, shut down nav immediately, and assert osk_stream_idle() immediately after shutdown.
    if (has_nav_pak) {
        int nav_pending_observed = 0, nav_inflight_observed = 0;
        for (int iter = 0; iter < 3; iter++) {
            CHECK(drain_stream_idle(500));
            OskNavConfig nc;
            osk_nav_default_config(&nc);
            CHECK(osk_nav_init(&nc) == OSK_OK);
            osk_nav_set_location(0x3Cu, 0u);
            osk_nav_update(player);
            if (wait_for_in_flight(200)) nav_inflight_observed++;
            if (osk_stream_stats()->queued > 0 || osk_stream_stats()->in_flight > 0) nav_pending_observed++;
            osk_nav_shutdown();
            CHECK(osk_stream_idle());
        }
        CHECK(nav_pending_observed == 3);
        CHECK(nav_inflight_observed == 3);
    }

    osk_res_shutdown();
    osk_stream_shutdown();
    osk_pak_unmount_all();
    osk_frame_shutdown();
    std::printf("test_actor_shutdown: %d checks, %d failures\n", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
