// Tree LOD (engine/world/world_landscape.c): a block's instances whose TREE ref is disabled (script state, else the
// resolved initial state from the parent source) are built as zero-area quads — no extra draws, no per-frame work —
// while enabled / unknown refs keep their billboard. Small synthetic world: 4x4 cells + one kind-2 OSKB block.
#include <cmath>

#include <common/pak_writer.h>

#include "asset/asset_shim.h"
#include "asset/pak.h"
#include "asset/stream.h"
#include "asset_mock_gpu.h"
#include "world/synth_mesh.h"
#include "world/world.h"
extern "C" {
#include "world/world_landscape.h"
}
#include "world_view_util.h"

#include <osk/landscape.h>

static const u32 WORLD = 0x3D;
static const u32 T_PLAIN = 0x7E000001u, T_SCRIPT_OFF = 0x7E000002u, T_SCRIPT_ON = 0x7E000003u, T_INIT_OFF = 0x7E000004u;
static const u32 TREES[4] = {T_PLAIN, T_SCRIPT_OFF, T_SCRIPT_ON, T_INIT_OFF};
static u64 tex_key(int i) { return osk_path_key(("textures/t/t" + std::to_string(i) + ".dds").c_str()); }

static int state_fn(void *, u32 form) { return form == T_SCRIPT_OFF ? 1 : form == T_SCRIPT_ON ? 0 : -1; }
static int parent_fn(void *, u32 form) { return form == T_SCRIPT_ON || form == T_INIT_OFF ? 1 : -1; }

static std::string build_pak() {
    std::string path = test_tmp_path("treelod.osk");
    osk::PakWriter w;
    w.open(path);
    auto t = make_texture(64, 64);
    w.add(tex_key(0), OSK_ASSET_TEXTURE, t.data(), t.size());
    std::vector<OskWorldCellEntry> cells;
    for (int y = 0; y < 4; y++)
        for (int x = 0; x < 4; x++) {
            OskWorldCellEntry e{};
            e.grid_x = (s16)x; e.grid_y = (s16)y; e.flags = OSK_CELLF_EXTERIOR | OSK_CELLF_HAS_TERRAIN;
            e.z_min = -200; e.z_max = 600;
            cells.push_back(e);
            u64 layers[4][5] = {};
            for (int q = 0; q < 4; q++) layers[q][0] = tex_key(0);
            u64 tk = osk_synth_key(OSK_ASSET_TERRAIN, WORLD, (u32)x, (u32)y);
            auto c = make_cell(WORLD, x, y, {}, tk);
            w.add(osk_synth_key(OSK_ASSET_CELL, WORLD, (u32)x, (u32)y), OSK_ASSET_CELL, c.data(), c.size());
            auto tr = make_terrain(WORLD, x, y, layers);
            w.add(tk, OSK_ASSET_TERRAIN, tr.data(), tr.size());
        }
    // the OSKB block: 4 trees in cell (0, 0), one type
    {
        std::vector<u8> b(256, 0);
        OskTreeLodHeader h{};
        h.magic = OSK_TREELOD_MAGIC; h.version = OSK_TREELOD_VERSION; h.world_form_id = WORLD;
        h.level = 4; h.atlas_key = tex_key(0);
        h.type_count = 1; h.type_offset = 96;
        h.instance_count = 4; h.instance_offset = 128;
        h.ref_offset = 192;
        h.cell_count = 1; h.cell_offset = 208;
        OskTreeLodType ty{};
        ty.width = 400.f; ty.height = 800.f; ty.uv_max[0] = ty.uv_max[1] = 1.f;
        std::memcpy(b.data() + 96, &ty, sizeof ty);
        for (int i = 0; i < 4; i++) {
            OskTreeLodInstance in{};
            in.pos[0] = 500.f + 700.f * (f32)i; in.pos[1] = 1000.f; in.pos[2] = 0.f;
            in.scale_q = 64;
            std::memcpy(b.data() + 128 + 16 * i, &in, sizeof in);
            std::memcpy(b.data() + 192 + 4 * i, &TREES[i], 4);
        }
        OskTreeLodCell tc{};
        tc.first = 0; tc.count = 4;
        std::memcpy(b.data() + 208, &tc, sizeof tc);
        h.bounds_max[0] = h.bounds_max[1] = 4096.f; h.bounds_max[2] = 800.f;
        std::memcpy(b.data(), &h, sizeof h);
        w.add(osk_treelod_key(WORLD, 4, 0, 0), OSK_ASSET_WORLD, b.data(), b.size());
    }
    OskWorldLodEntry le{};
    le.level = 4; le.kind = 2; le.mesh_key = osk_treelod_key(WORLD, 4, 0, 0);
    OskWorldHeader h{};
    h.magic = OSK_WORLD_MAGIC; h.version = OSK_WORLD_VERSION; h.world_form_id = WORLD;
    std::strcpy(h.editor_id, "TreeWorld");
    h.min_x = 0; h.min_y = 0; h.max_x = 3; h.max_y = 3;
    std::vector<u8> b(sizeof h);
    pad16(b);
    h.cell_count = (u32)cells.size(); h.cell_offset = (u32)b.size();
    b.insert(b.end(), (u8 *)cells.data(), (u8 *)(cells.data() + cells.size()));
    pad16(b);
    h.lod_count = 1; h.lod_offset = (u32)b.size();
    b.insert(b.end(), (u8 *)&le, (u8 *)(&le + 1));
    std::memcpy(b.data(), &h, sizeof h);
    w.add(osk_synth_key(OSK_ASSET_WORLD, WORLD, 0, 0), OSK_ASSET_WORLD, b.data(), b.size(), "world");
    w.finish();
    return path;
}

// The tree LOD mesh the world built on the mock GPU (synthetic kind OSK_SYNTH_TREELOD), or nullptr.
static const OskMeshHeader *find_tree_mesh(const MockGpu &gpu) {
    for (auto &kv : gpu.live[OSK_RES_MESH]) {
        const OskMeshHeader *mh = (const OskMeshHeader *)kv.second.mem;
        if (mh->magic == OSK_MESH_MAGIC && osk_synth_kind(mh) == OSK_SYNTH_TREELOD) return mh;
    }
    return nullptr;
}

static u32 run(MockGpu &gpu, const OskWorldConfig &wc, bool with_state, u32 *hidden_quads) {
    CHECK_EQ(osk_world_init(&wc), OSK_OK);
    if (with_state) { // installed by the app after osk_world_init
        osk_world_set_ref_state_fn(state_fn, nullptr);
        osk_world_set_ref_parent_fn(parent_fn, nullptr);
    }
    CHECK_EQ(osk_world_open(osk_synth_key(OSK_ASSET_WORLD, WORLD, 0, 0)), OSK_OK);
    const float pos[3] = {2.5f * OSK_CELL_SIZE, 2.5f * OSK_CELL_SIZE, 300.f}, zero[3] = {0, 0, 0};
    static OskDrawItem items[512];
    OskDrawList dl{};
    dl.items = items, dl.capacity = 512;
    const OskMeshHeader *mh = nullptr;
    for (int i = 0; i < 2000 && !mh; i++) {
        osk_stream_pump(4000);
        osk_res_update();
        osk_world_update(pos, zero);
        OskFrameView v = make_view(pos[0], pos[1], pos[2], 0.f, 0.f);
        dl.count = 0;
        osk_world_build_draws(&v, &dl);
        mh = find_tree_mesh(gpu);
        if (!mh) oskshim_sleep_us(100);
    }
    CHECK(mh != nullptr);
    u32 hidden = 0, n = 0;
    if (mh) {
        n = mh->vertex_count / 4;
        const OskSynthVert *vt = (const OskSynthVert *)((const u8 *)mh + mh->vertex_offset);
        for (u32 k = 0; k < n; k++) {
            const OskSynthVert *q = &vt[k * 4];
            const bool flat = q[0].pos[2] == q[2].pos[2] && q[0].col[3] == 0 && q[1].nrm[0] == 0;
            if (flat) hidden |= 1u << k;
        }
        CHECK_EQ(n, 4u);
    }
    *hidden_quads = hidden;
    const u32 counted = wl_tree_lod_hidden();
    osk_world_shutdown();
    osk_world_set_ref_state_fn(nullptr, nullptr);
    osk_world_set_ref_parent_fn(nullptr, nullptr);
    return counted;
}

int main() {
    std::string pak = build_pak();
    CHECK(osk_pak_mount(pak.c_str()) != nullptr);
    OskStreamConfig sc;
    osk_stream_default_config(&sc);
    CHECK_EQ(osk_stream_init(&sc), OSK_OK);
    MockGpu gpu;
    OskResConfig rc;
    osk_res_default_config(&rc);
    rc.gpu = &gpu.api;
    rc.ext = gpu.ext();
    rc.max_resources = 256;
    CHECK_EQ(osk_res_init(&rc), OSK_OK);
    OskWorldConfig wc;
    osk_world_default_config(&wc);
    wc.cell_heap_bytes = 1u << 20;
    wc.gpu = &gpu.api;

    u32 quads = 0;
    // no state source: every tree drawn
    CHECK_EQ(run(gpu, wc, false, &quads), 0u);
    CHECK_EQ(quads, 0u);
    // script-disabled and initially-disabled (unknown to scripts) trees are flattened; the script-enabled one, whose
    // initial state is disabled, and the plain one keep their billboards
    CHECK_EQ(run(gpu, wc, true, &quads), 2u);
    CHECK_EQ(quads, (1u << 1) | (1u << 3));
    std::printf("tree lod: disabled refs flattened (mask %x)\n", quads);

    osk_res_shutdown();
    osk_stream_shutdown();
    osk_pak_unmount_all();
    CHECK_EQ(gpu.errors, 0);
    std::remove(pak.c_str());
    if (g_failures) { std::fprintf(stderr, "%d failures\n", g_failures); return 1; }
    std::printf("world_treelod_test OK\n");
    return 0;
}
