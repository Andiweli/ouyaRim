// Scenario 29: a fist fight with one who knows spells (Odvan in Cidhna Mine: Flames, Sparks, Oakflesh).
//   - broken off half way, a blow takes it up again, and that is no crime
//   - while it is a brawl he uses his fists, no spell
//   - beaten he goes down, gets up and speaks to the player by himself, and lands no blow while they talk
#include "ingame_harness.h"

#include <cstring>

namespace {
constexpr u32 CIDHNA_MINE = 0x16203, ODVAN = 0x19913, BRAWL_EVENT = 0x47AE2, BRAWL = 0x47AE6;

u32 casts() { const OskMagic *m = app_magic_state(); return m ? m->npc_casts : 0u; }
int stage() { return osk_quest_get_stage(ig_qs(), BRAWL); }
f32 player_hp() { return osk_app_combat_info() ? osk_app_combat_info()->av[0] : -1.f; }
} // namespace

void ig_brawl(const std::string &data) { // 29
    if (!ig_boot(data, IG_TAMRIEL, {4000.f, -20000.f, -5170.f}, 0.f, 13.f)) { IG_CHECK(false, "the game starts in the hills"); return; }
    ig_until(900, ig_arrived), ig_idle(30), ig_read_boxes(true);
    if (!ig_travel(0, CIDHNA_MINE, {-3558.f, -86.f, -106.f}, -1.571f)) { IG_CHECK(false, "to Cidhna Mine"); return; }
    ig_until(600, [] { return osk_combatant_get(ODVAN) != nullptr; });
    ig_console("player.forceav health 2000");
    IG_CHECK(osk_quest_story_send(ig_qs(), OSK_FOURCC('S', 'C', 'P', 'T'), ODVAN, 0, 0, 0, BRAWL_EVENT, 0, 0) > 0, "a brawl with him begins");
    OskCombatant *c = nullptr;
    IG_CHECK(ig_until(900, [&] { c = osk_combatant_get(ODVAN); return stage() == 10 && c && c->brawls && c->flags & OSK_CBT_F_IN_COMBAT; }), "he comes at the player with his fists");
    if (!c) return;
    /* broken off (a guard's arrest): the quest waits. Struck again he fights on, with his fists, and that is no crime. */
    osk_quest_stop_combat(ig_qs(), ODVAN);
    ig_idle(60);
    IG_CHECK(!(osk_combatant_get(ODVAN)->flags & OSK_CBT_F_IN_COMBAT) && stage() == 10, "StopCombat breaks it off");
    const OskCrimeSave law = ig_crime();
    IG_CHECK(ig_until(900, [] {
        OskActorState as;
        if (!osk_actors_get_loaded(ODVAN, &as)) return false;
        IgV3 at{as.pos[0], as.pos[1], as.pos[2]};
        ig_walk_to(at, 70.f, 60);
        at.z += 90.f;
        for (int i = 0; i < 20; i++) { OskInput in{}; if (i % 10 < 3) in.buttons = OSK_BTN_R, in.pressed = i % 10 ? 0u : (u32)OSK_BTN_R; ig_step_at(at, in); }
        return (osk_combatant_get(ODVAN)->flags & OSK_CBT_F_IN_COMBAT) != 0;
    }), "a blow, and he fights on");
    IG_CHECK((c = osk_combatant_get(ODVAN)) && c->brawls && stage() == 10, "still a brawl");
    if (!c) return;
    const OskCrimeSave law1 = ig_crime();
    IG_CHECK(!std::memcmp(&law, &law1, sizeof law), "and no crime");
    const u32 c0 = casts();
    const f32 hp0 = player_hp();
    f32 least = hp0;
    for (int i = 0; i < 30 * 20; i++) ig_idle(1), least = fminf(least, player_hp());
    IG_CHECK(least < hp0 - 1.f, "his blows land (%.0f -> %.0f)", (double)hp0, (double)least);
    IG_CHECK(casts() == c0, "and he casts nothing in 20 s (%u)", casts() - c0);
    if ((c = osk_combatant_get(ODVAN))) c->av.cur[OSK_AV_HEALTH] = 1.f; // the last blow
    IG_CHECK(ig_until(300, [] { return osk_quest_actor_bleeding(ig_qs(), ODVAN) && stage() == 15; }), "beaten, he goes down (stage %d)", stage());
    IG_CHECK(ig_until(1200, [] { return osk_dialogue_active() && osk_dialogue_view()->speaker == ODVAN; }), "and speaks to the player by himself");
    const f32 hp1 = player_hp();
    int kept = 0;
    f32 low = hp1;
    for (int i = 0; i < 30 * 8; i++) ig_idle(1), kept += osk_dialogue_active() != 0, low = fminf(low, player_hp());
    IG_CHECK(kept > 30 * 7, "their talk goes on (%d of 240 frames)", kept);
    IG_CHECK(low >= hp1 - 0.5f, "and he does not strike meanwhile (%.0f -> %.0f)", (double)hp1, (double)low);
}
