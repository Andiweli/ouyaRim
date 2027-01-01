// Scenario 36: scenes that take the game out of the player's hands, and what he does meanwhile (Under Saarthal's vision, MG02):
// saved and loaded at any moment, walked away from, begun in another order. The quest goes on every time, and he gets his hands back.
#include "ingame_harness.h"

extern "C" {
#include "app/app_magic.h"
#include "app/imod.h"
}

namespace {
constexpr u32 SAARTHAL = 0x15220, EYE = 0x1AEC3, JYRIK = 0x1BB27, TRIGGER = 0x79B2E, QUEST = 0x1F252, MONKS = 0xFBFDD, TOLFDIR = 0x1C1A1, AMULET = 0x233D0, FLAMES = 0x12FCD, NERIEN = 0x233D3;
constexpr IgV3 WALL_AT = {0.f, 4864.f, -170.f}, BEFORE = {-10.f, 4640.f, -250.f}, SEEN = {-1143.f, 6269.f, -240.f};

int stage() { return osk_quest_get_stage(ig_qs(), QUEST); }
bool back(const std::vector<u8> &img, int frames) {
    const u32 done = ig_frame()->transitions_done;
    if (osk_app_load_state(img.data(), (u32)img.size()) != OSK_OK || !ig_settle(done)) return false;
    ig_idle(frames);
    return true;
}
bool again(int frames = 30) { return back(ig_save(), frames); }
void burn(int frames = 60) { // Flames at the wall
    ig_stand(BEFORE, 0.05f);
    if (osk_inv_count(osk_inv_player(), AMULET)) osk_inv_equip(AMULET, 1);
    ig_arm(IG_SPELL, FLAMES);
    OskInput in{};
    in.buttons = OSK_BTN_R;
    for (int i = 0; i < frames; i++) ig_step_at(WALL_AT, in);
    ig_idle(10);
}
void tell(const char *what) {
    const IgV3 p = ig_player();
    OskActorState t{};
    osk_actors_get(TOLFDIR, &t);
    const OskCombatant *c = osk_combatant_get(TOLFDIR);
    ig_note("he fights %d, Tolfdir fights %08X flags %X (quest: %08X)", osk_app_combat_info()->in_combat, c ? (unsigned)c->foe : 0, c ? (unsigned)c->flags : 0, (unsigned)osk_quest_combat_target(ig_qs(), TOLFDIR));
    ig_note("%s: stage %d, update %d, toggle %d, ready %d, me %.0f %.0f %.0f, Tolfdir %.0f %.0f %.0f, monks %d", what, stage(), ig_var(QUEST, "TolfdirUpdate"), ig_var(QUEST, "TrapCollisionToggle"),
            ig_var(QUEST, "PlayerVisionReady"), (double)p.x, (double)p.y, (double)p.z, (double)t.pos[0], (double)t.pos[1], (double)t.pos[2], osk_quest_is_running(ig_qs(), MONKS));
}
// to the end of the vision: he stands where it is seen, `each` is called every second
// `leaves`: he walks out of the conversation in the middle of its line of that number (-1: hears it out)
bool ends(int seconds, const std::function<void(int)> &each = nullptr, int leaves = -1) {
    for (int s = 0; s < seconds && stage() < 50; s++) {
        if (each) each(s);
        ig_idle(30);
    }
    ig_idle(150);
    if (stage() < 50 || osk_quest_is_running(ig_qs(), MONKS)) return false;
    // everybody may move again, the picture is his own, and Tolfdir has what comes next to say
    if (osk_quest_actor_restrained(ig_qs(), TOLFDIR)) return ig_note("Tolfdir still stands frozen"), false;
    if (osk_quest_player_controls(ig_qs())) return ig_note("his controls are still off"), false;
    for (u32 im : {0xEF95Fu, 0xEF960u}) if (osk_imod_live(im)) return ig_note("the vision's picture %06X is still on", (unsigned)im), false;
    u32 last = 0;
    int line = -1;
    for (int i = 0; i < 240 && stage() < 60; i++) {
        const OskDialogueView *v = osk_dialogue_active() ? osk_dialogue_view() : nullptr;
        if (v && v->speaking && v->turn != last) last = v->turn, line++;
        if (v && v->speaking && line == leaves) leaves = -1, ig_press(OSK_BTN_CIRCLE, 300);
        else if (v) ig_press(OSK_BTN_CROSS, 8);
        else if (i % 8 == 0) ig_talk_to(TOLFDIR);
        else ig_idle(20);
    }
    ig_menus_close();
    if (stage() < 60) ig_note("Tolfdir does not go on");
    return stage() >= 60;
}
}

void ig_visions(const std::string &data) {
    if (!ig_boot(data, IG_TAMRIEL, {92196.f, 91650.f, -12775.f}, 0.f, 12.f)) { IG_CHECK(false, "the game starts"); return; }
    ig_read_boxes(true);
    ig_hurry(true);
    app_magic_learn(FLAMES);
    ig_console("setstage MG02 10");
    ig_idle(30);
    const std::vector<u8> first = ig_save();
    for (int s : {20, 30}) ig_console(("setstage MG02 " + std::to_string(s)).c_str());
    IG_CHECK(ig_travel(0, SAARTHAL, BEFORE, 0.f), "into Saarthal");
    ig_console("tgm");
    ig_idle(300);
    tell("there");
    const std::vector<u8> before = ig_save();
    const auto take = [](int frames = 240) { osk_quest_activate(ig_qs(), TRIGGER, 0x14), ig_idle(frames); };
    const auto until = [](int st, int frames) { return ig_until(frames, [&] { return stage() >= st; }); };
    const auto seen = [] { ig_stand(SEEN, 0.f); };
    const auto monks = [] { return osk_quest_is_running(ig_qs(), MONKS) != 0; };
    // what is done once the wall is open, up to the vision
    struct Way { std::string name; std::function<bool()> play; };
    std::vector<Way> ways = {
        {"as told", [&] { take(); burn(); seen(); return ends(220); }},
        {"he waits before the wall is gone", [&] { take(); burn(); ig_idle(900); seen(); return ends(220); }},
        {"there before Tolfdir", [&] { take(); burn(30); seen(); return ends(220); }},
        {"the spell at once", [&] { take(10); burn(20); ig_idle(200); burn(); ig_lower(); seen(); return ends(220); }},
        {"the amulet off again", [&] { take(); osk_inv_equip(AMULET, 1); ig_idle(60); osk_inv_equip(AMULET, 0); ig_idle(60); burn(); osk_inv_equip(AMULET, 0); seen(); return ends(220); }},
        {"he goes back up first", [&] {
             take();
             IG_CHECK(ig_travel(IG_TAMRIEL, 0, {92196.f, 91650.f, -12700.f}, 0.f), "out");
             ig_idle(200);
             IG_CHECK(ig_travel(0, SAARTHAL, BEFORE, 0.f), "in again");
             ig_idle(200), burn(), seen();
             return ends(220); }},
        {"he goes back up with the wall open", [&] {
             take(), burn();
             IG_CHECK(ig_travel(IG_TAMRIEL, 0, {92196.f, 91650.f, -12700.f}, 0.f), "out");
             ig_idle(200);
             IG_CHECK(ig_travel(0, SAARTHAL, BEFORE, 0.f), "in again");
             ig_idle(200), seen();
             return ends(220); }},
        {"he walks off in the vision", [&] {
             take(), burn(), seen(), ig_until(900, monks), ig_idle(120);
             ig_stand(BEFORE, 0.f);
             return ends(220); }},
        {"he leaves in the vision", [&] {
             take(), burn(), seen(), ig_until(900, monks), ig_idle(120);
             IG_CHECK(ig_travel(IG_TAMRIEL, 0, {92196.f, 91650.f, -12700.f}, 0.f), "out");
             ig_idle(600);
             IG_CHECK(ig_travel(0, SAARTHAL, SEEN, 0.f), "in again");
             return ends(220); }},
        {"CROSS all the time", [&] { take(), burn(), seen(); return ends(220, [](int) { for (int k = 0; k < 3; k++) ig_press(OSK_BTN_CROSS, 8); if (osk_ui_active()) ig_menus_close(); }); }},
        {"he talks to the monk", [&] { take(), burn(), seen(); return ends(220, [](int) { if (ig_approach_actor(NERIEN)) ig_press(OSK_BTN_CROSS, 60); }); }},
        {"he talks to Tolfdir", [&] { take(), burn(), seen(); return ends(280, [&](int n) {
             if (osk_dialogue_active() || monks()) { if (monks() || !osk_dialogue_view()->speaking) ig_menus_close(); } // (who is talked to does not walk on)
             else if (n % 8 == 0) ig_talk_to(TOLFDIR); }); }},
        {"a menu in between", [&] { take(), burn(), seen(); return ends(220, [](int) { ig_press(OSK_BTN_START, 20), ig_menus_close(); }); }},
        {"flames held on Tolfdir as he comes through", [&] {
             take(), burn(60);
             OskInput in{};
             in.buttons = OSK_BTN_R;
             OskActorState t{};
             int on = 0;
             for (int i = 0; i < 240 && osk_actors_get_loaded(TOLFDIR, &t); i++) ig_step_at({t.pos[0], t.pos[1], t.pos[2] + 80.f}, in), on += osk_app_combat_info()->in_combat != 0;
             ig_note("he fights %d frames of it", on), tell("burnt"), ig_lower(), seen();
             return ends(220); }},
        {"in combat", [&] {
             take(), burn();
             const f32 p[3] = {SEEN.x + 120.f, SEEN.y, SEEN.z + 20.f};
             const u32 foe = osk_quest_spawn(ig_qs(), 0x1BCD8, p, 0.f, 0);
             seen(), ig_idle(300);
             osk_actors_command(foe, OSK_ACTOR_CMD_DIE);
             if (OskCombatant *c = osk_combatant_get(foe)) c->av.cur[0] = 0.f, c->flags |= OSK_CBT_F_DEAD;
             tell("dead"), ig_idle(300), tell("10 s on");
             if (stage() < 50 && !monks()) ig_stand(BEFORE, 0.f), seen(); // (both came in during the fight: its script wants him to step in again)
             return ends(220); }},
    };
    for (int at : {5, 60, 110, 130, 200}) ways.push_back({"saved " + std::to_string(at) + " frames after the amulet", [&, at] { take(at); again(); ig_idle(200); burn(); seen(); return ends(220); }});
    for (int at : {2, 20, 60, 150}) ways.push_back({"saved " + std::to_string(at) + " frames after the wall", [&, at] { take(); burn(); ig_idle(at); again(); seen(); return ends(220); }});
    for (int at : {1, 15, 40, 62, 75, 100, 130, 200, 300, 500, 700, 900}) ways.push_back({"saved " + std::to_string(at) + " frames into the vision's place", [&, at] {
        take(), burn(), ig_until(600, [] { return ig_var(QUEST, "TolfdirUpdate") >= 2; }), seen(), ig_idle(at), again(); return ends(220); }});
    for (int at : {1, 10, 40, 70}) ways.push_back({"saved " + std::to_string(at) + " frames after the monk's last word", [&, at] { take(), burn(), seen(), until(50, 3000), ig_idle(at), again(); return ends(220); }});
    for (int line = 0; line < 8; line++) ways.push_back({"he turns away in Tolfdir's line " + std::to_string(line), [&, line] { take(), burn(), seen(); return ends(220, nullptr, line); }});
    ways.push_back({"saved every second", [&] { take(), again(), burn(), again(), seen(); return ends(300, [](int) { again(1); }); }});
    for (const auto &w : ways) {
        if (std::getenv("IG_ONLY") && w.name.find(std::getenv("IG_ONLY")) == std::string::npos) continue;
        if (!back(before, 60)) { IG_CHECK(false, "loads"); break; }
        const bool ok = w.play();
        if (!ok) tell(w.name.c_str());
        IG_CHECK(ok, "%s: the vision is over (stage %d)", w.name.c_str(), stage());
    }
    if (!std::getenv("IG_ONLY")) for (int from : {10, 20, 25}) { // past Tolfdir and his lecture, straight to the amulet
        if (!back(first, 30)) { IG_CHECK(false, "loads"); break; }
        for (int st : {20, 25}) if (from >= st) ig_console(("setstage MG02 " + std::to_string(st)).c_str());
        IG_CHECK(ig_travel(0, SAARTHAL, BEFORE, 0.f), "into Saarthal");
        ig_console("tgm");
        ig_idle(100), take();
        const std::string a = "the amulet at stage " + std::to_string(from);
        tell(a.c_str());
        burn(), seen();
        const bool ok = ends(220);
        if (!ok) tell(a.c_str());
        IG_CHECK(ok, "%s: the vision is over (stage %d)", a.c_str(), stage());
    }
    // Jyrik cannot be hurt until Tolfdir has turned to the Eye
    if (!back(before, 60)) return;
    for (int s : {40, 50, 60}) ig_console(("setstage MG02 " + std::to_string(s)).c_str()), ig_idle(60);
    IG_CHECK(ig_travel(0, EYE, {5290.f, -6890.f, 330.f}, 4.5f), "to the Eye");
    ig_idle(300);
    const std::vector<u8> eye = ig_save();
    const auto ghost = [] { const OskCombatant *c = osk_combatant_get(JYRIK); return !c || (c->flags & OSK_CBT_F_UNHURT) != 0; };
    const auto fight = [&](int seconds, const std::function<void(int)> &each) {
        ig_stand({3424.f, -7392.f, 60.f}, 0.f), ig_idle(20); // the trigger that wakes him (000E1346)
        ig_stand({2300.f, -7250.f, -370.f}, 2.f);
        int hurt = -1;
        for (int k = 0; k < seconds && hurt < 0; k++) {
            if (each) each(k);
            ig_idle(30);
            if (!ghost()) hurt = k;
        }
        return hurt;
    };
    std::vector<std::pair<std::string, std::function<void(int)>>> eyes = {{"Jyrik as told", nullptr}, };
    for (int n : {3, 5, 8}) eyes.push_back({"Jyrik, saved every " + std::to_string(n) + " s", [n](int k) { if (k % n == n - 1) again(1); }});
    for (int at : {3, 9, 12, 15, 18, 22, 26, 30}) eyes.push_back({"Jyrik, saved after " + std::to_string(at) + " s", [at](int k) { if (k == at) again(1); }});
    for (const auto &e : eyes) {
        if (std::getenv("IG_ONLY") && e.first.find(std::getenv("IG_ONLY")) == std::string::npos) continue;
        if (!back(eye, 60)) { IG_CHECK(false, "loads"); break; }
        const int s = fight(300, e.second);
        IG_CHECK(s >= 0, "%s: he can be hurt after %d s (stage %d)", e.first.c_str(), s, stage());
    }
    ig_budget("visions");
    ig_shutdown();
}

// Scenario 37: the other quests that do so: the College standing still (MG04), the Psijic in Mzulft (MG06), the Elder Scroll at the Time-Wound (MQ206)
void ig_visions_others(const std::string &data) {
    constexpr u32 MG04 = 0x1F254, STILL = 0x76F39, QUARANIR = 0x2BA3D, MG06 = 0x1F256, MQ206 = 0x36193, SCROLL = 0x2D513;
    constexpr u32 HALL = 0x1380E, QUARTERS = 0xCAB92, MZULFT = 0x54B6F;
    constexpr IgV3 AT_HIM = {-65.f, -700.f, 10.f}, PSIJIC = {-649.f, 6439.f, 1330.f}, WOUND = {56044.f, -47760.f, 35800.f};
    if (!ig_boot(data, IG_TAMRIEL, {92196.f, 91650.f, -12775.f}, 0.f, 12.f)) { IG_CHECK(false, "the game starts"); return; }
    ig_read_boxes(true);
    ig_hurry(true);
    ig_idle(30);
    const std::vector<u8> first = ig_save();
    struct Vision {
        const char *name; u32 quest; int from;         // the stage it is at
        std::function<bool()> to;                      // how it ends
        std::function<void()> begin; std::function<void()> meanwhile; // what the player does every second in it
        std::vector<int> saves;
        u32 world, cell; IgV3 at; int frames;          // how long he watches
    };
    const auto talk = [&](u32 who) {
        const OskDialogueView *v = osk_dialogue_active() ? osk_dialogue_view() : nullptr;
        u32 pick = 0; // what he has not asked yet
        for (u32 i = 0; v && i < v->nchoices; i++) if (v->choice_new[i]) { pick = i; break; }
        if (v && v->nchoices) osk_dialogue_choose(pick);
        else if (v) ig_press(OSK_BTN_CROSS, 8);
        else ig_talk_to(who);
    };
    const Vision all[] = {
        {"the College stands still", MG04, 30, [&] { return osk_quest_get_stage(ig_qs(), MG04) >= 40; }, [] { osk_quest_start(ig_qs(), STILL); }, [&] { talk(QUARANIR); }, {1, 20, 60, 150, 400}, 0, QUARTERS, AT_HIM, 6000},
        {"the Psijic in Mzulft", MG06, 60, [&] { return !osk_quest_scene_playing(ig_qs(), 0x34CCD) && osk_quest_ref_disabled(ig_qs(), 0x34CC9) == 1; }, [&] { ig_stand(PSIJIC, 0.f); }, nullptr, {1, 10, 40, 80, 130, 200, 300, 450}, 0, MZULFT, {PSIJIC.x, PSIJIC.y - 200.f, PSIJIC.z}, 2400},
        {"the Elder Scroll", MQ206, 10, [&] { return osk_quest_get_stage(ig_qs(), MQ206) >= 30; }, [&] {
             ig_stand(WOUND, 0.f), ig_console("player.additem 2D513 1"), ig_idle(30);
             osk_quest_item_equipped(ig_qs(), 0x14u, SCROLL, 0); }, nullptr, {1, 30, 90, 150, 200, 260, 330, 420, 700}, IG_TAMRIEL, 0, WOUND, 16000},
    };
    (void)HALL;
    for (const Vision &v : all) {
        if (std::getenv("IG_ONLY") && std::string(v.name).find(std::getenv("IG_ONLY")) == std::string::npos) continue;
        if (!back(first, 30)) { IG_CHECK(false, "loads"); return; }
        char set[64];
        for (int s : {10, 20, 30, 40, 50, 60}) if (s <= v.from) std::snprintf(set, sizeof set, "setstage %08X %d", (unsigned)v.quest, s), ig_console(set), ig_idle(20);
        IG_CHECK(ig_travel(v.world, v.cell, v.at, 0.f), "%s: there", v.name);
        ig_console("tgm");
        ig_idle(200);
        const std::vector<u8> before = ig_save();
        std::vector<std::pair<std::string, std::function<void(int)>>> ways = {{"as told", nullptr}, {"a menu in between", [](int k) { if (k % 300 == 30 && k < 1300) ig_press(OSK_BTN_START, 20), ig_menus_close(); }},
            {"CIRCLE now and then", [](int k) { if (k % 200 == 10 && k < 1300) ig_press(OSK_BTN_CIRCLE, 4), ig_menus_close(); }}, {"saved every second", [](int k) { if (k % 30 == 29 && k < 1200) again(1); }}};
        for (int at : v.saves) ways.push_back({"saved after " + std::to_string(at) + " frames", [at](int k) { if (k == at) again(1); }});
        for (const auto &w : ways) {
            if (!back(before, 60)) { IG_CHECK(false, "loads"); return; }
            v.begin();
            if (&w == &ways[0]) { const IgV3 p = ig_player(); ig_note("%s: he is at %.0f %.0f %.0f", v.name, (double)p.x, (double)p.y, (double)p.z); }
            const auto over = [&] { return v.to() && !osk_quest_player_controls(ig_qs()) && !osk_quest_is_running(ig_qs(), STILL); };
            int k = 0;
            f32 lowest = 1e9f; // where the living heroes get to while Alduin flies about over the abyss
            for (; k < v.frames && !(k > 60 && over()); k++) {
                if (w.second) w.second(k);
                for (u32 hero : {0x4423Bu, 0x4423Du, 0x44446u}) {
                    f32 p[3];
                    if (v.quest == MQ206 && !osk_quest_ref_dead(ig_qs(), hero) && osk_actors_position(hero, p, nullptr)) lowest = std::fmin(lowest, p[2]);
                }
                if (v.meanwhile && k > 460 && k % 12 == 0) v.meanwhile();
                ig_idle(1);
            }
            IG_CHECK(over(), "%s, %s: over after %d frames (stage %d, controls %X)", v.name, w.first.c_str(), k, osk_quest_get_stage(ig_qs(), v.quest), (unsigned)osk_quest_player_controls(ig_qs()));
            if (v.quest == MQ206) IG_CHECK(lowest > 35300.f && lowest < 1e8f, "%s, %s: the heroes stay on the mountain (down to %.0f)", v.name, w.first.c_str(), (double)lowest);
        }
    }
    ig_budget("visions");
    ig_shutdown();
}
