#ifndef OSK_SIDE_PUZZLE_H
#define OSK_SIDE_PUZZLE_H
#include "app/side_brain.h"
#include "quest/quest_internal.h"
/* The next thing to do at a puzzle whose answer a player knows (or reads up), done with his own hands: how, ref and item of
 * `g`. 0 = none here. */
int side_puzzle(OskQuestSys *qs, u32 quest, s32 stage, OskSideGoal *g);
void side_puzzle_anew(void);
int side_puzzle_leave(u32 cell, u32 ref, int step); /* a lever that stands right (step: asked for a step of the table) */
int side_puzzle_shut_away(OskQuestSys *qs, u32 ref);
int side_puzzle_first(OskQuestSys *qs, u32 cell, OskSideGoal *g);
void side_puzzle_used(u32 ref);
u32 side_puzzle_slab(OskQuestSys *qs, u32 ref);
int side_puzzle_at_once(OskQuestSys *qs, u32 quest);
int side_puzzle_step(OskQuestSys *qs, u32 quest, u32 ref); /* ref is one of the levers it has him use at this stage; 0: he has a step of his own to do first */
u32 side_puzzle_begun(OskQuestSys *qs, u32 quest); /* how many of the quests begun with it are: a step on for it */
/* What the game picks at random (a wayside encounter, one of ten hunts) falls on what is played: every condition still counts. */
int side_house_built(u32 quest); /* a Hearthfire house: 1 nothing more can be made for it, 0 not yet, -1 no house */
void side_puzzle_luck(OskQuestSys *qs, u32 quest);
#endif
