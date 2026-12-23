#ifndef OSK_SIDE_PUZZLE_H
#define OSK_SIDE_PUZZLE_H
#include "app/side_brain.h"
#include "quest/quest_internal.h"
/* The next thing to do at a puzzle whose answer a player knows (or reads up), done with his own hands: how, ref and item of
 * `g`. 0 = none here. */
int side_puzzle(OskQuestSys *qs, u32 quest, s32 stage, OskSideGoal *g);
#endif
