// Plays the real engine on the real converted Skyrim data: a dungeon, a town, the shops at night, the quest lines. See
// ingame_harness.h for how and for what a KNOWN_GAP is; scripts/ingame_parity_test.py runs it and sums it up.
//   test_ingame_quests_parity [--scenario N]... [--data DIR]
// The data: --data, $OSK_INGAME_DATA, ~/OpenSK-Vita-data. Without any: SKIP, and 0.
#include "ingame_harness.h"

#include <sys/stat.h>

#include <algorithm>
#include <iterator>

void ig_dungeon(const std::string &data);  // 1 Bleak Falls Barrow
void ig_town(const std::string &data);     // 2 Riverwood
void ig_whiterun(const std::string &data); // 3 Whiterun, its shops at night
void ig_quests(const std::string &data);   // 4 the quest lines
void ig_ranged(const std::string &data);   // 13 bows and staffs
void ig_grab(const std::string &data);     // 14 carrying things, dragging bodies
void ig_water(const std::string &data);    // 15 swimming
void ig_horses(const std::string &data);   // 16 riding
void ig_stables(const std::string &data);  // 17 a horse bought, stolen, given
void ig_own_horse(const std::string &data); // 18 it waits, goes home, dies; saves
void ig_carriage(const std::string &data); // 19 a carriage to another town
void ig_orders(const std::string &data);   // 20 a follower is told what to do
void ig_werewolf(const std::string &data); // 21 the player as a werewolf
void ig_disarm(const std::string &data);   // 22 weapons out of hands, people who run
void ig_steps(const std::string &data);    // 23 steps to every side
void ig_effects(const std::string &data);  // 24 what blows and spells carry
void ig_attacks(const std::string &data);  // 25 every kind's attacks
void ig_guards(const std::string &data);   // 26 shields and guards
void ig_threats(const std::string &data);  // 31 creatures and camps that threaten before they attack
void ig_shot_shown(const std::string &data); // 32 the camera that goes with a killing arrow
void ig_vampire(const std::string &data);  // 27 vampirism
void ig_ways(const std::string &data);     // 28 a wall that swings, ramps steep for a few steps
void ig_finish(const std::string &data);   // 30 finishing moves
void ig_alike(const std::string &data);    // 33 what the side-by-side check found
void ig_rest(const std::string &data);     // 34 animals at their idle markers
void ig_gates(const std::string &data);    // 35 gates across saved games
void ig_brawl(const std::string &data);    // 29 a fist fight with a mage
void ig_mages(const std::string &data);    // 5 mages fight with spells
void ig_combat(const std::string &data); // 6 blows, bars, what comes back
void ig_character(const std::string &data); // 7 items' worth, the enchanting table
void ig_guild(const std::string &data); // 8 planting, quest items, the kidnapping
void ig_menus(const std::string &data);    // 9 the menus over the game, and when it saves
void ig_placed(const std::string &data);   // 10 things quests make and put somewhere
void ig_voices(const std::string &data);   // 11 people all over Skyrim are heard
void ig_gate(const std::string &data);     // 12 into Whiterun the first time

// (a number may be missing: its scenario is on another branch)
static const struct { int n; const char *name; void (*run)(const std::string &); } k_scenario[] = {
    {1, "Bleak Falls Barrow", ig_dungeon}, {2, "Riverwood", ig_town}, {3, "Whiterun and night shops", ig_whiterun}, {4, "quest lines", ig_quests},
    {5, "mages", ig_mages}, {6, "combat", ig_combat}, {7, "items' worth and enchanting", ig_character}, {8, "guild work", ig_guild}, {9, "menus and saves", ig_menus}, {10, "placed things", ig_placed}, {11, "voices", ig_voices}, {12, "Whiterun's gate", ig_gate}, {13, "bows and staffs", ig_ranged}, {14, "carrying", ig_grab}, {15, "swimming", ig_water}, {16, "horses", ig_horses}, {17, "horses to buy", ig_stables}, {18, "one's own horse", ig_own_horse}, {19, "carriages", ig_carriage}, {20, "a follower's orders", ig_orders}, {21, "the werewolf", ig_werewolf}, {22, "disarmed, frightened", ig_disarm}, {23, "steps to every side", ig_steps}, {24, "what blows and spells carry", ig_effects}, {25, "every kind's attacks", ig_attacks}, {26, "guards", ig_guards}, {27, "vampirism", ig_vampire}, {28, "ways out", ig_ways}, {29, "a brawl", ig_brawl}, {30, "finishing moves", ig_finish}, {31, "who warns first", ig_threats}, {32, "an arrow's flight", ig_shot_shown}, {33, "as the original", ig_alike}, {34, "animals at rest", ig_rest}, {35, "gates and saves", ig_gates}};

static bool has(const std::string &p) { struct stat st; return stat(p.c_str(), &st) == 0; }

int main(int argc, char **argv) {
    std::string data;
    std::vector<int> which;
    for (int i = 1; i < argc; i++) {
        if (!std::strcmp(argv[i], "--scenario") && i + 1 < argc) which.push_back(std::atoi(argv[++i]));
        else if (!std::strcmp(argv[i], "--data") && i + 1 < argc) data = argv[++i];
        else {
            std::fprintf(stderr, "usage: %s [--scenario N]... [--data DIR]\n", argv[0]);
            return 2;
        }
    }
    if (data.empty() && std::getenv("OSK_INGAME_DATA")) data = std::getenv("OSK_INGAME_DATA");
    if (data.empty()) data = std::string(std::getenv("HOME") ? std::getenv("HOME") : ".") + "/OpenSK-Vita-data";
    if (data.back() != '/') data += '/';
    for (const char *need : {"records.osk", "interiors.osk", "world_tamriel.osk", "scripts.osk", "quest_ai.osk"})
        if (!has(data + need)) {
            std::printf("SKIP: no converted Skyrim data (%s%s is not there): tools/convert_all.py makes it\n", data.c_str(), need);
            return 0;
        }
    if (which.empty())
        for (const auto &s : k_scenario) which.push_back(s.n);
    int bad = 0;
    for (int n : which) {
        const auto *sc = std::find_if(std::begin(k_scenario), std::end(k_scenario), [&](const auto &s) { return s.n == n; });
        if (sc == std::end(k_scenario)) {
            std::fprintf(stderr, "no scenario %d\n", n);
            return 2;
        }
        g_ig = IgTally();
        std::printf("SCENARIO %d: %s (%s)\n", n, sc->name, data.c_str());
        sc->run(data);
        ig_shutdown();
        std::printf("RESULT scenario=%d pass=%d fail=%d gaps=%d closed=%d\n", n, g_ig.pass, g_ig.fail, g_ig.gaps, g_ig.closed);
        std::fflush(stdout);
        bad += g_ig.fail != 0 || !g_ig.pass;
    }
    return bad ? 1 : 0;
}
