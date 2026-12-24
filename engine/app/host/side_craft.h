#ifndef OSK_SIDE_CRAFT_H
#define OSK_SIDE_CRAFT_H
#include <osk/types.h>
/* Makes (or improves) `form`, 0 = any potion, at this workbench through the crafting menu. 1 = done. */
int side_craft(const char *root, u32 furniture, u32 form);
#endif
