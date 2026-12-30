// A carriage outside a town: its driver and horse, the fare, climbing in, and the way to the other town.
#include "ingame_harness.h"

namespace {
constexpr u32 BJORLAM = 0x13698u, SYSTEM = 0x17F01u, SEAT = 0x1070F0u;
constexpr IgV3 BY_HIM = {17724.f, -12552.f, -4743.f};
}

void ig_carriage(const std::string &data) { // 19
    if (!ig_boot(data, IG_TAMRIEL, BY_HIM, 0.f, 13.f)) { IG_CHECK(false, "the game starts outside Whiterun"); return; }
    ig_console("tgm"), ig_console("player.additem F 5000");
    ig_read_boxes(true);
    ig_idle(120);
    OskActorState s;
    IG_CHECK(osk_actors_get(BJORLAM, &s) && std::fabs(s.pos[0] - 17740.f) < 20.f && std::fabs(s.pos[1] + 12438.f) < 20.f, "the driver sits on his carriage (%.0f %.0f)", (double)s.pos[0], (double)s.pos[1]);
    const s32 gold = osk_inv_count(osk_inv_player(), OSK_FORM_GOLD);
    IG_CHECK(ig_talk_to(BJORLAM) && ig_talk_choices(), "he can be talked to");
    IG_CHECK(ig_talk_pick("hire") || ig_talk_pick("carriage"), "his carriage is for hire");
    IG_CHECK(ig_talk_choices() && ig_talk_pick("Dawnstar"), "to Dawnstar, among others");
    ig_until(400, [] { return !osk_dialogue_active(); });
    ig_idle(30);
    ig_note("destination %d, driver %08X, waiting %d", (int)ig_var(SYSTEM, "::currentDestination_var"), (unsigned)ig_var(SYSTEM, "::currentDriver_var"), (int)ig_var(SYSTEM, "::bWaitForPlayerToSit_var"));
    IG_CHECK(ig_approach(SEAT, 40.f), "the back of the carriage is offered (\"%s\")", ig_prompt().c_str());
    const u32 loads = ig_frame()->transitions_done;
    ig_press(OSK_BTN_CROSS, 30);
    const bool left = ig_until(900, [&] { return ig_frame()->transitions_done != loads; });
    IG_CHECK(osk_inv_count(osk_inv_player(), OSK_FORM_GOLD) == gold - 50, "the fare is paid (%d gold)", (int)(gold - osk_inv_count(osk_inv_player(), OSK_FORM_GOLD)));
    ig_until(300, [] { return ig_arrived(); });
    const IgV3 p = ig_player();
    IG_CHECK(left && p.y > 90000.f, "the ride ends by Dawnstar (%.0f %.0f %.0f)", (double)p.x, (double)p.y, (double)p.z);
    ig_idle(60);
    for (int i = 0; i < 20 && osk_dialogue_active(); i++) ig_press(OSK_BTN_CIRCLE, 30); // (somebody on the road may have come up to him: WE25)
    const IgV3 from = ig_player();
    ig_hold(0, 45, 0.f, 1.f);
    IG_CHECK(ig_dist(from, ig_player()) > 80.f, "he is on his feet and can walk (%.0f)", (double)ig_dist(from, ig_player()));
    ig_budget("a carriage ride");
}
