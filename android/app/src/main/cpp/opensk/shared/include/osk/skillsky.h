/* skillsky.osk: the sky behind the skills screen (tools/oskc/main_skillsky.cpp -> engine/ui/ui_swf_skills.c). One header,
 * then the pictures (swizzled BC3). Angles run clockwise from skill 0 (Enchanting), one skill every 20 degrees. */
#ifndef OSK_SKILLSKY_H
#define OSK_SKILLSKY_H

#include <osk/types.h>
#include <osk/le_begin.h>

#define OSK_SKILLSKY_MAGIC 0x594B5353u /* 'SSKY' */
#define OSK_SKILLSKY_VERSION 1u
#define OSK_SKILLSKY_TURN 4000.0f /* picture columns in one turn; the rest repeat the first ones */
#define OSK_SKILLSKY_TOP 0.64f    /* top and bottom row: up per unit away */
#define OSK_SKILLSKY_BOTTOM (-0.48f)
enum { OSK_SKILLSKY_SKY, OSK_SKILLSKY_ART, OSK_SKILLSKY_STAR, OSK_SKILLSKY_IMAGES };

typedef struct OskSkillArt { f32 th0, th1, t0, t1, u0, v0, u1, v1; } OskSkillArt; /* where it hangs, and in the picture */
typedef struct OskSkillSkyHeader {
    u32 magic, version, size, pad;
    struct { u32 w, h, at, bytes; } image[OSK_SKILLSKY_IMAGES];
    OskSkillArt art[18];
} OskSkillSkyHeader;

#include <osk/le_end.h>

#endif
