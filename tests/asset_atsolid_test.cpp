// Host test (T-ALPHA): "alpha test never discards" sidecar (osk/atsolid.h) in the residency layer.
//  - a listed alpha-tested material gets the OSK_MAT_AT_SOLID hint before the renderer's mesh_create reads the payload
//  - unlisted materials, listed materials without OSK_MAT_ALPHA_TEST and stale entries (mesh pak changed) are untouched
//  - the residency pass stays OSK_PASS_ALPHA_TEST (the renderer decides per frame, osk_gfx_set_at_solid)
#include "asset_mock_gpu.h"

#include <common/pak_writer.h>
#include <osk/atsolid.h>

#include "asset/asset_shim.h"
#include "asset/pak.h"
#include "asset/stream.h"

static u64 mkey(int i) { return osk_path_key(("meshes/at" + std::to_string(i) + ".nif").c_str()); }
static u64 tkey(int i) { return osk_path_key(("textures/at" + std::to_string(i) + ".dds").c_str()); }

static const OskMaterial *payload_mats(MockGpu &g, OskGpuMesh gm) {
    const u8 *p = g.live[OSK_RES_MESH][gm].mem;
    return (const OskMaterial *)(p + ((const OskMeshHeader *)p)->material_offset);
}

int main() {
    std::string tex_path = test_tmp_path("at_tex.osk"), mesh_path = test_tmp_path("at_mesh.osk");
    std::string side_path = test_tmp_path("at_side.osk");
    {
        osk::PakWriter w;
        w.open(tex_path);
        auto t = make_texture(8, 8);
        w.add(tkey(0), OSK_ASSET_TEXTURE, t.data(), t.size());
        CHECK(w.finish());
    }
    std::vector<u8> m0, m1;
    {
        std::vector<TestMaterial> mats(3);
        for (auto &m : mats) m.diffuse = tkey(0);
        mats[0].flags = OSK_MAT_ALPHA_TEST; // listed -> hint
        mats[1].flags = OSK_MAT_ALPHA_TEST; // not listed
        mats[2].flags = 0;                  // listed but not alpha-tested -> untouched
        m0 = make_mesh(mats);
        std::vector<TestMaterial> one(1);
        one[0].diffuse = tkey(0);
        one[0].flags = OSK_MAT_ALPHA_TEST;
        m1 = make_mesh(one, 64); // its sidecar entry will be stale
        osk::PakWriter w;
        w.open(mesh_path);
        w.add(mkey(0), OSK_ASSET_MESH, m0.data(), m0.size());
        w.add(mkey(1), OSK_ASSET_MESH, m1.data(), m1.size());
        CHECK(w.finish());
    }
    CHECK(osk_pak_mount(tex_path.c_str()) != nullptr);
    CHECK(osk_pak_mount(mesh_path.c_str()) != nullptr);
    {   // sidecar: entries must match the mounted pak entry (offset + size)
        const OskPakEntry *e0 = osk_assets_find(mkey(0), nullptr), *e1 = osk_assets_find(mkey(1), nullptr);
        CHECK(e0 && e1);
        if (!e0 || !e1) return 1;
        OskAtSolidEntry ents[2] = {};
        ents[0] = {mkey(0), e0->offset, e0->size, 0x5u};
        ents[1] = {mkey(1), e1->offset, e1->size + 16u, 0x1u}; // stale
        if (ents[0].mesh_key > ents[1].mesh_key) std::swap(ents[0], ents[1]);
        OskAtSolidHeader h{};
        h.magic = OSK_ATSOLID_MAGIC;
        h.version = OSK_ATSOLID_VERSION;
        h.header_size = sizeof h;
        h.entry_count = 2;
        h.entry_offset = sizeof h;
        h.materials = 3;
        std::vector<u8> blob(sizeof h + sizeof ents);
        std::memcpy(blob.data(), &h, sizeof h);
        std::memcpy(blob.data() + sizeof h, ents, sizeof ents);
        osk::PakWriter w;
        w.open(side_path);
        w.add(osk_synth_key(OSK_ASSET_ATSOLID, 0, 0, 0), OSK_ASSET_ATSOLID, blob.data(), blob.size(), "atsolid");
        CHECK(w.finish());
    }
    CHECK(osk_pak_mount(side_path.c_str()) != nullptr);
    OskStreamConfig sc;
    osk_stream_default_config(&sc);
    CHECK_EQ(osk_stream_init(&sc), OSK_OK);
    MockGpu g;
    OskResConfig c;
    osk_res_default_config(&c);
    c.gpu = &g.api;
    c.ext = g.ext();
    c.max_resources = 64;
    c.draw_gate = 0; /* the GPU handle as soon as the payload is created (textures are not the point here) */
    CHECK_EQ(osk_res_init(&c), OSK_OK);
    CHECK_EQ(osk_res_stats()->at_solid_entries, 2u);

    OskResMesh a = osk_res_mesh_acquire(mkey(0), 10), b = osk_res_mesh_acquire(mkey(1), 10);
    for (int i = 0; i < 4000 && (osk_res_state(a) != OSK_RES_RESIDENT || osk_res_state(b) != OSK_RES_RESIDENT); i++) {
        osk_stream_pump(1000);
        osk_res_update();
        oskshim_sleep_us(50);
    }
    OskGpuMesh ga = osk_res_mesh_gpu(a), gb = osk_res_mesh_gpu(b);
    CHECK(ga != 0 && gb != 0);
    if (!ga || !gb) return 1;
    const OskMaterial *ma = payload_mats(g, ga), *mb = payload_mats(g, gb);
    CHECK((ma[0].flags & (OSK_MAT_ALPHA_TEST | OSK_MAT_AT_SOLID)) == (OSK_MAT_ALPHA_TEST | OSK_MAT_AT_SOLID));
    CHECK((ma[1].flags & OSK_MAT_AT_SOLID) == 0);
    CHECK((ma[2].flags & OSK_MAT_AT_SOLID) == 0);
    CHECK((mb[0].flags & OSK_MAT_AT_SOLID) == 0); // stale entry ignored
    CHECK_EQ(osk_res_stats()->at_solid_meshes, 1u);
    CHECK_EQ(osk_res_stats()->at_solid_materials, 1u);
    CHECK_EQ(osk_res_stats()->at_solid_stale, 1u);
    const OskResSubmeshInfo *subs = nullptr;
    u32 n = 0;
    osk_res_mesh_draw_info(a, &subs, &n, nullptr);
    CHECK_EQ(n, 3u);
    if (n == 3) {
        CHECK_EQ(subs[0].pass, (u8)OSK_PASS_ALPHA_TEST);
        CHECK_EQ(subs[2].pass, (u8)OSK_PASS_OPAQUE);
    }
    CHECK_EQ(g.errors, 0u);
    osk_res_release(a);
    osk_res_release(b);
    osk_res_shutdown();
    osk_stream_shutdown();
    osk_pak_unmount_all();
    for (auto &p : {tex_path, mesh_path, side_path}) std::remove(p.c_str());
    if (g_failures) { std::fprintf(stderr, "%d failures\n", g_failures); return 1; }
    std::printf("asset_atsolid_test OK\n");
    return 0;
}
