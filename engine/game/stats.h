/* The journal's General Stats page: the original's statistics by name, counted as they happen and saved. Game thread only. */
#ifndef OSK_GAME_STATS_H
#define OSK_GAME_STATS_H

#include <osk/types.h>


#define OSK_STATS_CHUNK OSK_FOURCC('S', 'T', 'A', 'T')

void osk_stat_add(const char *name, s32 n); /* unknown names are ignored */
s32 osk_stat_get(const char *name);
void osk_stat_max(const char *name, s32 v);
/* In the page's order. category 0 general, 1 quest, 2 combat, 3 magic, 4 crafting, 5 crime; -1 past the end */
int osk_stat_at(u32 i, const char **name, s32 *value);
void osk_stats_reset(void);
const s32 *osk_stats_data(u32 *bytes); /* to save */
void osk_stats_load(const void *data, u32 bytes);

/* Typed Combat stat helpers (category 2: People/Animals/Creatures/Undead/Daedra/Automatons/Bunnies Killed,
 * Critical Strikes, Sneak Attacks, Backstabs, Weapons Disarmed, Brawls Won). */
typedef enum OskStatKillKind {
    OSK_STAT_KILL_PERSON = 0,
    OSK_STAT_KILL_ANIMAL,
    OSK_STAT_KILL_CREATURE,
    OSK_STAT_KILL_UNDEAD,
    OSK_STAT_KILL_DAEDRA,
    OSK_STAT_KILL_AUTOMATON,
    OSK_STAT_KILL_BUNNY,
} OskStatKillKind;

void osk_stat_record_kill(OskStatKillKind kind);
void osk_stat_record_hit(int critical, int sneak_attack, int backstab, int disarmed);
void osk_stat_record_brawl_won(void);

#endif
