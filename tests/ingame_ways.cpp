// Scenario 28: places the player has to get out of again.
//   - Sunderstone Gorge: the spiked wall that swings out of its niche takes him along, and does not pass through him and shut
//     him in behind it when it goes back
//   - Volunruud: the Elder's Cairn behind its two shut leaves is out of the hand's reach, from in front and from beside them
//   - Hob's Fall Cave: the ramps up from the shaft's floor, steeper for a few steps than he can climb a hill
#include "ingame_harness.h"

#include <cmath>

namespace {
constexpr u32 SUNDERSTONE = 0x8B84D, WALL = 0x8B8AB, HOBS_FALL = 0x1525F;
constexpr IgV3 PLATE = {-40.f, 2380.f, 14.f};

void swinging_wall() {
    if (!ig_travel(0, SUNDERSTONE, {-55.f, 2200.f, 14.f}, 0.f)) { IG_CHECK(false, "to Sunderstone Gorge"); return; }
    ig_idle(60);
    const IgV3 kAt[5] = {PLATE, {-80.f, 2400.f, 14.f}, {-110.f, 2360.f, 14.f}, {-60.f, 2440.f, 14.f}, {-130.f, 2420.f, 14.f}};
    int shut_in = 0, struck = 0;
    for (const IgV3 &at : kAt) {
        for (int tries = 0; tries < 4; tries++) {
            ig_stand({-55.f, 2150.f, 14.f}, 0.f), ig_idle(240); // off the plate, until it is back and armed
            ig_stand({-50.f, 2290.f, 14.f}, 0.f), ig_idle(10);
            ig_walk_to(PLATE, 20.f, 120);
            ig_stand(at, 0.f);
            if (ig_player().z < 45.f) break; // (else he was put into the wall itself, which somebody else had set off, and stands on it)
        }
        const IgV3 from = ig_player();
        f32 most = 0.f;
        for (int i = 0; i < 240; i++) {
            ig_idle(1);
            most = fmaxf(most, std::hypot(ig_player().x - from.x, ig_player().y - from.y));
        }
        const IgV3 p = ig_player();
        ig_note("  from (%.0f %.0f) the wall leaves him at (%.0f %.0f %.0f), %.0f moved", (double)at.x, (double)at.y, (double)p.x, (double)p.y, (double)p.z, (double)most);
        shut_in += p.x < -200.f, struck += most > 20.f;
    }
    IG_CHECK(struck > 0, "the wall swings out and pushes him (%d of 5)", struck);
    IG_CHECK(shut_in == 0, "and never leaves him in the niche behind it (%d of 5)", shut_in);
}
void shut_leaves() {
    constexpr u32 VOLUNRUUD = 0x151FB, CAIRN = 0x20320;
    if (!ig_travel(0, VOLUNRUUD, {366.f, -760.f, 139.f}, 0.f)) { IG_CHECK(false, "to Volunruud"); return; }
    ig_idle(60);
    const IgV3 kFrom[5] = {{233.f, -560.f, 128.f}, {130.f, -540.f, 128.f}, {60.f, -513.f, 160.f}, {330.f, -580.f, 128.f}, {233.f, -482.f, 128.f}};
    int through = 0;
    for (const IgV3 &at : kFrom)
        for (int k = 0; k < 9; k++) { // over the leaves and the frames beside them
            ig_stand(at, 0.f), ig_idle(2);
            const f32 to[3] = {233.f + 50.f * (f32)(k % 3 - 1), -364.f, 190.f + 50.f * (f32)(k / 3)};
            osk_app_test_aim(to), ig_idle(2);
            through += osk_app_test_aim(nullptr) == CAIRN;
        }
    IG_CHECK(through == 0, "the door behind Volunruud's shut leaves is not to be had (%d of 45)", through);
}
void turning_walls() {
    constexpr u32 CATACOMBS = 0x261C6, LEVER[3] = {0x1F13B, 0x1F13C, 0x1F13E};
    if (!ig_travel(0, CATACOMBS, {-2250.f, -330.f, -220.f}, 4.7f)) { IG_CHECK(false, "to Potema's catacombs"); return; }
    ig_idle(60);
    int out = 0, tries = 0;
    for (int k = 0; k < 240; k++) { // before the first, beside its frame, all of them turning or only that one
        const IgV3 at = {-2412.f + 5.f * (f32)(k % 4), -241.f - 27.f * (f32)(k / 8 % 5), -223.f};
        ig_stand(at, 1.57f * (f32)(k / 80)), ig_idle(3);
        for (u32 l : LEVER) if (k / 40 & 1 || l == LEVER[0]) osk_quest_activate(ig_qs(), l, 0x14);
        tries++;
        for (int i = 0; i < 200; i++) { // some stand, some push on, some jump
            (void)ig_hold(k / 80 && i % 45 == 5 ? (u32)OSK_BTN_TRIANGLE : 0u, 1, 0.f, k & 4 ? 1.f : 0.f);
            const IgV3 p = ig_player();
            if (p.x > -2350.f || p.x < -2700.f || p.z > -300.f) continue; // (the floor there is at -223)
            ig_note("  %d from (%.0f %.0f) he falls at (%.0f %.0f %.0f)", k, (double)at.x, (double)at.y, (double)p.x, (double)p.y, (double)p.z), out++;
            break;
        }
    }
    IG_CHECK(out == 0, "Potema's turning walls do not press him through the walls beside them (%d of %d)", out, tries);
}
void steep_ramps() {
    if (!ig_travel(0, HOBS_FALL, {1880.f, 8086.f, 6830.f}, 1.571f)) { IG_CHECK(false, "to Hob's Fall Cave"); return; }
    ig_idle(60);
    IG_CHECK(ig_walk_to({2230.f, 8060.f, 6990.f}, 60.f, 600), "up the first ramp (55 degrees for 48 units)");
    IG_CHECK(ig_walk_to({2264.f, 7960.f, 7010.f}, 60.f, 300) && ig_walk_to({2250.f, 7480.f, 7240.f}, 60.f, 600), "up the second");
    const IgV3 p = ig_player();
    IG_CHECK(p.z > 7200.f, "he is on the cave's upper floor (%.0f)", (double)p.z);
}
} // namespace

void ig_ways(const std::string &data) { // 28
    if (!ig_boot(data, IG_TAMRIEL, {4000.f, -20000.f, -5170.f}, 0.f, 13.f)) { IG_CHECK(false, "the game starts in the hills"); return; }
    ig_until(900, ig_arrived), ig_idle(30);
    ig_console("player.forceav stamina 5000"), ig_read_boxes(true);
    ig_console("tgm"), ig_console("tcai"); // who lives there is not the question
    swinging_wall();
    shut_leaves();
    turning_walls();
    steep_ramps();
}
