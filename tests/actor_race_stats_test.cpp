// Racial stats the actors and the player start with (engine/chargen osk_chargen_race_stats): base health / magicka /
// stamina with the racial bonus, unarmed damage (Khajiit claws), resistances, powers, starting spells, skill bonuses,
// vampire variants; and the NPC_ NAM9 -> slider table's shape. No data needed.
#include <cstdio>
#include <cstring>

extern "C" {
#include "chargen/chargen.h"
}

static int g_fail = 0, g_checks = 0;
#define CHECK(c)                                                                          \
    do {                                                                                  \
        g_checks++;                                                                       \
        if (!(c)) { g_fail++; std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } \
    } while (0)

int main() {
    static const char *races[] = {"HighElfRace", "ArgonianRace", "WoodElfRace", "BretonRace", "DarkElfRace",
                                  "ImperialRace", "KhajiitRace", "NordRace", "OrcRace", "RedguardRace"};
    for (const char *r : races) {
        OskCgRaceStats s;
        CHECK(osk_chargen_race_stats_edid(r, &s) == 1);
        CHECK(s.health == 100.f && s.stamina == 100.f && s.magicka == 100.f + s.magicka_bonus);
        CHECK(s.power && s.spells[0] && s.spells[1]);
        CHECK(!std::strcmp(s.spells[0], "Flames") && !std::strcmp(s.spells[1], "Healing"));
        int tens = 0, fives = 0, sum = 0;
        for (int i = 0; i < OSK_CG_RACE_SKILLS; i++) {
            CHECK(s.skills[i].skill != nullptr);
            tens += s.skills[i].bonus == 10;
            fives += s.skills[i].bonus == 5;
            sum += s.skills[i].bonus;
        }
        CHECK(tens == 1 && fives == 5 && sum == 35);
        CHECK(s.height[0] > 0.8f && s.height[0] < 1.2f && s.height[1] > 0.8f && s.height[1] < 1.2f);
        CHECK(s.unarmed_reach > 0.f && s.unarmed_damage > 0.f);
    }
    OskCgRaceStats he, kh, nd, ar, br, nv, un;
    CHECK(osk_chargen_race_stats_edid("HighElfRace", &he) && he.magicka == 150.f && he.magicka_bonus == 50.f);
    CHECK(osk_chargen_race_stats_edid("KhajiitRace", &kh) && kh.claws && kh.night_eye);
    CHECK(osk_chargen_race_stats_edid("NordRace", &nd) && nd.resist_frost == 50.f && nd.magicka == 100.f);
    CHECK(kh.unarmed_damage == nd.unarmed_damage + 15.f);  // claws
    CHECK(osk_chargen_race_stats_edid("ArgonianRace", &ar) && ar.water_breathing && ar.resist_disease == 50.f);
    CHECK(osk_chargen_race_stats_edid("BretonRace", &br) && br.resist_magic == 25.f);
    CHECK(osk_chargen_race_stats_edid("NordRaceVampire", &nv) && nv.resist_frost == 50.f);  // vampire variant
    CHECK(!std::strcmp(nv.power, nd.power));
    CHECK(osk_chargen_race_stats_edid("nordrace", &nv) == 1);  // EDIDs are case-insensitive
    CHECK(osk_chargen_race_stats_edid("DremoraRace", &un) == 0 && un.health == 100.f && un.magicka == 100.f);
    CHECK(osk_chargen_race_stats_edid(nullptr, &un) == 0);

    // NAM9: one entry per face morph; every slider-mapped entry has a sign of +-1, unmapped ones 0
    int mapped = 0;
    for (unsigned i = 0;; i++) {
        int sl = -2, sg = -2;
        if (!osk_cg_nam9_map(i, &sl, &sg)) break;
        CHECK(sl >= -1);
        CHECK(sl < 0 ? sg == 0 || sg == 1 || sg == -1 : sg == 1 || sg == -1);
        mapped += sl >= 0;
        CHECK(i < 64);
    }
    CHECK(mapped > 10);
    std::printf("test_actor_race_stats: %d checks, %d failures\n", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
