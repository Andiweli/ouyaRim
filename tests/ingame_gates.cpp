// Scenario 35: gates that a lever works, across saved games (Saarthal, issue #184):
//   - saved at any moment of their way up or down, they are found where they were going, and the lever still turns them round
//   - the wind on the way up to the Throat of the World lets nobody by until Clear Skies is shouted at it (issue #198)
//   - a saved game that holds the trap of Saarthal the wrong way round is put right, the trap itself stays shut
#include "ingame_harness.h"

extern "C" {
#include "app/app_magic.h"
}

namespace {
constexpr u32 SAARTHAL = 0x15220, LEVER = 0xBC8B8, AMULET = 0x79B2E, QUEST = 0x1F252;
constexpr u32 BARS[] = {0xB9759, 0xB9755, 0x1032DC}; // two ways in, and one of those that only fill the gaps
int up() { // how many of them stand in the way; -1: what is seen is not what the quests say
    int n = 0;
    for (u32 ref : BARS) {
        int open, solid;
        f32 t;
        if (!osk_app_test_gate(ref, &open, &t, &solid)) return -2;
        if (t != (open ? 1.f : 0.f) || (ig_var(ref, "isOpen") != 0) != (open != 0)) return -1;
        n += !open;
    }
    return n;
}
bool back(const std::vector<u8> &img, int frames) {
    const u32 done = ig_frame()->transitions_done;
    if (osk_app_load_state(img.data(), (u32)img.size()) != OSK_OK || !ig_settle(done)) return false;
    ig_idle(frames);
    return true;
}
void wind() {
    constexpr u32 WALL = 0x34E03, PUSH = 0x9DD0F, BLIZZARD = 0x105375, SKIES = 0x3CD34;
    constexpr IgV3 FOOT = {57391.f, -38581.f, 24400.f};
    constexpr f32 UP = 2.548f;
    OskInput on{};
    on.ly = 1.f;
    for (u32 w : {0x3CD31u, 0x3CD32u, 0x3CD33u}) osk_quest_set_word_state(ig_qs(), w, 3);
    osk_quest_add_spell(ig_qs(), IG_PLAYER, SKIES, 1), app_magic_set_voice_recovery(0.f);
    IG_CHECK(ig_travel(IG_TAMRIEL, 0, FOOT, UP), "to the foot of the path");
    ig_idle(300);
    const auto far = [&] { return ig_dist(ig_player(), FOOT); };
    ig_until(480, [&] { return far() > 1400.f; }, on);
    IG_CHECK(far() < 1000.f && !osk_quest_ref_disabled(ig_qs(), WALL), "the wind does not let him by (%.0f units)", (double)far());
    ig_arm(IG_SHOUT, SKIES), ig_hold(OSK_BTN_SQUARE, 50), ig_idle(300);
    for (u32 ref : {WALL, PUSH, BLIZZARD}) IG_CHECK(osk_quest_ref_disabled(ig_qs(), ref), "Clear Skies takes %08X away", ref);
    ig_stand(ig_player(), UP), ig_until(480, [&] { return far() > 1400.f; }, on);
    IG_CHECK(far() > 1400.f, "and he goes on up (%.0f units)", (double)far());
}
} // namespace

void ig_gates(const std::string &data) {
    if (!ig_boot(data, IG_TAMRIEL, {-84700.f, 8000.f, -4000.f}, 0.f, 12.f)) { IG_CHECK(false, "Rorikstead"); return; }
    ig_console("tgm");
    for (int stage : {10, 20, 30}) ig_console(("setstage MG02 " + std::to_string(stage)).c_str());
    IG_CHECK(ig_travel(0, SAARTHAL, {-384.f, 4000.f, -250.f}, 3.f), "to Saarthal");
    ig_idle(300);
    IG_CHECK(up() == 0, "the bars are down as the player comes (%d)", up());
    const std::vector<u8> before = ig_save();
    for (int way = 0; way < 2; way++) // up by the amulet, down again by the spell on the wall
        for (int at : {2, 10, 30, 60}) {
            IG_CHECK(back(before, 240), "loads");
            osk_quest_activate(ig_qs(), AMULET, 0x14);
            if (way) ig_idle(300), IG_CHECK(up() == 3, "the trap is shut (%d)", up()), osk_quest_activate(ig_qs(), LEVER, 0x14);
            ig_idle(at);
            const std::vector<u8> moving = ig_save();
            IG_CHECK(back(moving, 330), "loads");
            IG_CHECK(up() == (way ? 0 : 3), "saved %d frames into their way %s: %d are up", at, way ? "down" : "up", up());
            osk_quest_activate(ig_qs(), LEVER, 0x14);
            ig_idle(300);
            IG_CHECK(up() == (way ? 3 : 0), "and the lever turns them round (%d)", up());
        }
    IG_CHECK(back(before, 240), "loads");
    osk_quest_activate(ig_qs(), LEVER, 0x14);
    ig_idle(130); // (left alone longer, they are put right here already)
    IG_CHECK(up() == 3, "up without the amulet (%d)", up());
    const std::vector<u8> wrong = ig_save();
    IG_CHECK(back(wrong, 900), "loads");
    IG_CHECK(up() == 0, "a saved game with the bars up before the trap: they come down (%d)", up());
    osk_quest_activate(ig_qs(), AMULET, 0x14);
    ig_idle(1500);
    IG_CHECK(osk_quest_stage_done(ig_qs(), QUEST, 40) && up() == 3, "the trap itself stays shut (%d)", up());
    wind();
    ig_budget("gates");
    ig_shutdown();
}
