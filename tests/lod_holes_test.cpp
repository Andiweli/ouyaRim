// The holes of distant houses (asset/lod_holes.h): the few triangles that show a hole of their texture become a submesh of their
// own that is alpha-tested, in every list and cell; the rest keeps its material; nothing is lost.
#include "asset_mock_gpu.h"

#include <common/pak_writer.h>

#include <algorithm>
#include <map>

#include "asset/asset_shim.h"
#include "asset/lod_holes.h"
#include "asset/pak.h"
#include "asset/stream.h"

static const u64 k_atlas = osk_path_key("textures/terrain/tamriel/objects/tamriel.objects.dds"), k_rock = osk_path_key("textures/rock.dds");
static const u32 K = 240; // triangles of the full list of a shape

// 256 x 256, UBC2: one block of its 128 x 128 level is a hole, texels 64..67 x 32..35 (u 0.5, v 0.25)
static std::vector<u8> atlas() {
    OskTextureHeader h{};
    h.magic = OSK_TEXTURE_MAGIC, h.version = OSK_TEXTURE_VERSION, h.width = h.height = 256, h.mip_count = 9, h.format = OSK_TEX_UBC2;
    h.layout = OSK_TEX_LAYOUT_SWIZZLED, h.data_offset = 128;
    for (u32 k = 0; k < h.mip_count; k++) h.mip_offset[k] = h.data_size, h.data_size += gfx_tl_level_size(OSK_TEX_UBC2, 256, 256, k);
    h.face_size = h.data_size;
    std::vector<u8> b(128 + h.data_size, 0xFF);
    std::memcpy(b.data(), &h, sizeof h);
    std::memset(&b[128 + h.mip_offset[1] + 16 * gfx_tl_swizzle_index(16, 8, 32, 32)], 0, 8);
    return b;
}
static bool holed(u32 t) { return t % 5u == 2u; }

// Two shapes, the small things (material 0) and high-detail rock (1), each with its own vertices; `lists` lists of K, K / 2, K / 2
// triangles; triangle t of shape s has the vertices 3t.., and a hole when holed(t).
static std::vector<u8> block(u32 lists, bool cells) {
    const u32 per = 3u * K, nv = 2u * per, n[3] = {K, K / 2u, K / 2u};
    OskMeshHeader h{};
    h.magic = OSK_MESH_MAGIC, h.version = OSK_MESH_VERSION, h.vertex_format = OSK_VF_STATIC, h.vertex_stride = 20, h.vertex_count = nv, h.index_count = 2u * per;
    h.submesh_count = h.material_count = 2, h.flags = (u16)((lists > 1 ? OSK_MESH_F_LODS : 0) | (cells ? OSK_MESH_F_LODCELLS : 0));
    for (int a = 0; a < 3; a++) h.bounds_max[a] = 100.f, h.pos_scale[a] = 0.01f;
    h.sphere[3] = 200.f;
    u32 ni = 0;
    for (u32 l = 0; l < lists; l++) ni += 2u * 3u * n[l];
    h.submesh_offset = 112, h.material_offset = 192, h.vertex_offset = 416, h.index_offset = h.vertex_offset + nv * 20u;
    const u32 lod_at = (h.index_offset + ni * 2u + 15u) & ~15u, cell_at = (u32)(lod_at + sizeof(OskMeshLodTable) + 4 * sizeof(OskMeshLodRange) + 15u) & ~15u;
    if (h.flags) h.reserved[0] = lod_at;
    std::vector<u8> b(cell_at + 6 * sizeof(OskMeshCellRange), 0);
    std::memcpy(b.data(), &h, sizeof h);
    OskSubmesh sm[2] = {};
    OskMaterial mt[2] = {};
    for (u32 s = 0; s < 2; s++) {
        sm[s].vertex_first = s * per, sm[s].vertex_count = per, sm[s].index_first = s * per, sm[s].index_count = per, sm[s].material = (u16)s, sm[s].sphere[3] = 200.f;
        mt[s].diffuse_key = s ? k_rock : k_atlas, mt[s].normal_key = k_rock, mt[s].shader_class = OSK_SHADER_LOD, mt[s].flags = OSK_MAT_NORMAL_MAP | (s ? (u32)OSK_MAT_VERTEX_COLOR : 0u);
        for (u32 v = 0; v < per; v++) {
            u16 uv[2] = {(u16)(0x3000 + v % 3u), 0x3000}; // 0.125: whole
            if (holed(v / 3u)) uv[0] = v % 3u == 1u ? 0x3A00 : 0x3400, uv[1] = v % 3u == 2u ? 0x3800 : 0x3000; // 0.25 .. 0.75 x 0.125 .. 0.5, around the hole
            std::memcpy(&b[h.vertex_offset + (s * per + v) * 20u + 12u], uv, 4);
        }
    }
    std::memcpy(&b[h.submesh_offset], sm, sizeof sm), std::memcpy(&b[h.material_offset], mt, sizeof mt);
    OskMeshLodTable lt{};
    lt.magic = OSK_MESH_LOD_MAGIC, lt.level_count = (u16)(lists - 1), lt.submesh_count = 2, lt.error[0] = 5.f, lt.error[1] = lists > 2 ? 50.f : 0.f, lt.reserved[0] = cells ? cell_at : 0;
    OskMeshLodRange lr[4] = {};
    OskMeshCellRange cr[6] = {};
    u16 *ib = (u16 *)(void *)&b[h.index_offset];
    for (u32 l = 0, at = 0; l < lists; l++)
        for (u32 s = 0; s < 2; s++) {
            if (l) lr[(l - 1) * 2 + s] = {at, 3u * n[l]};
            for (u32 c = 0; c <= 16; c++) cr[l * 2 + s].offsets[c] = at + 3u * (n[l] * c / 16u);
            for (u32 i = 0; i < 3u * n[l]; i++) ib[at++] = (u16)i;
        }
    if (h.flags) std::memcpy(&b[lod_at], &lt, sizeof lt), std::memcpy(&b[lod_at + sizeof lt], lr, (lists - 1) * 2 * sizeof *lr);
    if (cells) std::memcpy(&b[cell_at], cr, sizeof cr);
    return b;
}

// What is left after the split: shapes 0 and 1, and the holes as 2; triangle by triangle, in the cells they were in.
static void check_split(const u8 *p, u32 size, bool cells) {
    const OskMeshHeader *h = (const OskMeshHeader *)(const void *)p;
    CHECK(h->submesh_count == 3 && h->material_count == 3);
    const OskMeshLodTable *lt = osk_meshlod_table(h, size);
    CHECK(lt && lt->level_count == 1 && lt->error[0] == 5.f);
    if (!lt || h->submesh_count != 3) return;
    const OskSubmesh *sm = (const OskSubmesh *)(const void *)(p + h->submesh_offset);
    const OskMaterial *mt = (const OskMaterial *)(const void *)(p + h->material_offset);
    CHECK(sm[0].material == 0 && sm[1].material == 1 && sm[2].material == 2 && sm[2].vertex_first == 0);
    CHECK(mt[0].normal_key == k_rock && !(mt[0].flags & OSK_MAT_ALPHA_TEST) && (mt[0].flags & OSK_MAT_NORMAL_MAP));
    CHECK(mt[1].normal_key == k_rock && !(mt[1].flags & OSK_MAT_ALPHA_TEST));
    CHECK(mt[2].diffuse_key == k_atlas && !mt[2].normal_key && (mt[2].flags & OSK_MAT_ALPHA_TEST) && !(mt[2].flags & OSK_MAT_NORMAL_MAP) && mt[2].alpha_ref == 128);
    const OskMeshCellRange *cr = osk_mesh_cell_table(h, size);
    CHECK((cr != nullptr) == cells);
    const u16 *ib = (const u16 *)(const void *)(p + h->index_offset);
    for (u32 l = 0; l < 2; l++) {
        const u32 n = l ? K / 2u : K;
        std::map<u32, int> seen[2];
        for (u32 s = 0; s < 3; s++) {
            const u32 first = l ? osk_meshlod_ranges(lt)[s].index_first : sm[s].index_first, count = l ? osk_meshlod_ranges(lt)[s].index_count : sm[s].index_count;
            for (u32 i = first; i < first + count; i += 3) {
                const u32 t = ib[i] / 3u;
                CHECK(ib[i + 1] == ib[i] + 1 && ib[i + 2] == ib[i] + 2);
                if (s != 1) CHECK(holed(t) == (s == 2));
                seen[s == 1][t]++;
                if (!cr) continue;
                u32 c = 0, was = 0;
                while (i >= cr[l * 3 + s].offsets[c + 1]) c++;
                while (t >= n * (was + 1) / 16u) was++;
                CHECK(c == was);
            }
        }
        for (auto &m : seen) {
            CHECK(m.size() == n);
            for (auto &e : m) CHECK(e.second == 1);
        }
    }
}

int main() {
    const std::vector<u8> tex = atlas();
    OskTextureHeader th;
    std::memcpy(&th, tex.data(), sizeof th);
    static OskHoleMask m;
    CHECK(osk_hole_level(&th) == 1);
    CHECK(osk_hole_mask(&m, k_atlas, &th, &tex[th.data_offset + th.mip_offset[1]]) && m.w == 128 && m.h == 128);
    for (u32 y = 0; y < 128; y++)
        for (u32 x = 0; x < 128; x++) CHECK(((m.bit[y][x / 8] >> (x & 7)) & 1) == (x >= 64 && x < 68 && y >= 32 && y < 36));
    const f32 beside[3][2] = {{60.f, 30.f}, {64.f, 30.f}, {64.f, 40.f}}, touch[3][2] = {{60.f, 30.f}, {65.f, 30.f}, {65.f, 40.f}}, inside[3][2] = {{65.2f, 33.2f}, {65.4f, 33.2f}, {65.2f, 33.4f}},
              around[3][2] = {{0.f, 0.f}, {128.f, 0.f}, {0.f, 128.f}}, past[3][2] = {{0.f, 0.f}, {90.f, 0.f}, {0.f, 40.f}};
    CHECK(!osk_hole_shows(&m, beside) && osk_hole_shows(&m, touch) && osk_hole_shows(&m, inside) && osk_hole_shows(&m, around) && !osk_hole_shows(&m, past));
    CHECK(osk_hole_half(0x3800) == .5f && osk_hole_half(0x3C00) == 1.f && osk_hole_half(0) == 0.f && osk_hole_half(0xB800) == -.5f);

    OskTextureHeader t5 = th; // UBC3: both kinds of steps between its two values
    t5.format = OSK_TEX_UBC3, t5.width = t5.height = 4, t5.mip_count = 1;
    const u8 seven[16] = {255, 0, 0x88, 0xC6, 0xFA, 0x88, 0xC6, 0xFA}, five[16] = {0, 255, 0x88, 0xC6, 0xFA, 0x88, 0xC6, 0xFA}; // texel i has code i & 7
    CHECK(osk_hole_mask(&m, 1, &t5, seven) && m.bit[0][0] == 0x0E && m.bit[1][0] == 0x0F);
    CHECK(osk_hole_mask(&m, 1, &t5, five) && m.bit[0][0] == 0x0D && m.bit[1][0] == 0x07);
    CHECK(osk_hole_mask(&m, k_atlas, &th, &tex[th.data_offset + th.mip_offset[1]]));

    for (int cells = 0; cells < 2; cells++) {
        std::vector<u8> b = block(3, cells != 0);
        CHECK(osk_lod_holes_split(&m, 1, b.data(), (u32)b.size()) == 1);
        check_split(b.data(), (u32)b.size(), cells != 0);
        const std::vector<u8> once = b;
        CHECK(osk_lod_holes_split(&m, 1, b.data(), (u32)b.size()) == 0 && b == once); // no level left to make place
        const std::vector<u8> two = block(2, cells != 0), one = block(1, cells != 0);
        for (const auto &w : {two, one}) CHECK((b = w, osk_lod_holes_split(&m, 1, b.data(), (u32)b.size()) == 0) && b == w); // nor here, and most of it is whole
    }
    static OskHoleMask none = m, other = m;
    std::memset(none.bit, 0, sizeof none.bit), other.key = 5;
    std::vector<u8> b = block(3, true);
    const std::vector<u8> b0 = b;
    CHECK(osk_lod_holes_split(&none, 1, b.data(), (u32)b.size()) == 0 && osk_lod_holes_split(&other, 1, b.data(), (u32)b.size()) == 0 && osk_lod_holes_split(&m, 0, b.data(), (u32)b.size()) == 0 && b == b0);
    static OskHoleMask full = m;
    std::memset(full.bit, 255, sizeof full.bit); // a block that has nothing but holes is tested as it is
    CHECK(osk_lod_holes_split(&full, 1, b.data(), (u32)b.size()) == 2);
    const OskMaterial *mt = (const OskMaterial *)(const void *)&b[192];
    CHECK((mt[0].flags & OSK_MAT_ALPHA_TEST) && !mt[0].normal_key && !(mt[1].flags & OSK_MAT_ALPHA_TEST) && mt[1].normal_key);

    // and as the loader does it
    const std::string path = test_tmp_path("lod_holes.osk");
    const u64 key = osk_path_key("meshes/terrain/tamriel/objects/tamriel.4.8.-8.bto");
    {
        osk::PakWriter w;
        w.open(path);
        w.add(k_atlas, OSK_ASSET_TEXTURE, tex.data(), tex.size());
        const auto r = make_texture(8, 8);
        w.add(k_rock, OSK_ASSET_TEXTURE, r.data(), r.size());
        w.add(key, OSK_ASSET_MESH, b0.data(), b0.size());
        CHECK(w.finish());
    }
    CHECK(osk_pak_mount(path.c_str()) != nullptr);
    OskStreamConfig sc;
    osk_stream_default_config(&sc);
    CHECK_EQ(osk_stream_init(&sc), OSK_OK);
    {
        MockGpu g;
        OskResConfig c;
        osk_res_default_config(&c);
        c.gpu = &g.api, c.ext = g.ext(), c.max_resources = 64, c.draw_gate = 0;
        CHECK_EQ(osk_res_init(&c), OSK_OK);
        CHECK_EQ(osk_res_load_lod_holes(), 1u); // (no Sovngarde here)
        const OskResMesh r = osk_res_mesh_acquire(key, 10);
        for (int i = 0; i < 4000 && osk_res_state(r) != OSK_RES_RESIDENT; i++) osk_stream_pump(1000), osk_res_update(), oskshim_sleep_us(50);
        const OskGpuMesh gm = osk_res_mesh_gpu(r);
        CHECK(gm != 0);
        if (!gm) return 1;
        check_split(g.live[OSK_RES_MESH][gm].mem, (u32)b0.size(), true);
        const OskResSubmeshInfo *subs = nullptr;
        u32 n = 0;
        osk_res_mesh_draw_info(r, &subs, &n, nullptr);
        CHECK(n == 3 && subs[0].pass == OSK_PASS_OPAQUE && subs[1].pass == OSK_PASS_OPAQUE && subs[2].pass == OSK_PASS_ALPHA_TEST);
        CHECK_EQ(g.errors, 0u);
        osk_res_release(r);
        osk_res_shutdown();
    }
    osk_stream_shutdown();
    osk_pak_unmount_all();
    std::remove(path.c_str());
    if (!g_failures) std::printf("lod_holes_test OK\n");
    return g_failures != 0;
}
