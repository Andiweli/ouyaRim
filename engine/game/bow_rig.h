/* engine/game/bow_rig: bows that bend. A bow is skinned to a little skeleton of its own (the two limbs and the string), which
 * the game moves with clips of its own while an archer draws and lets go (meshes/weapons/bow, behaviors/bowbehavior.hkx;
 * the bound bow has its own set). bows.osk holds the skeletons, the clips and the skinned bows (osk/skin.h OSK_BOW_SKIN_KEY).
 * The player (player_body.c) and the archers (actor.c) share this. Without bows.osk every osk_bow_skin is NULL and a bow is
 * drawn as it always was, stiff. */
#ifndef OSK_GAME_BOW_RIG_H
#define OSK_GAME_BOW_RIG_H

#include <osk/types.h>

#ifdef __cplusplus
extern "C" {
#endif

/* What the string does. The clips keep time with the archer's own (Bow_DrawLight, Bow_IdleDrawn, Bow_Release). */
typedef enum OskBowState {
    OSK_BOW_REST = 0,
    OSK_BOW_DRAW,    /* t: the archer's clip time, 0 .. 1.667 */
    OSK_BOW_HOLD,    /* drawn to the ear */
    OSK_BOW_RELEASE, /* t: since the string was let go */
} OskBowState;

typedef struct OskBowSkin OskBowSkin;

/* Mounts <data_root>bows.osk and reads the skeletons, clips and bone tables (load time; some 100 KB). Again: no-op. */
void osk_bow_rig_init(const char *data_root);
void osk_bow_rig_shutdown(void);
/* The bending twin of a bow by its rigid mesh's key; NULL = it has none. */
const OskBowSkin *osk_bow_skin(u64 rigid_key);
/* Its mesh (osk_res_mesh_acquire). */
u64 osk_bow_skin_mesh(const OskBowSkin *s);
/* This frame's bones (frame memory), 3x4 each, NULL when there is no memory. `ease` 0..1: how much of the rest pose is
 * mixed in (a bow lowered undrawn). */
const f32 *osk_bow_palette(const OskBowSkin *s, OskBowState st, f32 t, f32 ease);
/* The bones of submesh sm within that palette. */
const f32 *osk_bow_submesh_bones(const OskBowSkin *s, const f32 *palette, u32 sm);
/* How far the string is from its rest, in units along the bow's own axes (tests). */
f32 osk_bow_string_pull(const OskBowSkin *s, OskBowState st, f32 t);

#ifdef __cplusplus
}
#endif
#endif
