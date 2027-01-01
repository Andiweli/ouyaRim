// Scenario 52: guards let go (issue #262), in Whiterun. Nobody stays the player's enemy for good:
//   - who owes for a murder is stopped and spoken to, not cut down; who resists is fought, puts the weapon away and is spoken to again
//   - who runs from the guards and comes back later is stopped again, not attacked
//   - the bounty paid, those who fought with the player's company stop too
//   - a guard in a fight nobody has a reason for any more (as saves up to 1.4 hold them) lets it be, across a save as well
#include "ingame_harness.h"

namespace {
constexpr u32 LAW = 0x267EA, CITY = 0x1A26F, GUARD = 0x1000EC;
constexpr IgV3 STREET = {20800, -8064, -3560};
u32 owed() { return ig_crime().holds[OSK_HOLD_WHITERUN].bounty; }
bool spoken_to() { return osk_dialogue_active() || osk_ui_box_active(); }
void call(const char *cls, const char *fn, u32 self, std::vector<OskScriptValue> a) {
    void *user = nullptr;
    const OskScriptNativeFn f = osk_script_native_fn(osk_quest_app_vm(), cls, fn, &user);
    OskScriptCall c{};
    c.vm = osk_quest_app_vm(), c.self = osk_script_obj(self, 0), c.args = a.data(), c.argc = (u32)a.size();
    if (f) f(&c, user);
}
void owe(s32 violent) { call("Faction", "SetCrimeGold", LAW, {osk_script_int(0)}), call("Faction", "SetCrimeGoldViolent", LAW, {osk_script_int(violent)}), ig_idle(5); }
bool fights(u32 ref) {
    const OskCombatant *c = osk_combatant_get(ref);
    return c && !(c->flags & OSK_CBT_F_DEAD) && (c->flags & OSK_CBT_F_IN_COMBAT);
}
bool foe(u32 ref) { // of the player, for the game or for the quests
    const OskCombatant *c = osk_combatant_get(ref);
    return (c && c->flags & (OSK_CBT_F_IN_COMBAT | OSK_CBT_F_HOSTILE)) || osk_quest_combat_target(ig_qs(), ref) == IG_PLAYER;
}
std::vector<u32> guards() {
    std::vector<u32> r;
    for (const OskActorState &a : ig_actors()) if (a.loaded && !a.dead && osk_quest_is_guard(ig_qs(), a.ref_id)) r.push_back(a.ref_id);
    return r;
}
u32 foes() { u32 n = 0; for (u32 g : guards()) n += foe(g); return n; }
u32 put(u32 base, f32 ahead) {
    const IgV3 p = ig_player();
    const f32 at[3] = {p.x + ahead, p.y, p.z + 20.f};
    const u32 ref = osk_quest_spawn(ig_qs(), base, at, 0.f, 0);
    ig_until(300, [&] { OskActorState s; return osk_actors_get_loaded(ref, &s) && osk_combatant_get(ref); });
    return ref;
}
void before(u32 ref) { // in front of them
    OskActorState s;
    if (osk_actors_get_loaded(ref, &s)) ig_stand({s.pos[0] + 150.f * std::sin(s.heading), s.pos[1] + 150.f * std::cos(s.heading), s.pos[2] + 8.f}, s.heading + (f32)M_PI);
}
bool stopped(u32 g) { // some guard speaks to him about it
    for (int k = 0; k < 8 && !spoken_to(); k++) before(g), ig_until(120, spoken_to);
    if (!spoken_to() || !osk_dialogue_active() || !ig_talk_choices()) return false;
    const OskDialogueView *v = osk_dialogue_view();
    for (u32 i = 0; i < v->nchoices; i++) if (v->choices[i] && std::strstr(v->choices[i], "pay off my bounty")) return true;
    return false;
}
bool resists() {
    if (!ig_talk_pick("rather die")) return false;
    ig_until(300, [] { return !osk_dialogue_active(); });
    ig_menus_close();
    return ig_until(300, [] { return foes() > 0; });
}
bool back(const std::vector<u8> &img, int frames) {
    const u32 done = ig_frame()->transitions_done;
    if (osk_app_load_state(img.data(), (u32)img.size()) != OSK_OK || !ig_settle(done)) return false;
    ig_idle(frames);
    return true;
}
bool town() { ig_menus_close(); const bool r = ig_travel(CITY, 0, STREET, 0.f); ig_idle(60); return r; }

void murder() {
    IG_CHECK(town(), "Whiterun");
    const u32 g = put(GUARD, 260.f);
    owe(1100);
    IG_CHECK(stopped(g) && !foes(), "who owes 1100 for a murder is spoken to, nobody fights them (%u do)", foes());
    IG_CHECK(resists(), "who resists is fought");
    ig_arm(IG_SWORD, 0x12EB7), ig_idle(60);
    ig_lower();
    ig_until(60, spoken_to);
    IG_CHECK(stopped(g), "the weapon put away: spoken to again");
    IG_CHECK(!foes(), "and nobody fights meanwhile (%u do)", foes());
    IG_CHECK(ig_talk_pick("pay off my bounty"), "the fine can be paid");
    ig_until(900, [] { return owed() == 0; });
    ig_menus_close(), ig_idle(300);
    IG_CHECK(!owed() && !foes(), "it is, and nobody is the player's enemy (%u owed, %u enemies)", owed(), foes());
}
void later() {
    IG_CHECK(town(), "Whiterun again");
    u32 g = put(GUARD, 260.f);
    ig_idle(480); // (whoever was paid looks away for a while)
    owe(100);
    IG_CHECK(stopped(g) && resists(), "stopped, resisted");
    IG_CHECK(ig_travel(IG_TAMRIEL, 0, {4000.f, -20000.f, -5000.f}, 0.f), "off into the hills");
    ig_console("killall"), ig_idle(30);
    for (int h = 0; h < 5; h++) osk_app_hour_passes(0, h == 0, h == 4);
    ig_idle(60);
    IG_CHECK(town(), "back five hours later");
    g = put(GUARD, 260.f);
    bool fought = false;
    for (int k = 0; k < 8 && !spoken_to(); k++) before(g), ig_until(120, [&] { return fought = fought || fights(g), spoken_to(); });
    IG_CHECK(!fought && stopped(g), "the guard speaks and does not strike (%s)", fought ? "struck" : "did not");
    ig_talk_pick("pay off my bounty"), ig_until(900, [] { return owed() == 0; });
    ig_menus_close(), ig_idle(480);
}
void company() {
    IG_CHECK(town(), "Whiterun, with a wolf of one's own");
    const u32 g = put(GUARD, 300.f), wolf = put(0x23ABEu, 200.f); // EncWolf
    osk_quest_set_commander(ig_qs(), wolf, IG_PLAYER);
    ig_idle(20);
    OskCombatant *a = osk_combatant_get(g), *b = osk_combatant_get(wolf);
    IG_CHECK(a && b, "both are there");
    if (!a || !b) return;
    a->av.cur[0] = a->av.base[0] = b->av.cur[0] = b->av.base[0] = 5000.f;
    osk_quest_actor_combat_state(ig_qs(), g, wolf, 1), osk_quest_actor_combat_state(ig_qs(), wolf, g, 1);
    IG_CHECK(ig_until(300, [&] { const OskCombatant *w = osk_combatant_get(wolf), *q = osk_combatant_get(g); return (w && w->foe == g) || (q && q->foe == wolf); }), "the wolf and a guard fight");
    owe(100);
    call("Faction", "PlayerPayCrimeGold", LAW, {osk_script_bool(0), osk_script_bool(0)});
    ig_idle(240);
    a = osk_combatant_get(g), b = osk_combatant_get(wolf);
    IG_CHECK(!owed() && a && b && a->foe != wolf && b->foe != g && osk_quest_combat_target(ig_qs(), g) != wolf, "the fine paid, they let each other be");
    char t[48];
    std::snprintf(t, sizeof t, "%08x.disable", (unsigned)wolf), ig_console(t);
}
void stuck() {
    IG_CHECK(town() && !owed(), "Whiterun, nothing owed");
    const u32 g = put(GUARD, 260.f);
    if (OskCombatant *c = osk_combatant_get(g)) c->flags |= OSK_CBT_F_HOSTILE | OSK_CBT_F_IN_COMBAT; // (what resisting left behind once the bounty was gone)
    osk_quest_actor_combat_state(ig_qs(), g, IG_PLAYER, 1);
    IG_CHECK(ig_until(60, [&] { return fights(g); }), "a guard fights, for nothing that anybody knows");
    const std::vector<u8> img = ig_save();
    IG_CHECK(ig_until(900, [&] { return !foe(g); }), "the player's hands are empty: they let it be");
    IG_CHECK(back(img, 30), "the save made in that fight");
    IG_CHECK(ig_until(900, [&] { return !foe(g); }), "there too");
    ig_idle(300);
    IG_CHECK(!foe(g), "for good");
}
}

void ig_letgo(const std::string &data) {
    if (!ig_boot(data, IG_TAMRIEL, {19700.f, -44700.f, 0.f}, 0.f, 13.f)) { IG_CHECK(false, "the game starts"); return; }
    ig_until(900, ig_arrived), ig_idle(30), ig_hurry(true), ig_read_boxes(true);
    ig_console("tgm"), ig_console("player.additem f 9000");
    murder(), later(), company(), stuck();
    ig_budget("guards let go");
    ig_shutdown();
}
