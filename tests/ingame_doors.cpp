// Scenario 53: through the door (issue #263). Whoever is seen going through a door is at its other side when the player follows, or
// as far on their way from there as the time allows: people on their day's round, out of a house, into one and from one into another,
// in a walled town; with a save loaded in between; people a quest sends; those who fight the player or run from him.
#include "ingame_harness.h"
#include "actor/nav.h"
#include <cstdlib>
#include <map>

namespace {
constexpr u32 CITY = 0x1A26F;
struct Gone { u32 ref = 0, world = 0, cell = 0; IgV3 at{}, out{}; f32 heading = 0.f; int frames = 0; f32 hour = 0.f; bool sent = false; }; // who, to where, from which spot, where its door lets one out
bool place_of(u32 ref, u32 *w, u32 *c, IgV3 *p) { // for the game: a quest's word before the schedule's
    f32 pos[3], rot[3];
    OskActorState s;
    if (osk_quest_ref_moved(ig_qs(), ref, pos, rot, w, c)) { *p = {pos[0], pos[1], pos[2]}; return true; }
    if (!osk_actors_get(ref, &s)) return false;
    *w = s.world, *c = s.cell, *p = {s.pos[0], s.pos[1], s.pos[2]};
    return true;
}
// The door here nearest to `at` that leads there.
bool door_to(u32 world, u32 cell, IgV3 at, Gone *g) {
    const OskWorldCell *cells[64];
    const u32 n = osk_world_ready_cells(cells, 64);
    f32 best = 700.f;
    for (u32 i = 0; i < n; i++)
        for (u32 k = 0; k < cells[i]->door_count; k++) {
            const OskDoorLink &l = cells[i]->doors[k];
            IgV3 p;
            if ((l.flags & OSK_DOORLINK_DEST_INTERIOR ? l.dest_cell_form_id != cell : !world || l.dest_world_form_id != world) || !ig_ref(l.ref_form_id, &p)) continue;
            const f32 d = ig_dist(p, at);
            if (d >= best) continue;
            best = d, g->out = {l.dest_pos[0], l.dest_pos[1], l.dest_pos[2]}, g->heading = l.dest_rot[2];
        }
    return best < 700.f;
}
// Somebody (who: only this one) goes through a door here within so many frames.
Gone somebody_leaves(int frames, u32 who = 0) {
    std::map<u32, IgV3> was;
    const u32 here = ig_frame()->location_form;
    const bool in = ig_frame()->interior;
    for (int f = 0; f < frames; f++) {
        ig_idle(1);
        std::map<u32, IgV3> now;
        for (const OskActorState &a : ig_actors()) if (a.loaded && !a.dead && (!who || a.ref_id == who)) now[a.ref_id] = {a.pos[0], a.pos[1], a.pos[2]};
        for (const auto &p : was) {
            if (now.count(p.first)) continue;
            Gone g;
            IgV3 at;
            if (!place_of(p.first, &g.world, &g.cell, &at) || (in ? g.cell == here : !g.cell && g.world == here) || !door_to(g.world, g.cell, p.second, &g)) continue;
            g.ref = p.first, g.at = p.second, g.frames = f, g.hour = ig_frame()->hour, g.sent = osk_quest_ai_current_package(ig_qs(), p.first) != 0;
            return g;
        }
        was = now;
    }
    return {};
}
// The player goes after them, `late` frames later: how far from the door they are there (-1: not there), and are they on their feet.
f32 after(const Gone &g, int late, IgV3 *at = nullptr) {
    ig_idle(late);
    if (!ig_travel(g.world, g.cell, g.out, g.heading, true)) return -1.f;
    OskActorState s;
    if (!osk_actors_get_loaded(g.ref, &s)) return -1.f;
    if (at) *at = {s.pos[0], s.pos[1], s.pos[2]};
    return ig_dist({s.pos[0], s.pos[1], s.pos[2]}, g.out);
}
void hour(f32 h) { char t[48]; std::snprintf(t, sizeof t, "set gamehour to %.2f", (double)h), ig_console(t), ig_idle(5); }

void probe(const char *what, u32 world, u32 cell, IgV3 at, f32 h, int frames) {
    hour(h);
    if (!ig_travel(world, cell, at, 0.f)) { std::printf("PROBE %s: no arrival\n", what); return; }
    ig_idle(60);
    for (int n = 0; n < 4; n++) {
        const Gone g = somebody_leaves(frames);
        if (!g.ref) { std::printf("PROBE %s %.1f: nobody leaves (any more)\n", what, (double)h); return; }
        IgV3 p{};
        const f32 d = after(g, 20, &p);
        u32 w = 0, c = 0;
        IgV3 q{};
        place_of(g.ref, &w, &c, &q);
        std::printf("PROBE %s %.2f: %08x after %d frames to %08x/%08x: %.0f from the door; now %08x/%08x, %.0f from it\n", what, (double)ig_frame()->hour, (unsigned)g.ref, g.frames, (unsigned)g.world, (unsigned)g.cell, (double)d, (unsigned)w, (unsigned)c, (double)ig_dist(q, g.out));
        ig_travel(world, cell, at, 0.f), ig_idle(30);
    }
}

f32 since(f32 h) { return std::fmod(ig_frame()->hour - h + 24.f, 24.f) * 180.f; } // seconds of the game's clock (20 to 1)
bool back(const std::vector<u8> &img) {
    const u32 done = ig_frame()->transitions_done;
    return osk_app_load_state(img.data(), (u32)img.size()) == OSK_OK && ig_settle(done);
}
struct Case { const char *what; u32 world, cell; IgV3 at; f32 hour; u32 to_world, to_cell; int late; bool saved; };
// The first who leaves that place through a door after that hour is followed, and is there: no farther than they can have walked.
void follow(const Case &k, const std::vector<u8> &first) {
    Gone g;
    for (int day = 0; day < 3 && !g.ref; day++) { // (not everybody goes every day)
        back(first); // (each from the same morning: nobody is home yet, or away, from the case before)
        if (!day) { // nobody about while the clock is set
            ig_travel(IG_TAMRIEL, 0, {4000.f, -20000.f, -5000.f}, 0.f);
            hour(k.hour), ig_idle(30);
        }
        if (!ig_travel(k.world, k.cell, k.at, 0.f)) { IG_CHECK(false, "%s: the place", k.what); return; }
        if (day) hour(k.hour); // (who should go had been put at the end of his way: this time before the player's eyes)
        g = somebody_leaves(5400);
        for (int n = 0; n < 6 && g.ref && !(k.to_cell ? g.cell == k.to_cell : k.to_world ? g.world == k.to_world : true); n++) g = somebody_leaves(5400);
    }
    if (!g.ref) { IG_CHECK(false, "%s: somebody goes through a door", k.what); return; }
    if (k.saved) IG_CHECK(back(ig_save()), "%s: saved and loaded", k.what);
    const f32 d = after(g, k.late), s = (f32)k.late / 30.f + (k.saved ? 3.7f : 2.f), clock = since(g.hour); // (played: the door's fade, a second there)
    u32 w = 0, c = 0;
    IgV3 q{};
    place_of(g.ref, &w, &c, &q);
    IG_CHECK(d >= 0.f && d < 200.f + (g.sent ? 380.f : 150.f) * s, "%s: %08x (%s) is behind the door, %.0f from it after %.1f s (%08x/%08x, %.2f h)", k.what, (unsigned)g.ref, g.sent ? "a quest's package" : "the day's round", (double)d, (double)s, (unsigned)w, (unsigned)c, (double)ig_frame()->hour);
    IG_CHECK(clock < s + 1.f, "%s: the clock stood still while the game loaded (%.1f s went by)", k.what, (double)clock);
}

// ---------------------------------------------------------------- in a fight, and with company: out of the Sleeping Giant by its door
constexpr u32 INN = 0x133C6, BANDIT = 0x1BCD8, WOLF = 0x23ABE, LYDIA = 0xA2C94, RAISE = 0x7E8E1, FAMILIAR = 0x640B6;
bool here(u32 ref, OskActorState *s) { return osk_actors_get_loaded(ref, s) && s->loaded; }
bool fights(u32 ref) { const OskCombatant *c = osk_combatant_get(ref); return c && !(c->flags & OSK_CBT_F_DEAD) && c->flags & OSK_CBT_F_IN_COMBAT; }
f32 off(u32 ref) { OskActorState s; return here(ref, &s) ? ig_dist({s.pos[0], s.pos[1], s.pos[2]}, ig_player()) : 1e9f; }
OskDoorLink way_out() { // of the inn, and how it looks from inside
    const OskWorldCell *cells[64];
    const u32 n = osk_world_ready_cells(cells, 64);
    for (u32 i = 0; i < n; i++)
        for (u32 k = 0; k < cells[i]->door_count; k++) if (!(cells[i]->doors[k].flags & (OSK_DOORLINK_DEST_INTERIOR | OSK_DOORLINK_DEST_UNRESOLVED))) return cells[i]->doors[k];
    return {};
}
bool into_inn() { // nobody there but the player, some way from the door
    ig_menus_close();
    if (!ig_travel(0, INN, {-890.f, 0.f, 10.f}, 0.f)) { IG_CHECK(false, "into the inn"); return false; }
    ig_idle(30);
    char t[48];
    for (const OskActorState &a : ig_actors()) if (a.ref_id != LYDIA) std::snprintf(t, sizeof t, "%08x.disable", (unsigned)a.ref_id), ig_console(t);
    ig_idle(10);
    return true;
}
u32 near_front(u32 base, const OskDoorLink &l, f32 back) { // so far inside from the door, in a straight line to the player
    f32 f[3], z = 0.f;
    if (!osk_quest_door_front(ig_qs(), l.ref_form_id, f)) return 0;
    const IgV3 p = ig_player();
    const f32 d = std::hypot(p.x - f[0], p.y - f[1]), k = d > 1.f ? back / d : 0.f;
    f32 at[3] = {f[0] + (p.x - f[0]) * k, f[1] + (p.y - f[1]) * k, f[2] + 4.f};
    if (osk_nav_locate(at, &z)) at[2] = z + 4.f;
    const u32 r = osk_quest_spawn(ig_qs(), base, at, 0.f, 0);
    ig_until(300, [&] { OskActorState s; return here(r, &s) && osk_combatant_get(r); });
    return r;
}
bool out_by(const OskDoorLink &l) { // the door, as he uses it
    const u32 done = ig_frame()->transitions_done;
    if (!ig_approach(l.ref_form_id)) return false;
    ig_press(OSK_BTN_CROSS, 1);
    return ig_settle(done) && !ig_frame()->interior;
}
void enemy(u32 base, const char *who, bool comes, bool saved = false) { // saved: saved right behind the door, and loaded
    if (!into_inn()) return;
    const OskDoorLink l = way_out();
    const u32 r = near_front(base, l, saved ? 800.f : 420.f);
    OskCombatant *c = osk_combatant_get(r);
    if (!c) { IG_CHECK(false, "a %s", who); return; }
    c->flags |= OSK_CBT_F_HOSTILE | OSK_CBT_F_IN_COMBAT, c->lost_t = 0.f;
    const IgV3 p = ig_player();
    c->last_seen[0] = p.x, c->last_seen[1] = p.y, c->last_seen[2] = p.z;
    ig_until(60, [&] { return c->target == 1; });
    IG_CHECK(fights(r) && out_by(l), "a %s fights the player, who goes out by the door", who);
    if (saved) {
        OskActorState s;
        IG_CHECK(!here(r, &s), "the %s is not there yet", who);
        const std::vector<u8> b = ig_save();
        ig_travel(IG_TAMRIEL, 0, {4000.f, -20000.f, -5000.f}, 0.f), ig_idle(30); // (that fight is over)
        const u32 done = ig_frame()->transitions_done;
        IG_CHECK(!b.empty() && osk_app_load_state(b.data(), (u32)b.size()) == OSK_OK && ig_settle(done), "the save is loaded");
    }
    const bool came = ig_until(300, [&] { OskActorState s; return here(r, &s); });
    const f32 d = off(r);
    if (!comes) { IG_CHECK(!came && !fights(r), "a %s can't open it and stays behind, the fight is over", who); return; }
    IG_CHECK(came && d < 700.f, "the %s comes out after them (%.0f away)", who, (double)d);
    IG_CHECK(ig_until(300, [&] { return fights(r) && off(r) < 250.f; }), "and fights on");
    ig_travel(IG_TAMRIEL, 0, {4000.f, -20000.f, -5000.f}, 0.f), ig_idle(30);
    IG_CHECK(!fights(r), "nobody follows who only travels off");
}
void runs() {
    u32 gone = 0;
    OskDoorLink l{};
    for (int k = 0; k < 6 && !gone; k++) {
        if (!into_inn()) return;
        l = way_out();
        std::vector<u32> all;
        for (int i = 0; i < 4; i++) all.push_back(near_front(BANDIT, l, 260.f + 60.f * (f32)i));
        for (u32 r : all) if (OskCombatant *c = osk_combatant_get(r)) c->flags |= OSK_CBT_F_HOSTILE | OSK_CBT_F_IN_COMBAT, c->lost_t = 0.f, c->mood |= OSK_MOOD_FEAR, c->mood_t = 60.f;
        ig_until(960, [&] {
            for (u32 r : all) { u32 w, c; IgV3 at; if (place_of(r, &w, &c, &at) && !c && w == l.dest_world_form_id) gone = r; }
            return gone != 0;
        });
        char t[48];
        for (u32 r : all) if (r != gone) std::snprintf(t, sizeof t, "%08x.disable", (unsigned)r), ig_console(t);
    }
    IG_CHECK(gone != 0, "of those who run some take the door");
    if (!gone) return;
    OskActorState s;
    ig_idle(20);
    IG_CHECK(!here(gone, &s), "who took it is not in the inn any more");
    IG_CHECK(out_by(l), "the player follows");
    ig_until(60, [&] { return here(gone, &s); }), ig_idle(20);
    const f32 d = off(gone);
    IG_CHECK(d > 60.f && d < 1500.f, "there they are, on the run (%.0f away)", (double)d);
}
void company() {
    if (!into_inn()) return;
    char t[64];
    std::snprintf(t, sizeof t, "%08x.enable", LYDIA), ig_console(t);
    std::snprintf(t, sizeof t, "%08x.moveto player", LYDIA), ig_console(t);
    OskActorState s;
    ig_until(600, [&] { return here(LYDIA, &s) && osk_combatant_get(LYDIA); });
    osk_actors_follower_cmd(LYDIA, OSK_FOLLOW_CMD_FOLLOW);
    const OskDoorLink l = way_out();
    const u32 b = near_front(BANDIT, l, 420.f);
    std::snprintf(t, sizeof t, "%08x.kill", b), ig_console(t);
    ig_until(300, [&] { return here(b, &s) && s.dead; }), ig_idle(120);
    here(b, &s);
    const f32 from[3] = {s.pos[0], s.pos[1] - 60.f, s.pos[2] + 90.f}, dir[3] = {0.f, 0.55f, -0.83f};
    app_magic_thing_cast(0x14u, 0x14u, RAISE, from, dir, 1);
    IG_CHECK(ig_until(300, [&] { return here(b, &s) && !s.dead; }) && osk_quest_commander(ig_qs(), b) == IG_PLAYER, "a dead one is up at the player's side");
    ig_idle(90);
    const auto together = [&](const char *when) {
        ig_until(60, [&] { return here(LYDIA, &s) && here(b, &s); });
        IG_CHECK(off(LYDIA) < 400.f, "%s: the follower is with them (%.0f away)", when, (double)off(LYDIA));
        IG_CHECK(off(b) < 400.f, "%s: so is the raised one (%.0f away)", when, (double)off(b));
    };
    IG_CHECK(out_by(l), "the player goes out");
    together("out");
    const u32 done = ig_frame()->transitions_done;
    if (ig_approach(l.dest_door_form_id)) ig_press(OSK_BTN_CROSS, 1);
    IG_CHECK(ig_settle(done) && ig_frame()->interior, "and in again");
    together("in");
    const f32 up[3] = {ig_player().x, ig_player().y, ig_player().z + 100.f}, ahead[3] = {0.f, 0.7f, -0.7f};
    app_magic_thing_cast(0x14u, 0x14u, FAMILIAR, up, ahead, 1);
    u32 f = 0;
    ig_until(150, [&] { for (const OskActorState &a : ig_actors()) if (a.loaded && a.ref_id >> 16 == 0xFF80u) f = a.ref_id; return f != 0; }); // (a summoned one's reference)
    IG_CHECK(f != 0, "a familiar is called");
    IG_CHECK(out_by(l), "out again");
    ig_until(60, [&] { return here(f, &s); });
    IG_CHECK(off(f) < 400.f, "the familiar is with them (%.0f away)", (double)off(f));
}
// The three lifts between Skyrim and Blackreach: their script (blackreachExitElevatorScript) answers OnActivate with Activate of the
// lift itself. Each use is one trip, first held (without power), then not; it went back and forth without end (#274).
void lifts() {
    struct Lift { const char *who, *power; u32 below, above; IgV3 at, top; };
    static const Lift k[] = {
        {"Alftand", "BlackreachElevatorAlftandGlobal", 0xEF7B8, 0xEF79B, {22880, 12679, 2090}, {80507, 55426, -2245}},
        {"Raldbthar", "BlackreachElevatorRaldbtharGlobal", 0xEF7B9, 0xEF7AA, {12191, 102, 1040}, {89697, 28088, -5823}},
        {"Mzinchaleft", "BlackreachElevatorMzinchaleftGlobal", 0xEF7BA, 0xEF933, {-4184, 14893, 1800}, {7038, 78151, -11160}},
    };
    constexpr u32 BLACKREACH = 0x1EE62;
    ig_hurry(false);
    for (const Lift &l : k) {
        ig_travel(BLACKREACH, 0, l.at, 0.f), ig_until(900, ig_arrived), ig_idle(60);
        const auto use = [&](u32 door, IgV3 to) {
            const u32 done = ig_frame()->transitions_done;
            if (!ig_approach(door)) return 0;
            ig_press(OSK_BTN_CROSS, 1);
            if (!ig_settle(done)) return -1;
            ig_idle(600); // (a second trip would come at once)
            return ig_dist(ig_player(), to) > 300.f ? -2 : (int)(ig_frame()->transitions_done - done);
        };
        char t[80];
        std::snprintf(t, sizeof t, "set %s to 1", l.power), ig_console(t);
        int n = use(l.below, l.top);
        IG_CHECK(n == 1, "%s: the lift up is one trip (%d)", l.who, n);
        n = use(l.above, l.at);
        IG_CHECK(n == 1, "down again as well (%d)", n);
        n = use(l.below, l.top);
        IG_CHECK(n == 1, "and up once more (%d)", n);
    }
    ig_hurry(true);
}
}

void ig_doors(const std::string &data) {
    if (!ig_boot(data, IG_TAMRIEL, {19700.f, -44700.f, 0.f}, 0.f, 13.f)) { IG_CHECK(false, "the game starts"); return; }
    ig_until(900, ig_arrived), ig_idle(30), ig_hurry(true), ig_read_boxes(true);
    ig_console("tgm");
    if (const char *e = std::getenv("OSK_DOOR_PROBE")) {
        const f32 h = (f32)std::atof(e);
        if (std::getenv("OSK_DOOR_INN")) return probe("Riverwood's inn", 0, 0x133C6, {-890, 0, 10}, h, 1800);
        probe("street", CITY, 0, {20800, -8064, -3560}, h, 1800);
        probe("wind district", CITY, 0, {22300, -5200, -3000}, h, 1800);
        if (std::getenv("OSK_DOOR_STREETS")) return;
        struct In { u32 cell; IgV3 at; };
        std::vector<In> in;
        for (const IgV3 &p : {IgV3{20800, -8064, -3560}, IgV3{22300, -5200, -3000}, IgV3{24500, -9500, -3400}}) {
            ig_travel(CITY, 0, p, 0.f);
            const OskWorldCell *cells[64];
            const u32 n = osk_world_ready_cells(cells, 64);
            for (u32 i = 0; i < n; i++)
                for (u32 k = 0; k < cells[i]->door_count; k++) {
                    const OskDoorLink &l = cells[i]->doors[k];
                    bool had = !(l.flags & OSK_DOORLINK_DEST_INTERIOR);
                    for (const In &x : in) had = had || x.cell == l.dest_cell_form_id;
                    if (!had) in.push_back({l.dest_cell_form_id, {l.dest_pos[0], l.dest_pos[1], l.dest_pos[2]}});
                }
        }
        for (const In &x : in) { char t[24]; std::snprintf(t, sizeof t, "cell %x", (unsigned)x.cell); probe(t, 0, x.cell, x.at, h, 1200); }
        return;
    }
    static const Case k[] = {
        {"from the street into a house", CITY, 0, {20800, -8064, -3560}, 20.05f, 0, 0, 5, false},
        {"... some seconds later", CITY, 0, {20800, -8064, -3560}, 20.05f, 0, 0, 90, false},
        {"... with a save loaded in between", CITY, 0, {20800, -8064, -3560}, 20.05f, 0, 0, 5, true},
        {"out into the country", 0, 0x133C6, {-890, 0, 10}, 21.92f, IG_TAMRIEL, 0, 5, false},
        {"out of an inn", 0, 0x1605E, {-125, -1102, 68}, 19.9f, CITY, 0, 5, false},
        {"... with a save loaded in between", 0, 0x1605E, {-125, -1102, 68}, 19.9f, CITY, 0, 5, true},
        {"from one hall into the next", 0, 0x165A3, {-448, -128, -320}, 19.9f, 0, 0x80C6A, 5, false},
        {"... with a save loaded in between", 0, 0x165A3, {-448, -128, -320}, 19.9f, 0, 0x80C6A, 5, true},
    };
    const char *only = std::getenv("OSK_DOOR_CASE"); // (one of them, while working on it)
    const std::vector<u8> first = ig_save();
    for (u32 i = 0; i < OSK_ARRAY_COUNT(k); i++) if (!only || (u32)std::atoi(only) == i) follow(k[i], first);
    const auto one = [&](u32 i) { return !only || (u32)std::atoi(only) == OSK_ARRAY_COUNT(k) + i; };
    if (one(0)) back(first), enemy(BANDIT, "bandit", true);
    if (one(0)) back(first), enemy(BANDIT, "bandit", true, true);
    if (one(1)) back(first), enemy(WOLF, "wolf", false);
    if (one(2)) back(first), runs();
    if (one(3)) back(first), company();
    if (one(4)) back(first), lifts();
    ig_budget("through the door");
}
