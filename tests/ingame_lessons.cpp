// Scenario 39: the lessons of the craftsmen (Alvor and Adrianne at the forge, Orgnar, Zaria and Arcadia at the
// alchemy lab, Farengar at the enchanter), with the pad at the real benches: every step is taken, in more than one order.
#include "ingame_harness.h"
#include <algorithm>
extern "C" {
#include "ui/ui_swf_craft.h"
}

namespace {
constexpr u32 SMITHING = 0x105385, ALCHEMY = 0x10557C, ENCHANTING = 0x105A60;
constexpr u32 IRON = 0x5ACE4, DAGGER = 0x1397E, HIDE = 0x3AD90, LEATHER = 0xDB5D2, STRIPS = 0x800E4, HELMET = 0x13913;
struct Smith { const char *name; u32 base, world; IgV3 at; u32 forge, wheel, rack, table; };
constexpr Smith SMITHS[] = {
    {"Alvor", 0x13475, IG_TAMRIEL, {20620.f, -45230.f, -60.f}, 0xD6987, 0x1C785, 0x105390, 0x3550D},
    {"Adrianne", 0x13BB9, 0x1A26F, {20480.f, -8150.f, -3590.f}, 0xC430A, 0x16D07, 0x2056A, 0x2056C},
};
s32 has(u32 form) { return osk_inv_count(osk_inv_player(), form); }
void give(u32 form, s32 n) { osk_inv_add(osk_inv_player(), form, n, 0); }
void drop_all(u32 form) { if (has(form) > 0) osk_inv_remove(osk_inv_player(), form, has(form)); }
s32 stage(u32 q) { return osk_quest_get_stage(ig_qs(), q); }

bool back(const std::vector<u8> &img) {
    const u32 done = ig_frame()->transitions_done;
    if (osk_app_load_state(img.data(), (u32)img.size()) != OSK_OK || !ig_settle(done)) return false;
    ig_idle(60);
    return true;
}
// at the bench: CROSS, the line, CROSS, yes, and CIRCLE until he is free again
bool make(u32 bench, u32 form, const char *step) {
    ig_menus_close();
    ig_read_boxes(false); // (the question is answered here)
    struct Again { ~Again() { ig_read_boxes(true); } } again;
    if (!ig_approach(bench)) { ig_note("%s: the bench %08X is not offered", step, (unsigned)bench); return false; }
    const s32 was = has(form);
    for (int k = 0; k < 40; k++) { // (who works at it is waited for)
        ig_notices_clear();
        ig_press(OSK_BTN_CROSS, 6);
        if (!ig_notice("Someone else")) break;
        if (!k) for (const OskActorState &a : ig_actors()) if (ig_dist({a.pos[0], a.pos[1], a.pos[2]}, ig_player()) < 250.f) ig_note("   beside it: %08X, sits %d", (unsigned)a.ref_id, 0);
        ig_idle(300), ig_approach(bench);
        if (k == 39) ig_note("%s: somebody is always there", step);
    }
    if (!ig_menu_up(OSK_UI_CRAFT, 600)) { ig_note("%s: no crafting menu ('%s', screen %d box %d, %.0f %.0f), it says '%s'", step, ig_prompt().c_str(), (int)osk_ui_screen(), osk_ui_box_active(), (double)ig_player().x, (double)ig_player().y, ig_notices().c_str()); ig_menus_close(); return false; }
    int row = -1;
    for (u32 i = 0; i < craft.n && row < 0; i++) if (osk_item_base(craft.row[i].form) == form || craft.row[i].form == form) row = (int)i;
    bool did = false;
    if (row >= 0 && craft.row[row].ok) {
        OskItemInfo it;
        osk_items_get(form, &it);
        const std::string name = it.name;
        if (ig_pick_all(name.c_str(), 14, [&] { return craft.sel == row; })) {
            ig_press(OSK_BTN_CROSS, 10);
            if (!osk_ui_box_active()) ig_press(OSK_BTN_SQUARE, 10); // (improving: picked first)
            for (int k = 0; k < 4 && osk_ui_box_active(); k++) ig_box_answer(0);
            did = true;
        } else ig_note("%s: \"%s\" cannot be reached in the list", step, name.c_str());
    } else ig_note("%s: %08X is %s", step, (unsigned)form, row < 0 ? "not in the list" : "not possible");
    for (int k = 0; k < 20 && (osk_ui_active() || osk_ui_box_active()); k++) ig_press(OSK_BTN_CIRCLE, 12);
    ig_idle(90);
    ig_note("%s: %d of %08X before, %d after", step, (int)was, (unsigned)form, (int)has(form));
    return did;
}
// what he has to say, and the topic if it is there
bool ask_once(u32 who, u32 topic, bool rude) { // rude: he walks off while the answer is being said
    bool found = false;
    int other = 0;
    if (!ig_talk_to(who)) { ig_note("%08X does not answer", (unsigned)who); return false; }
    for (int i = 0; i < 600 && osk_dialogue_active(); i++) {
        const OskDialogueView *v = osk_dialogue_view();
        if (v->speaking || !v->nchoices) { ig_press(OSK_BTN_CROSS, 8); continue; }
        int pick = -1;
        for (u32 k = 0; k < v->nchoices; k++) if (v->choice_topic[k] == topic) pick = (int)k;
        if (found || (pick < 0 && other++ > 5)) { osk_dialogue_leave(); break; }
        if (pick < 0) pick = (int)v->nchoices - 1; // (he has something of his own on his mind first)
        else found = true;
        osk_dialogue_choose((u32)pick), ig_idle(4);
        if (rude && found) { ig_idle(6), ig_menus_close(); break; }
    }
    ig_menus_close();
    ig_idle(60);
    return found;
}
bool ask(u32 who, u32 topic, bool rude = false) {
    for (int k = 0; k < 4; k++) { // (a smith on the way to his forge offers nothing yet: 256 units round it)
        if (ask_once(who, topic, rude)) return true;
        const IgV3 at = ig_player();
        ig_stand({at.x + 150.f, at.y, at.z + 10.f}, 0.f), ig_idle(1200);
    }
    return false;
}
void smithing(const Smith &s, u32 who, int order, const char *name) {
    const auto at = [&](s32 want, const char *what) {
        ig_until(300, [&] { return stage(SMITHING) >= want; });
        IG_CHECK(stage(SMITHING) == want, "%s, %s: %s (stage %d)", s.name, name, what, (int)stage(SMITHING));
        if (order == 2) back(ig_save());
        return stage(SMITHING) == want;
    };
    if (order == 1) { give(LEATHER, 5), give(STRIPS, 4), give(HIDE, 3), give(IRON, 6), make(s.rack, STRIPS, "strips beforehand"); }
    ask(who, 0x10537E, order == 4);
    if (!at(10, "the lesson begins")) return;
    if (order == 1) make(s.rack, LEATHER, "leather before its turn");
    make(s.forge, DAGGER, "the dagger");
    if (!at(20, "the dagger is made")) return;
    ask(who, 0x10537D, order == 4);
    if (!at(30, "he has seen it")) return;
    if (order == 1) make(s.rack, LEATHER, "leather before its turn");
    make(s.wheel, DAGGER, "sharpened");
    if (!at(40, "the dagger is sharpened")) return;
    ask(who, 0x10537C, order == 4);
    if (!at(50, "on to the leather")) return;
    make(s.rack, LEATHER, "the leather");
    if (!at(60, "the leather is made")) return;
    if (order == 3) make(s.rack, STRIPS, "all of it cut up"), make(s.rack, STRIPS, "all of it cut up");
    if (order == 3 && !has(LEATHER)) {
        IG_CHECK(!ask(who, 0x10537B, order == 4), "%s, %s: none left, nothing to show", s.name, name);
        give(HIDE, 1), make(s.rack, LEATHER, "leather again");
    }
    ask(who, 0x10537B, order == 4);
    if (!at(70, "he takes the leather")) return;
    make(s.forge, HELMET, "the helmet");
    if (!at(80, "the helmet is made")) return;
    ask(who, 0x10537A, order == 4);
    if (!at(90, "he has seen it too")) return;
    make(s.table, HELMET, "improved");
    if (!at(100, "the helmet is improved")) return;
    ask(who, 0x105379, order == 4);
    ig_until(450, [&] { return stage(SMITHING) >= 110 && !osk_quest_is_running(ig_qs(), SMITHING); });
    IG_CHECK(stage(SMITHING) >= 110 && !osk_quest_is_running(ig_qs(), SMITHING), "%s, %s: the lesson is over (stage %d)", s.name, name, (int)stage(SMITHING));
}
u32 person(u32 base) { // the placed one of these
    for (const OskActorState &a : ig_actors()) if (a.npc_id == base) return a.ref_id;
    return 0;
}
// the alchemists' lesson is a potion of healing; the wizard shows where the enchanter is. Both end when he goes away, too
struct Lab { const char *name; u32 base, cell, bench, quest, topic; IgV3 at; };
constexpr Lab LABS[] = {
    {"Orgnar", 0x13479, 0x133C6, 0x26D7B, ALCHEMY, 0x10556B, {-900.f, 200.f, 10.f}},
    {"Arcadia", 0x13BA4, 0x165B6, 0xC6E45, ALCHEMY, 0x10556B, {-150.f, -150.f, 74.f}},
    {"Zaria", 0x3A19A, 0x3A183, 0xC6CEA, ALCHEMY, 0x10556B, {-1000.f, -150.f, 10.f}},
    {"Farengar", 0x13BBB, 0x165A3, 0xC6E44, ENCHANTING, 0x105A5E, {1200.f, 1900.f, -70.f}},
};
bool brew(u32 bench, u32 a, u32 b) {
    ig_menus_close();
    ig_read_boxes(false);
    struct Again { ~Again() { ig_read_boxes(true); } } again;
    if (!ig_approach(bench)) { ig_note("the bench %08X is not offered", (unsigned)bench); return false; }
    ig_press(OSK_BTN_CROSS, 6);
    if (!ig_menu_up(OSK_UI_CRAFT, 600)) { ig_note("no crafting menu"); ig_menus_close(); return false; }
    int picked = 0;
    for (const u32 form : {a, b}) {
        OskItemInfo it;
        osk_items_get(form, &it);
        if (ig_pick_all(it.name, 14, [&] { return craft.sel >= 0 && craft.sel < (int)craft.n && craft.row[craft.sel].form == form; })) ig_press(OSK_BTN_CROSS, 12), picked++;
        else ig_note("\"%s\" cannot be reached in the list", it.name);
    }
    ig_press(OSK_BTN_SQUARE, 12);
    for (int k = 0; k < 4 && osk_ui_box_active(); k++) ig_box_answer(0);
    for (int k = 0; k < 20 && (osk_ui_active() || osk_ui_box_active()); k++) ig_press(OSK_BTN_CIRCLE, 12);
    ig_idle(90);
    return picked == 2;
}
void lab(const Lab &l) {
    const u32 who = person(l.base);
    IG_CHECK(who != 0, "%s is there (%08X)", l.name, (unsigned)who);
    if (!who) return;
    IG_CHECK(ask(who, l.topic) && stage(l.quest) == 10, "%s: the lesson begins (stage %d)", l.name, (int)stage(l.quest));
    if (l.quest == ALCHEMY) {
        give(0x4B0BA, 3), give(0x77E1C, 3); // wheat and blue mountain flower: health restored
        IG_CHECK(brew(l.bench, 0x4B0BA, 0x77E1C), "%s: something is brewed", l.name);
        ig_until(300, [&] { return stage(l.quest) >= 20; });
        IG_CHECK(stage(l.quest) == 20 && !osk_quest_is_running(ig_qs(), l.quest), "%s: and the lesson is over (stage %d)", l.name, (int)stage(l.quest));
        return;
    }
    ig_travel(IG_TAMRIEL, 0, SMITHS[0].at, 0.f), ig_console("set timescale to 2000"), ig_until(600, [&] { return stage(l.quest) >= 100; });
    ig_console("set timescale to 20");
    IG_CHECK(stage(l.quest) == 100 && !osk_quest_is_running(ig_qs(), l.quest), "%s: over once he has gone away (stage %d)", l.name, (int)stage(l.quest));
}
}

void ig_lessons(const std::string &data) {
    if (!ig_boot(data, IG_TAMRIEL, SMITHS[0].at, 0.f, 10.f)) { IG_CHECK(false, "the game starts"); return; }
    ig_read_boxes(true);
    ig_hurry(true);
    ig_console("tgm"), ig_idle(60);
    const std::vector<u8> first = ig_save();
    { // his work: he may sit, talk and go to the idle markers there, not wander about; and he does not stand in one spot
        const u32 may = osk_quest_package_may(ig_qs(), 0x1CB07);
        IG_CHECK((may & (OSK_QMAY_MARKERS | OSK_QMAY_SIT | OSK_QMAY_WANDER | OSK_QMAY_SLEEP)) == (OSK_QMAY_MARKERS | OSK_QMAY_SIT), "what Alvor may do at his forge (%02X)", (unsigned)may);
        u32 places = 0;
        IgV3 at{0.f, 0.f, 0.f};
        ig_until(18000, [&] {
            for (const OskActorState &a : ig_actors())
                if (a.npc_id == 0x13475 && std::hypot(a.pos[0] - at.x, a.pos[1] - at.y) > 150.f) at = {a.pos[0], a.pos[1], a.pos[2]}, places++;
            return places >= 3;
        });
        IG_CHECK(places >= 3, "Alvor goes about his work (%u places)", (unsigned)places);
    }
    const char *ways[] = {"step by step", "things made beforehand", "saved and loaded at every step", "the leather cut up", "walked out on"};
    const char *only = std::getenv("IG_ONLY");
    for (const Smith &s : SMITHS)
        for (int order = 0; order < 5; order++) {
            const std::string name = std::string(s.name) + ", " + ways[order];
            if (only && name.find(only) == std::string::npos) continue;
            if (!back(first) || !ig_travel(s.world, 0, s.at, 0.f)) { IG_CHECK(false, "%s: there", name.c_str()); return; }
            ig_console("set gamehour to 11"), ig_idle(300);
            const u32 who = person(s.base);
            IG_CHECK(who != 0, "%s is there (%08X)", s.name, (unsigned)who);
            if (who) smithing(s, who, order, ways[order]);
        }
    for (const Lab &l : LABS) {
        if (only && !std::strstr(l.name, only)) continue;
        if (!back(first) || !ig_travel(0, l.cell, l.at, 0.f)) { IG_CHECK(false, "%s: there", l.name); return; }
        ig_console("set gamehour to 11"), ig_idle(300);
        lab(l);
    }
    ig_shutdown();
}
