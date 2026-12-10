// Host test (T-LODSNOW): the distant-object normals + snow table (osk/lodsnow.h) in the residency layer.
//  - a listed mesh loses its "model-space" normal map (flag, key and texture request), its other materials are untouched
//  - mode 2 also marks the LOD material, gives it the snow colour and zeroes the alpha of the bare vertices only
//  - mode 3 does the same and keeps the normal map, as a tangent-space one
//  - an entry made from another payload is ignored
#include "asset_mock_gpu.h"

#include <common/pak_writer.h>
#include <osk/lodsnow.h>

#include "asset/asset_shim.h"
#include "asset/pak.h"
#include "asset/stream.h"

static u64 mkey(int i) { return osk_path_key(("meshes/ls" + std::to_string(i) + ".bto").c_str()); }
static const u64 k_diffuse = osk_path_key("textures/ls.dds"), k_normal = osk_path_key("textures/ls_n.dds");

static OskGpuMesh load(u64 key, OskResMesh *h) {
    *h = osk_res_mesh_acquire(key, 10);
    for (int i = 0; i < 4000 && osk_res_state(*h) != OSK_RES_RESIDENT; i++) {
        osk_stream_pump(1000);
        osk_res_update();
        oskshim_sleep_us(50);
    }
    return osk_res_mesh_gpu(*h);
}

int main() {
    std::string tex_path = test_tmp_path("ls_tex.osk"), mesh_path = test_tmp_path("ls_mesh.osk");
    std::string side_path = test_tmp_path("ls_side.osk");
    {
        osk::PakWriter w;
        w.open(tex_path);
        auto t = make_texture(8, 8);
        w.add(k_diffuse, OSK_ASSET_TEXTURE, t.data(), t.size());
        w.add(k_normal, OSK_ASSET_TEXTURE, t.data(), t.size());
        CHECK(w.finish());
    }
    std::vector<u8> m[2];
    {
        std::vector<TestMaterial> mats(2);
        mats[0].diffuse = mats[1].diffuse = k_diffuse;
        mats[0].normal = mats[1].normal = k_normal;
        mats[0].flags = mats[1].flags = OSK_MAT_MODEL_SPACE_NORMALS;
        mats[0].shader = OSK_SHADER_LOD;
        mats[0].flags |= OSK_MAT_VERTEX_COLOR;
        m[0] = make_mesh(mats, 40);      // 6 + 2 vertices
        m[1] = make_mesh(mats, 40, 70.f); // same size, other header: its entry is stale
        osk::PakWriter w;
        w.open(mesh_path);
        for (int i = 0; i < 2; i++) w.add(mkey(i), OSK_ASSET_MESH, m[i].data(), m[i].size());
        CHECK(w.finish());
    }
    {
        const u8 runs[] = {2, 3, 3}; // 2 bare, 3 snow, 3 bare
        OskLodSnowEntry e[2] = {};
        for (int i = 0; i < 2; i++) {
            OskMeshHeader h;
            std::memcpy(&h, m[0].data(), sizeof h);
            e[i].mesh_key = mkey(i);
            e[i].src_size = (u32)m[0].size();
            e[i].header_hash = osk_lodsnow_hash(&h, sizeof h);
            e[i].vertex_count = h.vertex_count;
            e[i].data_size = sizeof runs;
        }
        if (e[0].mesh_key > e[1].mesh_key) std::swap(e[0], e[1]);
        OskLodSnowHeader h{};
        h.magic = OSK_LODSNOW_MAGIC;
        h.version = OSK_LODSNOW_VERSION;
        h.header_size = sizeof h;
        h.entry_count = 2;
        h.entry_offset = sizeof h;
        h.data_offset = sizeof h + sizeof e;
        h.data_size = sizeof runs;
        std::vector<u8> blob((const u8 *)&h, (const u8 *)&h + sizeof h);
        blob.insert(blob.end(), (const u8 *)e, (const u8 *)e + sizeof e);
        blob.insert(blob.end(), runs, runs + sizeof runs);
        osk::PakWriter w;
        w.open(side_path);
        w.add(osk_path_key(OSK_LODSNOW_KEY_PATH), OSK_ASSET_RAW, blob.data(), blob.size(), OSK_LODSNOW_KEY_PATH);
        CHECK(w.finish());
    }
    for (auto *p : {&tex_path, &mesh_path, &side_path}) CHECK(osk_pak_mount(p->c_str()) != nullptr);
    for (u32 mode = 0; mode <= 3; mode++) {
        OskStreamConfig sc;
        osk_stream_default_config(&sc);
        CHECK_EQ(osk_stream_init(&sc), OSK_OK);
        MockGpu g;
        OskResConfig c;
        osk_res_default_config(&c);
        c.gpu = &g.api;
        c.ext = g.ext();
        c.max_resources = 64;
        c.draw_gate = 0;
        CHECK_EQ(osk_res_init(&c), OSK_OK);
        CHECK_EQ(osk_res_load_lodsnow(mode), mode ? 2u : 0u);
        OskResMesh hs[2];
        for (int i = 0; i < 2; i++) {
            const OskGpuMesh gm = load(mkey(i), &hs[i]);
            CHECK(gm != 0);
            if (!gm) return 1;
            const u8 *p = g.live[OSK_RES_MESH][gm].mem;
            const OskMeshHeader *h = (const OskMeshHeader *)p;
            const OskMaterial *mt = (const OskMaterial *)(p + h->material_offset);
            const u32 nm = OSK_MAT_MODEL_SPACE_NORMALS | OSK_MAT_NORMAL_MAP;
            const bool hit = mode && i == 0;
            CHECK_EQ(mt[0].flags & nm, !hit ? nm : mode == 3 ? (u32)OSK_MAT_NORMAL_MAP : 0u); // 3 = per pixel
            CHECK_EQ(mt[0].normal_key != 0, !hit || mode == 3);
            CHECK_EQ(mt[1].flags & nm, nm); // not class LOD
            CHECK_EQ((mt[0].flags & OSK_MAT_LOD_SNOW) != 0, hit && mode >= 2);
            if (hit && mode >= 2) CHECK(mt[0].specular[0] == k_osk_lodsnow_color[1][0]); // vertex colours = HD
            for (u32 v = 0; v < h->vertex_count; v++) {
                const u8 *vx = p + h->vertex_offset + v * h->vertex_stride;
                const bool bare = v < 2 || v >= 5;
                CHECK_EQ(vx[19], hit && mode >= 2 && bare ? 0 : 0x11);
                CHECK_EQ(vx[18], 0x11);
            }
        }
        CHECK_EQ(osk_res_stats()->lod_snow_meshes, mode ? 1u : 0u);
        CHECK_EQ(osk_res_stats()->lod_snow_stale, mode ? 1u : 0u);
        CHECK_EQ(g.errors, 0u);
        for (OskResMesh r : hs) osk_res_release(r);
        osk_res_shutdown();
        osk_stream_shutdown();
    }
    osk_pak_unmount_all();
    for (auto &p : {tex_path, mesh_path, side_path}) std::remove(p.c_str());
    if (!g_failures) std::printf("asset_lodsnow_test OK\n");
    return g_failures != 0;
}
