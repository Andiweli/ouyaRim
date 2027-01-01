// Scenario 42: a guard of every hold arrests the player, in town and out in the country. Who pays is let go at the jail's
// door, who goes to jail comes into its cell, sleeps the sentence off there and is let go too: every time on the ground,
// where one can walk away (Whiterun's marker is 166 units under the street, others hang in the air).
#include "ingame_harness.h"
extern "C" {
#include "actor/nav.h"
}

namespace {
struct Hold { OskHold hold; u32 guard, world; IgV3 town, land; u32 cell; IgV3 out; const char *name; };
// (the guard of the side that holds the place at the start: those there fight the other side's)
constexpr Hold HOLDS[] = {
    {OSK_HOLD_WHITERUN, 0x1000EC, 0x1A26F, {20800, -8064, -3560}, {31808, -10496, -4120}, 0x4A376, {27065, 599, -1753}, "Whiterun"},
    {OSK_HOLD_HAAFINGAR, 0x1020A4, 0x37EDF, {-66000, 103500, -9000}, {-101161, 81626, -12503}, 0x56E88, {-61800, 108562, -7936}, "Haafingar"},
    {OSK_HOLD_EASTMARCH, 0x45C31, 0x1691D, {134834, 38895, -11938}, {135562, 10318, -11943}, 0x1677A, {135325, 40699, -11921}, "Eastmarch"},
    {OSK_HOLD_RIFT, 0x458AF, 0x16BB4, {176216, -99098, 11193}, {173226, -85310, 10372}, 0xA8B23, {172880, -100534, 11496}, "the Rift"},
    {OSK_HOLD_FALKREATH, 0x10107B, IG_TAMRIEL, {-33936, -89301, -3055}, {-49000, -86000, 0}, 0xEF324, {-29493, -87831, -2980}, "Falkreath"},
    {OSK_HOLD_HJAALMARCH, 0x604FF, IG_TAMRIEL, {-37900, 62696, -13883}, {-37900, 58000, -13800}, 0x5D010, {-36905, 63138, -13802}, "Hjaalmarch"},
    {OSK_HOLD_PALE, 0x874FD, IG_TAMRIEL, {31944, 105827, -13909}, {26000, 98000, -13000}, 0xEB440, {33024, 102838, -13136}, "the Pale"},
    {OSK_HOLD_WINTERHOLD, 0x24B63, IG_TAMRIEL, {110079, 100343, -9032}, {127491, 76279, -8008}, 0x961FF, {109243, 101453, -8950}, "Winterhold"},
    {OSK_HOLD_RAVEN_ROCK, 0x4033D09, 0x4000800, {29971, 36656, 440}, {32118, 32549, 515}, 0x4019AD8, {32453, 32756, 504}, "Raven Rock"}, // (Dragonborn)
    {OSK_HOLD_REACH, 0xFDA39, 0x16D71, {-179095, 4564, -2178}, {-148273, 15188, -5955}, 0x16203, {-174520, 1557, -3612}, "the Reach"}, // (last: out of Cidhna Mine leads a quest only, and it keeps his gold)
};
u32 owes(const Hold &h) { return ig_crime().holds[h.hold].bounty; }
bool stopped() { return osk_dialogue_active() || osk_ui_box_active(); }

// Somebody of the hold's guard comes up; the talk is there.
void owe(const Hold &h, u32 gold) {
    const u32 fact = osk_crime_hold_faction(h.hold);
    void *user = nullptr;
    const OskScriptNativeFn set = osk_script_native_fn(osk_quest_app_vm(), "Faction", "SetCrimeGold", &user);
    OskScriptValue n = osk_script_int((s32)gold);
    OskScriptCall c{};
    c.vm = osk_quest_app_vm(), c.self = osk_script_obj(fact, 0), c.args = &n, c.argc = 1;
    if (set) set(&c, user);
    ig_idle(10);
    if (owes(h) != gold) ig_note("%s: owes %u", h.name, (unsigned)owes(h));
}
bool arrested(const Hold &h, u32 gold) {
    char t[80];
    owe(h, gold);
    std::snprintf(t, sizeof t, "player.placeatme %08x 1", (unsigned)h.guard), ig_console(t);
    ig_until(200, [] { return stopped(); });
    for (int k = 0; k < 12 && !stopped(); k++) {
        u32 guard = 0;
        f32 best = 1e9f;
        for (const OskActorState &a : ig_actors()) {
            const char *n = osk_quest_ref_name(ig_qs(), a.ref_id);
            const f32 d = ig_dist({a.pos[0], a.pos[1], a.pos[2]}, ig_player());
            if (a.loaded && !a.dead && n && std::strstr(n, "Guard") && d < best) best = d, guard = a.ref_id;
        }
        OskActorState s;
        if (!guard || !osk_actors_get_loaded(guard, &s)) { ig_idle(60); continue; }
        ig_stand({s.pos[0] + 150.f * std::sin(s.heading), s.pos[1] + 150.f * std::cos(s.heading), s.pos[2] + 8.f}, s.heading + (f32)M_PI);
        ig_until(150, [] { return stopped(); });
    }
    return stopped() && osk_dialogue_active() && ig_talk_choices();
}
// The ground carries, and there is a way on: some hundred units in one direction at least.
void on_the_ground(const Hold &h, const char *when) {
    ig_menus_close();
    ig_idle(60);
    const IgV3 a = ig_player();
    IG_CHECK(ig_dist(a, h.out) < 400.f && ig_frame()->location_form == h.world, "%s, %s: at the jail's door (%.0f %.0f %.0f in %08X)", h.name, when, (double)a.x, (double)a.y, (double)a.z, (unsigned)ig_frame()->location_form);
    const f32 at[3] = {a.x, a.y, a.z + 20.f};
    f32 z = -1e9f;
    IG_CHECK(osk_nav_locate(at, &z) && std::fabs(a.z - z) < 70.f, "%s, %s: on the ground there, not under it (%.0f, people walk at %.0f)", h.name, when, (double)a.z, (double)z);
    f32 far = 0.f;
    for (int k = 0; k < 4 && far < 300.f; k++) {
        static const f32 way[4][2] = {{0, 1}, {1, 0}, {0, -1}, {-1, 0}};
        const IgV3 from = ig_player();
        ig_hold(0, 60, way[k][0], way[k][1]), ig_idle(10);
        const IgV3 to = ig_player();
        if (std::fabs(to.z - from.z) < 300.f) far = std::fmax(far, std::hypot(to.x - from.x, to.y - from.y));
        else IG_CHECK(false, "%s, %s: walking on they fall (%.0f to %.0f)", h.name, when, (double)from.z, (double)to.z);
    }
    IG_CHECK(far > 150.f, "%s, %s: one can walk away (%.0f units)", h.name, when, (double)far);
}
void start(const Hold &h, bool town) {
    ig_menus_close();
    IG_CHECK(ig_travel(town || h.hold == OSK_HOLD_RAVEN_ROCK ? h.world : IG_TAMRIEL, 0, town ? h.town : h.land, 0.f), "%s, %s", h.name, town ? "in town" : "out in the country");
    ig_idle(60);
}
void hold(const Hold &h) {
    for (int town = 1; town >= 0; town--) {
        start(h, town != 0);
        if (!arrested(h, 60)) { IG_CHECK(false, "%s: a guard stops the player (%s)", h.name, town ? "town" : "country"); continue; }
        const u32 done = ig_frame()->transitions_done;
        const s32 gold = osk_inv_count(osk_inv_player(), 0xF);
        IG_CHECK(ig_talk_pick("pay off my bounty"), "%s: \"I'll pay off my bounty\" can be said", h.name);
        ig_until(900, [&] { return owes(h) == 0; });
        IG_CHECK(owes(h) == 0 && gold - osk_inv_count(osk_inv_player(), 0xF) == 60, "%s: the fine is paid (%d gold, %u owed)", h.name, (int)(gold - osk_inv_count(osk_inv_player(), 0xF)), (unsigned)owes(h));
        ig_until(240, [&] { return ig_frame()->transitions_done > done || ig_dist(ig_player(), h.out) < 400.f; });
        ig_settle(done);
        on_the_ground(h, town ? "a fine paid in town" : "a fine paid in the country");
    }
    start(h, true);
    if (!arrested(h, 100)) { IG_CHECK(false, "%s: a guard stops the player again", h.name); return; }
    const u32 done = ig_frame()->transitions_done;
    IG_CHECK(ig_talk_pick("jail"), "%s: \"Take me to jail\" can be said", h.name);
    IG_CHECK(ig_settle(done) && ig_until(300, [&] { return ig_frame()->location_form == h.cell; }), "%s: in the cell (%08X, meant %08X)", h.name, (unsigned)ig_frame()->location_form, (unsigned)h.cell);
    ig_menus_close(), ig_idle(90);
    const IgV3 in = ig_player();
    ig_idle(60);
    IG_CHECK(std::fabs(ig_player().z - in.z) < 5.f, "%s: on the cell's floor", h.name);
    if (h.hold == OSK_HOLD_REACH) { return; } // (Cidhna Mine: no bed, one digs)
    u32 bed = 0;
    f32 best = 1e9f;
    const OskWorldCell *cells[8];
    const u32 n = osk_world_ready_cells(cells, 8);
    for (u32 c = 0; c < n; c++)
        for (u32 i = 0; i < cells[c]->ref_count; i++) {
            OskRecFurn fu;
            const OskCellRef &r = cells[c]->refs[i];
            const f32 d = ig_dist({r.pos[0], r.pos[1], r.pos[2]}, in);
            if (d < best && ui_row("UFRN", r.base_form_id, &fu, sizeof fu) && fu.sleep) best = d, bed = r.form_id;
        }
    const bool on = bed && ig_approach(bed);
    IG_CHECK(on, "%s: the cell's bed %08X is offered (%.0f units away)", h.name, (unsigned)bed, (double)best);
    const u32 d2 = ig_frame()->transitions_done;
    if (on) ig_press(OSK_BTN_CROSS, 20);
    IG_CHECK(osk_ui_box_active(), "%s: it asks whether to serve the time", h.name);
    ig_box_answer(0);
    ig_settle(d2);
    IG_CHECK(owes(h) == 0, "%s: served", h.name);
    on_the_ground(h, "the time served");
}
// #278: several guards fight him; he puts the sword away, one of them speaks, and nobody strikes him while he answers.
int fighting() {
    int n = 0;
    for (u32 i = 0; i < OSK_COMBATANTS_MAX; i++) {
        const OskCombatant *c = osk_combatant_at(i);
        n += c && !(c->flags & OSK_CBT_F_DEAD) && (c->flags & OSK_CBT_F_IN_COMBAT) && osk_quest_combat_target(ig_qs(), c->ref_id) == 0x14u;
    }
    return n;
}
void band() {
    const Hold &h = HOLDS[0];
    start(h, false);
    ig_arm(IG_SWORD);
    // The sword put away with nobody after him is no giving up: it would not work again for ten minutes.
    owe(h, 500);
    if (!osk_app_combat_info()->weapon_drawn) ig_press(OSK_BTN_SQUARE, 90);
    ig_press(OSK_BTN_SQUARE, 90);
    IG_CHECK(!osk_app_combat_info()->weapon_drawn && !stopped(), "Whiterun: the sword put away with nobody about");
    ig_console("player.setav health 5000");
    IG_CHECK(arrested(h, 500) && ig_talk_pick("rather die"), "Whiterun: arrest is resisted");
    ig_menus_close();
    for (u32 g : {0x1000ECu, 0x1000EEu, 0x1000ECu, 0x1000EEu}) {
        char t[80];
        std::snprintf(t, sizeof t, "player.placeatme %08x 1", (unsigned)g), ig_console(t);
    }
    if (!osk_app_combat_info()->weapon_drawn) ig_press(OSK_BTN_SQUARE, 60);
    ig_until(1200, [] { return fighting() >= 4; });
    ig_idle(240);
    const int n = fighting();
    IG_CHECK(n >= 3, "%d guards fight him", n);
    for (int i = 0; i < 6 && !stopped(); i++) if (osk_app_combat_info()->weapon_drawn && !osk_app_combat_info()->action) ig_press(OSK_BTN_SQUARE, 45); else ig_idle(20); // (not in the middle of a stagger)
    IG_CHECK(ig_until(300, stopped), "the sword put away: one of them speaks (%d still fight)", fighting());
    ig_idle(30); // (a blow already on its way)
    const u32 before = osk_app_combat_info()->hits_taken;
    int most = 0;
    for (int i = 0; i < 1500 && stopped(); i++) {
        ig_idle(1);
        most = std::max(most, fighting());
    }
    const int blows = (int)(osk_app_combat_info()->hits_taken - before);
    IG_CHECK(stopped() && !most && !blows, "25 s of thinking about it: %d blows, %d in the fight at most, %s", blows, most, stopped() ? "still asked" : "the talk is over");
    IG_CHECK(ig_talk_pick("pay off my bounty") && ig_until(900, [&] { return owes(h) == 0; }), "and the fine is paid");
    ig_idle(300), ig_menus_close();
}
}

void ig_fines(const std::string &data) {
    if (!ig_boot(data, IG_TAMRIEL, {19700.f, -44700.f, 0.f}, 0.f, 13.f)) { IG_CHECK(false, "the game starts"); return; }
    ig_until(900, ig_arrived), ig_idle(30), ig_hurry(true);
    ig_console("player.additem f 5000");
    const char *only = std::getenv("IG_ONLY");
    if (!only || std::strstr("band", only)) band();
    ig_console("tgm");
    OskItemInfo addon;
    for (const Hold &h : HOLDS) if (h.hold != OSK_HOLD_RAVEN_ROCK || osk_items_get(0x040206E7, &addon)) if (!only || std::strstr(h.name, only)) hold(h);
    ig_shutdown();
}
