// Host tests (T-S1): texture mip-tail sidecar (osk-textail builder + residency runtime) and the draw gate.
//  - every texture of a mesh is resident from its sidecar tail at acquire time (no storage read): the mesh is
//    drawable the moment its own payload arrives, never with a placeholder
//  - full chains are read only when the texture priority reaches tail_upgrade_priority; dependents are rebound
//  - stale sidecar entries (texture pak changed) are ignored, the normal read path is used
//  - texture budget pressure downgrades low-priority full textures back to their tail
#include "asset_mock_gpu.h"

#include <common/pak_writer.h>
#include <textail_build.h>

#include "asset/asset_shim.h"
#include "asset/pak.h"
#include "asset/stream.h"

static u64 mkey(int i) { return osk_path_key(("meshes/s" + std::to_string(i) + ".nif").c_str()); }
static u64 tkey(int i) { return osk_path_key(("textures/s" + std::to_string(i) + ".dds").c_str()); }

static void settle() {
    for (int i = 0; i < 4000; i++) {
        osk_stream_pump(2000);
        osk_res_update();
        const OskResStats *s = osk_res_stats();
        if (osk_stream_idle() && s->in_flight == 0 && s->pending == 0 && s->waiting_deps == 0) break;
        oskshim_sleep_us(100);
    }
    osk_res_update();
}

int main() {
    // texture pak: 6 x 256x256 + one 8x8 (complete tail) + one stale-to-be texture
    std::string tex_path = test_tmp_path("tail_tex.osk"), mesh_path = test_tmp_path("tail_mesh.osk");
    std::string tail_path = test_tmp_path("tail_sidecar.osk"), over_path = test_tmp_path("tail_override.osk");
    {
        osk::PakWriter w;
        w.open(tex_path);
        for (int i = 0; i < 6; i++) { auto t = make_texture(256, 256); w.add(tkey(i), OSK_ASSET_TEXTURE, t.data(), t.size()); }
        auto small = make_texture(8, 8);
        w.add(tkey(6), OSK_ASSET_TEXTURE, small.data(), small.size());
        auto st = make_texture(128, 128);
        w.add(tkey(7), OSK_ASSET_TEXTURE, st.data(), st.size());
        CHECK(w.finish());
    }
    {
        osk::PakWriter w;
        w.open(mesh_path);
        for (int i = 0; i < 6; i++) {
            std::vector<TestMaterial> mats(2);
            mats[0].diffuse = tkey(i);
            mats[1].diffuse = tkey((i + 1) % 6);
            mats[1].normal = tkey(6);
            auto m = make_mesh(mats, 2000);
            w.add(mkey(i), OSK_ASSET_MESH, m.data(), m.size());
        }
        std::vector<TestMaterial> mats(1);
        mats[0].diffuse = tkey(7);
        auto m = make_mesh(mats, 2000);
        w.add(mkey(7), OSK_ASSET_MESH, m.data(), m.size());
        CHECK(w.finish());
    }
    std::vector<u8> blob;
    oska::TexTailReport rep;
    std::string err;
    CHECK(oska::build_tex_tails({tex_path}, 16, blob, &rep, &err));
    CHECK_EQ(rep.tails, 8u);
    CHECK_EQ(rep.complete, 1u); // the 8x8 texture
    {
        osk::PakWriter w;
        w.open(tail_path);
        w.add(osk_synth_key(OSK_ASSET_TEXTAIL, 0, 0, 0), OSK_ASSET_TEXTAIL, blob.data(), blob.size());
        CHECK(w.finish());
    }
    {   // override pak mounted later: tkey(7) changes size -> its sidecar entry is stale
        osk::PakWriter w;
        w.open(over_path);
        auto t = make_texture(64, 64);
        w.add(tkey(7), OSK_ASSET_TEXTURE, t.data(), t.size());
        CHECK(w.finish());
    }
    CHECK(osk_pak_mount(tex_path.c_str()) != nullptr);
    CHECK(osk_pak_mount(mesh_path.c_str()) != nullptr);
    CHECK(osk_pak_mount(tail_path.c_str()) != nullptr);
    CHECK(osk_pak_mount(over_path.c_str()) != nullptr);
    OskStreamConfig sc;
    osk_stream_default_config(&sc);
    CHECK_EQ(osk_stream_init(&sc), OSK_OK);

    MockGpu g;
    OskResConfig c;
    osk_res_default_config(&c);
    c.gpu = &g.api;
    c.ext = g.ext();
    c.max_resources = 256;
    c.shared_mesh_texture = 0; /* T-WORLD: per-type texture budget semantics */
    c.tail_upgrade_priority = 5;
    c.tex_dim_per_priority = 8;
    CHECK_EQ(osk_res_init(&c), OSK_OK);
    CHECK_EQ(osk_res_stats()->tail_entries, 8u);

    // 1. texture acquire: resident at once from the 16x16 tail (256 -> mip 4), no read issued
    OskResTexture t0 = osk_res_texture_acquire(tkey(0), 1);
    CHECK_EQ(osk_res_state(t0), OSK_RES_RESIDENT);
    CHECK_EQ(osk_res_texture_first_mip(t0), 4u);
    CHECK(osk_res_texture_gpu(t0) != 0);
    CHECK_EQ(g.tex_first_mip[osk_res_texture_gpu(t0)], 4u);
    CHECK_EQ(osk_res_stats()->requests_issued, 0u);
    CHECK_EQ(osk_res_stats()->tail_hits, 1u);
    // the 8x8 texture's tail is complete: full resolution without any read
    OskResTexture t6 = osk_res_texture_acquire(tkey(6), 1000);
    CHECK_EQ(osk_res_texture_first_mip(t6), 0u);
    CHECK_EQ(osk_res_draw_state(t6), (u32)OSK_RES_DRAW_FULL);
    settle();
    CHECK_EQ(osk_res_stats()->requests_issued, 0u); // low priority tail: no upgrade; complete tail: nothing to read

    // 2. mesh: drawable as soon as its payload is resident (all textures from tails), low-mip state
    OskResMesh m = osk_res_mesh_acquire(mkey(1), 1);
    for (int i = 0; i < 4000 && osk_res_state(m) != OSK_RES_RESIDENT; i++) { osk_res_update(); osk_stream_pump(1000); oskshim_sleep_us(50); }
    OskGpuMesh gm = osk_res_mesh_gpu(m);
    CHECK(gm != 0);
    if (!gm) return 1;
    CHECK_EQ(osk_res_draw_state(m), (u32)OSK_RES_DRAW_LOW_MIP);
    CHECK(g.mesh_tex[gm][0].diffuse != 0 && g.mesh_tex[gm][1].diffuse != 0 && g.mesh_tex[gm][1].normal != 0);
    CHECK_EQ(osk_res_stats()->requests_issued, 1u); // only the mesh payload
    settle();
    CHECK_EQ(osk_res_stats()->requests_issued, 1u); // priority 1 < 5: tails stay
    // 3a. mid distance (priority 10 -> 80 px wanted): progressive read of levels 1.. (128x128) only
    for (int i = 0; i < 3; i++) { osk_res_touch(m, 10); osk_stream_pump(1000); osk_res_update(); }
    settle();
    CHECK_EQ(osk_res_stats()->requests_issued, 3u);
    CHECK_EQ(g.tex_first_mip[g.mesh_tex[gm][0].diffuse], 1u);
    CHECK_EQ(osk_res_draw_state(m), (u32)OSK_RES_DRAW_LOW_MIP);
    // 3b. close -> full chains (2 textures; the normal map was already complete), rebound
    OskGpuTexture before = g.mesh_tex[gm][0].diffuse;
    for (int i = 0; i < 3; i++) { osk_res_touch(m, 400); osk_stream_pump(1000); osk_res_update(); }
    settle();
    CHECK_EQ(osk_res_stats()->requests_issued, 5u);
    CHECK(g.mesh_tex[gm][0].diffuse != before);
    CHECK_EQ(g.tex_first_mip[g.mesh_tex[gm][0].diffuse], 0u);
    CHECK_EQ(osk_res_draw_state(m), (u32)OSK_RES_DRAW_FULL);

    // 4. stale entry: tkey(7) was overridden -> read path; the gate hides the mesh until it is resident
    u32 stale0 = osk_res_stats()->tail_stale;
    OskResMesh m7 = osk_res_mesh_acquire(mkey(7), 100);
    for (int i = 0; i < 4000 && osk_res_state(m7) != OSK_RES_RESIDENT; i++) { osk_res_update(); osk_stream_pump(1000); oskshim_sleep_us(50); }
    CHECK_EQ(osk_res_stats()->tail_stale, stale0 + 1);
    // the texture read was only issued now: not drawable before the next update + read
    if (osk_res_draw_state(m7) == OSK_RES_DRAW_WAIT_TEX) CHECK_EQ(osk_res_mesh_gpu(m7), 0);
    settle();
    CHECK(osk_res_mesh_gpu(m7) != 0);
    CHECK_EQ(osk_res_draw_state(m7), (u32)OSK_RES_DRAW_FULL);

    // 5. budget pressure: shrink the texture budget so the next upgrade must downgrade m's full textures
    osk_res_release(m7);
    osk_res_release(t0);
    osk_res_release(t6);
    osk_res_shutdown();
    CHECK_EQ(g.live_count(), 0);

    MockGpu g2;
    c.gpu = &g2.api;
    c.ext = g2.ext();
    c.tail_upgrade_priority = 5;
    c.budget[OSK_RES_TEXTURE] = 2 * 43832 + 4096; // two 256x256 UBC1 full payloads (43,832 B) + room for tails
    CHECK_EQ(osk_res_init(&c), OSK_OK);
    OskResMesh a = osk_res_mesh_acquire(mkey(0), 10); // t0, t1, t6
    settle();
    u32 full_a = 0;
    for (int i = 0; i < 2; i++) full_a += osk_res_draw_state(a) == OSK_RES_DRAW_FULL;
    CHECK(osk_res_mesh_gpu(a) != 0);
    // far away now, and a close mesh with other textures needs room
    for (int f = 0; f < 40; f++) { osk_stream_pump(1000); osk_res_update(); } // a not touched: priority decays
    OskResMesh b = osk_res_mesh_acquire(mkey(3), 400); // t3, t4, t6
    for (int f = 0; f < 200; f++) {
        osk_res_touch(b, 400);
        osk_stream_pump(1000);
        osk_res_update();
        oskshim_sleep_us(100);
    }
    CHECK(osk_res_stats()->tex_downgrades + osk_res_stats()->tex_trims >= 1);
    CHECK_EQ(osk_res_draw_state(b), (u32)OSK_RES_DRAW_FULL);
    CHECK(osk_res_mesh_gpu(a) != 0); // still drawable (at its tails)
    CHECK(osk_res_stats()->type[OSK_RES_TEXTURE].resident_bytes <= c.budget[OSK_RES_TEXTURE]);
    osk_res_release(a);
    osk_res_release(b);
    osk_res_release(m);
    osk_res_shutdown();
    CHECK_EQ(g2.live_count(), 0);
    CHECK_EQ(g.errors, 0);
    CHECK_EQ(g2.errors, 0);
    (void)full_a;

    // 6. T-P5: texture upgrades never hold more than max_upgrades_in_flight of the in-flight slots
    MockGpu g3;
    c.gpu = &g3.api;
    c.ext = g3.ext();
    c.budget[OSK_RES_TEXTURE] = 64u << 20;
    c.max_upgrades_in_flight = 1;
    c.max_upgrades_idle = 0;
    CHECK_EQ(osk_res_init(&c), OSK_OK);
    OskResMesh ms[6];
    for (int i = 0; i < 6; i++) ms[i] = osk_res_mesh_acquire(mkey(i), 1); // far: tails only
    settle();
    for (int i = 0; i < 6; i++) CHECK(osk_res_mesh_gpu(ms[i]) != 0);
    u32 issued0 = osk_res_stats()->requests_issued;
    osk_stream_pause(1);
    for (int i = 0; i < 6; i++) osk_res_touch(ms[i], 400); // close: every diffuse wants its full chain
    osk_res_update();
    osk_res_update();
    CHECK_EQ(osk_res_stats()->upgrades_in_flight, 1u);
    CHECK_EQ(osk_res_stats()->requests_issued, issued0 + 1);
    osk_stream_pause(0);
    for (int f = 0; f < 4000; f++) {
        for (int i = 0; i < 6; i++) osk_res_touch(ms[i], 400);
        osk_stream_pump(1000);
        osk_res_update();
        CHECK(osk_res_stats()->upgrades_in_flight <= 1u);
        u32 full = 0;
        for (int i = 0; i < 6; i++) full += osk_res_draw_state(ms[i]) == OSK_RES_DRAW_FULL;
        if (full == 6) break;
        oskshim_sleep_us(100);
    }
    for (int i = 0; i < 6; i++) CHECK_EQ(osk_res_draw_state(ms[i]), (u32)OSK_RES_DRAW_FULL);
    for (int i = 0; i < 6; i++) osk_res_release(ms[i]);
    osk_res_shutdown();
    CHECK_EQ(g3.live_count(), 0);
    CHECK_EQ(g3.errors, 0);

    osk_stream_shutdown();
    osk_pak_unmount_all();
    for (auto &p : {tex_path, mesh_path, tail_path, over_path}) std::remove(p.c_str());
    if (g_failures) { std::fprintf(stderr, "%d failures\n", g_failures); return 1; }
    std::printf("asset_textail_test OK\n");
    return 0;
}
