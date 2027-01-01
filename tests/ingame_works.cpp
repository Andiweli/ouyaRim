// Scenario 43: the places one works at: ore veins and chopping blocks, activated and struck, with the tool and without; and plants.
#include "ingame_harness.h"

#include <cstring>

namespace {
constexpr u32 PICKAXE = 0xE3C16, WOODAXE = 0x2F2F4, IRON = 0x71CF3, WOOD = 0x6F993;
constexpr u32 MINE = 0xB6BE6, VEIN = 0xDEAD8, MARKER = 0xDEAD9, VEIN2 = 0xDEAD6, BLOCK = 0xB6E46;
bool wanted(const char *n) { const char *o = std::getenv("IG_ONLY"); return !o || std::strstr(n, o); }
bool s_old;
s32 have(u32 f) { return osk_inv_count(osk_inv_player(), f); }
void tool(u32 form, bool on) {
    char t[48];
    std::snprintf(t, sizeof t, "player.%s %08x 1", on ? "additem" : "removeitem", (unsigned)form), ig_console(t), ig_idle(5);
}
bool at(u32 ref) {
    for (f32 up : {0.f, 60.f, -60.f, 30.f}) // (and still on it when the view has come to rest: two cabbages stand side by side)
        if (ig_approach(ref, up) && (ig_idle(10), ig_offered() == ref)) return true;
    return false;
}
// A press on it, and what there is of `what` until nothing more comes.
int works(u32 what, int seconds) {
    const s32 had = have(what);
    s32 n = had;
    ig_press(OSK_BTN_CROSS, 6);
    for (int still = 0, i = 0; i < seconds * 30 && still < 30 * 12; i++) {
        ig_idle(1);
        still = have(what) == n ? still + 1 : 0, n = have(what);
        if (std::getenv("IG_TRACE") && !still) ig_note("%d s: %d", i / 30, (int)(n - had));
    }
    return (int)(n - had);
}
void stand_up() { for (int i = 0; i < 6 && osk_quest_player_seat(ig_qs()); i++) ig_press(OSK_BTN_CIRCLE, 60); ig_idle(60); }
void vein() {
    IG_CHECK(ig_travel(0, MINE, {1300.f, 1120.f, 8310.f}, 0.f), "in Embershard Mine"), ig_console("killall"), ig_idle(300);
    if (!at(VEIN)) { IG_CHECK(false, "the vein is offered (\"%s\")", ig_prompt().c_str()); return; }
    IG_CHECK(ig_prompt().find("Mine") != std::string::npos && ig_prompt().find("Iron") != std::string::npos, "the vein says \"%s\"", ig_prompt().c_str());
    ig_notices_clear();
    const int none = works(IRON, 6);
    IG_CHECK(none == 0 && !ig_notices().empty(), "without a pickaxe there is a word about it and no ore (%d, \"%s\")", none, ig_notices().c_str());
    tool(PICKAXE, true);
    IG_CHECK(at(VEIN), "offered again");
    ig_notices_clear();
    const int got = works(IRON, 90);
    if (s_old) { stand_up(); return; }
    IG_CHECK(got == 3, "one press, and the vein is worked until it is empty: %d ore", got);
    ig_until(300, [] { return !osk_quest_player_seat(ig_qs()); });
    IG_CHECK(!osk_quest_player_seat(ig_qs()), "then the player stands again");
    stand_up();
    IG_CHECK(ig_notices().find("deplet") != std::string::npos, "it says that it is depleted (\"%s\")", ig_notices().c_str());
    IG_CHECK(!at(VEIN) && !at(MARKER), "and nothing is offered there any more (\"%s\")", ig_prompt().c_str());
}
void struck() {
    IG_CHECK(ig_travel(0, MINE, {1560.f, 4960.f, 8230.f}, 0.f), "at another vein"), ig_console("killall"), ig_idle(300);
    ig_arm(IG_SWORD, PICKAXE), ig_idle(60);
    if (!at(VEIN2)) { IG_CHECK(false, "the vein is offered"); return; }
    const s32 had = have(IRON);
    int blows = 0;
    for (; blows < 24 && have(IRON) - had < 3; blows++) {
        IgV3 p;
        ig_ref(VEIN2, &p), ig_aim({p.x, p.y, p.z + 10.f}, 15);
        ig_press(OSK_BTN_R, 30);
    }
    IG_CHECK(have(IRON) - had == 3, "struck with the pickaxe it gives 3 as well (%d after %d blows)", (int)(have(IRON) - had), blows);
    ig_lower();
}
void block() {
    IG_CHECK(ig_travel(0, MINE, {-1900.f, 1723.f, 8130.f}, 0.f), "at the chopping block"), ig_idle(60);
    if (!at(BLOCK)) { IG_CHECK(false, "the block is offered (\"%s\")", ig_prompt().c_str()); return; }
    ig_notices_clear();
    const int none = works(WOOD, 6);
    IG_CHECK(none == 0 && !ig_notices().empty(), "without an axe there is a word about it and no wood (%d, \"%s\")", none, ig_notices().c_str());
    stand_up();
    tool(WOODAXE, true);
    if (ig_until(600, [] { return osk_app_combat_info()->in_combat != 0; })) { // its bandits have come
        IG_CHECK(at(BLOCK), "offered in a fight too");
        ig_notices_clear();
        const int fight = works(WOOD, 14);
        IG_CHECK(fight == 0 && ig_notices().find("combat") != std::string::npos, "in a fight nobody chops wood (%d, \"%s\")", fight, ig_notices().c_str());
    }
    ig_console("killall"), ig_idle(300);
    IG_CHECK(at(BLOCK), "offered again (\"%s\")", ig_prompt().c_str());
    const int got = works(WOOD, 90);
    IG_CHECK(got == 6, "one press, and six pieces of firewood are chopped: %d", got);
    IG_CHECK(ig_until(300, [] { return !osk_quest_player_seat(ig_qs()); }), "then the player stands again");
}
// Outdoors the miner's place is up to 370 units from the vein, and on a slope as far below it.
void slopes() {
    static const struct { u32 vein, world, cell; IgV3 at; } kFar[] = {
        {0x10D4E4, 0x0, 0x7BC27, {658.f, 5071.f, -743.f}}, {0x10F023, 0x3C, 0x8F03, {91334.f, 90827.f, -12520.f}}, {0x10ED56, 0x3C, 0x70A2, {-173314.f, 36288.f, 68.f}}, {0xA65CD, 0x0, 0x79F9F, {2711.f, 5586.f, 6797.f}}};
    for (const auto &v : kFar) {
        IG_CHECK(ig_travel(v.world, v.world ? 0 : v.cell, v.at, 0.f), "%x: gets there", (unsigned)v.vein), ig_console("killall"), ig_idle(60);
        if (!at(v.vein)) { IG_CHECK(false, "%x: is offered (\"%s\")", (unsigned)v.vein, ig_prompt().c_str()); continue; }
        ig_press(OSK_BTN_CROSS, 6);
        IG_CHECK(ig_until(300, [] { return osk_quest_player_seat(ig_qs()) != 0; }), "%x: the player goes to its place and works", (unsigned)v.vein);
        stand_up();
    }
}
// What one picks looks picked: no blossoms on a flower, no eggs in a nest (issue #223), also after loading, until it has grown again.
void plants(const std::string &data) {
    static const struct { u32 ref; const char *what; } k[] = {{0xCE67D, "a purple flower"}, {0xA9EF4, "a blue flower"}, {0xA9FDD, "a thistle"}, {0x10DDC6, "a leek"}, {0xB770C, "a cabbage"},
                                                              {0xEEA1A, "wheat"}, {0x106743, "a nest"}, {0xA9EF5, "mushrooms"}};
    constexpr IgV3 FARM{-74700.f, 96700.f, -11400.f};
    FILE *f = std::fopen((data + "picked.osk").c_str(), "rb");
    if (!f) { ig_note("no picked.osk (doors v14): plants keep their look"); return; }
    std::fclose(f);
    const auto looks = [](u32 ref) { return ig_until(120, [ref] { return osk_world_ref_looks_picked(ref) != 0; }); };
    IG_CHECK(ig_travel(IG_TAMRIEL, 0, FARM, 0.f), "at a farm"), ig_idle(120);
    for (const auto &p : k) {
        if (!at(p.ref)) { IG_CHECK(false, "%s is offered (\"%s\")", p.what, ig_prompt().c_str()); continue; }
        const bool before = osk_world_ref_looks_picked(p.ref) != 0;
        ig_press(OSK_BTN_CROSS, 6);
        IG_CHECK(!before && looks(p.ref), "%s looks picked once it is (before: %d)", p.what, before);
    }
    IG_CHECK(!osk_world_ref_looks_picked(0xCE67C), "the next flower is as it was");
    const std::vector<u8> save = ig_save();
    for (const auto &p : k) osk_witems_set_taken(p.ref, 0);
    IG_CHECK(ig_until(60, [] { return !osk_world_ref_looks_picked(k[0].ref) && !osk_world_ref_looks_picked(k[6].ref); }), "grown again they look so");
    const u32 done = ig_frame()->transitions_done;
    IG_CHECK(osk_app_load_state(save.data(), (u32)save.size()) == OSK_OK && ig_settle(done), "loaded again"), ig_idle(60);
    for (const auto &p : k) IG_CHECK(looks(p.ref), "%s: picked after loading", p.what);
}
// OSK dev aid: IG_LIST=file of "vein world cell x y z" (hex, hex, hex, where its worker stands): is each one worked?
void listed(const char *path) {
    FILE *f = std::fopen(path, "r");
    unsigned vein, world, cell;
    IgV3 p;
    while (f && std::fscanf(f, "%x %x %x %f %f %f", &vein, &world, &cell, &p.x, &p.y, &p.z) == 6) {
        if (!ig_travel(world, world ? 0 : cell, {p.x, p.y, p.z + 20.f}, 0.f)) { IG_CHECK(false, "%x: gets there", vein); continue; }
        ig_console("killall"), ig_idle(60);
        if (!at(vein)) { IG_CHECK(false, "%x: is offered (\"%s\")", vein, ig_prompt().c_str()); continue; }
        ig_press(OSK_BTN_CROSS, 6);
        const bool sits = ig_until(300, [] { return osk_quest_player_seat(ig_qs()) != 0; });
        IG_CHECK(sits, "%x: is worked", vein);
        stand_up();
    }
    if (f) std::fclose(f);
}
}

void ig_works(const std::string &data) {
    { // the clips with their events came with anims v14
        int have = 0;
        char line[256];
        FILE *f = std::fopen((data + "opensk_manifest.txt").c_str(), "r");
        while (f && std::fgets(line, sizeof line, f)) std::sscanf(line, "format anims %d", &have);
        if (f) std::fclose(f);
        s_old = have && have < 14;
        if (s_old) ig_note("anims v%d: mining at a wall or a table yields nothing", have);
    }
    if (!ig_boot(data, IG_TAMRIEL, {19700.f, -44700.f, 0.f}, 0.f, 13.f)) { IG_CHECK(false, "the game starts"); return; }
    ig_until(900, ig_arrived), ig_idle(30), ig_hurry(true);
    ig_console("tgm");
    if (const char *list = std::getenv("IG_LIST")) { tool(PICKAXE, true), listed(list), ig_shutdown(); return; }
    if (wanted("vein")) vein();
    if (wanted("slopes")) tool(PICKAXE, true), slopes();
    if (wanted("struck")) struck();
    if (wanted("block")) block();
    if (wanted("plants")) plants(data);
    ig_shutdown();
}
