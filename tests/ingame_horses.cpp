// Scenario 16: on horseback. On the plain south of Whiterun and in Lake Ilinalta:
//   - CROSS beside a horse gets on it, from its left and from its right, with the clip; he sits in the saddle, seen from behind
//   - it walks, gallops and sprints as fast as its records say, turns to where the stick points, does not go through a rock
//   - a sprint costs its stamina, not his
//   - he strikes from the saddle, at the side he looks to, and never his own horse; no guard, no spells
//   - wolves go for him; he can be hit
//   - it swims with him, he gets off in the water and swims
//   - it dies under him: he is on foot
//   - a save made in the saddle is loaded in the saddle, with the horse's stamina
#include "ingame_harness.h"

#include <osk/actors.h>

#include <set>

extern "C" {
#include "game/mount.h"
}

static const IgV3 PLAIN = {4000.f, -20000.f, -5000.f};
static const OskMountState &M() { return *osk_app_test_mount(); }
static bool state(u32 ref, OskActorState *s) {
    OskActorState any;
    return osk_actors_get_loaded(ref, s ? s : &any) != 0;
}

static u32 put(u32 base, f32 ahead, f32 side, f32 turn) {
    const IgV3 p = ig_player();
    const f32 h = std::atan2(-ig_frame()->view.view[8], -ig_frame()->view.view[9]);
    const f32 at[3] = {p.x + ahead * std::sin(h) + side * std::cos(h), p.y + ahead * std::cos(h) - side * std::sin(h), p.z + 20.f};
    const u32 ref = osk_quest_spawn(ig_qs(), base, at, h + turn, 0);
    ig_until(600, [&] { OskActorState s; return state(ref, &s) && osk_combatant_get(ref); });
    ig_idle(30);
    return ref;
}
static void stand_beside(u32 horse, bool left, int look = 25, f32 round = 0.f) {
    OskActorState s;
    if (!state(horse, &s)) return;
    const f32 a = s.heading + (left ? 0.5f : -0.5f) * (f32)M_PI + round; // looks this way, the horse before him
    ig_stand({s.pos[0] - std::sin(a) * 110.f, s.pos[1] - std::cos(a) * 110.f, s.pos[2] + 8.f}, a);
    ig_aim({s.pos[0], s.pos[1], s.pos[2] + 90.f}, look);
}
static bool get_on(u32 horse, bool left = true) {
    for (int go = 0; go < 9; go++) { // (it may be walking, or stand in its stall with a wall beside it)
        stand_beside(horse, left, go && go < 6 ? 2 : 25, go < 6 ? 0.f : (f32)(go - 5) * 0.5f * (f32)M_PI);
        ig_press(OSK_BTN_CROSS, 1);
        if (ig_until(150, [&] { return M().active && M().horse_ref == horse && M().phase == OSK_MOUNT_RIDES; })) return true;
    }
    return false;
}
static bool get_off() {
    ig_press(OSK_BTN_CROSS, 1);
    return ig_until(150, [] { return !M().active; });
}
// Whom the road sends (duelling mages, a traveller with something to say) is not part of this: away with them
static void nobody_else(u32 horse) {
    int gone = 0;
    for (const OskActorState &o : ig_actors())
        if (o.ref_id >> 24 == 0xFFu && o.ref_id != horse && !o.dead) { char t[48]; std::snprintf(t, sizeof t, "%08x.disable", (unsigned)o.ref_id), ig_console(t), gone++; }
    if (gone) ig_idle(5);
    ig_until(600, [] { return !osk_dialogue_active(); });
}
static OskInput stick(f32 y, u32 buttons = 0, f32 x = 0.f) {
    OskInput i{};
    i.lx = x, i.ly = y, i.buttons = i.pressed = buttons;
    return i;
}
// the pace over the ground, units a second, during `frames` with that stick after `first` of them
static f32 pace(OskInput in, int first, int frames) {
    for (int i = 0; i < first; i++) ig_step(in);
    f32 way = 0.f;
    IgV3 a = ig_player();
    for (int i = 0; i < frames; i++) {
        ig_step(in);
        const IgV3 b = ig_player();
        way += std::hypot(b.x - a.x, b.y - a.y);
        a = b;
    }
    return way / ((f32)frames * IG_DT);
}

static void look_along(f32 yaw) {
    ig_aim({M().pos[0] + 2000.f * std::sin(yaw), M().pos[1] + 2000.f * std::cos(yaw), M().pos[2] + 145.f}, 80);
}
static void gaits(u32 horse) {
    const f32 h = M().heading, home[2] = {M().pos[0], M().pos[1]};
    const f32 hp = osk_app_combat_info()->av[OSK_AV_STAMINA], st = M().stamina;
    f32 walk = 0.f, run = 0.f, fast = 0.f;
    int gait = 0;
    for (int k = 0; k < 8; k++) { // the first way with nothing in it: beside a stall or a rock it runs against that (where it stood is the day's luck)
        look_along(h + (f32)k * 0.785f);
        ig_idle(60);
        walk = pace(stick(0.45f), 45, 30);
        ig_idle(45);
        run = pace(stick(1.f), 45, 30), gait = M().gait;
        fast = pace(stick(1.f, OSK_BTN_CIRCLE), 24, 12);
        for (int i = 0; i < 2; i++) fast = std::fmax(fast, pace(stick(1.f, OSK_BTN_CIRCLE), 0, 12));
        if (walk > 115.f && run > 420.f && fast > 540.f) break;
    }
    IG_CHECK(gait >= OSK_HORSE_GAIT_GALLOP, "it gallops (gait %d)", gait);
    IG_CHECK(run > 420.f && run < 460.f, "a gallop is 450 a second (seen: %.0f)", (double)run);
    IG_CHECK(walk > 115.f && walk < 135.f, "with the stick half pushed it walks, 125 a second (seen: %.0f)", (double)walk);
    IG_CHECK(fast > 540.f && fast < 620.f, "a sprint is 600 a second (seen: %.0f)", (double)fast);
    IG_CHECK(M().stamina < st - 5.f, "it costs the horse's stamina: %.0f of %.0f", (double)M().stamina, (double)st);
    IG_CHECK(osk_app_combat_info()->av[OSK_AV_STAMINA] > hp - 0.5f, "and not the rider's");
    ig_until(120, [] { return M().speed < 1.f && std::hypot(M().vel[0], M().vel[1]) < 5.f; });
    // to the right of where he looks: it turns there
    const f32 h0 = M().heading;
    for (int i = 0; i < 30; i++) ig_step(stick(0.f, 0, 1.f));
    f32 turned = M().heading - h0;
    while (turned < -(f32)M_PI) turned += 2.f * (f32)M_PI;
    IG_CHECK(turned > 1.2f && turned < 2.6f, "it turns to the right: %.0f degrees in a second", (double)(turned * 57.2958f));
    ig_idle(60);
    OskActorState s;
    IG_CHECK(state(horse, &s) && std::hypot(s.pos[0] - ig_player().x, s.pos[1] - ig_player().y) < 30.f, "horse and rider are in one place");
    // standing it rears, on the run it jumps
    ig_press(OSK_BTN_TRIANGLE, 2);
    IG_CHECK(M().rearing, "standing, it rears");
    ig_until(150, [] { return !M().rearing; });
    look_along(std::atan2(home[0] - M().pos[0], home[1] - M().pos[1])); // back to the level ground he started from: the rest is played there
    for (int i = 0; i < 40; i++) ig_step(stick(1.f));
    f32 top = -1e9f, low = 0.f;
    OskInput up = stick(1.f, OSK_BTN_TRIANGLE);
    up.pressed = OSK_BTN_TRIANGLE;
    ig_step(up);
    ig_until(45, [&] {
        if (M().grounded) low = M().pos[2];
        else top = std::fmax(top, M().pos[2] - low);
        return false;
    }, stick(1.f));
    ig_until(60, [] { return M().grounded != 0; }, stick(1.f)); // (down a hillside it flies further)
    for (int i = 0; i < 300 && std::hypot(home[0] - M().pos[0], home[1] - M().pos[1]) > 300.f; i++) {
        if (i % 30 == 0) look_along(std::atan2(home[0] - M().pos[0], home[1] - M().pos[1]));
        ig_step(stick(1.f));
    }
    IG_CHECK(top > 25.f && M().grounded, "on the run it jumps, %.0f high, and lands", (double)top);
    ig_idle(60);
}

static void fight(u32 horse) {
    ig_console("player.additem 00012EB7 1");
    ig_arm(IG_SWORD, 0x00012EB7u);
    ig_idle(45);
    IG_CHECK(osk_app_combat_info()->weapon_drawn, "he draws his sword in the saddle");
    const f32 *c = ig_frame()->view.cam_pos;
    IG_CHECK(ig_dist(ig_player(), {c[0], c[1], c[2]}) < 400.f && c[2] > M().pos[2] + 200.f, "and the view comes nearer and higher: %.0f away, %.0f up", (double)ig_dist(ig_player(), {c[0], c[1], c[2]}), (double)(c[2] - M().pos[2]));
    nobody_else(horse);
    const f32 hp = ig_health(horse);
    for (int i = 0; i < 4; i++) ig_press(OSK_BTN_R, 45);
    IG_CHECK(ig_health(horse) >= hp - 0.01f, "his blows do not touch his horse: %.0f of %.0f", (double)ig_health(horse), (double)hp);
    ig_console("player.setav health 5000");
    ig_console("player.restoreav health 5000");
    const u32 wolf = put(0x0010FE05u, 260.f, 200.f, 3.14f);
    OskCombatant *w = osk_combatant_get(wolf);
    IG_CHECK(w != nullptr, "a wolf %08X", (unsigned)wolf);
    if (!w) return;
    w->av.cur[OSK_AV_HEALTH] = w->av.base[OSK_AV_HEALTH] = 400.f;
    const f32 me = osk_app_combat_info()->av[OSK_AV_HEALTH], whole = ig_health(wolf), of_horse = ig_health(horse);
    f32 least = me;
    bool struck = false;
    ig_until(30 * 40, [&] {
        OskActorState s;
        least = std::fmin(least, osk_app_combat_info()->av[OSK_AV_HEALTH]);
        struck |= ig_health(wolf) < whole - 1.f;
        if (struck && (least < me - 0.5f || ig_health(horse) < of_horse - 0.5f)) return true;
        static int n;
        if (n % 300 == 0 && state(wolf, &s)) ig_note("wolf %.0f away, %.0f degrees from where the horse looks, combat %d", (double)std::hypot(s.pos[0] - M().pos[0], s.pos[1] - M().pos[1]), (double)(57.2958f * std::remainder(std::atan2(s.pos[0] - M().pos[0], s.pos[1] - M().pos[1]) - M().heading, 2.f * (f32)M_PI)), (int)s.combat);
        if (state(wolf, &s)) ig_step_at({s.pos[0], s.pos[1], s.pos[2] + 40.f}, stick(0.f, ++n % 40 == 0 ? OSK_BTN_R : 0));
        return false;
    });
    IG_CHECK(struck, "his sword reaches the wolf from the saddle: %.0f of %.0f", (double)ig_health(wolf), (double)whole);
    IG_CHECK(least < me - 0.5f || ig_health(horse) < of_horse - 0.5f, "the wolf bites one of them: the rider %.0f, the horse %.0f", (double)(me - least), (double)(of_horse - ig_health(horse)));
    IG_CHECK(M().active, "he is still in the saddle");
    // off the horse in the middle of it: the horse fights too
    IG_CHECK(get_off(), "off in the fight");
    ig_console("tgm");
    const auto alone = [&] { // (robbers who come by join in, and too many are a reason for the horse to run: not today)
        for (const OskActorState &o : ig_actors())
            if (o.ref_id != horse && o.ref_id != wolf && !o.dead) { char t[48]; std::snprintf(t, sizeof t, "%08x.disable", (unsigned)o.ref_id), ig_console(t); }
    };
    alone();
    const bool joins = ig_until(30 * 15, [&] {
        const OskCombatant *hc = osk_combatant_get(horse);
        if (w->foe && w->foe != 0x14u && w->foe != horse) { // travellers who came by and drew it away: not today
            const u32 by = w->foe;
            osk_actors_command(by, OSK_ACTOR_CMD_DIE);
            if (OskCombatant *k = osk_combatant_get(by)) k->flags |= OSK_CBT_F_DEAD, k->av.cur[OSK_AV_HEALTH] = 0.f;
        }
        return hc && hc->foe == wolf;
    });
    const OskCombatant *hc = osk_combatant_get(horse);
    IG_CHECK(joins, "the horse goes for the wolf (there %d, its foe %08X)", hc != nullptr, hc ? (unsigned)hc->foe : 0u);
    const f32 w0 = ig_health(wolf);
    alone();
    if (OskCombatant *steady = osk_combatant_get(horse)) steady->nerve = 1.f; // (how brave it feels is drawn: the bravest here, the most timid below)
    IG_CHECK(ig_until(30 * 20, [&] { return ig_health(wolf) < w0 - 0.5f; }), "and kicks it: %.0f of %.0f", (double)ig_health(wolf), (double)w0);
    // three of them and a wound are too many for it: it runs (whole, it stands its ground: the game weighs both sides)
    if (OskCombatant *hurt = osk_combatant_get(horse)) hurt->av.cur[0] = 0.15f * of_horse, hurt->nerve = -0.25f;
    const u32 more[2] = {put(0x0010FE05u, 300.f, 200.f, 3.14f), put(0x0010FE05u, 300.f, -200.f, 3.14f)};
    for (const OskActorState &o : ig_actors()) // (robbers who came by joined in, and killed it before it was away)
        if (o.ref_id != horse && o.ref_id != wolf && o.ref_id != more[0] && o.ref_id != more[1] && !o.dead) { char t[48]; std::snprintf(t, sizeof t, "%08x.disable", (unsigned)o.ref_id), ig_console(t); }
    OskActorState hs{};
    state(horse, &hs);
    const f32 from[2] = {hs.pos[0], hs.pos[1]};
    f32 ran = 0.f;
    ig_until(30 * 25, [&] {
        if (OskCombatant *hurt = osk_combatant_get(horse)) hurt->av.cur[0] = 0.15f * of_horse; // (as badly hurt, but not bitten to death)
        if (state(horse, &hs)) ran = std::fmax(ran, std::hypot(hs.pos[0] - from[0], hs.pos[1] - from[1]));
        return ran > 900.f;
    });
    IG_CHECK(ran > 900.f, "from three it runs: %.0f", (double)ran);
    ig_console("tgm");
    for (u32 m : more) {
        osk_actors_command(m, OSK_ACTOR_CMD_DIE);
        if (OskCombatant *k = osk_combatant_get(m)) k->flags |= OSK_CBT_F_DEAD, k->av.cur[OSK_AV_HEALTH] = 0.f;
    }
    osk_actors_command(wolf, OSK_ACTOR_CMD_DIE);
    w->flags |= OSK_CBT_F_DEAD, w->av.cur[OSK_AV_HEALTH] = 0.f;
    ig_lower();
    ig_idle(150);
    IG_CHECK(get_on(horse), "on it again after the fight");
}

static void water() {
    ig_stand({-13250.f, -55950.f, 760.f}, 3.49f);
    ig_until(300, ig_arrived);
    ig_idle(60);
    const u32 horse = put(0x00068D03u, 260.f, 0.f, 0.f);
    IG_CHECK(get_on(horse), "on a horse at the lake");
    look_along(3.49f); // (into it, from whatever side he got up)
    const bool swims = ig_until(30 * 12, [] { return M().swimming != 0; }, stick(1.f));
    IG_CHECK(swims, "it swims");
    const f32 v = pace(stick(1.f), 45, 30);
    IG_CHECK(v > 180.f && v < 230.f, "210 a second (seen: %.0f)", (double)v);
    IG_CHECK(osk_app_test_swim(nullptr) == 0u || M().active, "with him on its back");
    IG_CHECK(get_off(), "he gets off in the water");
    ig_idle(60);
    f32 depth = 0.f;
    IG_CHECK((osk_app_test_swim(&depth) & 1u) && std::fabs(depth - 89.6f) < 6.f, "and swims himself, %.0f deep", (double)depth);
}

// where the horse is by the quest state: in a loaded cell or far away
static bool where(u32 horse, IgV3 *p, u32 *world) {
    f32 at[3] = {0, 0, 0};
    u32 cell = 0;
    if (!osk_quest_ref_position(ig_qs(), horse, at, world, &cell)) return false;
    *p = {at[0], at[1], at[2]};
    return !cell;
}
static bool goes(IgV3 to, f32 heading = 0.f) { // the map's fast travel
    const f32 p[3] = {to.x, to.y, to.z};
    const u32 came = ig_frame()->transitions_done;
    if (osk_app_fast_travel(IG_TAMRIEL, p, heading) != OSK_OK) return false;
    const bool there = ig_settle(came);
    ig_idle(45);
    return there;
}

// the stablemaster sells his horse: 1000 gold
static bool buy(u32 hostler) {
    if (!ig_talk_to(hostler)) {
        OskActorState a{};
        const bool in = state(hostler, &a);
        ig_note("no talk: %s %.0f %.0f %.0f, the player at %.0f %.0f %.0f, prompt \"%s\", sees %d", in ? "at" : "gone, last at", a.pos[0], a.pos[1], a.pos[2], ig_player().x, ig_player().y, ig_player().z,
                ig_prompt().c_str(), ig_ray_clear({ig_player().x, ig_player().y, ig_player().z + 110.f}, {a.pos[0], a.pos[1], a.pos[2] + 90.f}));
        return false;
    }
    bool ok = ig_talk_choices();
    std::string have;
    for (u32 i = 0; ok && i < osk_dialogue_view()->nchoices; i++) have += std::string(" | ") + osk_dialogue_view()->choices[i];
    ok = ok && ig_talk_pick("buy a horse") && ig_talk_pick("1000 gold");
    if (!ok) ig_note("the choices: %s", have.c_str());
    ig_until(900, [] { return osk_dialogue_active() && !osk_dialogue_view()->speaking; });
    ig_menus_close();
    ig_until(120, [] { return !osk_dialogue_active(); }, stick(0.f, OSK_BTN_CIRCLE));
    ig_idle(60);
    return ok;
}

static const u32 SKULVARS = 0x00068D74u;
static const IgV3 WHITERUN_STABLES = {18691.f, -11400.f, -4580.f}, RIVERWOOD = {19616.f, -46000.f, 700.f};

// Each stable's horse has a coat of its own: the 'NPCA' rows name five horse models, all there
static void coats() {
    OskPak *pak = nullptr;
    const OskPakEntry *e = osk_assets_find(osk_synth_key(OSK_ASSET_RECORDS, OSK_REC_KIND_TABLE, OSK_FOURCC('N', 'P', 'C', 'A'), 0), &pak);
    std::vector<u8> t(e ? e->size : 0);
    if (!e || osk_pak_read_sync(pak, e, 0, t.data(), e->size) != (s64)e->size) { IG_CHECK(false, "the table of what people and animals look like"); return; }
    std::set<u64> coat;
    u32 there = 0;
    for (u32 npc : {0x00068CFAu, 0x00068D04u, 0x00068D03u, 0x00068D02u, 0x00023AB2u}) { // (Whiterun, Solitude, Riften, Markarth, Windhelm: who they are made from)
        const OskRecNpcLook *L = (const OskRecNpcLook *)osk_rec_find(t.data(), npc);
        if (!L || !L->meshes.count) continue;
        const u32 *m = osk_rec_list(t.data(), L->meshes, 4);
        for (u32 i = 0; i < L->meshes.count; i++) {
            const u64 key = (u64)m[i * 4] | (u64)m[i * 4 + 1] << 32;
            const bool skin = m[i * 4 + 2] & 1u; // (the animal; its saddle has another slot)
            if (skin && coat.insert(key).second) there += osk_assets_find(key, nullptr) != nullptr;
        }
    }
    IG_CHECK(coat.size() == 5 && there == 5, "the five stables' horses are of five colours (%u, %u of them there)", (unsigned)coat.size(), (unsigned)there);
}
static void stables() {
    const u32 SKULVAR = 0x0001A69Cu;
    if (!ig_travel(IG_TAMRIEL, 0, WHITERUN_STABLES, 0.f)) { IG_CHECK(false, "at Whiterun's stables"); return; }
    ig_until(600, ig_arrived);
    ig_console("player.additem f 1500");
    ig_idle(120);
    OskActorState s{};
    IgV3 p{};
    u32 owner = 0, w = 0;
    IG_CHECK(state(SKULVARS, &s), "the horse for sale stands there");
    IG_CHECK(buy(SKULVAR), "Skulvar sells it");
    osk_quest_owner(ig_qs(), SKULVARS, &owner);
    IG_CHECK(osk_inv_count(osk_inv_player(), 0xF) == 500, "it costs 1000 gold (%u left of 1500)", (unsigned)osk_inv_count(osk_inv_player(), 0xF));
    IG_CHECK(owner == 0xDB1u && osk_quest_in_faction(ig_qs(), SKULVARS, 0x00068D78u), "it is the player's (owner %08X)", (unsigned)owner);
    IG_CHECK(!std::strcmp(osk_quest_ref_name(ig_qs(), SKULVARS), "Prisoner's Horse"), "and is called so (\"%s\")", osk_quest_ref_name(ig_qs(), SKULVARS));
    const OskCrimeSave c0 = ig_crime();
    IG_CHECK(get_on(SKULVARS), "on the new horse");
    const OskCrimeSave c1 = ig_crime();
    IG_CHECK(!std::memcmp(&c0, &c1, sizeof c0), "that is no crime");
    IG_CHECK(osk_quest_last_horse(ig_qs()) == SKULVARS, "it is the one that comes along");

    IG_CHECK(goes(RIVERWOOD), "to Riverwood on horseback");
    IG_CHECK(M().active && M().horse_ref == SKULVARS && ig_dist(ig_player(), RIVERWOOD) < 400.f, "there in the saddle (%.0f from the spot)", (double)ig_dist(ig_player(), RIVERWOOD));
    IG_CHECK(get_off(), "off it");
    for (int i = 0; i < 150; i++) ig_step(stick(1.f));
    where(SKULVARS, &p, &w);
    ig_note("walked off: horse %.0f away", (double)ig_dist(p, ig_player()));

    const IgV3 back = {18691.f, -14000.f, -4580.f};
    IG_CHECK(goes(back), "back to Whiterun on foot");
    f32 mk[3];
    u32 mw = 0, mc = 0;
    osk_quest_ref_position(ig_qs(), 0x0002C915u, mk, &mw, &mc);
    where(SKULVARS, &p, &w);
    IG_CHECK(!M().active && w == IG_TAMRIEL && ig_dist(p, {mk[0], mk[1], mk[2]}) < 500.f, "the horse waits at the stables' marker (%.0f from it, %.0f from the player)",
             (double)ig_dist(p, {mk[0], mk[1], mk[2]}), (double)ig_dist(p, ig_player()));

    const IgV3 wild = {4000.f, -20000.f, -5000.f};
    IG_CHECK(goes(wild), "out on the plain on foot, where no horses wait");
    where(SKULVARS, &p, &w);
    IG_CHECK(w == IG_TAMRIEL && ig_dist(p, ig_player()) < 300.f, "it stands beside the player (%.0f)", (double)ig_dist(p, ig_player()));
    IG_CHECK(state(SKULVARS, &s), "and can be seen");

    // somebody else's: a crime, and it never becomes the one that comes along
    if (ig_travel(IG_TAMRIEL, 0, {136416.f, 25300.f, -12776.f}, 0.f)) {
        ig_until(600, ig_arrived);
        ig_idle(90);
        osk_app_set_time(12.f);
        OskActorState ws{};
        state(0x0009848Cu, &ws);
        stand_beside(0x0009848Cu, true);
        const IgV3 me = ig_player();
        int looks = 0;
        for (int i = 0; i < 12 && looks < 3; i++) { // (Arivanya of the stables looks on, from where the view is clear: who is of another hold tells that one)
            const f32 h = (f32)i * 0.5236f, by[3] = {me.x + std::sin(h) * 260.f, me.y + std::cos(h) * 260.f, me.z + 10.f};
            if (!ig_ray_clear({by[0], by[1], by[2] + 100.f}, {me.x, me.y, me.z + 90.f})) continue;
            const u32 man = osk_quest_spawn(ig_qs(), 0x00014127u, by, h + (f32)M_PI, 0);
            looks += ig_until(600, [&] { OskActorState m; return state(man, &m) && osk_combatant_get(man); });
        }
        ig_idle(10);
        ig_note("%d look on", looks);
        const OskCrimeSave a = ig_crime();
        IG_CHECK(get_on(0x0009848Cu), "on Windhelm's horse, which is for sale");
        const OskCrimeSave b = ig_crime();
        IG_CHECK(b.holds[OSK_HOLD_EASTMARCH].bounty == a.holds[OSK_HOLD_EASTMARCH].bounty + 100u, "seen, it costs 100 gold in Eastmarch (%u)", (unsigned)b.holds[OSK_HOLD_EASTMARCH].bounty);
        IG_CHECK(osk_quest_last_horse(ig_qs()) == SKULVARS, "the player's own is still the one that comes along");
        nobody_else(0x0009848Cu);
        IG_CHECK(goes({136000.f, 20000.f, -12700.f}), "away on it");
        IG_CHECK(M().active && M().horse_ref == 0x0009848Cu, "in its saddle");
        where(SKULVARS, &p, &w);
        ig_note("own horse %.0f away", (double)ig_dist(p, ig_player()));
        ig_until(60, [] { return !M().active; }, stick(0.f));
        get_off();
    } else IG_CHECK(false, "at Windhelm's stables");
    ig_note("%s", ig_notices().c_str());
}

// the others have a horse for sale too, and somebody to sell it
static void other_stables() {
    static const struct { const char *name; u32 horse, hostler; IgV3 at; } kAt[3] = {
        {"Solitude", 0x000CE66Fu, 0x000198D5u, {-74202.f, 96600.f, -11480.f}},
        {"Riften", 0x000984ABu, 0x00019DFEu, {172885.f, -91800.f, 11180.f}},
        {"Markarth", 0x0003F351u, 0x000198F0u, {-171280.f, 6950.f, -3890.f}},
    };
    for (const auto &k : kAt) {
        if (!ig_travel(IG_TAMRIEL, 0, k.at, 0.f)) { IG_CHECK(false, "at %s's stables", k.name); continue; }
        ig_until(600, ig_arrived);
        ig_console("player.additem f 1000");
        ig_idle(120);
        OskActorState h{}, m{};
        const u32 gold = (u32)osk_inv_count(osk_inv_player(), 0xF);
        IG_CHECK(state(k.horse, &h), "%s: the horse for sale stands there", k.name);
        bool sold = false, met = false;
        for (int go = 0; go < 5 && !sold; go++) { // (Hofgrir goes from his house to the stalls and back: after him)
            f32 at[3] = {0, 0, 0};
            u32 w = 0, cell = 0;
            osk_quest_ref_position(ig_qs(), k.hostler, at, &w, &cell);
            if (!ig_until(300, [&] { return state(k.hostler, &m); })) ig_travel(cell ? 0 : w, cell, {at[0] + 60.f, at[1], at[2]}, 0.f), ig_until(600, ig_arrived);
            if (go > 2) { // (still on his way in or out: called over)
                char line[32];
                std::snprintf(line, sizeof line, "prid %x", (unsigned)k.hostler);
                ig_travel(IG_TAMRIEL, 0, k.at, 0.f), ig_until(600, ig_arrived), ig_idle(30);
                ig_console(line), ig_console("moveto 14"), ig_idle(20);
            }
            if (ig_until(300, [&] { return state(k.hostler, &m); })) met = true, sold = buy(k.hostler);
        }
        IG_CHECK(met, "%s: the stablemaster is about", k.name);
        u32 owner = 0;
        osk_quest_owner(ig_qs(), k.horse, &owner);
        IG_CHECK(sold && owner == 0xDB1u && (u32)osk_inv_count(osk_inv_player(), 0xF) + 1000u == gold, "%s: it is sold (owner %08X, gold %u of %u)", k.name, (unsigned)owner,
                 (unsigned)osk_inv_count(osk_inv_player(), 0xF), (unsigned)gold);
    }
}

// Shadowmere comes up out of the pool at the sanctuary (DB07) and is nobody's: free to ride, and then the player's
static void shadowmere() {
    const u32 SHADOWMERE = 0x0009CCD8u;
    if (!ig_travel(IG_TAMRIEL, 0, {-41500.f, -83200.f, -3900.f}, 0.f)) { IG_CHECK(false, "at the sanctuary's pool"); return; }
    ig_until(600, ig_arrived);
    ig_idle(60);
    OskActorState s{};
    IG_CHECK(!state(SHADOWMERE, &s), "no horse at the pool before the quest");
    ig_console("prid f456f"), ig_console("enable"); // (Astrid's line, TIF__00064167)
    ig_idle(60);
    osk_quest_activate(ig_qs(), 0x000F4570u, 0x14u);
    IG_CHECK(ig_until(900, [&] { return state(SHADOWMERE, &s); }), "Shadowmere comes out of it");
    ig_idle(600);
    ig_note("at %.0f %.0f %.0f, name \"%s\"", s.pos[0], s.pos[1], s.pos[2], osk_quest_ref_name(ig_qs(), SHADOWMERE));
    const OskCrimeSave a = ig_crime();
    IG_CHECK(get_on(SHADOWMERE), "on Shadowmere");
    const OskCrimeSave b = ig_crime();
    IG_CHECK(!std::memcmp(&a, &b, sizeof a) && osk_quest_last_horse(ig_qs()) == SHADOWMERE, "no crime, and it comes along from now on");
    IG_CHECK(M().max_stamina > 100.f, "with a stamina of its own (%.0f)", (double)M().max_stamina);
}

static bool door(u32 ref) {
    const u32 came = ig_frame()->transitions_done;
    if (!ig_approach(ref)) return false;
    ig_press(OSK_BTN_CROSS, 1);
    return ig_settle(came);
}
// left before a house, sold and dead ones, saves
static void apart() {
    const u32 WINDHELMS = 0x0009848Cu, STABLES = 0x00068D73u, WHITERUN_HORSE = 0x19u;
    if (!ig_travel(IG_TAMRIEL, 0, WHITERUN_STABLES, 0.f)) { IG_CHECK(false, "at Whiterun's stables"); return; }
    ig_until(600, ig_arrived);
    ig_console("player.additem f 3000");
    ig_idle(120);
    IgV3 p{}, q{}, home{};
    u32 w = 0;
    where(SKULVARS, &home, &w);
    IG_CHECK(buy(0x0001A69Cu) && get_on(SKULVARS), "a horse from Skulvar, and up");
    IG_CHECK(goes(RIVERWOOD), "to Riverwood");

    // a save in the saddle of one's own horse, loaded from elsewhere
    const std::vector<u8> rides = ig_save();
    const IgV3 at = ig_player();

    IG_CHECK(get_off(), "off before the inn");
    where(SKULVARS, &p, &w);
    IG_CHECK(door(0x13424u), "into the inn");
    IG_CHECK(ig_frame()->interior && !state(SKULVARS, nullptr), "the horse does not come in");
    ig_idle(300);
    IG_CHECK(door(0x13419u), "out again");
    ig_idle(60);
    where(SKULVARS, &q, &w);
    IG_CHECK(w == IG_TAMRIEL && ig_dist(p, q) < 600.f, "it is outside where it was left (%.0f from there)", (double)ig_dist(p, q));
    const std::vector<u8> stands = ig_save();

    IG_CHECK(goes({136416.f, 25300.f, -12740.f}), "to Windhelm");
    u32 owner = 0;
    auto load = [&](const std::vector<u8> &sav) {
        const u32 done = ig_frame()->transitions_done;
        return osk_app_load_state(sav.data(), (u32)sav.size()) == OSK_OK && ig_settle(done);
    };
    IG_CHECK(load(rides) && ig_until(600, [] { return M().active; }), "the save made in the saddle");
    osk_quest_owner(ig_qs(), SKULVARS, &owner);
    IG_CHECK(M().horse_ref == SKULVARS && owner == 0xDB1u && osk_quest_last_horse(ig_qs()) == SKULVARS && ig_dist(at, ig_player()) < 100.f, "in the saddle of the same horse, bought, %.0f from the spot", (double)ig_dist(at, ig_player()));
    IG_CHECK(load(stands), "the save with the horse standing by");
    ig_idle(60);
    where(SKULVARS, &p, &w);
    IG_CHECK(!M().active && osk_quest_last_horse(ig_qs()) == SKULVARS && w == IG_TAMRIEL && ig_dist(p, q) < 300.f, "it stands where it stood (%.0f off)", (double)ig_dist(p, q));

    // a second one: the first goes home
    IG_CHECK(goes({136416.f, 25300.f, -12740.f}), "to Windhelm");
    IG_CHECK(buy(0x0001B145u) && get_on(WINDHELMS), "Ulundil's horse, and up");
    IG_CHECK(osk_quest_last_horse(ig_qs()) == WINDHELMS, "now this one comes along");
    IG_CHECK(goes(RIVERWOOD) && M().active, "to Riverwood on it");
    where(SKULVARS, &q, &w);
    ig_note("Skulvar's is %.0f from its stable", (double)ig_dist(q, home));
    ig_idle(200);
    where(SKULVARS, &p, &w);
    IG_CHECK(ig_dist(p, home) + 300.f < ig_dist(q, home) || ig_dist(p, home) < 1500.f, "the other one goes home to its stable (%.0f, was %.0f)", (double)ig_dist(p, home), (double)ig_dist(q, home));

    // dead: another one for sale
    IG_CHECK(get_off(), "off");
    IG_CHECK(goes(WHITERUN_STABLES), "to Whiterun");
    ig_idle(60);
    ig_console("prid 68d74"), ig_console("kill"), ig_idle(120);
    IG_CHECK(osk_quest_ref_dead(ig_qs(), SKULVARS), "Skulvar's horse is dead");
    IG_CHECK(goes(RIVERWOOD), "away");
    ig_idle(300);
    const u32 next = osk_quest_alias_ref(ig_qs(), STABLES, WHITERUN_HORSE);
    IG_CHECK(next && next != SKULVARS, "another horse %08X", (unsigned)next);
    osk_app_set_time(12.f); // (Skulvar is not in bed)
    IG_CHECK(goes(WHITERUN_STABLES), "back at Whiterun's stables");
    ig_idle(120);
    osk_quest_owner(ig_qs(), next, &owner);
    where(next, &p, &w);
    IG_CHECK(state(next, nullptr) && ig_dist(p, home) < 800.f, "it stands in the stables (%.0f from where the first stood)", (double)ig_dist(p, home));
    IG_CHECK(owner == 0x00068D78u - 0u || owner != 0xDB1u, "for sale, not the player's (owner %08X)", (unsigned)owner);
    IG_CHECK(buy(0x0001A69Cu), "and Skulvar sells it");
    osk_quest_owner(ig_qs(), next, &owner);
    IG_CHECK(owner == 0xDB1u && get_on(next), "the player's (%08X), and up", (unsigned)owner);
    ig_note("%s", ig_notices().c_str());
}

// Frost: somebody's until the papers or a word with Louis make him the player's (MS03)
static void frost() {
    const u32 FROST = 0x00097E1Fu;
    ig_console("prid 97e1f"), ig_console("enable");
    ig_idle(30);
    IgV3 p{};
    u32 w = 0, owner = 0;
    where(FROST, &p, &w);
    if (!ig_travel(w, 0, {p.x + 300.f, p.y, p.z + 40.f}, 0.f)) { IG_CHECK(false, "at Frost's place"); return; }
    ig_until(600, ig_arrived);
    OskActorState s{};
    IG_CHECK(ig_until(600, [&] { return state(FROST, &s); }), "Frost is there");
    osk_quest_owner(ig_qs(), FROST, &owner);
    ig_note("\"%s\", owner %08X", osk_quest_ref_name(ig_qs(), FROST), (unsigned)owner);
    IG_CHECK(get_on(FROST) && osk_quest_last_horse(ig_qs()) != FROST, "on Frost, who is not the player's");
    IG_CHECK(get_off(), "and off");
    ig_console("setstage 1da3c 225"); // (Letrush lets the player keep him and the papers)
    ig_idle(60);
    osk_quest_owner(ig_qs(), FROST, &owner);
    IG_CHECK(owner == 7u && get_on(FROST) && osk_quest_last_horse(ig_qs()) == FROST, "MS03 gives him to the player (owner %08X)", (unsigned)owner);
    get_off();
}

static bool south_of_whiterun(const std::string &data) {
    if (!ig_boot(data, IG_TAMRIEL, PLAIN, 0.f, 12.f)) { IG_CHECK(false, "the game starts south of Whiterun"); return false; }
    ig_read_boxes(true);
    ig_console("tcai"); // (the wolves of the plain stay out of it)
    return true;
}
void ig_stables(const std::string &data) {
    if (!south_of_whiterun(data)) return;
    coats();
    stables();
    shadowmere();
    frost();
}
void ig_own_horse(const std::string &data) {
    if (!south_of_whiterun(data)) return;
    apart();
    other_stables();
}
void ig_horses(const std::string &data) {
    if (!south_of_whiterun(data)) return;
    ig_console("killall");
    ig_idle(90);
    nobody_else(0);
    const u32 horse = put(0x00068D03u, 260.f, 0.f, 0.f);
    IG_CHECK(horse != 0, "a horse %08X", (unsigned)horse);
    stand_beside(horse, true);
    IG_CHECK(get_on(horse), "up from its left");
    IG_CHECK(M().stamina > 20.f, "it has the stamina of its record: %.0f", (double)M().stamina);
    f32 behind = 0.f; // (the farthest of a few ways to look: a rock may be in one)
    for (int k = -3; k <= 3; k++) {
        const f32 a = M().heading + 0.45f * (f32)k;
        ig_aim({M().pos[0] + 2000.f * std::sin(a), M().pos[1] + 2000.f * std::cos(a), M().pos[2] + 145.f}, 25);
        ig_idle(20);
        const f32 *c = ig_frame()->view.cam_pos;
        behind = std::fmax(behind, std::hypot(c[0] - M().pos[0], c[1] - M().pos[1]));
    }
    IG_CHECK(behind > 400.f && behind < 470.f, "seen from behind, %.0f away", (double)behind);
    nobody_else(horse);
    IG_CHECK(get_off(), "and off");
    OskActorState s{};
    state(horse, &s);
    const f32 away = std::hypot(ig_player().x - s.pos[0], ig_player().y - s.pos[1]);
    IG_CHECK(away > 40.f && away < 160.f, "he stands beside it: %.0f", (double)away);
    ig_idle(30);
    IG_CHECK(get_on(horse, false), "up from its right");
    gaits(horse);
    ig_console("tcai");
    fight(horse);
    ig_console("tcai");

    // a save in the saddle
    const std::vector<u8> sav = ig_save();
    const f32 st = M().stamina;
    const IgV3 at = ig_player();
    IG_CHECK(get_off(), "off again");
    IG_CHECK(!sav.empty() && osk_app_load_state(sav.data(), (u32)sav.size()) == OSK_OK, "the save made on it is loaded");
    const bool again = ig_until(900, [&] { return ig_arrived() && M().active && M().horse_ref == horse; });
    IG_CHECK(again, "he sits on the same horse");
    IG_CHECK(ig_dist(ig_player(), at) < 60.f && std::fabs(M().stamina - st) < 12.f, "where he was (%.0f), its stamina %.0f as it was (%.0f)", (double)ig_dist(ig_player(), at), (double)M().stamina, (double)st);

    // it dies under him
    ig_idle(30);
    osk_actors_command(horse, OSK_ACTOR_CMD_DIE);
    if (OskCombatant *k = osk_combatant_get(horse)) k->flags |= OSK_CBT_F_DEAD, k->av.cur[OSK_AV_HEALTH] = 0.f;
    IG_CHECK(ig_until(60, [] { return !M().active; }), "the horse dies: he is thrown off");
    ig_idle(60);
    IG_CHECK(osk_app_combat_info()->av[OSK_AV_HEALTH] > 0.f, "alive");
    stand_beside(horse, true);
    ig_press(OSK_BTN_CROSS, 90);
    IG_CHECK(!M().active, "nobody rides a dead horse");
    ig_menus_close();
    water();
    ig_budget("riding");
}
