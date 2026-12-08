// O1 host tests (synthetic data only): osk-batch cell batching (eligibility, geometry, table validation, strip
// round trip) and the engine/world runtime path (batch drawn instead of its refs, fallback when the batch mesh is
// missing, disabled config).
#include <cmath>

#include <common/pak_writer.h>

#include "asset/asset_shim.h"
#include "asset/pak.h"
#include "asset/stream.h"
#include "asset_mock_gpu.h"
#include "batch_build.h"
#include "world/world.h"
#include "world_view_util.h"

static const u32 WORLD_A = 0x3C, WORLD_B = 0x3D;

static u64 mkey(const char *n) { return osk_path_key((std::string("meshes/t/") + n + ".nif").c_str()); }
static u64 tkey(int i) { return osk_path_key(("textures/t/t" + std::to_string(i) + ".dds").c_str()); }

struct Fixture {
    std::vector<u8> rock, glass, house;
    std::vector<TestRef> refs;
};

static Fixture make_fixture() {
    Fixture f;
    std::vector<TestMaterial> m1(1), m2(1);
    m1[0].diffuse = tkey(0);
    m2[0].diffuse = tkey(1);
    m2[0].flags = OSK_MAT_ALPHA_BLEND;
    f.rock = make_mesh(m1, 0, 40.f);
    f.glass = make_mesh(m2, 0, 40.f);
    f.house = make_mesh(m1, 0, 900.f);
    // refs 0..2: small rocks (batched); 3: alpha-blend (material veto); 4: big (radius veto); 5: door (flag veto)
    f.refs.push_back({mkey("rock"), 1900.f, 1600.f, 0.f, 40.f});
    f.refs.push_back({mkey("rock"), 1800.f, 1800.f, 10.f, 40.f});
    f.refs.push_back({mkey("rock"), 2000.f, 1700.f, 20.f, 40.f});
    f.refs.push_back({mkey("glass"), 2200.f, 1900.f, 0.f, 40.f});
    f.refs.push_back({mkey("house"), 2050.f, 2500.f, 0.f, 900.f});
    TestRef door{mkey("rock"), 1950.f, 2000.f, 0.f, 40.f};
    door.flags = OSK_REFF_DOOR;
    f.refs.push_back(door);
    return f;
}

static osk::batch::MeshLookup lookup_for(const Fixture &f) {
    return [&f](u64 k) -> const std::vector<u8> * {
        if (k == mkey("rock")) return &f.rock;
        if (k == mkey("glass")) return &f.glass;
        if (k == mkey("house")) return &f.house;
        return nullptr;
    };
}

static void test_converter(const Fixture &f) {
    std::vector<u8> cell = make_cell(WORLD_A, 0, 0, f.refs, 0, OSK_CELLF_EXTERIOR, 0x5000);
    const std::vector<u8> orig = cell;
    osk::batch::Options opt;
    osk::batch::Stats st;
    std::vector<osk::batch::MeshOut> meshes;
    std::string err;
    CHECK(osk::batch::batch_cell(cell, lookup_for(f), nullptr, opt, meshes, st, &err));
    CHECK(osk::batch::validate_cell(cell, &err));
    CHECK_EQ(st.refs_batched, 3);
    CHECK_EQ(st.batches, 1);
    CHECK_EQ(st.submeshes, 1);
    CHECK_EQ(st.rejected_material, 1);
    CHECK_EQ(st.rejected_radius, 1);
    CHECK_EQ(st.rejected_flags, 1);
    CHECK_EQ(st.ref_draws_before, 3);
    CHECK(!meshes.empty());
    const OskCellHeader *h = (const OskCellHeader *)cell.data();
    u32 toff = osk_cell_batch_table_offset(h);
    CHECK(toff >= orig.size() && (toff & 15u) == 0);
    const OskCellBatchTable *t = (const OskCellBatchTable *)(cell.data() + toff);
    CHECK_EQ(t->magic, OSK_CELL_BATCH_MAGIC);
    CHECK_EQ(t->batch_count, 1);
    const OskCellBatch *b = (const OskCellBatch *)(t + 1);
    CHECK_EQ(b->mesh_key, osk::batch::batch_mesh_key(0x5000, 0, 0));
    CHECK_EQ(b->ref_count, 3);
    const OskCellRef *refs = (const OskCellRef *)(cell.data() + h->ref_offset);
    for (int i = 0; i < 6; i++) CHECK_EQ((refs[i].flags & OSK_REFF_BATCHED) != 0, i < 3);
    // geometry: every batch vertex = some source vertex transformed by its ref's world matrix
    const OskMeshHeader *sh = (const OskMeshHeader *)f.rock.data();
    s16 q[4];
    std::memcpy(q, f.rock.data() + sh->vertex_offset, 8);
    f32 o[3];
    for (int k = 0; k < 3; k++) o[k] = q[k] * sh->pos_scale[k] + sh->pos_bias[k];
    const OskMeshHeader *bh = (const OskMeshHeader *)meshes[0].bytes.data();
    CHECK_EQ(bh->vertex_format, OSK_VF_STATIC);
    CHECK_EQ(bh->vertex_count, 9);
    CHECK_EQ(bh->index_count, 9);
    for (u32 v = 0; v < bh->vertex_count; v++) {
        std::memcpy(q, meshes[0].bytes.data() + bh->vertex_offset + v * 20, 8);
        f32 w[3];
        for (int k = 0; k < 3; k++) w[k] = q[k] * bh->pos_scale[k] + bh->pos_bias[k] + b->world[k * 4 + 3];
        const TestRef &r = f.refs[v / 3];
        CHECK(std::fabs(w[0] - (r.x + o[0])) < 0.1f && std::fabs(w[1] - (r.y + o[1])) < 0.1f &&
              std::fabs(w[2] - (r.z + o[2])) < 0.1f);
    }
    // filter veto + strip round trip
    std::vector<u8> c2 = orig;
    osk::batch::Stats st2;
    std::vector<osk::batch::MeshOut> m2;
    CHECK(osk::batch::batch_cell(c2, lookup_for(f), [](const OskCellRef &r) { return r.form_id != 0x2001; }, opt, m2, st2));
    CHECK_EQ(st2.refs_batched, 2);
    CHECK_EQ(st2.rejected_filter, 1);
    CHECK(osk::batch::strip_cell(cell));
    CHECK(cell == orig);
    CHECK(!osk::batch::strip_cell(cell));
    // min_refs: a single eligible ref stays individual
    std::vector<TestRef> one(f.refs.begin(), f.refs.begin() + 1);
    std::vector<u8> c3 = make_cell(WORLD_A, 0, 0, one, 0, OSK_CELLF_EXTERIOR, 0x5001);
    osk::batch::Stats st3;
    std::vector<osk::batch::MeshOut> m3;
    CHECK(osk::batch::batch_cell(c3, lookup_for(f), nullptr, opt, m3, st3));
    CHECK_EQ(st3.batches, 0);
    CHECK(m3.empty());
    // corrupt table is rejected by the validator
    std::vector<u8> c4 = orig;
    std::vector<osk::batch::MeshOut> m4;
    osk::batch::Stats st4;
    osk::batch::batch_cell(c4, lookup_for(f), nullptr, opt, m4, st4);
    ((OskCellRef *)(c4.data() + ((const OskCellHeader *)c4.data())->ref_offset))[4].flags |= OSK_REFF_BATCHED;
    CHECK(!osk::batch::validate_cell(c4));
}

static std::string build_pak(const Fixture &f) {
    std::string path = test_tmp_path("batch_world.osk");
    osk::PakWriter w;
    w.open(path);
    for (int i = 0; i < 2; i++) { auto t = make_texture(64, 64); w.add(tkey(i), OSK_ASSET_TEXTURE, t.data(), t.size()); }
    w.add(mkey("rock"), OSK_ASSET_MESH, f.rock.data(), f.rock.size());
    w.add(mkey("glass"), OSK_ASSET_MESH, f.glass.data(), f.glass.size());
    w.add(mkey("house"), OSK_ASSET_MESH, f.house.data(), f.house.size());
    for (u32 world : {WORLD_A, WORLD_B}) {
        OskWorldCellEntry e{};
        e.flags = OSK_CELLF_EXTERIOR;
        e.ref_count = (u16)f.refs.size();
        e.z_min = -100;
        e.z_max = 1000;
        OskWorldHeader h{};
        h.magic = OSK_WORLD_MAGIC;
        h.version = OSK_WORLD_VERSION;
        h.world_form_id = world;
        std::vector<u8> b(sizeof h);
        pad16(b);
        h.cell_count = 1;
        h.cell_offset = (u32)b.size();
        b.insert(b.end(), (u8 *)&e, (u8 *)(&e + 1));
        pad16(b);
        h.lod_offset = (u32)b.size();
        std::memcpy(b.data(), &h, sizeof h);
        w.add(osk_synth_key(OSK_ASSET_WORLD, world, 0, 0), OSK_ASSET_WORLD, b.data(), b.size());
        // cell batched by the converter; world B's batch meshes are NOT in the pak (fallback path)
        std::vector<u8> cell = make_cell(world, 0, 0, f.refs, 0, OSK_CELLF_EXTERIOR, world == WORLD_A ? 0x5000 : 0x5002);
        osk::batch::Options opt;
        osk::batch::Stats st;
        std::vector<osk::batch::MeshOut> meshes;
        CHECK(osk::batch::batch_cell(cell, lookup_for(f), nullptr, opt, meshes, st));
        CHECK_EQ(st.batches, 1);
        w.add(osk_synth_key(OSK_ASSET_CELL, world, 0, 0), OSK_ASSET_CELL, cell.data(), cell.size());
        if (world == WORLD_A)
            for (auto &m : meshes) w.add(m.key, OSK_ASSET_MESH, m.bytes.data(), m.bytes.size());
    }
    w.finish();
    return path;
}

static std::vector<OskDrawItem> g_items(1024);
static OskDrawList g_list;

static const OskWorldStats *settle() {
    const float pos[3] = {2048.f, 200.f, 300.f}, zero[3] = {0, 0, 0};
    const OskWorldStats *s = nullptr;
    for (int i = 0; i < 4000; i++) {
        osk_stream_pump(4000);
        osk_res_update();
        osk_world_update(pos, zero);
        OskFrameView v = make_view(pos[0], pos[1], pos[2], 1.5708f, -0.1f);
        g_list.count = 0;
        osk_world_build_draws(&v, &g_list);
        s = osk_world_stats();
        if (i > 3 && osk_stream_idle() && s->res->pending == 0 && s->res->in_flight == 0 && s->pending_cell_requests == 0 &&
            s->res->waiting_deps == 0 && s->refs_pending == 0)
            break;
        if (!osk_stream_idle()) oskshim_sleep_us(200);
    }
    return s;
}

static void open_world(u32 world, u32 batches_enabled) {
    osk_world_shutdown();
    OskWorldConfig wc;
    osk_world_default_config(&wc);
    wc.cell_heap_bytes = 1u << 20;
    wc.batches_enabled = batches_enabled;
    CHECK_EQ(osk_world_init(&wc), OSK_OK);
    CHECK_EQ(osk_world_open(osk_synth_key(OSK_ASSET_WORLD, world, 0, 0)), OSK_OK);
}

static void test_runtime(const Fixture &f) {
    std::string pak = build_pak(f);
    CHECK(osk_pak_mount(pak.c_str()) != nullptr);
    g_list.items = g_items.data();
    g_list.capacity = (u32)g_items.size();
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

    // A: 1 batch draw (3 rocks) + 3 individual refs (glass, house, door)
    open_world(WORLD_A, 1);
    const OskWorldStats *s = settle();
    std::printf("A: draws %u batch draws %u batches vis %u refs vis %u fallbacks %u\n", s->draws, s->batch_draws,
                s->batches_visible, s->refs_visible, s->batch_fallbacks);
    CHECK_EQ(s->batches_visible, 1);
    CHECK_EQ(s->batch_draws, 1);
    CHECK_EQ(s->refs_batched, 3);
    CHECK_EQ(s->refs_visible, 3);
    CHECK_EQ(s->draws, 4);
    CHECK_EQ(s->batch_fallbacks, 0);
    int with_batch_world = 0;
    for (u32 i = 0; i < g_list.count; i++) with_batch_world += g_list.items[i].world && g_list.items[i].world[0] == 1.f && g_list.items[i].world[3] != 0.f;
    CHECK(with_batch_world >= 1);

    // B: batch mesh missing -> its refs are drawn individually
    open_world(WORLD_B, 1);
    s = settle();
    std::printf("B: draws %u batch draws %u refs vis %u fallbacks %u\n", s->draws, s->batch_draws, s->refs_visible,
                s->batch_fallbacks);
    CHECK_EQ(s->batch_fallbacks, 1);
    CHECK_EQ(s->batch_draws, 0);
    CHECK_EQ(s->draws, 6);

    // A with batching disabled: every ref individually, the table is ignored
    open_world(WORLD_A, 0);
    s = settle();
    CHECK_EQ(s->batches_tested, 0);
    CHECK_EQ(s->draws, 6);
    osk_world_shutdown();
    osk_res_shutdown();
    osk_stream_shutdown();
    std::remove(pak.c_str());
}

int main() {
    Fixture f = make_fixture();
    test_converter(f);
    test_runtime(f);
    if (g_failures) std::fprintf(stderr, "%d failures\n", g_failures);
    else std::printf("batch tests OK\n");
    return g_failures ? 1 : 0;
}
