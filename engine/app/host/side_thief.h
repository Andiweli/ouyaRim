#ifndef OSK_SIDE_THIEF_H
#define OSK_SIDE_THIEF_H
#include "app/side_brain.h"
#include "quest/quest_internal.h"
/* The test player as a thief. 0 = nothing here for him. */
int side_steal(OskQuestSys *qs, u32 quest, s32 stage, OskSideGoal *g); /* goods out of a city's houses */
int side_rob(OskQuestSys *qs, u32 quest, OskSideGoal *g);              /* what the quest wants out of somebody's pocket */
#endif
