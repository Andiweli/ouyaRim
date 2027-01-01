// Scenario 10: things a quest makes and puts somewhere (aliases "create at", ObjectReference.PlaceAtMe). No cell holds
// them, so they have to be drawn, found by the crosshair, taken with CROSS, and still be right after a save, a load and a
// walk out and back in. Andurs' Amulet of Arkay (FreeformWhiterunQuest04) is one the player has to take to go on.
#include "ingame_harness.h"

extern "C" {
#include "game/rec_lookup.h"
}

static const u32 ARKAY = 0x94E3C, CATACOMBS = 0x94BAB, AMULET = 0x94E3E, BREEZEHOME = 0x165A8;
static const u32 COLLEGE = 0x5D2E9, COUNTENANCE = 0x1380F;
static const IgV3 AMULET_AT = {-746.f, -3907.f, -413.f}, NOTES_AT = {79.f, 392.f, -384.f};

static bool where(u32 ref, IgV3 *at) {
    f32 p[3];
    u32 w = 0, c = 0;
    if (!osk_quest_ref_position(ig_qs(), ref, p, &w, &c)) return false;
    *at = {p[0], p[1], p[2]};
    return true;
}
static bool drawn(IgV3 at) { // a mesh hangs right below that marker, or in it: the thing (it lies on what is there)
    const OskDrawList &d = ig_frame()->draws;
    for (u32 i = 0; i < d.count; i++) {
        const f32 *m = d.items[i].world;
        if (m && std::hypot(m[3] - at.x, m[7] - at.y) < 0.5f && m[11] < at.z + 9.f && m[11] > at.z - 130.f) return true;
    }
    return false;
}
static IgV3 lies(IgV3 at) { // ... where
    const OskDrawList &d = ig_frame()->draws;
    for (u32 i = 0; i < d.count; i++) {
        const f32 *m = d.items[i].world;
        if (m && std::hypot(m[3] - at.x, m[7] - at.y) < 0.5f && m[11] < at.z + 9.f && m[11] > at.z - 130.f) return {m[3], m[7], m[11]};
    }
    return at;
}
static bool offered(u32 ref, IgV3 marker) { // from somewhere around it the crosshair is on it
    for (f32 d : {70.f, 110.f})
        for (int k = 0; k < 8; k++) {
            const IgV3 at = lies(marker);
            const f32 h = (f32)k * (f32)M_PI / 4.f;
            const IgV3 from = {at.x - std::sin(h) * d, at.y - std::cos(h) * d, at.z + 20.f};
            ig_stand(from, h);
            const IgV3 p = ig_player();
            if (std::fabs(p.z - at.z) > 150.f || std::hypot(p.x - from.x, p.y - from.y) > 60.f) continue;
            if (ig_aim({at.x, at.y, at.z + 3.f}, 25) == ref) return true;
        }
    return false;
}
static s32 has(u32 form) { return osk_inv_count(osk_inv_player(), form); }
static void reload(const std::vector<u8> &b) {
    const u32 done = ig_frame()->transitions_done;
    IG_CHECK(osk_app_load_state(b.data(), (u32)b.size()) == OSK_OK, "the save loads (%zu bytes)", b.size());
    ig_settle(done);
    ig_idle(60);
}

// The Horn of Jurgen Windcaller (MQ105) never lies about: on its stand in Ustengrav is a note, a thing of the cell that
// the player takes, and the horn, which the quest makes and keeps disabled, goes into the player's bag by script later.
static void horn() {
    static const u32 MQ105 = 0x242BA, MQ105USTENGRAV = 0x713DC, NOTE_REF = 0xC65AE, NOTE = 0x3031F, HORN = 0x3292F;
    osk_quest_start(ig_qs(), MQ105), osk_quest_set_stage(ig_qs(), MQ105, 160);
    ig_idle(60);
    IG_CHECK(ig_travel(0, 0x152AA, {10659.f, 3000.f, -944.f}, 0.f), "Ustengrav's depths load");
    osk_quest_set_stage(ig_qs(), MQ105, 190); // the tomb has been seen
    ig_idle(60);
    IG_CHECK(ig_approach(NOTE_REF), "the crosshair offers the note on the horn's stand (\"%s\")", ig_prompt().c_str());
    IG_CHECK(has(HORN) == 0, "no horn yet");
    ig_press(OSK_BTN_CROSS, 60);
    ig_menus_close();
    ig_idle(30);
    IG_CHECK(osk_quest_get_stage(ig_qs(), MQ105) == 200 && osk_quest_get_stage(ig_qs(), MQ105USTENGRAV) == 20, "read: the quest goes on (stages %d, %d; %d carried)",
             (int)osk_quest_get_stage(ig_qs(), MQ105), (int)osk_quest_get_stage(ig_qs(), MQ105USTENGRAV), (int)has(NOTE));
    osk_quest_set_stage(ig_qs(), MQ105, 220); // Delphine hands the horn over
    ig_idle(60);
    IG_CHECK(has(HORN) == 1, "the horn is in the bag (%d)", (int)has(HORN));
}

void ig_placed(const std::string &data) {
    IG_CHECK(ig_boot(data, IG_TAMRIEL, {19000.f, -8000.f, -3500.f}, 0.f, 12.f), "the game starts");
    ig_read_boxes(true);
    ig_console("tgm"); // (the catacombs have draugr, and the dead are offered nothing)
    horn();
    osk_quest_start(ig_qs(), ARKAY), osk_quest_set_stage(ig_qs(), ARKAY, 10);
    ig_idle(60);
    const u32 ref = osk_quest_alias_ref(ig_qs(), ARKAY, 8);
    IgV3 at = AMULET_AT;
    IG_CHECK(ref != 0 && where(ref, &at) && ig_dist(at, AMULET_AT) < 1.f, "the quest has made the amulet %08X, at its marker", ref);
    IG_CHECK(ig_travel(0, CATACOMBS, {AMULET_AT.x + 90.f, AMULET_AT.y, AMULET_AT.z + 20.f}, 0.f), "the catacombs load");
    ig_idle(90);
    where(ref, &at);
    const IgV3 lie = lies(at);
    ig_note("the amulet %08X is %sdrawn, %.1f below its marker", ref, drawn(at) ? "" : "not ", (double)(at.z - lie.z));
    const bool on = offered(ref, at);
    if (!osk_rec_plcm_ready()) { // everything stays as it was
        IG_CHECK(!on && !drawn(at), "data without the table of placed things: nothing new is drawn or offered");
        ig_note("the rest needs the effects stage again (STAGE_FORMAT effects 6)");
        return;
    }
    IG_CHECK(on, "the crosshair offers the amulet %08X (\"%s\")", ref, ig_prompt().c_str());
    if (!on) return;
    IG_CHECK(drawn(at), "it is drawn");

    // a save while it lies there: there after the load, once
    std::vector<u8> before = ig_save();
    reload(before);
    IG_CHECK(osk_quest_alias_ref(ig_qs(), ARKAY, 8) == ref && offered(ref, at), "after a load it is offered again (\"%s\")", ig_prompt().c_str());

    const s32 had = has(AMULET);
    ig_press(OSK_BTN_CROSS, 30);
    IG_CHECK(has(AMULET) == had + 1, "CROSS takes it (%d, had %d)", (int)has(AMULET), (int)had);
    IG_CHECK(osk_quest_get_stage(ig_qs(), ARKAY) == 20, "the quest notices (stage %d)", (int)osk_quest_get_stage(ig_qs(), ARKAY));
    IG_CHECK(!offered(ref, at) && !drawn(at), "it is gone from its place");
    std::vector<u8> after = ig_save();
    reload(after);
    IG_CHECK(has(AMULET) == had + 1 && !offered(ref, at) && !drawn(at), "after a load too (%d carried)", (int)has(AMULET));
    IG_CHECK(ig_travel(0, BREEZEHOME, {0.f, 0.f, 100.f}, 0.f) && ig_travel(0, CATACOMBS, {AMULET_AT.x + 90.f, AMULET_AT.y, AMULET_AT.z + 20.f}, 0.f), "out and back in");
    ig_idle(60);
    IG_CHECK(has(AMULET) == had + 1 && !offered(ref, at) && !drawn(at), "it stays gone (%d carried)", (int)has(AMULET));

    // left lying: still there after a walk out and back in; the older save brings it back
    reload(before);
    IG_CHECK(has(AMULET) == had && ig_travel(0, BREEZEHOME, {0.f, 0.f, 100.f}, 0.f), "the save from before it was taken, and out");
    IG_CHECK(ig_travel(0, CATACOMBS, {AMULET_AT.x + 90.f, AMULET_AT.y, AMULET_AT.z + 20.f}, 0.f) && offered(ref, at), "back in: it lies there (\"%s\")", ig_prompt().c_str());

    // a disabled one shows only once a script enables it
    osk_quest_start(ig_qs(), COLLEGE);
    ig_idle(60);
    const u32 notes = osk_quest_alias_ref(ig_qs(), COLLEGE, 2);
    IgV3 nat = NOTES_AT;
    IG_CHECK(notes && where(notes, &nat), "the college's notes are made (%08X)", notes);
    char line[64];
    std::snprintf(line, sizeof line, "prid %08X", notes);
    ig_console(line), ig_console("disable");
    IG_CHECK(ig_travel(0, COUNTENANCE, {nat.x + 90.f, nat.y, nat.z + 20.f}, 0.f), "the Hall of Countenance loads");
    ig_idle(60);
    IG_CHECK(!offered(notes, nat), "disabled, the notes are not to be found");
    ig_console(line), ig_console("enable");
    ig_idle(30);
    IG_CHECK(offered(notes, nat), "enabled, they are (\"%s\")", ig_prompt().c_str());

    // Hjerim's wardrobe (MS11): its door, then the false back behind it, both by hand
    if (ig_travel(0, 0x00016778u, {1936.f, -1800.f, -50.f}, 0.f)) {
        const u32 door = 0x000DF5A4u, back = 0x000DF5A3u;
        IG_CHECK(ig_approach(door), "the wardrobe's door is offered (\"%s\")", ig_prompt().c_str());
        ig_press(OSK_BTN_CROSS, 90);
        IG_CHECK(osk_quest_door_open(ig_qs(), door), "it opens");
        ig_stand({1936.f, -1790.f, -50.f}, 0.f);
        IG_CHECK(ig_aim({1936.f, -1696.f, 30.f}) == back, "the false back is offered (\"%s\")", ig_prompt().c_str());
        ig_press(OSK_BTN_CROSS, 120);
        IG_CHECK(osk_quest_door_open(ig_qs(), back), "it opens too");
        IG_CHECK(ig_walk_to({1936.f, -1560.f, 0.f}, 60.f, 240), "he walks through the wardrobe");
    } else IG_CHECK(false, "into Hjerim");
    // Dead Men's Respite: the secret door beside the entrance waits for its lever on the far side; no hand moves it
    if (ig_travel(0, 0x0001529Du, {-2160.f, 7400.f, -230.f}, 3.14159f)) {
        const u32 gate = 0x0005D416u;
        ig_stand({-2160.f, 7330.f, -230.f}, 3.14159f);
        IG_CHECK(ig_aim({-2160.f, 7248.f, -140.f}) != gate, "the secret door is not offered (\"%s\")", ig_prompt().c_str());
        ig_press(OSK_BTN_CROSS, 120);
        IG_CHECK(!osk_quest_door_open(ig_qs(), gate), "and stays shut");
        osk_quest_activate(ig_qs(), 0x00061CEAu, 0x14u);
        ig_idle(120);
        IG_CHECK(osk_quest_door_open(ig_qs(), gate), "its lever opens it");
        const u32 claw = 0x0005D40Au, next = 0x0005D412u;
        ig_stand({-2672.f, 8590.f, -210.f}, 3.14159f);
        IG_CHECK(!osk_quest_door_open(ig_qs(), next), "the gate behind the claw is shut");
        IG_CHECK(ig_approach(claw), "the ruby claw on its pedestal is offered (\"%s\")", ig_prompt().c_str());
        ig_press(OSK_BTN_CROSS, 180);
        IG_CHECK(osk_quest_door_open(ig_qs(), next), "taken, it opens the gate");
    } else IG_CHECK(false, "into Dead Men's Respite");

    // Fort Kastav's cells (CWMission04): a door people do not open while they search for him is still one for his hand
    if (ig_travel(0, 0x00015279u, {3265.f, -3400.f, -850.f}, 3.14159f)) {
        const u32 cell = 0x000BDF41u;
        ig_console("prid 000bdf41"), ig_console("unlock");
        IG_CHECK(ig_approach(cell), "the prisoner's cell is offered (\"%s\")", ig_prompt().c_str());
        ig_press(OSK_BTN_CROSS, 90);
        IG_CHECK(osk_quest_door_open(ig_qs(), cell), "it opens");
    } else IG_CHECK(false, "into Fort Kastav");

    // Frost (MS03): getting on him is activating him, and his quest hears of it
    {
        const u32 theft = 0x0001DA3Cu, frost = 0x00097E1Fu;
        osk_quest_start(ig_qs(), theft), osk_quest_set_stage(ig_qs(), theft, 30);
        ig_console("prid 00097e1f"), ig_console("enable");
        ig_idle(30);
        IgV3 at{};
        if (where(frost, &at) && ig_travel(0x0000003Cu, 0, {at.x + 110.f, at.y, at.z + 20.f}, 0.f)) {
            OskActorState as;
            for (int i = 0; i < 20 && !osk_actors_get_loaded(frost, &as); i++) ig_idle(30);
            IG_CHECK(ig_approach_actor(frost), "Frost is offered (loaded %d, off %d, \"%s\")", osk_actors_get_loaded(frost, &as), osk_quest_ref_disabled(ig_qs(), frost), ig_prompt().c_str());
            ig_press(OSK_BTN_CROSS, 90);
            IG_CHECK(osk_quest_get_stage(ig_qs(), theft) >= 50, "on Frost's back the theft is done (stage %d, \"%s\")", (int)osk_quest_get_stage(ig_qs(), theft), ig_prompt().c_str());
            ig_press(OSK_BTN_CROSS, 120); // down again
        } else IG_CHECK(false, "to Frost");
    }

    // the ramp behind Mercer's house (TG07): a shot through the beam that holds it brings it down, a man under it does not
    if (ig_travel(0x00016BB4u, 0, {176589.f, -95932.f, 11160.f}, 0.f)) {
        const u32 ramp = 0x0004EC0Bu;
        ig_console("prid 00075928"), ig_console("enable");
        ig_idle(60);
        const f32 a[3] = {176589.f, -95932.f, 11260.f}, b[3] = {176182.f, -95956.f, 11612.f}, c[3] = {176589.f, -95532.f, 11260.f};
        OskWorldPropState st{};
        IG_CHECK(!osk_quest_shot_passes(ig_qs(), a, c, 0), "a shot the other way hits nothing");
        ig_idle(30);
        IG_CHECK(!osk_world_prop_state(ramp, &st) || strcasecmp(st.anim, "Trigger01"), "the ramp stands (\"%s\")", st.anim);
        IG_CHECK(osk_quest_shot_passes(ig_qs(), a, b, 0) == 0x00075924u, "a shot at the beam sets it off");
        ig_idle(60);
        IG_CHECK(osk_world_prop_state(ramp, &st) && !strcasecmp(st.anim, "Trigger01"), "the ramp falls (\"%s\")", st.anim);
    } else IG_CHECK(false, "into Riften");

    // Somebody a quest gives something to do sets out from where his day has him, not from where the editor put him: Pavo Attius is
    // in Left Hand Mine while the Forsworn hold Kolskeggr, and walked out of his house beside it to his death
    {
        const u32 pavo = 0x000199B6u;
        const IgV3 mine = {-165341.f, 1548.f, -4560.f};
        ig_console("startquest FreeformKolskeggrA");
        IG_CHECK(ig_travel(IG_TAMRIEL, 0, {-170031.f, 5884.f, -4040.f}, 2.3f), "to Karthwasten's road");
        IG_CHECK(ig_until(900, [&] { return osk_quest_ai_current_package(ig_qs(), pavo) != 0; }), "his quest has something for Pavo Attius to do");
        IgV3 at{};
        IG_CHECK(where(pavo, &at) && ig_dist(at, mine) < 3000.f, "he is at Left Hand Mine (%.0f away, at %.0f %.0f %.0f)", (double)ig_dist(at, mine), (double)at.x, (double)at.y, (double)at.z);
        ig_idle(300);
        IG_CHECK(where(pavo, &at) && ig_dist(at, mine) < 3000.f, "and stays there (%.0f away)", (double)ig_dist(at, mine));
    }

    // Two who fight and are in different places by now have no fight any more: Esbern "fought" a man of the Ratway for the rest of the
    // game (a save made in the middle of it kept that), and every scene he was in held still, the peace council among them
    {
        const u32 esbern = 0x00019DFDu, ratway = 0x001069F6u;
        osk_quest_start_combat(ig_qs(), esbern, ratway);
        const f32 there[3] = {53898.f, -37514.f, 23688.f};
        osk_quest_put_ref(ig_qs(), esbern, there, 0.f, IG_TAMRIEL, 0);
        IG_CHECK(osk_quest_combat_target(ig_qs(), esbern) == ratway, "a fight");
        ig_until(60 * 20, [&] { return osk_quest_combat_target(ig_qs(), esbern) == 0; });
        IG_CHECK(osk_quest_combat_target(ig_qs(), esbern) == 0, "is over once they are far from each other");
    }

    ig_budget("placed things");
}
