/* The shadows that people and beasts throw: each body is a few rounded parts along its bones; what they keep the sun from is
 * marked in the stencil buffer and darkened in one go. Nothing is drawn twice.
 * Exteriors only; they fall on what stands still, not on other bodies. */
#ifndef OSK_MOVER_SHADOWS_H
#define OSK_MOVER_SHADOWS_H

#include "common/draw.h"

void osk_mover_shadows_set(int on);
/* After the actors' and the player's draws were built: sets list->shadow (frame memory), or NULL. */
void osk_mover_shadows_build(const OskFrameView *v, const f32 player_pos[3], int player_casts, OskDrawList *list);
/* Of the last build: parts, triangles, microseconds. */
void osk_mover_shadows_stats(u32 *caps, u32 *tris, u32 *us);

#endif
