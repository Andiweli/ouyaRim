// The player in the world, end to end: the whole app (osk_app_frame) on synthetic paks, driven by the pad alone. Nothing here
// activates, hits or triggers anything by a call of its own: the crosshair, CROSS, R and the left stick do it, and the
// scripts' own variables say what came of it.
//  - #28: a scripted pillar and a lever under the crosshair (by their bounds), PlayAnimationAndWait waits for the animation
//    the renderer's hook plays, OnAnimationEvent comes when it is over, the activate children (XAPR) follow after their delay,
//    and a thing that is "Parent Activate Only" (XAPD) is not the player's to use
//  - #13: a shop's door is open by day and shut at night (its lock is in the data on the inner side only), and whoever is
//    inside always gets out
//  - traps: what a moving part touches (OnTrapHitStart, OnTrapHit, OnTrapHitStop), fires that stand in the world (PHZD)
//  - machines, as the app itself runs them (a second start, with doors.osk): a blade whose own clip carries it through the
//    player, things that glide and turn (TranslateTo), an arrow that strikes a target without collision
//  - a save made among them: the blade, the lift, the pillar, the wounds of who fought, dragon souls, jail, horse, summon, seat
//  - a trigger box walked through (OnTriggerEnter, OnTriggerLeave), a blow on something that is nobody (OnHit, destruction)
#include "app_interact.h"
#include "app_test_paks.h"

#include <map>

extern "C" {
#include "actor/actor.h"
#include "app/app_skills.h"
#include "app/arrows.h"
#include "combat/combat.h"
#include "game/crime.h"
#include "game/mount.h"
#include "quest/quest.h"
#include "save/save.h"
#include "world/world_prop.h"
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
                                {R_BLADE, B_BLADE, WALL, BLADE_POS, 130.f, A}, {R_LIFT, B_LIFT, PILLAR, LIFT_POS, 100.f, A},
                                {R_DIAL, B_DIAL, PILLAR, DIAL_POS, 100.f, A}, {R_TARGET, B_TARGET, SMALL, TARGET_POS, 40.f, A},
                                {R_SWITCH_BLADE, B_LEVER, SMALL, SWITCH_BLADE_POS, 40.f, A}, {R_SWITCH_LIFT, B_LEVER, SMALL, SWITCH_LIFT_POS, 40.f, A},
                                {R_SWITCH_DIAL, B_LEVER, SMALL, SWITCH_DIAL_POS, 40.f, A},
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
    CHECK(!offered("Trap Linker")); /* only the editor draws it */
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
static void script_uses(u32 ref, u32 who) { /* ref.Activate(who) */
    void *user = nullptr;
    OskScriptNativeFn f = osk_script_native_fn(osk_quest_app_vm(), "ObjectReference", "Activate", &user);
    CHECK(f != nullptr);
    OskScriptValue v = osk_script_obj(who, 0);
    OskScriptCall c{};
    c.vm = osk_quest_app_vm(), c.self = osk_script_obj(ref, 0), c.args = &v, c.argc = 1, c.native_id = OSK_SCR_NONE;
    if (f) f(&c, user);
}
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

    /* a script uses a load door for them (Nocturnal's portals): through it goes, but not through a locked one, nor for another */
    s_days = at_hour(24.0 + 12.0);
    idle(5);
    script_uses(R_DOOR_IN, 0x00ABE003u);
    CHECK_EQ(idle(60)->interior, 1);
    done = idle(1)->transitions_done;
    script_uses(R_DOOR_IN, 0x14u);
    CHECK_EQ(settle(done)->interior, 0);
    s_days = at_hour(23.0);
    idle(5);
    script_uses(R_DOOR_OUT, 0x14u);
    CHECK_EQ(idle(60)->interior, 0);
}

// ---------------------------------------------------------------- machines
enum : u32 { R_NOBODY = 0x00ABE003u };
static const f32 *matrix(u32 ref) {
    static f32 m[12];
    CHECK_EQ(osk_world_ref_matrix(ref, m), 1);
    return m;
}
static bool at(u32 ref, f32 x, f32 y, f32 z) {
    const f32 *m = matrix(ref);
    const bool ok = std::fabs(m[3] - x) < 1.f && std::fabs(m[7] - y) < 1.f && std::fabs(m[11] - z) < 1.f;
    if (!ok) std::printf("%x is at %.1f %.1f %.1f, not %.1f %.1f %.1f\n", (unsigned)ref, (double)m[3], (double)m[7], (double)m[11], (double)x, (double)y, (double)z);
    return ok;
}
static bool turned90(u32 ref) { const f32 *m = matrix(ref); return std::fabs(m[0]) < 0.01f && std::fabs(std::fabs(m[1]) - 1.f) < 0.01f; }
/* Is this thing's collision there (a ray from the south, at chest height)? */
static bool solid_at(u32 ref, f32 x, f32 y) {
    const f32 o[3] = {x, y - 150.f, 80.f}, d[3] = {0.f, 1.f, 0.f};
    OskWorldPickHit h{};
    return osk_world_pick_ref(o, d, 300.f, OSK_PICK_ANY, &h) && h.ref_id == ref && h.exact;
}
static void native(const char *cls, const char *fn, u32 ref, std::vector<f32> args) {
    OskScriptVM *vm = osk_quest_app_vm();
    void *user = nullptr;
    OskScriptNativeFn f = osk_script_native_fn(vm, cls, fn, &user);
    CHECK(f != nullptr);
    if (!f) return;
    std::vector<OskScriptValue> v;
    for (f32 a : args) v.push_back(osk_script_float(a));
    OskScriptCall c{};
    c.vm = vm, c.self = osk_script_obj(ref, 0), c.args = v.data(), c.argc = (u32)v.size(), c.native_id = OSK_SCR_NONE;
    f(&c, user);
}
static void machines() {
    travel(DUNGEON, 0.f, -100.f);
    /* the blade comes through where its switch is worked from: its clip moves its collision, and that strikes */
    stand(SWITCH_BLADE_POS, 110.f);
    CHECK(offered("Lever"));
    CHECK(at(R_BLADE, BLADE_POS[0], BLADE_POS[1], 0.f) && solid_at(R_BLADE, BLADE_POS[0], BLADE_POS[1]));
    const f32 h0 = health();
    press(OSK_BTN_CROSS, 8);
    CHECK_EQ(var(R_BLADE, "used"), 1);
    CHECK_EQ(var(R_BLADE, "swung"), 0);
    idle(50);
    std::printf("blade: struck %d let %d, health %.1f -> %.1f\n", (int)var(R_BLADE, "struck"), (int)var(R_BLADE, "let"), (double)h0, (double)health());
    CHECK_EQ(var(R_BLADE, "swung"), 1);
    CHECK(var(R_BLADE, "struck") == 1 && var(R_BLADE, "let") == 1);
    CHECK(health() < h0 - 15.f && health() > h0 - 21.f);
    const f32 bx = BLADE_POS[0] + BLADE_WAY;
    CHECK(at(R_BLADE, bx, BLADE_POS[1], 0.f));
    CHECK(solid_at(R_BLADE, bx, BLADE_POS[1]) && !solid_at(R_BLADE, BLADE_POS[0], BLADE_POS[1]));
    OskWorldPropState st{};
    CHECK(osk_world_prop_state(R_BLADE, &st) && st.source == OSK_PROP_PLAY_TRACK && st.moved && !st.animating && st.owns_collision);

    /* TranslateTo: degrees, the speed asked for, and word of it once */
    stand(SWITCH_LIFT_POS, 110.f);
    press(OSK_BTN_CROSS, 15);
    CHECK_EQ(var(R_LIFT, "used"), 1);
    CHECK_EQ(var(R_LIFT, "there"), 0);
    const f32 y = matrix(R_LIFT)[7];
    CHECK(y > LIFT_POS[1] + 20.f && y < LIFT_POS[1] + LIFT_WAY - 20.f);
    idle(45);
    CHECK_EQ(var(R_LIFT, "there"), 1);
    CHECK(at(R_LIFT, LIFT_POS[0], LIFT_POS[1] + LIFT_WAY, 0.f) && turned90(R_LIFT));
    CHECK(solid_at(R_LIFT, LIFT_POS[0], LIFT_POS[1] + LIFT_WAY));
    /* only a turn: it takes as long as the turn does */
    stand(SWITCH_DIAL_POS, 110.f);
    press(OSK_BTN_CROSS, 20);
    CHECK_EQ(var(R_DIAL, "there"), 0);
    CHECK(!turned90(R_DIAL));
    idle(30);
    CHECK_EQ(var(R_DIAL, "there"), 1);
    CHECK(at(R_DIAL, DIAL_POS[0], DIAL_POS[1], 0.f) && turned90(R_DIAL));

    /* up with the player on it, and stopped half way */
    const f32 top[3] = {LIFT_POS[0], LIFT_POS[1] + LIFT_WAY, 161.f};
    osk_app_teleport(top, 0.f);
    const f32 z0 = idle(20)->player_pos[2];
    CHECK(std::fabs(z0 - 160.f) < 4.f);
    native("ObjectReference", "TranslateTo", R_LIFT, {top[0], top[1], 200.f, 0.f, 0.f, 90.f, 100.f, 0.f});
    const f32 z1 = idle(30)->player_pos[2];
    native("ObjectReference", "StopTranslation", R_LIFT, {});
    idle(30);
    const f32 lz = matrix(R_LIFT)[11], z2 = idle(1)->player_pos[2];
    std::printf("lift: player %.1f -> %.1f, lift %.1f, at rest %.1f\n", (double)z0, (double)z1, (double)lz, (double)z2);
    CHECK(z1 > z0 + 80.f && lz > 80.f && lz < 120.f && std::fabs(z2 - z0 - lz) < 6.f);
    CHECK_EQ(var(R_LIFT, "there"), 1);
    native("ObjectReference", "TranslateTo", R_LIFT, {top[0], top[1], 0.f, 0.f, 0.f, 90.f, 0.f, 0.f}); /* no speed: at once */
    idle(5);
    CHECK(at(R_LIFT, top[0], top[1], 0.f));
    CHECK_EQ(var(R_LIFT, "there"), 2);

    /* the pillar's behaviour file says it is one: a third of the way round */
    stand(PILLAR_POS, 130.f);
    press(OSK_BTN_CROSS, 90);
    CHECK_EQ(var(R_PILLAR, "turned"), 1);
    CHECK(osk_world_prop_state(R_PILLAR, &st) && st.source == OSK_PROP_PLAY_MOTION && st.value == 1.f);

    /* an arrow at a target that has no collision */
    stand(TARGET_POS, 500.f);
    CHECK(var(R_TARGET, "hits") <= 0);
    const f32 from[3] = {TARGET_POS[0], TARGET_POS[1] - 450.f, 104.f}, beside[3] = {TARGET_POS[0] + 60.f, from[1], 104.f}, north[3] = {0.f, 1.f, 0.f};
    osk_arrows_fire(OSK_ARROW_PLAYER, 0, 0, beside, north, 0.f, 20.f, DUNGEON);
    idle(20);
    CHECK(var(R_TARGET, "hits") <= 0);
    osk_arrows_fire(OSK_ARROW_PLAYER, 0, 0, from, north, 0.f, 20.f, DUNGEON);
    idle(20);
    std::printf("target: hits %d stages %d\n", (int)var(R_TARGET, "hits"), (int)var(R_TARGET, "stages"));
    CHECK_EQ(var(R_TARGET, "hits"), 1);
    CHECK_EQ(var(R_TARGET, "stages"), 1);

    /* a dead actor that a script has back: the body is told, too */
    osk_actors_command(R_NOBODY, OSK_ACTOR_CMD_DIE);
    CHECK(osk_actors_is_dead(R_NOBODY));
    native("Actor", "Resurrect", R_NOBODY, {});
    CHECK(!osk_actors_is_dead(R_NOBODY));
}

// ---------------------------------------------------------------- saves
static std::vector<u8> save() {
    std::vector<u8> b(4u << 20);
    b.resize(osk_app_save_state(b.data(), (u32)b.size(), nullptr, nullptr, nullptr));
    CHECK(!b.empty());
    return b;
}
static void load(const std::vector<u8> &b) {
    const u32 done = idle(1)->transitions_done;
    CHECK_EQ(osk_app_load_state(b.data(), (u32)b.size()), OSK_OK);
    settle(done);
    idle(40);
}
static std::vector<u8> chunk(const std::vector<u8> &b, u32 id, u32 *version = nullptr) {
    OskSaveImage im;
    u32 n = 0;
    CHECK_EQ(osk_save_parse(b.data(), (u32)b.size(), &im), OSK_OK);
    const u8 *p = (const u8 *)osk_save_find(&im, id, &n, version);
    return p ? std::vector<u8>(p, p + n) : std::vector<u8>();
}
/* The same save with one chunk of another content. */
static std::vector<u8> with(const std::vector<u8> &b, u32 id, u32 version, const std::vector<u8> &data) {
    static const u32 all[] = {OSK_SAVE_CHUNK_PLAYER, OSK_SAVE_CHUNK_LOCATION, OSK_SAVE_CHUNK_QUEST, OSK_SAVE_CHUNK_ACTORS, OSK_SAVE_CHUNK_COMBAT,
                              OSK_SAVE_CHUNK_CRIME, OSK_SAVE_CHUNK_MOUNT, OSK_SAVE_CHUNK_WSTA, OSK_SKILLS_SAVE_CHUNK};
    std::vector<u8> o(b.size() + data.size() + 4096);
    OskSaveWriter w;
    osk_save_writer_init(&w, o.data(), (u32)o.size());
    for (u32 c : all) {
        u32 v = 0;
        const auto old = chunk(b, c, &v);
        if (c == id) osk_save_put(&w, c, version, data.data(), (u32)data.size());
        else if (!old.empty()) osk_save_put(&w, c, v, old.data(), (u32)old.size());
    }
    OskSaveMeta m{};
    m.interior_cell = DUNGEON;
    o.resize(osk_save_finish(&w, &m));
    CHECK(!o.empty());
    return o;
}
template <class T> static T from(const std::vector<u8> &b) { T t{}; CHECK(b.size() >= sizeof t); if (b.size() >= sizeof t) std::memcpy(&t, b.data(), sizeof t); return t; }
/* A save made between arriving somewhere and the quests hearing of it still has its arrival; one made after it, and one from
 * before 1.0 (8 bytes), has none. */
static void arrivals() {
    const auto changes = [] { OskQuestQ3Stats q{}; osk_quest_q3_stats(osk_quest_app_sys(), &q); return q.loc_changes; };
    idle(40);
    const std::vector<u8> a = save();
    std::vector<u8> l = chunk(a, OSK_SAVE_CHUNK_LOCATION);
    CHECK_EQ(l.size(), 16);
    CHECK_EQ(l[12], 1);
    u32 n = changes();
    load(a);
    CHECK_EQ(changes(), n);
    load(with(a, OSK_SAVE_CHUNK_LOCATION, 1, std::vector<u8>(l.begin(), l.begin() + 8)));
    CHECK_EQ(changes(), n);
    l[8] ^= 0x55; /* he had last been told of another place */
    load(with(a, OSK_SAVE_CHUNK_LOCATION, 1, l));
    CHECK_EQ(changes(), n + 1);
}
static void saves() {
    const u32 foe = 0x00ABE001u, horse = 0x00ABE002u;
    const f32 bx = BLADE_POS[0] + BLADE_WAY, ly = LIFT_POS[1] + LIFT_WAY;
    OskWorldPropState st{};
    OskCombatant *c = osk_combatant_add(foe);
    CHECK(c != nullptr);
    osk_av_init(&c->av, 180.f, 90.f, 70.f);
    c->av.cur[0] = 33.f, c->av.cur[1] = 44.f, c->av.cur[2] = 55.f;
    c->flags = OSK_CBT_F_HOSTILE | OSK_CBT_F_IN_COMBAT, c->def.armor_rating = 12.5f, c->attack.weapon_damage = 9.f, c->attack.crit_spell = 0x77u, c->bleed_t = 100.f;
    c->last_hit_t = c->anger_t = 0.f; /* (struck just now: who was not for a minute lets it go, in one frame of 61) */
    CHECK(app_skills() != nullptr);
    app_skills()->dragon_souls = 3;
    /* the lift is under way when it is saved */
    native("ObjectReference", "TranslateTo", R_LIFT, {LIFT_POS[0], ly, 100.f, 0.f, 0.f, 90.f, 50.f, 0.f});
    idle(30);
    const s32 there = var(R_LIFT, "there"), swung = var(R_BLADE, "swung"), used = var(R_BLADE, "used");
    const f32 z = matrix(R_LIFT)[11];
    CHECK(z > 40.f && z < 60.f);
    const std::vector<u8> a = save();
    u32 ver = 0;
    const auto cmbt = chunk(a, OSK_SAVE_CHUNK_COMBAT, &ver);
    CHECK_EQ(ver, 3);
    CHECK(!chunk(a, OSK_SAVE_CHUNK_WSTA).empty());

    /* all of it undone: then the save has it back */
    osk_world_prop_clear_all();
    app_skills()->dragon_souls = 0;
    osk_combatants_reset();
    idle(5);
    CHECK(at(R_BLADE, BLADE_POS[0], BLADE_POS[1], 0.f) && solid_at(R_BLADE, BLADE_POS[0], BLADE_POS[1]));
    const u32 done = idle(1)->transitions_done;
    CHECK_EQ(osk_app_load_state(a.data(), (u32)a.size()), OSK_OK);
    settle(done);
    idle(10);
    CHECK(at(R_BLADE, bx, BLADE_POS[1], 0.f) && solid_at(R_BLADE, bx, BLADE_POS[1]) && !solid_at(R_BLADE, BLADE_POS[0], BLADE_POS[1]));
    CHECK(osk_world_prop_state(R_PILLAR, &st) && st.value == 1.f && st.moved);
    CHECK(turned90(R_DIAL));
    CHECK_EQ(osk_app_dragon_souls(), 3);
    c = osk_combatant_get(foe);
    CHECK(c != nullptr);
    if (c) {
        CHECK(c->av.cur[0] >= 33.f && c->av.cur[0] < 60.f && c->av.base[0] == 180.f && c->av.base[2] == 70.f);
        std::printf("fight: flags %x, bleeds on for %.1f of 100\n", (unsigned)c->flags, (double)c->bleed_t);
        CHECK(!(c->flags & OSK_CBT_F_DEAD));
        CHECK(c->flags & OSK_CBT_F_HOSTILE);
        CHECK(c->def.armor_rating == 12.5f);
        CHECK(c->attack.weapon_damage == 9.f);
        CHECK_EQ(c->attack.crit_spell, 0x77u);
        CHECK(c->bleed_t > 1.f && c->bleed_t <= 100.f); /* (how much is left goes by how long the place took to load) */
    }
    const f32 zl = matrix(R_LIFT)[11];
    std::printf("lift: saved at %.1f, %.1f a moment after the load\n", (double)z, (double)zl);
    CHECK(zl >= z - 1.f && zl <= 100.f);
    idle(60);
    CHECK(at(R_LIFT, LIFT_POS[0], ly, 100.f));
    CHECK_EQ(var(R_LIFT, "there"), there + 1);
    CHECK(var(R_BLADE, "swung") == swung && var(R_BLADE, "used") == used); /* shown as it was: no script ran for it */

    /* saved again before its cell is seen, and loaded: nothing is lost on the way */
    const std::vector<u8> b = save();
    const u32 d2 = idle(1)->transitions_done;
    CHECK_EQ(osk_app_load_state(b.data(), (u32)b.size()), OSK_OK);
    CHECK(chunk(save(), OSK_SAVE_CHUNK_WSTA) == chunk(b, OSK_SAVE_CHUNK_WSTA));
    settle(d2);
    idle(10);
    CHECK(at(R_BLADE, bx, BLADE_POS[1], 0.f));

    /* v1 of CMBT from another build: the player's values count, its combatants are left out; a longer v2 record is read */
    {
        auto old = cmbt;
        u32 size = 1000;
        std::memcpy(&old[sizeof(f32) * 6 + 4 * 12], &size, 4); /* SaveCombat.combatant_size */
        load(with(a, OSK_SAVE_CHUNK_COMBAT, 1, old));
        CHECK(osk_combatant_get(foe) == nullptr);
        u32 n, rec;
        std::memcpy(&n, &cmbt[sizeof(f32) * 6 + 4 * 11], 4), std::memcpy(&rec, &cmbt[sizeof(f32) * 6 + 4 * 12], 4);
        const size_t head = cmbt.size() - (size_t)n * rec;
        std::vector<u8> longer(cmbt.begin(), cmbt.begin() + (long)head);
        size = rec + 8;
        std::memcpy(&longer[sizeof(f32) * 6 + 4 * 12], &size, 4);
        for (u32 i = 0; i < n; i++) {
            longer.insert(longer.end(), cmbt.begin() + (long)(head + i * rec), cmbt.begin() + (long)(head + (i + 1) * rec));
            longer.insert(longer.end(), 8, 0xEE);
        }
        load(with(a, OSK_SAVE_CHUNK_COMBAT, 2, longer));
        c = osk_combatant_get(foe);
        CHECK(c && c->av.base[0] == 180.f && c->def.armor_rating == 12.5f);
    }

    /* a summoned creature and a seat: 'WSTA' is a header of 8 words, the things, the summon, the seat */
    {
        auto w = chunk(a, OSK_SAVE_CHUNK_WSTA, &ver);
        struct { u32 npc, world, cell, gen; f32 pos[3], heading, fade, health[3]; u32 fading, pad; } s = {B_KEEPER, 0, DUNGEON, 7, {50.f, -300.f, 0.f}, 1.f, 0.f, {40.f, 0.f, 0.f}, 0, 0};
        struct { u32 furn, kind, settled, has_entry; f32 seat[3], entry[3], yaw, look[2]; } q = {R_ROCK, OSK_SIT_FURN_CHAIR, 1, 1, {500.f, -300.f, 20.f}, {500.f, -240.f, 0.f}, 0.5f, {0.f, 0.f}};
        const u32 sizes[2] = {sizeof s, sizeof q};
        std::memcpy(&w[12], sizes, sizeof sizes);
        w.insert(w.end(), (u8 *)&s, (u8 *)&s + sizeof s);
        w.insert(w.end(), (u8 *)&q, (u8 *)&q + sizeof q);
        load(with(a, OSK_SAVE_CHUNK_WSTA, ver, w));
        const OskAppFrame *F = idle(5);
        CHECK(std::fabs(F->player_pos[0] - 500.f) < 1.f && std::fabs(F->player_pos[1] + 300.f) < 1.f && std::fabs(F->player_pos[2] - 20.f) < 1.f);
        const auto again = chunk(save(), OSK_SAVE_CHUNK_WSTA);
        u32 got[2] = {0, 0};
        std::memcpy(got, &again[12], sizeof got);
        CHECK(got[0] == sizeof s && got[1] == sizeof q);
        if (got[0] == sizeof s && got[1] == sizeof q) {
            auto s2 = s;
            auto q2 = q;
            std::memcpy(&s2, &again[again.size() - sizeof q - sizeof s], sizeof s2), std::memcpy(&q2, &again[again.size() - sizeof q], sizeof q2);
            CHECK(s2.npc == B_KEEPER && s2.cell == DUNGEON && s2.gen == 7 && s2.pos[1] == -300.f);
            CHECK(q2.furn == R_ROCK && q2.kind == OSK_SIT_FURN_CHAIR && q2.settled == 1 && q2.entry[1] == -240.f);
        }
        OskInput in{};
        in.ly = 1.f;
        F = play(in, 2); /* the stick gets him up, where he sat down from */
        CHECK(std::fabs(F->player_pos[1] + 240.f) < 30.f);
        idle(5);
        std::memcpy(got, &chunk(save(), OSK_SAVE_CHUNK_WSTA)[12], sizeof got);
        CHECK(got[0] == sizeof s && got[1] == 0);
    }

    /* in jail: still in the cell after the load (who leaves it then has escaped) */
    {
        OskCrimeSys cr;
        osk_crime_init(&cr);
        cr.holds[OSK_HOLD_WHITERUN].bounty = 500, cr.jail_phase = OSK_JAIL_IN_CELL, cr.jail_hold = OSK_HOLD_WHITERUN;
        std::vector<u8> v(sizeof(OskCrimeSave));
        OskCrimeSave cs;
        osk_crime_save_fill(&cr, &cs);
        std::memcpy(v.data(), &cs, sizeof cs);
        load(with(a, OSK_SAVE_CHUNK_CRIME, OSK_CRIME_SAVE_VERSION, v));
        cs = from<OskCrimeSave>(chunk(save(), OSK_SAVE_CHUNK_CRIME));
        CHECK(cs.jail_phase == OSK_JAIL_IN_CELL && cs.jail_escapes == 0);
        stand(ROCK_POS, 130.f); /* the marker */
        travel(SHOP, 0.f, 0.f);
        cs = from<OskCrimeSave>(chunk(save(), OSK_SAVE_CHUNK_CRIME));
        std::printf("jail: phase %d, %u escape(s)\n", (int)cs.jail_phase, (unsigned)cs.jail_escapes);
        CHECK(cs.jail_phase != OSK_JAIL_IN_CELL && cs.jail_escapes == 1);
    }
    /* on a horse that is not here (yet): asked for until it is, in the next save too */
    {
        OskMountState ms;
        osk_mount_init(&ms);
        const f32 p[3] = {0.f, -100.f, 0.f};
        CHECK_EQ(osk_mount_enter(&ms, horse, p, 0.f), 1);
        OskMountSave sv;
        osk_mount_save_fill(&ms, &sv);
        std::vector<u8> v(sizeof sv);
        std::memcpy(v.data(), &sv, sizeof sv);
        load(with(a, OSK_SAVE_CHUNK_MOUNT, OSK_MOUNT_SAVE_VERSION, v));
        CHECK_EQ(from<OskMountSave>(chunk(save(), OSK_SAVE_CHUNK_MOUNT)).ridden_ref, horse);
    }
    /* a new game has nothing of this one */
    osk_app_new_game(0);
    CHECK_EQ(osk_app_dragon_souls(), 0);
    CHECK(!osk_world_prop_state(R_BLADE, &st));
}

static void start(const std::string &dir, OskGpuApi *api) {
    OskAppConfig cfg;
    osk_app_default_config(&cfg);
    cfg.gpu = api;
    cfg.data_root = dir.c_str();
    cfg.no_audio = 1;
    cfg.spawn[0] = 5700.f, cfg.spawn[1] = DOOR_OUT_POS[1], cfg.spawn[2] = -1e10f;
    cfg.spawn_heading = 1.5708f;
    CHECK_EQ(osk_app_init(&cfg), OSK_OK);
    settle(0);
    CHECK(osk_quest_app_sys() != nullptr);
    if (osk_quest_app_sys()) idle(10);
}

int main() {
    const std::string dir = test_tmp_path("interact/");
    test_mkdirs(dir);
    CHECK(interact_write_records(dir));
    build_world(dir);
    OskGpuApi api = mock_gpu();
    start(dir, &api);
    if (osk_quest_app_sys()) {
        osk_console_init();
        osk_app_install_console_callbacks();
        puzzle();
        plate();
        blows();
        traps();
        shop();
    }
    osk_app_shutdown();
    CHECK(interact_write_doors(dir)); /* (without it, the first time: a pak from before the clips) */
    start(dir, &api);
    if (osk_quest_app_sys()) {
        machines();
        saves();
        arrivals();
    }
    osk_app_shutdown();
    test_rmtree(dir);
    if (g_failures) { std::fprintf(stderr, "%d failures\n", g_failures); return 1; }
    std::printf("app_interact_test OK\n");
    return 0;
}
