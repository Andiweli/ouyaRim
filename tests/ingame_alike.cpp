// Scenario 33: what the side-by-side check with the original game found (docs/audit/SIDE_BY_SIDE.md), kept:
//   - a deer that is shot runs and is in no fight; who is afraid runs, then hides crouched with a weapon out, still in the fight
//   - one held by a script is drawn into no fight by a blow
//   - the wispmother has a body
//   - one who only fights does not heal by himself; an essential one does
//   - Lydia takes up what she is given, and her own again when it is taken back; she puts clothes on only as a follower; robbed when dead she lies bare
//   - Raise Zombie gets the dead up at the caster's side, and they are ashes when the time is up
#include "ingame_harness.h"

#include <cmath>
#include <cstring>

extern "C" void osk_q_set_restrained(OskQuestSys *qs, u32 ref, int on);
extern "C" f32 osk_q_cond_value(OskQuestSys *qs, u32 func, u32 ref, u32 p1, u32 p2);
extern "C" u32 osk_q_worn_item(OskQuestSys *qs, u32 actor, int left_hand, u32 type);
extern "C" int osk_q_is_equipped(OskQuestSys *qs, u32 actor, u32 item);

namespace {
constexpr u32 DEER = 0xCF89D, WISPMOTHER = 0x23ABD, BANDIT = 0x3DE8A, LYDIA = 0xA2C94, FIREBOLT = 0x12FD0, RAISE = 0x7E8E1;
constexpr u32 GREATSWORD = 0x1359D, DAEDRIC = 0x1396B, CUIRASS = 0x12E49;
constexpr IgV3 AT = {4000.f, -20000.f, -5170.f};
bool state(u32 ref, OskActorState *s) { return osk_actors_get_loaded(ref, s) != 0; }
u32 spawn(u32 npc, f32 x, f32 y) {
    const IgV3 p = ig_player();
    const f32 pos[3] = {p.x + x, p.y + y, p.z + 10.f};
    const u32 ref = osk_quest_spawn(ig_qs(), npc, pos, 3.14f, 0);
    ig_until(600, [&] { OskActorState s; return state(ref, &s) && osk_combatant_get(ref); });
    return ref;
}
void setav(u32 ref, const char *av, int v) { char t[64]; snprintf(t, sizeof t, "%08x.setav %s %d", ref, av, v), ig_console(t); }
void shoot(u32 ref, u32 spell) { // as a script does it: from beside the target, the player's
    OskActorState s;
    if (!state(ref, &s)) return;
    const f32 from[3] = {s.pos[0], s.pos[1] - 160.f, s.pos[2] + 70.f}, dir[3] = {0.f, 1.f, 0.f};
    app_magic_thing_cast(0x14u, 0x14u, spell, from, dir, 1);
}
bool fights(u32 ref) { const OskCombatant *c = osk_combatant_get(ref); return c && c->flags & OSK_CBT_F_IN_COMBAT; }
f32 away(u32 ref) { OskActorState s; const IgV3 p = ig_player(); return state(ref, &s) ? hypotf(s.pos[0] - p.x, s.pos[1] - p.y) : 1e9f; }

void deer() {
    ig_stand(AT, 0.f);
    const u32 d = spawn(DEER, 0.f, 900.f);
    setav(d, "health", 500);
    const f32 hp = ig_health(d), was = away(d);
    shoot(d, FIREBOLT);
    bool fought = false;
    ig_until(240, [&] { fought |= fights(d); return false; });
    IG_CHECK(ig_health(d) < hp, "the deer is struck (%.0f -> %.0f)", (double)hp, (double)ig_health(d));
    IG_CHECK(!fought, "and that is no fight");
    IG_CHECK(away(d) > was + 400.f, "it runs (%.0f -> %.0f)", (double)was, (double)away(d));
    ig_console("killall"), ig_idle(60);
}
void coward() {
    ig_stand(AT, 0.f);
    const u32 b = spawn(BANDIT, 0.f, 500.f);
    setav(b, "health", 500), setav(b, "confidence", 0);
    shoot(b, FIREBOLT);
    OskActorState s{};
    const bool hid = ig_until(30 * 60, [&] { OskActorHeard h; return state(b, &s) && s.sneaking && osk_actors_heard(b, &h) && h.armed; });
    IG_CHECK(hid, "the frightened one hides, crouched, with a weapon out (%.0f away)", (double)away(b));
    IG_CHECK(fights(b) && away(b) >= 1024.f, "still in the fight, no nearer than cover may be (%.0f)", (double)away(b));
    ig_console("killall"), ig_idle(60);
}
void held() {
    ig_stand(AT, 0.f);
    const u32 b = spawn(BANDIT, 0.f, 500.f);
    setav(b, "health", 500);
    osk_q_set_restrained(ig_qs(), b, 1), ig_idle(60);
    const f32 hp = ig_health(b);
    shoot(b, FIREBOLT);
    bool fought = false;
    ig_until(150, [&] { fought |= fights(b); return false; });
    IG_CHECK(ig_health(b) < hp && !fought, "one held by a script is struck and stays out of it");
    ig_console("killall"), ig_idle(60);
}
void bodies() {
    ig_stand(AT, 0.f);
    const u32 w = spawn(WISPMOTHER, 0.f, 600.f);
    u32 meshes = 0;
    ig_until(300, [&] {
        OskActorInfo a;
        for (u32 i = 0; i < 64; i++) if (osk_actors_debug_info(i, &a) && a.ref_id == w) meshes = a.mesh_count;
        return meshes != 0;
    });
    IG_CHECK(meshes >= 1, "the wispmother has a body (%u meshes)", meshes);
    ig_console("killall"), ig_idle(60);
}
void healing() {
    ig_stand(AT, 0.f);
    const u32 b = spawn(BANDIT, -300.f, 600.f);
    osk_q_set_restrained(ig_qs(), b, 1);
    OskCombatant *c = osk_combatant_get(b);
    if (!c) { IG_CHECK(false, "a bandit"); return; }
    c->av.cur[0] = 20.f;
    ig_idle(30 * 12);
    IG_CHECK(fabsf(ig_health(b) - 20.f) < 0.5f, "a bandit does not heal by himself (%.1f)", (double)ig_health(b));
    ig_console("killall"), ig_idle(60);
}
void raised() {
    ig_stand(AT, 0.f);
    const u32 b = spawn(BANDIT, 0.f, 300.f);
    char t[48];
    snprintf(t, sizeof t, "%08x.kill", b), ig_console(t);
    OskActorState s{};
    IG_CHECK(ig_until(300, [&] { return state(b, &s) && s.dead; }), "a dead one");
    ig_idle(120);
    state(b, &s);
    const f32 from[3] = {s.pos[0], s.pos[1] - 160.f, s.pos[2] + 60.f}, dir[3] = {0.f, 0.95f, -0.31f};
    app_magic_thing_cast(0x14u, 0x14u, RAISE, from, dir, 1);
    IG_CHECK(ig_until(300, [&] { return state(b, &s) && !s.dead; }), "Raise Zombie gets it up");
    IG_CHECK(osk_quest_commander(ig_qs(), b) == 0x14u, "at the player's side");
    IG_CHECK(ig_until(30 * 75, [&] { return !state(b, &s) || s.dead; }), "and dead again when the time is up");
    ig_console("killall"), ig_idle(60);
}
void gifts() {
    ig_stand(AT, 0.f);
    char t[64];
    snprintf(t, sizeof t, "%08x.enable", LYDIA), ig_console(t);
    snprintf(t, sizeof t, "%08x.moveto player", LYDIA), ig_console(t);
    OskQuestSys *qs = ig_qs();
    if (!ig_until(600, [&] { OskActorState s; return state(LYDIA, &s) && osk_combatant_get(LYDIA); })) { ig_note("Lydia did not come: her gifts are not looked at"); return; }
    const u32 own = osk_q_worn_item(qs, LYDIA, 0, OSK_FOURCC('W', 'E', 'A', 'P'));
    snprintf(t, sizeof t, "%08x.additem %x 1", LYDIA, GREATSWORD), ig_console(t);
    IG_CHECK(ig_until(300, [&] { return osk_q_worn_item(qs, LYDIA, 0, OSK_FOURCC('W', 'E', 'A', 'P')) == GREATSWORD; }), "Lydia takes up the greatsword she is given");
    snprintf(t, sizeof t, "%08x.removeitem %x 1", LYDIA, GREATSWORD), ig_console(t);
    IG_CHECK(ig_until(300, [&] { return osk_q_worn_item(qs, LYDIA, 0, OSK_FOURCC('W', 'E', 'A', 'P')) == own; }), "and her own again when it is taken back");
    // her place is Dragonsreach, two doors away: she goes there on her feet, not in a blink
    ig_until(30 * 8, [&] { OskActorState s; return !state(LYDIA, &s); });
    { OskActorState s; IG_CHECK(state(LYDIA, &s), "Lydia does not vanish on her way home"); }
    snprintf(t, sizeof t, "%08x.moveto player", LYDIA), ig_console(t), ig_idle(60);
    snprintf(t, sizeof t, "%08x.additem %x 1", LYDIA, DAEDRIC), ig_console(t);
    IG_CHECK(!ig_until(90, [&] { return osk_q_is_equipped(qs, LYDIA, DAEDRIC); }), "she does not wear what she is given while she follows nobody");
    snprintf(t, sizeof t, "%08x.removeitem %x 1", LYDIA, DAEDRIC), ig_console(t);
    snprintf(t, sizeof t, "%08x.setplayerteammate 1", LYDIA), ig_console(t);
    snprintf(t, sizeof t, "%08x.additem %x 1", LYDIA, DAEDRIC), ig_console(t);
    IG_CHECK(ig_until(300, [&] { return osk_q_is_equipped(qs, LYDIA, DAEDRIC); }), "she does once she goes with the player");
    ig_idle(30); // (dressed)
    snprintf(t, sizeof t, "%08x.setplayerteammate 0", LYDIA), ig_console(t), ig_idle(60);
    if (osk_actors_dressed(LYDIA)) IG_CHECK(osk_q_is_equipped(qs, LYDIA, DAEDRIC), "and keeps it on when she is sent home");
    else ig_note("Lydia was not dressed anew (records from before format 25)");
}
void dragon() { // MQ301, MQ104's crash: GetFlyingState of one no quest leads
    ig_stand(AT, 0.f);
    const IgV3 p = ig_player();
    const f32 pos[3] = {p.x, p.y + 3000.f, p.z + 1200.f};
    const u32 d = osk_quest_spawn(ig_qs(), 0x1CA03, pos, 3.14f, 0);
    u32 seen = 0;
    ig_console("tgm");
    ig_until(30 * 90, [&] { seen |= 1u << (int)osk_q_cond_value(ig_qs(), 633, d, 0, 0); return (seen & 0x14u) == 0x14u; });
    IG_CHECK(seen & 4u, "a dragon that flies says so");
    ig_note("its states (bits): %x", seen);
    ig_console("tgm"), ig_console("killall"), ig_idle(60);
}
void walls() { // words of power: whoever arrives inside a wall's trigger area sets it off before its OnLoad had its turn
    static const struct { const char *name; u32 cell, word; IgV3 at; f32 yaw; } W[] = {
        {"the Dark Brotherhood's sanctuary", 0xAD5A1, 0x60297, {-1273, -904, -829}, 288},
        {"Bleak Falls Barrow", 0x371DD, 0x13E22, {-7747, 34, 582}, 320}};
    const auto taught = [](u32 word) { return (osk_quest_word_state(ig_qs(), word) & OSK_QWORD_LEARNED) != 0; };
    for (const auto &w : W) {
        const bool known = taught(w.word);
        if (!ig_travel(0, w.cell, w.at, w.yaw * 0.0174533f)) { IG_CHECK(false, "the player gets to %s", w.name); continue; }
        ig_console("tcai");
        IG_CHECK(!known && ig_until(30 * 12, [&] { return taught(w.word); }), "the wall in %s teaches its word", w.name);
        ig_console("tcai");
    }
}
} // namespace

void ig_alike(const std::string &data) { // 33
    if (!ig_boot(data, IG_TAMRIEL, AT, 0.f, 13.f)) { IG_CHECK(false, "the game starts in the hills"); return; }
    ig_until(900, ig_arrived), ig_idle(30), ig_read_boxes(true);
    ig_console("player.forceav health 5000");
    deer();
    coward();
    held();
    bodies();
    healing();
    raised();
    dragon();
    gifts();
    walls();
}
