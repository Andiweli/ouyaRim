// tests/ingame_attacks.cpp: every kind strikes with the clips its behaviour graph has for its attacks (osk/anim_attacks.h),
// they carry it to whom it strikes, and its blows land.
#include "ingame_harness.h"
#include <cmath>
#include <cstring>
#include <map>
#include <set>
#include <string>
extern "C" {
#include "actor/actor.h"
#include "combat/combat.h"
}

static const struct { u32 base; const char *what; unsigned clips; bool leaps; } kKinds[] = {
    {0x00023ABEu, "wolf", 3, true},      {0x00023AABu, "giant frostbite spider", 3, false}, {0x00023AAEu, "giant", 3, true},
    {0x00023A8Au, "bear", 2, true},      {0x00023AB5u, "sabre cat", 2, true},              {0x00023ABAu, "troll", 3, true},
    {0x000A5600u, "chaurus", 2, true},  {0x00023AA7u, "frost atronach", 2, false},        {0x00023AB3u, "ice wraith", 2, false},
    {0x00023AB9u, "spriggan", 2, true},      {0x00023AB7u, "skeever", 2, true},             {0x0010EC86u, "dwarven spider", 2, true},
    {0x0010EC89u, "dwarven sphere", 2, true}, {0x0010F9B9u, "dwarven centurion", 2, true},
    {0x0001BCD8u, "bandit", 3, true},
};

void ig_attacks(const std::string &data) { // 25
    const IgV3 at = {4000.f, -20000.f, -5215.f};
    if (!ig_boot(data, IG_TAMRIEL, at, 0.f, 13.f)) { IG_CHECK(false, "the game starts in the hills"); return; }
    ig_until(900, ig_arrived), ig_idle(60);
    ig_console("tgm"), ig_console("killall"), ig_read_boxes(true);
    for (const auto &k : kKinds) {
        ig_stand(at, 0.f);
        const f32 p[3] = {at.x - 700.f, at.y, at.z + 60.f}; // (north of there lies a boulder)
        const u32 r = osk_quest_spawn(ig_qs(), k.base, p, 3.14159f, 0);
        std::map<std::string, int> seen;
        osk_quest_actor_combat_state(ig_qs(), r, 0x14u, 1); // (a giant would only threaten for a while)
        const char *clip = nullptr, *was = nullptr;
        f32 t = 0.f, far = 0.f, from = 0.f, blows = 0.f;
        u32 hits = 0;
        for (int i = 0; i < 30 * 60 && r; i++) {
            if (i % 200 == 0 && !getenv("IG_RATE")) ig_stand(IgV3{at.x + (i % 400 ? 350.f : 0.f), at.y, at.z}, 0.f); // (so that it has to come up again)
            const u32 h0 = osk_app_combat_info()->hits_taken;
            ig_step(OskInput{});
            hits += osk_app_combat_info()->hits_taken - h0;
            OskActorState s;
            if (!osk_actors_get_loaded(r, &s)) continue;
            const f32 d = std::hypot(s.pos[0] - ig_player().x, s.pos[1] - ig_player().y);
            if (!osk_actors_attack_now(r, &clip, &t)) { was = nullptr; continue; }
            if (clip != was) seen[clip ? clip : "(plain)"]++, from = d, was = clip, blows += 1.f;
            far = std::fmax(far, from - d);
            if (OskCombatant *c = osk_combatant_get(r)) c->av.cur[2] = 500.f;
        }
        std::string all;
        for (auto &e : seen) all += (all.empty() ? "" : ", ") + e.first + " x" + std::to_string(e.second);
        IG_CHECK(seen.size() >= k.clips && hits > 0, "%s: %s; %u blows land", k.what, all.c_str(), hits);
        IG_CHECK(!k.leaps || far > 40.f, "%s: a blow carries it %.0f units on", k.what, (double)far);
        ig_console("killall"), ig_idle(40);
    }
}

// Who only minds who comes near (AIDT's three radii) threatens first: a giant 600 off (750 is its middle ring) three times in
// 10 seconds, with its own clip, and comes after 15; one at 900 for ever; a bandit before a camp says so. A blow in the air is enough.
void ig_threats(const std::string &data) { // 31
    const IgV3 at = {4000.f, -20000.f, -5215.f};
    if (!ig_boot(data, IG_TAMRIEL, at, 0.f, 13.f)) { IG_CHECK(false, "the game starts in the hills"); return; }
    ig_until(900, ig_arrived), ig_idle(60);
    ig_console("tgm"), ig_console("killall"), ig_read_boxes(true);
    const struct { u32 base; f32 off, wait; bool swings; f32 from, to; const char *what; } kTries[] = {
        {0x00023AAEu, 600.f, 25.f, false, 14.f, 18.f, "a giant 600 off"},
        {0x00023AAEu, 900.f, 25.f, false, -1.f, 0.f, "a giant 900 off"},
        {0x00023AAEu, 250.f, 6.f, false, 0.f, 1.5f, "a giant 250 off"},
        {0x000B6FCDu, 700.f, 25.f, false, 14.f, 18.f, "a bandit of a camp 700 off"},
        {0x000B6FCDu, 700.f, 14.f, true, 6.5f, 9.f, "a bandit of a camp, a sword swung at 7 s"},
    };
    ig_arm(IG_SWORD);
    for (const auto &k : kTries) {
        ig_stand(at, -1.57f);
        const f32 p[3] = {at.x - k.off, at.y, at.z + 60.f}; // (north of there lies a boulder)
        const u32 r = osk_quest_spawn(ig_qs(), k.base, p, 1.57f, 0);
        f32 began = -1.f, came = -1.f;
        u32 threats = 0;
        for (int i = 0; i < (int)(k.wait * 30.f) && r && came < 0.f; i++) {
            const OskCombatant *c = osk_combatant_get(r);
            const f32 before = c ? c->threat_t : 0.f, t = began < 0.f ? 0.f : (f32)i / 30.f - began;
            OskInput in{};
            if (k.swings && t > 7.f && t < 7.2f) in.buttons = OSK_BTN_R, in.pressed = t < 7.04f ? (u32)OSK_BTN_R : 0u;
            ig_step(in);
            c = osk_combatant_get(r);
            if (!c) continue;
            if (began < 0.f && (c->threatens || c->flags & OSK_CBT_F_IN_COMBAT)) began = (f32)i / 30.f;
            threats += c->threatens && c->threat_t < before;
            if (c->flags & OSK_CBT_F_IN_COMBAT) came = (f32)i / 30.f - began;
        }
        const bool ok = k.from < 0.f ? came < 0.f && threats >= 4 : came >= k.from && came <= k.to;
        IG_CHECK(ok, "%s: %u threats, attacks after %.1f s (-1: never)", k.what, threats, (double)came);
        ig_console("killall"), ig_idle(40);
    }
}

// Guards: who has a shield raises it when somebody with a weapon is near (TESV.exe 0x7f4bf0), holds it for seconds, takes blows on it, and
// strikes and bashes from behind it; who looks away or stands far off is not guarded against.
void ig_guards(const std::string &data) { // 26
    const IgV3 at = {4000.f, -20000.f, -5215.f};
    if (!ig_boot(data, IG_TAMRIEL, at, 0.f, 13.f)) { IG_CHECK(false, "the game starts in the hills"); return; }
    ig_until(900, ig_arrived), ig_idle(60);
    ig_console("tgm"), ig_console("killall"), ig_read_boxes(true);
    ig_arm(IG_SWORD);
    const f32 p[3] = {at.x - 400.f, at.y, at.z + 60.f};
    const u32 r = osk_quest_spawn(ig_qs(), 0x0003DE8Au, p, 1.57f, 0); // EncBandit01Melee1HTankNordM: a shield, combat style csHumanTankLvl1
    auto run = [&](bool looks, bool swings, int frames, f32 *guarded, int *raised, int *bashes, int *taken) {
        int up = 0, was = 0;
        *raised = *bashes = *taken = 0;
        for (int i = 0; i < frames; i++) {
            OskActorState s;
            if (!osk_actors_get_loaded(r, &s)) { ig_step(OskInput{}); continue; }
            const IgV3 me = ig_player();
            const f32 k = looks ? 1.f : -1.f;
            OskInput in{};
            if (swings && i % 45 < 3) in.buttons = OSK_BTN_R, in.pressed = i % 45 ? 0u : (u32)OSK_BTN_R;
            ig_step_at(IgV3{me.x + k * (s.pos[0] - me.x), me.y + k * (s.pos[1] - me.y), s.pos[2] + 90.f}, in);
            if (OskCombatant *c = osk_combatant_get(r)) c->av.cur[0] = c->av.base[0] = 5000.f, c->av.cur[2] = 500.f;
            const int now = osk_actors_is_blocking(r);
            OskActorCombatInfo ci;
            *raised += now && !was, up += now, was = now;
            static u8 tac, hit;
            if (osk_actors_combat_info(r, &ci)) *bashes += ci.tactic == OSK_TACTIC_BASH && tac != OSK_TACTIC_BASH, *taken += ci.guard_hit && !hit, tac = ci.tactic, hit = ci.guard_hit;
        }
        *guarded = (f32)up / (f32)frames;
    };
    f32 g;
    int n, b, t;
    IG_CHECK(ig_until(900, [&] { OskActorState s; return osk_actors_get_loaded(r, &s) && std::hypot(s.pos[0] - ig_player().x, s.pos[1] - ig_player().y) < 220.f; }), "a bandit with a shield comes");
    run(true, false, 40 * 60, &g, &n, &b, &t);
    IG_CHECK(g > 0.2f && n > 1, "facing somebody he guards himself: %.0f%% of the time, raised it %d times, bashed %d times", (double)g * 100., n, b);
    run(false, false, 10 * 60, &g, &n, &b, &t); // (what is up stays up for its time)
    run(false, false, 20 * 60, &g, &n, &b, &t);
    IG_CHECK(n <= 1, "behind somebody's back he does not: raised it %d times", n);
    run(true, true, 30 * 60, &g, &n, &b, &t);
    IG_CHECK(t > 0, "he takes %d blows on his shield, guards himself %.0f%% of the time", t, (double)g * 100.);
}
