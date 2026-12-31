/* A screen of another shape than 16:9 (Amiga). The world fills it. The interface has its 960 x 544 in the 16:9 area in the middle,
 * as large as it fits: OSK_PART_X and _Y say how much of the screen that is, 1 and 1 on a 16:9 screen. */
#ifndef OSK_GFX_SCREEN_H
#define OSK_GFX_SCREEN_H

#ifdef OSK_AMIGA
extern float osk_am_part[2]; /* amiga/screen_amiga.c */
#define OSK_PART_X osk_am_part[0]
#define OSK_PART_Y osk_am_part[1]
#else
#define OSK_PART_X 1.f
#define OSK_PART_Y 1.f
#endif
#define OSK_SCREEN_ASPECT ((960.f / 544.f) * (OSK_PART_Y / OSK_PART_X)) /* width by height */
/* the edges of the screen, in the interface's pixels */
#define OSK_SCREEN_X0 (480.f - 480.f / OSK_PART_X)
#define OSK_SCREEN_X1 (480.f + 480.f / OSK_PART_X)
#define OSK_SCREEN_Y0 (272.f - 272.f / OSK_PART_Y)
#define OSK_SCREEN_Y1 (272.f + 272.f / OSK_PART_Y)
#endif
