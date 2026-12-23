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

#include "app_test_paks.h"

static const u32 INTERIOR = 0x5000;
static u64 mk(const char *p) { return osk_path_key(p); }
static const u64 HOUSE = mk("meshes/t/house.nif"), DOOR = mk("meshes/t/door.nif"), FLOOR = mk("meshes/t/floor.nif"),
                 PROP = mk("meshes/t/prop.nif");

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

    OskGpuApi api = mock_gpu();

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
    {   // with his back to it (inside its sphere) it is not offered; turned to it again it is
        f32 at[3] = {F->player_pos[0], F->player_pos[1], F->player_pos[2]};
        osk_app_teleport(at, -1.5708f);
        F = run(&in, 3);
        CHECK_EQ(F->door_target, 0u);
        osk_app_teleport(at, 1.5708f);
    }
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
