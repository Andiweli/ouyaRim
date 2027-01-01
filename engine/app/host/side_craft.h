#ifndef OSK_SIDE_CRAFT_H
#define OSK_SIDE_CRAFT_H
#include <osk/types.h>
/* Makes (or improves) `form`, 0 = any potion, at this workbench through the crafting menu. 1 = done. */
#define SIDE_CRAFT_NEXT 0xFFFFFFFFu /* as `form`: the next thing it offers that he has not made yet (a house, part by part) */
int side_craft(const char *root, u32 furniture, u32 form);
int side_craft_last(void); /* whether something came of the last time */
#endif
