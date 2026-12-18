#include "game/stats.h"

#include <string.h>

static const struct {
    const char *name;
    u8 cat;
} k_stats[] = {
    {"Locations Discovered", 0}, {"Dungeons Cleared", 0}, {"Days Passed", 0}, {"Hours Slept", 0}, {"Hours Waiting", 0},
    {"Standing Stones Found", 0}, {"Gold Found", 0}, {"Most Gold Carried", 0}, {"Chests Looted", 0}, {"Skill Increases", 0},
    {"Skill Books Read", 0}, {"Food Eaten", 0}, {"Training Sessions", 0}, {"Books Read", 0}, {"Horses Owned", 0}, {"Houses Owned", 0},
    {"Stores Invested In", 0}, {"Barters", 0}, {"Persuasions", 0}, {"Bribes", 0}, {"Intimidations", 0}, {"Diseases Contracted", 0},
    {"Days as a Vampire", 0}, {"Days as a Werewolf", 0}, {"Necks Bitten", 0}, {"Vampirism Cures", 0}, {"Werewolf Transformations", 0},
    {"Mauls", 0},
    {"Quests Completed", 1}, {"Misc Objectives Completed", 1}, {"Main Quests Completed", 1}, {"Side Quests Completed", 1},
    {"The Companions Quests Completed", 1}, {"College of Winterhold Quests Completed", 1}, {"Thieves' Guild Quests Completed", 1},
    {"The Dark Brotherhood Quests Completed", 1}, {"Civil War Quests Completed", 1}, {"Daedric Quests Completed", 1},
    {"Questlines Completed", 1},
    {"People Killed", 2}, {"Animals Killed", 2}, {"Creatures Killed", 2}, {"Undead Killed", 2}, {"Daedra Killed", 2}, {"Automatons Killed", 2},
    {"Critical Strikes", 2}, {"Sneak Attacks", 2}, {"Backstabs", 2}, {"Weapons Disarmed", 2}, {"Brawls Won", 2}, {"Bunnies Slaughtered", 2},
    {"Spells Learned", 3}, {"Dragon Souls Collected", 3}, {"Words Of Power Learned", 3}, {"Words Of Power Unlocked", 3},
    {"Shouts Learned", 3}, {"Shouts Unlocked", 3}, {"Shouts Mastered", 3}, {"Times Shouted", 3},
    {"Soul Gems Used", 4}, {"Souls Trapped", 4}, {"Magic Items Made", 4}, {"Weapons Improved", 4}, {"Weapons Made", 4}, {"Armor Improved", 4},
    {"Armor Made", 4}, {"Potions Mixed", 4}, {"Potions Used", 4}, {"Poisons Mixed", 4}, {"Poisons Used", 4}, {"Ingredients Harvested", 4},
    {"Ingredients Eaten", 4}, {"Nirnroots Found", 4}, {"Wings Plucked", 4},
    {"Total Lifetime Bounty", 5}, {"Largest Bounty", 5}, {"Locks Picked", 5}, {"Pockets Picked", 5}, {"Items Pickpocketed", 5},
    {"Times Jailed", 5}, {"Days Jailed", 5}, {"Fines Paid", 5}, {"Items Stolen", 5}, {"Assaults", 5}, {"Murders", 5}, {"Horses Stolen", 5},
    {"Trespasses", 5},
};
#define N OSK_ARRAY_COUNT(k_stats)
static s32 g_v[N];

static int same(const char *a, const char *b) {
    for (; *a && *b; a++, b++) {
        char x = *a, y = *b;
        if (x >= 'A' && x <= 'Z') x = (char)(x + 32);
        if (y >= 'A' && y <= 'Z') y = (char)(y + 32);
        if (x != y) return 0;
    }
    return *a == *b;
}
static int find(const char *name) {
    for (u32 i = 0; name && i < N; i++)
        if (same(k_stats[i].name, name)) return (int)i;
    return -1;
}
void osk_stat_add(const char *name, s32 n) {
    int i = find(name);
    if (i >= 0) g_v[i] += n;
}
void osk_stat_max(const char *name, s32 v) {
    int i = find(name);
    if (i >= 0 && v > g_v[i]) g_v[i] = v;
}
s32 osk_stat_get(const char *name) {
    int i = find(name);
    return i >= 0 ? g_v[i] : 0;
}
int osk_stat_at(u32 i, const char **name, s32 *value) {
    if (i >= N) return -1;
    *name = k_stats[i].name;
    *value = g_v[i];
    return k_stats[i].cat;
}
void osk_stats_reset(void) { memset(g_v, 0, sizeof g_v); }
const s32 *osk_stats_data(u32 *bytes) {
    *bytes = sizeof g_v;
    return g_v;
}
void osk_stats_load(const void *data, u32 bytes) {
    osk_stats_reset();
    if (data) memcpy(g_v, data, bytes < sizeof g_v ? bytes : sizeof g_v);
}

void osk_stat_record_kill(OskStatKillKind kind) {
    static const char *const kNames[] = {
        "People Killed", "Animals Killed", "Creatures Killed", "Undead Killed",
        "Daedra Killed", "Automatons Killed", "Bunnies Slaughtered",
    };
    if ((u32)kind < OSK_ARRAY_COUNT(kNames)) osk_stat_add(kNames[kind], 1);
}

void osk_stat_record_hit(int critical, int sneak_attack, int backstab, int disarmed) {
    if (critical) osk_stat_add("Critical Strikes", 1);
    if (sneak_attack) osk_stat_add("Sneak Attacks", 1);
    if (backstab) osk_stat_add("Backstabs", 1);
    if (disarmed) osk_stat_add("Weapons Disarmed", 1);
}

void osk_stat_record_brawl_won(void) {
    osk_stat_add("Brawls Won", 1);
}
