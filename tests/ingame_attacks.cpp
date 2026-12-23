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
        const char *clip = nullptr, *was = nullptr;
        f32 t = 0.f, far = 0.f, from = 0.f, blows = 0.f;
        u32 hits = 0;
        for (int i = 0; i < 30 * 60 && r; i++) {
            if (i % 200 == 0) ig_stand(IgV3{at.x + (i % 400 ? 350.f : 0.f), at.y, at.z}, 0.f); // (so that it has to come up again)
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
