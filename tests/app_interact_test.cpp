// The player in the world, end to end: the whole app (osk_app_frame) on synthetic paks, driven by the pad alone. Nothing here
// activates, hits or triggers anything by a call of its own: the crosshair, CROSS, R and the left stick do it, and the
// scripts' own variables say what came of it.
//  - #28: a scripted pillar and a lever under the crosshair (by their bounds), PlayAnimationAndWait waits for the animation
//    the renderer's hook plays, OnAnimationEvent comes when it is over, the activate children (XAPR) follow after their delay,
//    and a thing that is "Parent Activate Only" (XAPD) is not the player's to use
//  - #13: a shop's door is open by day and shut at night (its lock is in the data on the inner side only), and whoever is
//    inside always gets out
//  - traps: what a moving part touches (OnTrapHitStart, OnTrapHit, OnTrapHitStop), fires that stand in the world (PHZD)
//  - a trigger box walked through (OnTriggerEnter, OnTriggerLeave), a blow on something that is nobody (OnHit, destruction)
#include "app_interact.h"
#include "app_test_paks.h"

#include <map>

extern "C" {
#include "quest/quest.h"
#include "ui/ui_console.h"
#include "script/script_vm.h"
}

static u64 mk(const char *p) { return osk_path_key(p); }
static const u64 FLOOR = mk("meshes/t/floor.nif"), PILLAR = mk("meshes/t/pillar.nif"), SMALL = mk("meshes/t/small.nif"), WALL = mk("meshes/t/wall.nif"),
                 DOOR = mk("meshes/t/door.nif");

// ---------------------------------------------------------------- the world
struct Placed { u32 form, base; u64 mesh; const f32 *pos; f32 radius; u16 flags; };

static std::vector<u8> cell_of(u32 world, s32 gx, s32 gy, const std::vector<Placed> &refs, u64 terrain, u32 flags, u32 form) {
    std::vector<TestRef> t;
    for (const Placed &p : refs) {
        TestRef r{p.mesh, p.pos[0], p.pos[1], p.pos[2], p.radius};
        r.flags = p.flags;
        t.push_back(r);
    }
    auto c = make_cell(world, gx, gy, t, terrain, flags, form);
    OskCellHeader h;
    std::memcpy(&h, c.data(), sizeof h);
    for (size_t i = 0; i < refs.size(); i++) {
        OskCellRef *r = (OskCellRef *)(c.data() + h.ref_offset) + i;
        r->form_id = refs[i].form, r->base_form_id = refs[i].base;
    }
    return c;
}
static void build_world(const std::string &dir) {
    {
        osk::PakWriter w;
        w.open(dir + "meshes.osk");
        for (u64 k : {FLOOR, PILLAR, SMALL, WALL, DOOR}) {
            auto m = make_mesh({TestMaterial{}}, 0, 100.f);
            w.add(k, OSK_ASSET_MESH, m.data(), m.size());
        }
        w.finish();
    }
    {
        osk::PakWriter w;
        w.open(dir + "collision.osk");
        auto box = [&](u64 key, f32 x0, f32 y0, f32 z0, f32 x1, f32 y1, f32 z1) {
            const f32 lo[3] = {x0, y0, z0}, hi[3] = {x1, y1, z1};
            auto b = col_payload({box_shape(lo, hi)});
            w.add(osk_collision_key(key), OSK_ASSET_COLLISION, b.data(), b.size());
        };
        box(FLOOR, -2000, -2000, -40, 2000, 2000, 0);
        box(PILLAR, -30, -30, 0, 30, 30, 160);
        box(WALL, -64, -8, 0, 64, 8, 200);
        w.finish(); /* the lever (SMALL) has none, like many: its bounds alone are there to be hit */
    }
    {
        osk::PakWriter w;
        w.open(dir + "world_tamriel.osk");
        std::vector<OskWorldCellEntry> cells;
        for (int y = 0; y < 3; y++)
            for (int x = 0; x < 3; x++) {
                OskWorldCellEntry e{};
                e.grid_x = (s16)x, e.grid_y = (s16)y;
                e.flags = OSK_CELLF_EXTERIOR | OSK_CELLF_HAS_TERRAIN | (x == 1 && y == 1 ? OSK_CELLF_HAS_EXT : 0);
                e.z_min = -50, e.z_max = 500;
                cells.push_back(e);
            }
        OskWorldHeader h{};
        h.magic = OSK_WORLD_MAGIC, h.version = OSK_WORLD_VERSION, h.world_form_id = WORLD;
        std::strcpy(h.editor_id, "Interact");
        h.max_x = 2, h.max_y = 2;
        std::vector<u8> b(sizeof h);
        pad16(b);
        h.cell_count = (u32)cells.size(), h.cell_offset = (u32)b.size();
        push(b, cells.data(), cells.size() * sizeof cells[0]);
        pad16(b);
        h.lod_offset = (u32)b.size();
        std::memcpy(b.data(), &h, sizeof h);
        w.add(osk_synth_key(OSK_ASSET_WORLD, WORLD, 0, 0), OSK_ASSET_WORLD, b.data(), b.size());
        for (int y = 0; y < 3; y++)
            for (int x = 0; x < 3; x++) {
                const u64 ck = osk_synth_key(OSK_ASSET_CELL, WORLD, (u32)x, (u32)y), tk = osk_synth_key(OSK_ASSET_TERRAIN, WORLD, (u32)x, (u32)y);
                const bool here = x == 1 && y == 1;
                std::vector<Placed> refs;
                if (here) refs.push_back({R_DOOR_OUT, B_DOOR, DOOR, DOOR_OUT_POS, 80.f, OSK_REFF_DOOR});
                auto c = cell_of(WORLD, x, y, refs, tk, OSK_CELLF_EXTERIOR | OSK_CELLF_HAS_TERRAIN, 0);
                if (here) {
                    cell_patch(c, {}, OSK_CELLF_HAS_EXT);
                    ExtIn ex{ck, ((const OskCellHeader *)c.data())->form_id, WORLD, {}, {}, {}, {}};
                    OskDoorLink l{};
                    l.ref_form_id = R_DOOR_OUT;
                    l.flags = OSK_DOORLINK_DEST_INTERIOR;
                    l.dest_door_form_id = R_DOOR_IN;
                    l.dest_cell_form_id = SHOP;
                    l.dest_cell_key = osk_synth_key(OSK_ASSET_CELL, 0, SHOP, 0);
                    l.dest_pos[2] = 10.f;
                    l.dest_rot[2] = 3.14159265f; /* towards the door again */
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
    {
        static const f32 origin[3] = {0.f, 0.f, 0.f};
        const Placed floor = {0x9F01, 0x9F00, FLOOR, origin, 2800.f, 0};
        osk::PakWriter w;
        w.open(dir + "interiors.osk");
        const u64 sk = osk_synth_key(OSK_ASSET_CELL, 0, SHOP, 0), dk = osk_synth_key(OSK_ASSET_CELL, 0, DUNGEON, 0);
        auto shop = cell_of(0, 0, 0, {floor, {R_DOOR_IN, B_DOOR, DOOR, DOOR_IN_POS, 80.f, OSK_REFF_DOOR}}, 0, OSK_CELLF_INTERIOR | OSK_CELLF_HAS_EXT, SHOP);
        ExtIn ex{sk, SHOP, 0, {}, {}, {}, {}};
        OskDoorLink l{};
        l.ref_form_id = R_DOOR_IN;
        l.ref_index = 1;
        l.flags = OSK_DOORLINK_DEST_PERSISTENT_CELL | OSK_DOORLINK_LOCKED;
        l.dest_door_form_id = R_DOOR_OUT;
        l.dest_cell_key = osk_synth_key(OSK_ASSET_CELL, WORLD, 1, 1);
        l.dest_world_form_id = WORLD;
        l.dest_grid_x = 1, l.dest_grid_y = 1;
        l.dest_pos[0] = 6150.f, l.dest_pos[1] = DOOR_OUT_POS[1];
        l.dest_rot[2] = 1.5708f; /* towards the door again */
        ex.doors.push_back(l);
        auto xb = make_ext(ex);
        w.add(sk, OSK_ASSET_CELL, shop.data(), shop.size());
        w.add(ext_key(sk), OSK_ASSET_RECORDS, xb.data(), xb.size());
        const u16 A = OSK_REFF_ACTIVATOR;
        auto dungeon = cell_of(0, 0, 0,
                               {floor, {R_PILLAR, B_PILLAR, PILLAR, PILLAR_POS, 100.f, A}, {R_LEVER, B_LEVER, SMALL, LEVER_POS, 40.f, A},
                                {R_GATE, B_GATE, WALL, GATE_POS, 120.f, A}, {R_GRILLE, B_GATE, WALL, GRILLE_POS, 120.f, A},
                                {R_URN, B_URN, PILLAR, URN_POS, 90.f, A}, {R_ROCK, B_ROCK, PILLAR, ROCK_POS, 90.f, 0}},
                               0, OSK_CELLF_INTERIOR, DUNGEON);
        w.add(dk, OSK_ASSET_CELL, dungeon.data(), dungeon.size());
        w.finish();
    }
}

// ---------------------------------------------------------------- the play
static double s_days = 10.5; /* the world's clock: there is no env.osk here that would keep it */
static const OskAppFrame *play(const OskInput &in, int n) {
    const OskAppFrame *F = nullptr;
    OskInput one = in;
    for (int i = 0; i < n; i++) {
        double d = s_days;
        osk_quest_sys_sync_clock(osk_quest_app_sys(), &d);
        F = run(&one, 1);
        one.pressed = 0; /* a press is one frame */
    }
    return F;
}
static const OskAppFrame *idle(int n) { return play(OskInput{}, n); }
static const OskAppFrame *press(u32 button, int after) {
    OskInput in{};
    in.pressed = in.buttons = button;
    play(in, 1);
    return idle(after);
}
static const OskAppFrame *settle(u32 done_before) {
    OskInput in{};
    return until_idle(&in, done_before);
}
static s32 var(u32 ref, const char *name) {
    OskScriptVM *vm = osk_quest_app_vm();
    OskScriptValue v{};
    return osk_script_form_get_var(vm, ref, 0, osk_script_name(vm, name), &v) == OSK_OK ? v.v.i : -1;
}
static void stand(const f32 at[3], f32 back, f32 heading = 0.f) { /* `back` south of it, looking north */
    const f32 p[3] = {at[0] - std::sin(heading) * back, at[1] - std::cos(heading) * back, 0.f};
    osk_app_teleport(p, heading);
    idle(20);
}
static bool offered(const char *what) { return std::strstr(osk_app_item_info()->prompt, what) != nullptr; }

struct Prop { std::string anim; u32 base = 0; f32 last = 0.f; int steps = 0, done = 0, cut = 0; bool forward = true; };
static std::map<u32, Prop> s_anim; /* what the renderer would be told, by reference */
static f32 prop_play(void *, u32 ref, u32 base, u32 cell, u32 index, const char *anim) {
    const OskWorldCell *c = osk_world_cell(cell);
    CHECK(c && index < c->ref_count && c->refs[index].form_id == ref && c->refs[index].base_form_id == base);
    s_anim[ref] = Prop();
    s_anim[ref].anim = anim, s_anim[ref].base = base;
    return 0.8f;
}
static void prop_advance(void *, u32 ref, f32 t, f32 seconds) {
    Prop &p = s_anim[ref];
    CHECK(!p.done && seconds == 0.8f && t <= seconds);
    p.forward = p.forward && t >= p.last;
    p.last = t, p.steps++;
}
static void prop_stop(void *, u32 ref, int finished) { (finished ? s_anim[ref].done : s_anim[ref].cut)++; }

static void travel(u32 cell, f32 x, f32 y) {
    const u32 done = osk_app_frame(nullptr, 1.f / 30.f)->transitions_done;
    const f32 p[3] = {x, y, 10.f};
    CHECK_EQ(osk_app_travel(0, cell, p, 0.f), OSK_OK);
    const OskAppFrame *F = settle(done);
    CHECK_EQ(F->interior, cell != 0);
    idle(30);
}

static void puzzle() {
    travel(DUNGEON, 0.f, -100.f);
    const OskAppPropAnimFns fns = {nullptr, prop_play, prop_advance, prop_stop};
    osk_app_set_prop_anim_fns(&fns);

    stand(PILLAR_POS, 130.f);
    std::printf("pillar: \"%s\"\n", osk_app_item_info()->prompt);
    CHECK(offered("Turn Stone Pillar"));
    press(OSK_BTN_CROSS, 9); /* 0.33 s: it turns, and the script waits for that */
    CHECK_EQ(var(R_PILLAR, "used"), 1);
    CHECK_EQ(var(R_PILLAR, "turned"), 0);
    CHECK_EQ(var(R_PILLAR, "heard"), 0);
    CHECK_EQ(var(R_GRILLE, "opened"), 1); /* what hangs on it without a delay */
    const Prop &turn = s_anim[R_PILLAR];
    CHECK(s_anim.size() == 1 && turn.base == B_PILLAR && turn.anim == "Trigger01");
    CHECK(turn.steps > 5 && turn.last > 0.1f && turn.last < 0.8f && !turn.done);
    OskAppPropAnim pa{};
    CHECK(osk_app_prop_anim(R_PILLAR, &pa) && pa.hooked && pa.seconds == 0.8f);
    idle(30);
    CHECK(turn.done == 1 && turn.cut == 0 && turn.forward);
    CHECK_EQ(var(R_PILLAR, "turned"), 1);
    CHECK_EQ(var(R_PILLAR, "heard"), 1);
    CHECK_EQ(var(R_PILLAR, "used"), 1);   /* Activate(x, abDefaultProcessingOnly = true): not its own OnActivate again .. */
    CHECK_EQ(var(R_GRILLE, "opened"), 2); /* .. but what hangs on it */

    stand(LEVER_POS, 110.f);
    std::printf("lever: \"%s\"\n", osk_app_item_info()->prompt);
    CHECK(offered("Lever"));
    CHECK(var(R_GATE, "opened") <= 0);
    press(OSK_BTN_CROSS, 8); /* 0.3 s: the gate has a delay of half a second */
    CHECK_EQ(var(R_LEVER, "used"), 1);
    CHECK(var(R_GATE, "opened") <= 0);
    idle(45);
    CHECK_EQ(var(R_LEVER, "pulled"), 1);
    CHECK_EQ(var(R_GATE, "opened"), 1);
    CHECK_EQ(var(R_ROCK, "pulled"), 1); /* the gate's own child, a movable static with a script on the reference */
    CHECK(s_anim[R_LEVER].done == 1 && s_anim[R_ROCK].done == 1 && s_anim[R_ROCK].anim == "Pull");

    /* the gate is the lever's alone to open */
    stand(GATE_POS, 110.f);
    std::printf("gate: \"%s\"\n", osk_app_item_info()->prompt);
    CHECK(!offered("Gate"));
    press(OSK_BTN_CROSS, 30);
    CHECK_EQ(var(R_GATE, "opened"), 1);

    /* past the pillar, too far from it, or away from it: nothing is offered */
    stand(PILLAR_POS, 130.f, 3.14159265f);
    CHECK(offered("Stone Pillar")); /* from the other side */
    stand(PILLAR_POS, 700.f);
    CHECK(!offered("Stone Pillar"));
    const f32 beside[3] = {PILLAR_POS[0] + 110.f, PILLAR_POS[1], 0.f};
    stand(beside, 130.f);
    CHECK(!offered("Stone Pillar"));

    /* a static has no name and is nobody's to use, script or not */
    stand(ROCK_POS, 130.f);
    CHECK(!offered("Activate"));
    press(OSK_BTN_CROSS, 9);
    CHECK_EQ(var(R_ROCK, "used"), 1);

    /* without a renderer's hook the app keeps a time of its own: the script still waits, and still goes on */
    osk_app_set_prop_anim_fns(nullptr);
    stand(PILLAR_POS, 130.f);
    press(OSK_BTN_CROSS, 9);
    CHECK_EQ(var(R_PILLAR, "used"), 2);
    CHECK_EQ(var(R_PILLAR, "turned"), 1);
    idle(40);
    CHECK_EQ(var(R_PILLAR, "turned"), 2);
    CHECK_EQ(var(R_PILLAR, "heard"), 2);
}

static void plate() {
    stand(PLATE_POS, 300.f);
    CHECK(var(R_PLATE, "on") <= 0); /* put there from the other side of it: that is no walk across */
    OskInput in{};
    in.ly = 1.f;
    const OskAppFrame *F = nullptr;
    for (int i = 0; i < 200 && (!F || F->player_pos[1] < PLATE_POS[1]); i++) F = play(in, 1);
    idle(5);
    CHECK_EQ(var(R_PLATE, "on"), 1);
    CHECK_EQ(var(R_PLATE, "off"), 0);
    for (int i = 0; i < 200 && F->player_pos[1] < PLATE_POS[1] + 250.f; i++) F = play(in, 1);
    idle(5);
    CHECK_EQ(var(R_PLATE, "on"), 1);
    CHECK_EQ(var(R_PLATE, "off"), 1);
}

static void blows() {
    stand(URN_POS, 100.f);
    CHECK(!offered("Urn"));
    CHECK(var(R_URN, "hits") <= 0);
    for (int i = 0; i < 60 && !osk_app_combat_info()->weapon_drawn; i++) press(i ? 0u : (u32)OSK_BTN_SQUARE, 1);
    CHECK(osk_app_combat_info()->weapon_drawn);
    idle(30);
    press(OSK_BTN_R, 60);
    std::printf("urn: %d hit(s)\n", (int)var(R_URN, "hits"));
    CHECK_EQ(var(R_URN, "hits"), 1);
    stand(URN_POS, 100.f, 3.14159265f); /* from the other side, the back to nothing */
    press(OSK_BTN_R, 60);
    CHECK_EQ(var(R_URN, "hits"), 2);
    stand(URN_POS, 600.f);
    press(OSK_BTN_R, 60); /* thin air */
    CHECK_EQ(var(R_URN, "hits"), 2);
    press(OSK_BTN_SQUARE, 40);
}

static f32 health() { return osk_app_combat_info()->av[0]; }
static void traps() {
    /* a moving part sweeps through the player for five frames: the renderer's collision says so, the trap's script hurts */
    stand(GATE_POS, 100.f);
    f32 h0 = health();
    const f32 vel[3] = {300.f, 0.f, 0.f};
    for (int i = 0; i < 5; i++) osk_app_prop_touches(R_GATE, B_GATE, 0x14u, vel, GATE_POS), idle(1);
    CHECK_EQ(var(R_GATE, "let"), 0);
    idle(4);
    std::printf("trap: health %.1f -> %.1f\n", (double)h0, (double)health());
    std::printf("trap: start %d hit %d stop %d\n", (int)var(R_GATE, "struck"), (int)var(R_GATE, "held"), (int)var(R_GATE, "let"));
    CHECK(var(R_GATE, "struck") == 1 && var(R_GATE, "held") == 5 && var(R_GATE, "let") == 1);
    CHECK(health() < h0 - 15.f && health() > h0 - 21.f);

    /* what scripts do to health, they do to the player's own: ModActorValue moves the maximum too */
    h0 = health();
    const f32 max0 = osk_app_combat_info()->av_max[0];
    CHECK_EQ(osk_console_exec("player.modav health 50"), 1);
    CHECK(std::fabs(osk_app_combat_info()->av_max[0] - max0 - 50.f) < 0.01f);
    CHECK(std::fabs(health() - h0 - 50.f) < 1.f);
    CHECK_EQ(osk_console_exec("player.setav health 100"), 1);
    CHECK(std::fabs(osk_app_combat_info()->av_max[0] - 100.f) < 0.01f);

    /* a fire that stands there burns who stands in it, and one whose enable parent keeps it out does not */
    stand(FIRE_OFF_POS, 0.f);
    h0 = health();
    idle(30);
    CHECK(health() >= h0);
    stand(FIRE_POS, 150.f);
    h0 = health();
    idle(30);
    CHECK(health() >= h0); /* beside it */
    stand(FIRE_POS, 0.f);
    h0 = health();
    idle(20);
    std::printf("fire: health %.1f -> %.1f\n", (double)h0, (double)health());
    CHECK(health() < h0 - 10.f);
    stand(FIRE_OFF_POS, 0.f);
    h0 = health();
    char line[64];
    std::snprintf(line, sizeof line, "prid %x", (unsigned)R_ROCK);
    CHECK_EQ(osk_console_exec(line), 1);
    CHECK_EQ(osk_console_exec("disable"), 1);
    CHECK(osk_quest_ref_disabled(osk_quest_app_sys(), R_ROCK));
    idle(30);
    CHECK(health() < h0 - 10.f);
    CHECK_EQ(osk_console_exec("enable"), 1);
    CHECK(!osk_quest_ref_disabled(osk_quest_app_sys(), R_ROCK));
    CHECK_EQ(osk_console_exec("setscale 2"), 1);
    CHECK(osk_quest_ref_scale(osk_quest_app_sys(), R_ROCK) == 2.f);
    travel(DUNGEON, 0.f, -100.f);
}

static double at_hour(double h) { return std::floor(s_days) + h / 24.0; }
static void shop() {
    osk_app_lock_ui(1); /* as on the console: a lock is picked in its menu, and there is no lockpick here */
    u32 done = idle(1)->transitions_done;
    const f32 street[3] = {6150.f, DOOR_OUT_POS[1], 0.f};
    CHECK_EQ(osk_app_travel(WORLD, 0, street, 1.5708f), OSK_OK);
    const OskAppFrame *F = settle(done);
    CHECK_EQ(F->interior, 0);

    s_days = at_hour(12.0);
    F = idle(30);
    CHECK_EQ(F->door_target, R_DOOR_OUT);
    CHECK_EQ(osk_quest_ref_lock(osk_quest_app_sys(), R_DOOR_OUT, nullptr), 0);
    done = F->transitions_done;
    press(OSK_BTN_CROSS, 1);
    F = settle(done);
    CHECK_EQ(F->interior, 1); /* open for business */

    s_days = at_hour(22.0); /* it gets late in there, and the shop shuts */
    F = idle(30);
    CHECK_EQ(F->door_target, R_DOOR_IN);
    CHECK_EQ(osk_quest_ref_lock(osk_quest_app_sys(), R_DOOR_IN, nullptr), 1);
    done = F->transitions_done;
    press(OSK_BTN_CROSS, 1);
    F = settle(done);
    CHECK_EQ(F->interior, 0); /* nobody is locked in */

    F = idle(30);
    CHECK_EQ(F->door_target, R_DOOR_OUT);
    CHECK_EQ(osk_quest_ref_lock(osk_quest_app_sys(), R_DOOR_OUT, nullptr), 1); /* it fell shut behind them */
    done = F->transitions_done;
    F = press(OSK_BTN_CROSS, 90);
    CHECK_EQ(F->interior, 0);
    CHECK_EQ(F->transitions_done, done);
    CHECK_EQ(F->transition, OSK_APP_TRANSITION_NONE);

    s_days = at_hour(24.0 + 9.0); /* in the morning */
    F = idle(30);
    done = F->transitions_done;
    press(OSK_BTN_CROSS, 1);
    F = settle(done);
    CHECK_EQ(F->interior, 1);

    /* out again, and by force at night: broken open from outside it is open on both sides, till the morning mends it */
    s_days = at_hour(23.0);
    idle(5);
    done = idle(1)->transitions_done;
    press(OSK_BTN_CROSS, 1);
    CHECK_EQ(settle(done)->interior, 0);
    idle(30);
    osk_app_lock_ui(0); /* the host without the menu: the lock gives way */
    done = idle(1)->transitions_done;
    press(OSK_BTN_CROSS, 1);
    CHECK_EQ(settle(done)->interior, 1);
    CHECK_EQ(osk_quest_ref_lock(osk_quest_app_sys(), R_DOOR_OUT, nullptr), 0);
    CHECK_EQ(osk_quest_ref_lock(osk_quest_app_sys(), R_DOOR_IN, nullptr), 0);
    s_days = at_hour(24.0 + 12.0);
    idle(5);
    CHECK_EQ(osk_quest_ref_lock(osk_quest_app_sys(), R_DOOR_OUT, nullptr), 0);
    s_days = at_hour(23.0);
    idle(5);
    CHECK_EQ(osk_quest_ref_lock(osk_quest_app_sys(), R_DOOR_OUT, nullptr), 1);
}

int main() {
    const std::string dir = test_tmp_path("interact/");
    test_mkdirs(dir);
    CHECK(interact_write_records(dir));
    build_world(dir);
    OskGpuApi api = mock_gpu();
    OskAppConfig cfg;
    osk_app_default_config(&cfg);
    cfg.gpu = &api;
    cfg.data_root = dir.c_str();
    cfg.no_audio = 1;
    cfg.spawn[0] = 5700.f, cfg.spawn[1] = DOOR_OUT_POS[1], cfg.spawn[2] = -1e10f;
    cfg.spawn_heading = 1.5708f;
    CHECK_EQ(osk_app_init(&cfg), OSK_OK);
    settle(0);
    CHECK(osk_quest_app_sys() != nullptr);
    if (osk_quest_app_sys()) {
        osk_console_init();
        osk_app_install_console_callbacks();
        idle(10);
        puzzle();
        plate();
        blows();
        traps();
        shop();
    }
    osk_app_shutdown();
    test_rmtree(dir);
    if (g_failures) { std::fprintf(stderr, "%d failures\n", g_failures); return 1; }
    std::printf("app_interact_test OK\n");
    return 0;
}
