// Host integration test (R1): app layer on synthetic paks only.
//  - static collision: a multi-part OSKH payload placed with the reference's world matrix stops the player
//  - OSKX side tables load with their cells (door links, light ext, rooms/portals)
//  - door activation exterior -> interior -> exterior through the loading state
//  - interior lighting fallback from OSKX (no env.osk), point-light selection (off-by-default skipped)
//  - interior room/portal culling
#include <cmath>
#include <cstdio>
#include <string>
#include <sys/stat.h>
#include <vector>

#include <common/pak_writer.h>
#include <osk/cell_ext.h>
#include <osk/collision.h>

#include "asset_test_util.h"

extern "C" {
#include "app/app.h"
#include "game/collision.h"
#include "platform/file.h"
#include "world/world.h"
}

static const u32 WORLD = 0x3C;
static const u32 INTERIOR = 0x5000;
static u64 mk(const char *p) { return osk_path_key(p); }
static const u64 HOUSE = mk("meshes/t/house.nif"), DOOR = mk("meshes/t/door.nif"), FLOOR = mk("meshes/t/floor.nif"),
                 PROP = mk("meshes/t/prop.nif");

// ---- payload builders ----
static void push(std::vector<u8> &b, const void *p, size_t n) { b.insert(b.end(), (const u8 *)p, (const u8 *)p + n); }

static std::vector<u8> box_shape(const f32 mn[3], const f32 mx[3]) {
    f32 v[24];
    for (int c = 0; c < 8; c++) {
        v[c * 3 + 0] = (c & 1) ? mx[0] : mn[0];
        v[c * 3 + 1] = (c & 2) ? mx[1] : mn[1];
        v[c * 3 + 2] = (c & 4) ? mx[2] : mn[2];
    }
    static const u16 idx[36] = {0, 2, 1, 1, 2, 3, 4, 5, 6, 5, 7, 6, 0, 1, 4, 1, 5, 4,
                                2, 6, 3, 3, 6, 7, 0, 4, 2, 2, 4, 6, 1, 3, 5, 3, 7, 5};
    std::vector<u8> mem(osk_colshape_size(8, 12)), scratch(osk_colshape_scratch_size(12));
    const OskColShape *s = osk_colshape_build(mem.data(), mem.size(), v, 8, idx, 12, scratch.data(), scratch.size());
    CHECK(s != nullptr);
    return mem;
}

// Multi-part OSKH payload: each part = shape blob + OskColShapeExt (chained with next_part_offset).
static std::vector<u8> col_payload(const std::vector<std::vector<u8>> &parts) {
    std::vector<u8> b;
    std::vector<size_t> starts;
    for (size_t i = 0; i < parts.size(); i++) {
        while (b.size() & 15) b.push_back(0);
        starts.push_back(b.size());
        size_t ext_off = (parts[i].size() + 3) & ~(size_t)3;
        std::vector<u8> part = parts[i];
        part.resize(ext_off, 0);
        OskColShapeExt x{};
        x.magic = OSK_COLEXT_MAGIC;
        x.version = OSK_COLEXT_VERSION;
        x.part_index = (u16)i;
        x.part_count = (u16)parts.size();
        push(part, &x, sizeof x);
        ((OskColShape *)part.data())->ext_offset = (u32)ext_off;
        push(b, part.data(), part.size());
    }
    for (size_t i = 0; i + 1 < parts.size(); i++) { // patch next_part_offset
        const OskColShape *s = (const OskColShape *)&b[starts[i]];
        OskColShapeExt *x = (OskColShapeExt *)&b[starts[i] + s->ext_offset];
        x->next_part_offset = (u32)(starts[i + 1] - starts[i]);
    }
    return b;
}

static std::vector<u8> flat_terrain(s32 gx, s32 gy) {
    OskTerrainHeader h{};
    h.magic = OSK_TERRAIN_MAGIC;
    h.version = OSK_WORLD_VERSION;
    h.vertex_format = OSK_VF_TERRAIN;
    h.world_form_id = WORLD;
    h.grid_x = (s16)gx;
    h.grid_y = (s16)gy;
    h.z_min = -10;
    h.z_max = 10;
    for (int i = 0; i < 3; i++) h.pos_scale[i] = 1.f;
    h.pos_bias[0] = gx * OSK_CELL_SIZE;
    h.pos_bias[1] = gy * OSK_CELL_SIZE;
    const u32 stride = osk_vertex_stride(OSK_VF_TERRAIN);
    std::vector<u8> b(sizeof h);
    pad16(b);
    for (int q = 0; q < 4; q++) {
        h.quad[q].layer_count = 1;
        h.quad[q].vertex_offset = (u32)b.size();
        u32 ox = (q & 1) ? 16 : 0, oy = (q & 2) ? 16 : 0;
        for (u32 j = 0; j < 17; j++)
            for (u32 i = 0; i < 17; i++) {
                std::vector<u8> vtx(stride, 0);
                s16 p[3] = {(s16)((ox + i) * 128), (s16)((oy + j) * 128), 0};
                std::memcpy(vtx.data(), p, sizeof p);
                push(b, vtx.data(), stride);
            }
        pad16(b);
        h.quad[q].weight_offset = (u32)b.size();
        b.resize(b.size() + 289 * 4, 0);
        pad16(b);
    }
    std::memcpy(b.data(), &h, sizeof h);
    return b;
}

// Appends a light table to a make_cell() payload and patches header flags.
static void cell_patch(std::vector<u8> &c, const std::vector<OskCellLight> &lights, u16 extra_flags) {
    OskCellHeader h;
    std::memcpy(&h, c.data(), sizeof h);
    h.flags = (u16)(h.flags | extra_flags);
    if (!lights.empty()) {
        pad16(c);
        h.light_offset = (u32)c.size();
        h.light_count = (u32)lights.size();
        push(c, lights.data(), lights.size() * sizeof(OskCellLight));
        pad16(c);
    }
    std::memcpy(c.data(), &h, sizeof h);
}

struct ExtIn {
    u64 cell_key;
    u32 cell_form, world;
    OskCellLighting lighting{};
    std::vector<OskDoorLink> doors;
    std::vector<OskCellLightExt> lights;
    std::vector<OskCellPrim> prims;
};

static std::vector<u8> make_ext(const ExtIn &in) {
    OskCellExtHeader h{};
    h.magic = OSK_CELLX_MAGIC;
    h.version = OSK_CELLX_VERSION;
    h.cell_key = in.cell_key;
    h.cell_form_id = in.cell_form;
    h.world_form_id = in.world;
    h.lighting = in.lighting;
    std::vector<u8> b(sizeof h);
    pad16(b);
    h.door_count = (u32)in.doors.size();
    h.door_offset = (u32)b.size();
    push(b, in.doors.data(), in.doors.size() * sizeof(OskDoorLink));
    pad16(b);
    h.light_count = (u32)in.lights.size();
    h.light_offset = (u32)b.size();
    push(b, in.lights.data(), in.lights.size() * sizeof(OskCellLightExt));
    pad16(b);
    h.prim_count = (u32)in.prims.size();
    h.prim_offset = (u32)b.size();
    push(b, in.prims.data(), in.prims.size() * sizeof(OskCellPrim));
    pad16(b);
    std::memcpy(b.data(), &h, sizeof h);
    return b;
}

static u64 ext_key(u64 ck) { return osk_synth_key(OSK_ASSET_RECORDS, OSK_CELLX_KIND, (u32)ck, (u32)(ck >> 32)); }
static OskCellLight light(f32 x, f32 y, f32 z, f32 r, u8 cr, u8 cg, u8 cb, u32 form) {
    OskCellLight l{};
    l.form_id = form;
    l.pos[0] = x, l.pos[1] = y, l.pos[2] = z;
    l.radius = r;
    l.color[0] = cr, l.color[1] = cg, l.color[2] = cb;
    l.fade = 1.f;
    return l;
}
static OskCellPrim prim(u8 kind, u32 form, f32 x, f32 y, f32 z, f32 ex, f32 ey, f32 ez, u32 a = 0, u32 b2 = 0) {
    OskCellPrim p{};
    p.kind = kind;
    p.ref_form_id = form;
    p.prim_type = kind == OSK_PRIM_PORTAL ? 3 : 1;
    p.link_a = a;
    p.link_b = b2;
    p.extents[0] = ex, p.extents[1] = ey, p.extents[2] = ez;
    p.world[0] = p.world[5] = p.world[10] = 1.f;
    p.world[3] = x, p.world[7] = y, p.world[11] = z;
    return p;
}

// Exterior door (cell 1,1): ref index 1. Interior exit door: ref index 1.
static const f32 HOUSE_X = 6500.f, MID = 6144.f;
static const u32 EXT_DOOR_FORM = 0x2001, INT_DOOR_FORM = 0x2001;

static void build_paks(const std::string &dir) {
    // meshes
    {
        osk::PakWriter w;
        w.open(dir + "meshes.osk");
        for (u64 k : {HOUSE, DOOR, FLOOR, PROP}) {
            auto m = make_mesh({TestMaterial{}}, 0, 100.f);
            w.add(k, OSK_ASSET_MESH, m.data(), m.size());
        }
        w.finish();
    }
    // collision: house = two parts (east half first, so the player only stops if the chain is followed)
    {
        osk::PakWriter w;
        w.open(dir + "collision.osk");
        f32 e0[3] = {0, -400, 0}, e1[3] = {200, 400, 300}, w0[3] = {-200, -400, 0}, w1[3] = {0, 400, 300};
        auto house = col_payload({box_shape(e0, e1), box_shape(w0, w1)});
        w.add(osk_collision_key(HOUSE), OSK_ASSET_COLLISION, house.data(), house.size());
        f32 f0[3] = {-1000, -1000, -40}, f1[3] = {1000, 1000, 0};
        auto floor = col_payload({box_shape(f0, f1)});
        w.add(osk_collision_key(FLOOR), OSK_ASSET_COLLISION, floor.data(), floor.size());
        w.finish();
    }
    // world: 6x6 cells, flat terrain at z = 0 (large enough to exercise multi-cell hysteresis + L-turns)
    {
        osk::PakWriter w;
        w.open(dir + "world_tamriel.osk");
        std::vector<OskWorldCellEntry> cells;
        for (int y = 0; y < 6; y++)
            for (int x = 0; x < 6; x++) {
                OskWorldCellEntry e{};
                e.grid_x = (s16)x, e.grid_y = (s16)y;
                e.flags = OSK_CELLF_EXTERIOR | OSK_CELLF_HAS_TERRAIN | (x == 1 && y == 1 ? OSK_CELLF_HAS_EXT : 0);
                e.z_min = -50, e.z_max = 500;
                cells.push_back(e);
            }
        OskWorldHeader h{};
        h.magic = OSK_WORLD_MAGIC;
        h.version = OSK_WORLD_VERSION;
        h.world_form_id = WORLD;
        std::strcpy(h.editor_id, "R1Test");
        h.min_x = 0, h.min_y = 0, h.max_x = 5, h.max_y = 5;
        std::vector<u8> b(sizeof h);
        pad16(b);
        h.cell_count = (u32)cells.size();
        h.cell_offset = (u32)b.size();
        push(b, cells.data(), cells.size() * sizeof(OskWorldCellEntry));
        pad16(b);
        h.lod_offset = (u32)b.size();
        std::memcpy(b.data(), &h, sizeof h);
        w.add(osk_synth_key(OSK_ASSET_WORLD, WORLD, 0, 0), OSK_ASSET_WORLD, b.data(), b.size());
        for (int y = 0; y < 6; y++)
            for (int x = 0; x < 6; x++) {
                std::vector<TestRef> refs;
                u64 ck = osk_synth_key(OSK_ASSET_CELL, WORLD, (u32)x, (u32)y);
                u64 tk = osk_synth_key(OSK_ASSET_TERRAIN, WORLD, (u32)x, (u32)y);
                if (x == 1 && y == 1) {
                    refs.push_back({HOUSE, HOUSE_X, MID, 0.f, 450.f});
                    TestRef d{DOOR, HOUSE_X - 210.f, MID, 100.f, 80.f};
                    d.flags = OSK_REFF_DOOR;
                    refs.push_back(d);
                }
                auto c = make_cell(WORLD, x, y, refs, tk);
                if (x == 1 && y == 1) {
                    cell_patch(c, {light(HOUSE_X, MID - 600, 200, 300, 255, 200, 100, 0x7001)}, OSK_CELLF_HAS_EXT);
                    ExtIn ex{ck, ((const OskCellHeader *)c.data())->form_id, WORLD, {}, {}, {}, {}};
                    ex.lighting.source = OSK_LIGHTING_SRC_NONE;
                    OskDoorLink l{};
                    l.ref_form_id = EXT_DOOR_FORM;
                    l.ref_index = 1;
                    l.flags = OSK_DOORLINK_DEST_INTERIOR;
                    l.dest_door_form_id = INT_DOOR_FORM;
                    l.dest_cell_form_id = INTERIOR;
                    l.dest_cell_key = osk_synth_key(OSK_ASSET_CELL, 0, INTERIOR, 0);
                    l.dest_pos[2] = 10.f;
                    ex.doors.push_back(l);
                    auto xb = make_ext(ex);
                    w.add(ext_key(ck), OSK_ASSET_RECORDS, xb.data(), xb.size());
                }
                w.add(ck, OSK_ASSET_CELL, c.data(), c.size());
                auto t = flat_terrain(x, y);
                w.add(tk, OSK_ASSET_TERRAIN, t.data(), t.size());
            }
        w.finish();
    }
    // interior: floor, exit door (south), a prop in room B (north), rooms A/B with the portal south of A
    {
        osk::PakWriter w;
        w.open(dir + "interiors.osk");
        std::vector<TestRef> refs;
        refs.push_back({FLOOR, 0.f, 0.f, 0.f, 1400.f});
        TestRef d{DOOR, 0.f, -200.f, 100.f, 80.f};
        d.flags = OSK_REFF_DOOR;
        refs.push_back(d);
        refs.push_back({PROP, 0.f, 1500.f, 100.f, 50.f});
        u64 ck = osk_synth_key(OSK_ASSET_CELL, 0, INTERIOR, 0);
        auto c = make_cell(0, 0, 0, refs, 0, OSK_CELLF_INTERIOR, INTERIOR);
        std::vector<OskCellLight> lights = {
            light(0, 200, 150, 400, 255, 128, 64, 0x8001),  light(300, 0, 150, 300, 200, 200, 200, 0x8002),
            light(-300, 0, 150, 300, 100, 100, 255, 0x8003), light(0, -200, 150, 200, 255, 255, 255, 0x8004),
            light(600, 600, 150, 100, 50, 50, 50, 0x8005),   light(0, 0, 150, 2000, 255, 255, 255, 0x8006) /* off */};
        cell_patch(c, lights, OSK_CELLF_HAS_EXT);
        ExtIn ex{ck, INTERIOR, 0, {}, {}, {}, {}};
        ex.lighting.ambient[0] = 40, ex.lighting.ambient[1] = 50, ex.lighting.ambient[2] = 60;
        ex.lighting.directional[0] = 100, ex.lighting.directional[1] = 90, ex.lighting.directional[2] = 80;
        ex.lighting.fog_far_color[0] = 20;
        ex.lighting.fog_near = 100.f, ex.lighting.fog_far = 3000.f;
        ex.lighting.source = OSK_LIGHTING_SRC_XCLL;
        for (size_t i = 0; i < lights.size(); i++) {
            OskCellLightExt le{};
            le.form_id = lights[i].form_id;
            le.flags = i == 5 ? 0x20u : 0u; /* off by default */
            ex.lights.push_back(le);
        }
        OskDoorLink l{};
        l.ref_form_id = INT_DOOR_FORM;
        l.ref_index = 1;
        l.flags = OSK_DOORLINK_DEST_PERSISTENT_CELL;
        l.dest_door_form_id = EXT_DOOR_FORM;
        l.dest_cell_key = osk_synth_key(OSK_ASSET_CELL, WORLD, 1, 1);
        l.dest_world_form_id = WORLD;
        l.dest_grid_x = 1, l.dest_grid_y = 1;
        l.dest_pos[0] = 5900.f, l.dest_pos[1] = MID, l.dest_pos[2] = 0.f;
        l.dest_rot[2] = 1.5708f;
        ex.doors.push_back(l);
        ex.prims.push_back(prim(OSK_PRIM_ROOM, 0x9001, 0, 0, 100, 500, 500, 300));
        ex.prims.push_back(prim(OSK_PRIM_ROOM, 0x9002, 0, 1500, 100, 500, 500, 300));
        ex.prims.push_back(prim(OSK_PRIM_PORTAL, 0x9003, 0, -480, 100, 100, 5, 150, 0x9001, 0x9002));
        auto xb = make_ext(ex);
        w.add(ck, OSK_ASSET_CELL, c.data(), c.size());
        w.add(ext_key(ck), OSK_ASSET_RECORDS, xb.data(), xb.size());
        w.finish();
    }
}

// ---- trivial mock GPU (heap memory) ----
static void *m_alloc(void *, u32 size, void **cookie) { void *p = std::malloc(size ? size : 16); *cookie = p; return p; }
static void m_cancel(void *, void *c) { std::free(c); }
static std::vector<void *> g_live(1, nullptr);
static u32 m_take(void *c) { g_live.push_back(c); return (u32)g_live.size() - 1; }
static void m_destroy(void *, u32 h) { if (h < g_live.size()) { std::free(g_live[h]); g_live[h] = nullptr; } }
static OskGpuMesh m_mesh(void *, void *c, const OskMaterialTextures *) { return m_take(c); }
static OskGpuTexture m_tex(void *, void *c, u32) { return m_take(c); }
static OskGpuMesh m_terr(void *, void *c, const OskGpuTexture[4][5]) { return m_take(c); }
static void m_mset(void *, OskGpuMesh, const OskMaterialTextures *) {}
static void m_tset(void *, OskGpuMesh, const OskGpuTexture[4][5]) {}

static const OskAppFrame *run(const OskInput *in, int n) {
    const OskAppFrame *F = nullptr;
    for (int i = 0; i < n; i++) {
        F = osk_app_frame(in, 1.f / 30.f);
        usleep(300); // let the IO thread work
    }
    return F;
}
static const OskAppFrame *until_idle(OskInput *in, u32 done_before) {
    const OskAppFrame *F = nullptr;
    for (int i = 0; i < 3000; i++) {
        F = run(in, 1);
        in->pressed = 0;
        if (F->transitions_done > done_before && F->transition == OSK_APP_TRANSITION_NONE) break;
    }
    return F;
}

// OskRayHit / OskSweepHit expose the hit part + triangle (footstep materials).
static void hit_tri_test() {
    OskCollisionConfig cc = {4, 16, 64};
    std::vector<u8> mem(osk_collision_world_size(&cc));
    OskCollisionWorld *w = osk_collision_world_init(mem.data(), mem.size(), &cc);
    f32 mn[3] = {-100, -100, -10}, mx[3] = {100, 100, 0};
    auto box = col_payload({box_shape(mn, mx)});
    const OskColShape *s = (const OskColShape *)box.data();
    CHECK(osk_collision_add_instance(w, s, nullptr, 1, 77) != 0);
    f32 o[3] = {10, 20, 50}, d[3] = {0, 0, -1};
    OskRayHit h{};
    CHECK(osk_collision_raycast(w, o, d, 100.f, &h) == 1);
    CHECK(h.shape == s);
    CHECK(h.tri < s->tri_count);
    CHECK_EQ(h.owner, 77);
    // the reported triangle really is the top face (z = 0)
    const u16 *idx = (const u16 *)(box.data() + s->index_offset);
    const f32 *v = (const f32 *)(box.data() + s->vert_offset);
    for (int k = 0; k < 3; k++) CHECK(std::fabs(v[idx[h.tri * 3 + k] * 3 + 2]) < 1e-4f);
    OskCapsule cap = {30.f, 120.f};
    OskSweepHit sh{};
    f32 feet[3] = {0, 0, 20};
    CHECK(osk_collision_ground_probe(w, &cap, feet, 100.f, 0.5f, &sh) == 1);
    CHECK(sh.shape == s && sh.tri < s->tri_count);
}

int main() {
    hit_tri_test();
    std::string dir = test_tmp_path("r1/");
    mkdir(dir.c_str(), 0755);
    build_paks(dir);

    OskGpuApi api{};
    api.mesh_alloc = m_alloc, api.mesh_alloc_cancel = m_cancel, api.mesh_create = m_mesh, api.mesh_destroy = m_destroy;
    api.texture_alloc = m_alloc, api.texture_alloc_cancel = m_cancel, api.texture_create = m_tex, api.texture_destroy = m_destroy;
    api.terrain_alloc = m_alloc, api.terrain_alloc_cancel = m_cancel, api.terrain_create = m_terr, api.terrain_destroy = m_destroy;
    api.mesh_set_textures = m_mset, api.terrain_set_textures = m_tset;

    OskAppConfig cfg;
    osk_app_default_config(&cfg);
    cfg.gpu = &api;
    cfg.data_root = dir.c_str();
    cfg.no_audio = 1;
    cfg.spawn[0] = 5700.f, cfg.spawn[1] = MID, cfg.spawn[2] = -1e10f;
    cfg.spawn_heading = 1.5708f; // east, towards the house
    CHECK_EQ(osk_app_init(&cfg), OSK_OK);

    // 1. spawn loading state ends once static collision is in
    OskInput in{};
    const OskAppFrame *F = until_idle(&in, 0);
    CHECK_EQ(F->transition, OSK_APP_TRANSITION_NONE);
    CHECK_EQ(F->interior, 0);
    CHECK_EQ(F->location_form, WORLD);
    CHECK(F->static_instances >= 2); // both house parts
    CHECK(osk_world_stats()->cells_with_ext >= 1);
    std::printf("spawn: pos %.0f %.0f %.0f, static instances %u\n", F->player_pos[0], F->player_pos[1], F->player_pos[2],
                F->static_instances);

    // 2. walk east into the house: the WEST part (second in the chain) must stop the player
    in.ly = 1.f;
    F = run(&in, 120);
    in.ly = 0.f;
    std::printf("walk: stopped at x=%.1f (house west face %.0f)\n", F->player_pos[0], HOUSE_X - 200.f);
    CHECK(F->player_pos[0] > 5900.f);
    CHECK(F->player_pos[0] < HOUSE_X - 200.f);
    CHECK(std::fabs(F->player_pos[2]) < 5.f); // standing on terrain

    // 3. the door is under the crosshair; activate -> interior
    // T-P4: from here on (door trips both ways, world index reopened) the game thread does no sync file call
    osk_file_mark_game_thread();
    const OskFileSyncStats sync0 = *osk_file_game_thread_stats();
    F = run(&in, 2);
    CHECK_EQ(F->door_target, EXT_DOOR_FORM);
    CHECK_EQ(F->door_dest_cell, INTERIOR);
    u32 done = F->transitions_done;
    in.pressed = OSK_BTN_CROSS;
    F = run(&in, 1);
    in.pressed = 0;
    CHECK_EQ(F->transition, OSK_APP_TRANSITION_FADE_OUT);
    F = until_idle(&in, done);
    CHECK_EQ(F->interior, 1);
    CHECK_EQ(F->location_form, INTERIOR);
    F = run(&in, 30);
    std::printf("interior: pos %.1f %.1f %.1f, static %u, lights %u, ambient %.3f\n", F->player_pos[0], F->player_pos[1],
                F->player_pos[2], F->static_instances, F->view.point_light_count, F->view.ambient_color[0]);
    CHECK(std::fabs(F->player_pos[0]) < 1.f && std::fabs(F->player_pos[1]) < 1.f);
    CHECK(F->player_pos[2] > -5.f && F->player_pos[2] < 15.f); // on the floor box, not falling
    CHECK_EQ(F->static_instances, 1u);                         // floor only (exterior cells released)
    // OSKX lighting fallback (no env.osk)
    CHECK(std::fabs(F->view.ambient_color[0] - 40.f / 255.f) < 1e-3f);
    CHECK(std::fabs(F->view.ambient_color[2] - 60.f / 255.f) < 1e-3f);
    CHECK(std::fabs(F->view.sun_color[0] - 100.f / 255.f) < 1e-3f);
    CHECK(std::fabs(F->view.fog_far - 3000.f) < 1e-3f);
    // point lights: 4 best, the off-by-default (radius 2000 at the camera) is skipped
    CHECK_EQ(F->view.point_light_count, 4u);
    for (u32 i = 0; i < F->view.point_light_count; i++) {
        CHECK(F->view.point_lights[i][3] != 2000.f);
        CHECK(F->view.point_lights[i][3] != 100.f); // dim far light ranks last -> dropped
    }
    // 4. room/portal culling: facing north (portal behind) room B's prop is culled by the room test
    const OskWorldStats *ws = osk_world_stats();
    CHECK_EQ(ws->rooms_total, 2u);
    CHECK_EQ(ws->rooms_visible, 1u);
    CHECK(ws->refs_culled_room >= 1);
    f32 here[3] = {F->player_pos[0], F->player_pos[1], F->player_pos[2]};
    osk_app_teleport(here, 3.14159265f); // face south: portal visible -> both rooms
    F = run(&in, 3);
    CHECK_EQ(osk_world_stats()->rooms_visible, 2u);
    CHECK_EQ(F->door_target, INT_DOOR_FORM);

    // 5. exit door -> exterior at the marker
    done = F->transitions_done;
    CHECK_EQ(osk_app_activate(), 1);
    F = until_idle(&in, done);
    CHECK_EQ(F->interior, 0);
    CHECK_EQ(F->location_form, WORLD);
    CHECK(std::fabs(F->player_pos[0] - 5900.f) < 2.f && std::fabs(F->player_pos[1] - MID) < 2.f);
    F = run(&in, 10);
    CHECK_EQ(F->static_instances, 2u);
    CHECK(F->view.point_light_count <= 4u);
    {
        const OskFileSyncStats *sy = osk_file_game_thread_stats();
        std::printf("door trips: %u game-thread sync opens, %u reads\n", sy->opens - sync0.opens, sy->reads - sync0.reads);
        CHECK_EQ(sy->opens - sync0.opens, 0u);
        CHECK_EQ(sy->reads - sync0.reads, 0u);
    }

    // 6. travel API: unknown interior is rejected without leaving
    f32 p0[3] = {0, 0, 0};
    CHECK_EQ(osk_app_travel(0, 0xDEAD, p0, 0.f), OSK_ERR_NOT_FOUND);

    // 7. Regression: crossing orthogonal cell borders (L-turn / diagonal trail) must never starve collision terrain
    //    slots in the hysteresis window and create invisible walls at cell boundaries.
    {
        // Starting in cell (1,1), step north into (1,2), east into (2,2), then walk east across x=12288 into (3,2)
        // and north across y=12288 into (3,3) -> east into (4,3) -> north into (4,4).
        f32 p[3] = {8000.f, 8000.f, 2.f};
        osk_app_teleport(p, 0.f); // (1,1) near NE corner, facing north
        F = run(&in, 15);
        in.ly = 1.f;
        F = run(&in, 40); // cross y=8192 into (1,2)
        in.ly = 0.f;
        CHECK(F->player_pos[1] > 8300.f);
        F = run(&in, 15);

        // Turn east and cross x=8192 into (2,2)
        f32 p2[3] = {F->player_pos[0], F->player_pos[1], F->player_pos[2]};
        osk_app_teleport(p2, 1.5707963f);
        in.ly = 1.f;
        F = run(&in, 40); // cross x=8192 into (2,2)
        in.ly = 0.f;
        CHECK(F->player_pos[0] > 8300.f);
        F = run(&in, 20);

        // Move near the east edge of (2,2) and walk east across x=12288 into (3,2) — previously blocked by an
        // invisible wall because COL_SLOTS (13) and OskCollisionConfig.max_cells (16) < 5x5 hysteresis window (25).
        f32 p3[3] = {12150.f, 8400.f, 2.f};
        osk_app_teleport(p3, 1.5707963f);
        F = run(&in, 20);
        in.ly = 1.f;
        F = run(&in, 40);
        in.ly = 0.f;
        std::printf("L-turn east border (x=12288): reached x=%.1f\n", F->player_pos[0]);
        CHECK(F->player_pos[0] > 12400.f);

        // Continue zigzagging: north into (3,3), east into (4,3), north into (4,4)
        f32 p4[3] = {12500.f, 12150.f, 2.f};
        osk_app_teleport(p4, 0.f);
        F = run(&in, 20);
        in.ly = 1.f;
        F = run(&in, 40);
        in.ly = 0.f;
        std::printf("L-turn north border (y=12288): reached y=%.1f\n", F->player_pos[1]);
        CHECK(F->player_pos[1] > 12400.f);

        f32 p5[3] = {16250.f, 12500.f, 2.f};
        osk_app_teleport(p5, 1.5707963f);
        F = run(&in, 20);
        in.ly = 1.f;
        F = run(&in, 40);
        in.ly = 0.f;
        std::printf("L-turn east border (x=16384): reached x=%.1f\n", F->player_pos[0]);
        CHECK(F->player_pos[0] > 16500.f);

        f32 p6[3] = {16600.f, 16250.f, 2.f};
        osk_app_teleport(p6, 0.f);
        F = run(&in, 20);
        in.ly = 1.f;
        F = run(&in, 40);
        in.ly = 0.f;
        std::printf("L-turn north border (y=16384): reached y=%.1f\n", F->player_pos[1]);
        CHECK(F->player_pos[1] > 16500.f);
    }

    osk_app_shutdown();
    for (const char *n : {"meshes.osk", "collision.osk", "world_tamriel.osk", "interiors.osk"}) std::remove((dir + n).c_str());
    rmdir(dir.c_str());
    if (g_failures) { std::fprintf(stderr, "%d failures\n", g_failures); return 1; }
    std::printf("app_world_test OK\n");
    return 0;
}
