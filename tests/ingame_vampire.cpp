// Scenario 27: the player as a vampire, as the quests see it, and Falion's cure (VC01, Rising at Dawn).
//   - Sanguinare Vampiris turns the player after three days: the quests' global, the race with the Vampire keyword
//   - starved for three days more, the people of the holds attack on sight, who otherwise never attack first
//   - Falion, on his way to the summoning circle while the player waits, is there afterwards, near enough for his line
//   - VC01's end (PlayerVampireQuest.VampireCure) cures the engine's vampirism too, and nobody attacks any more
#include "ingame_harness.h"

namespace {
constexpr u32 SANGUINARE = 0xB8780u, IS_VAMPIRE = 0xED06Du, NORD = 0x13746u, NORD_VAMPIRE = 0x88794u, VC01 = 0x5C625u;
constexpr u32 JONNA = 0x1AA62u, FALION = 0x1AA5Eu, CIRCLE = 0x44389u, VAMPIRE_PC = 0xC4DE0u;
constexpr IgV3 AT = {-42700.f, 78113.f, -13700.f};
void hours(int n) {
    for (int i = 0; i < n; i++) osk_app_hour_passes(0, i == 0, i + 1 == n), ig_idle(4);
    ig_idle(60);
}
bool vampire() { return osk_quest_global(ig_qs(), IS_VAMPIRE) > 0.5f; }
f32 from_circle() {
    f32 a[3], b[3];
    u32 w = 0, c = 0, w2 = 0, c2 = 0;
    if (!osk_quest_ref_position(ig_qs(), FALION, a, &w, &c) || !osk_quest_ref_position(ig_qs(), CIRCLE, b, &w2, &c2) || c != c2) return 1e9f;
    return ig_dist({a[0], a[1], a[2]}, {b[0], b[1], b[2]});
}
}

void ig_vampire(const std::string &data) { // 27
    if (!ig_boot(data, IG_TAMRIEL, AT, 3.1f, 20.f)) { IG_CHECK(false, "the game starts at the summoning circle"); return; }
    ig_until(9000, ig_arrived), ig_idle(60);
    ig_console("tgm"), ig_read_boxes(true);
    OskQuestSys *qs = ig_qs();
    const u32 own = osk_quest_player_race(qs);
    IG_CHECK(!vampire() && own == NORD && !osk_quest_actor_hostile(qs, JONNA), "a Nord (%08x), nobody minds", own);

    ig_console("player.addspell b8780");
    IG_CHECK(osk_quest_has_spell(qs, IG_PLAYER, SANGUINARE), "ill with Sanguinare Vampiris");
    hours(70);
    IG_CHECK(!vampire(), "70 hours later still himself");
    hours(4);
    IG_CHECK(vampire() && osk_quest_player_race(qs) == NORD_VAMPIRE, "after three days a vampire for the quests, race %08x", osk_quest_player_race(qs));
    IG_CHECK(!osk_quest_has_spell(qs, IG_PLAYER, SANGUINARE) && !osk_quest_actor_hostile(qs, JONNA), "the illness is over, nobody minds yet");

    ig_console("setstage vc01 150");
    ig_until(600, [&] { return osk_quest_get_stage(qs, VC01) == 150; });
    hours((int)fmodf(24.f + 1.f - osk_quest_global(qs, 0x38u), 24.f) + 1); // some time after 1: before he goes
    ig_note("at %.1f he is %.0f from the circle", (double)osk_quest_global(qs, 0x38u), (double)from_circle());
    hours(3);
    ig_idle(300);
    IG_CHECK(from_circle() < 500.f && osk_quest_get_stage(qs, VC01) >= 175, "after three hours' wait (%.1f) Falion is %.0f from the circle, stage %d", (double)osk_quest_global(qs, 0x38u), (double)from_circle(), osk_quest_get_stage(qs, VC01));

    hours(72);
    IG_CHECK(osk_quest_in_faction(qs, IG_PLAYER, VAMPIRE_PC) && osk_quest_actor_hostile(qs, JONNA), "starved for three days: Jonna attacks on sight");

    ig_console("setstage vc01 200");
    IG_CHECK(ig_until(900, [&] { return !vampire(); }), "VampireCure has run");
    ig_idle(60);
    IG_CHECK(osk_quest_player_race(qs) == NORD && !osk_quest_in_faction(qs, IG_PLAYER, VAMPIRE_PC) && !osk_quest_actor_hostile(qs, JONNA), "a Nord again (%08x), nobody minds", osk_quest_player_race(qs));
    hours(30);
    IG_CHECK(!vampire(), "and stays cured: the engine's vampirism is over as well");
    ig_shutdown();
}
