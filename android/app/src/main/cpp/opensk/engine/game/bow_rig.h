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

/* The game's behaviour graph (1hm_behavior, Bow_AttackRootBehavior) over the Bow_DrawLight clip, whose time action_t of
 * OSK_BODY_ACT_BOW_DRAW is: the arrow is taken and put on the string at the clip's own speed (twice it with Quick Shot),
 * then the string is pulled at the weapon's. It is let go from InitiateWinBegin on (a button let go before is remembered),
 * and AttackWinStart of the release takes the next press. */
#define OSK_BOW_ARROW_S 0.3f   /* arrowAttach */
#define OSK_BOW_NOCKED_S 0.8f  /* bowDrawStart */
#define OSK_BOW_LET_GO_S 1.0f  /* InitiateWinBegin */
#define OSK_BOW_FLIES_S 0.0333f /* Bow_Release arrowRelease; crouched and in the first person 0.0667 */
#define OSK_BOW_FLIES_LATE_S 0.0667f
/* CrossBow_Release: one clip of 2.8333 s from the shot to the crossbow spanned again, at the weapon's speed or 1.3 with Quick
 * Shot (the ability's 30%): arrowRelease, the sound of the crank, arrowAttach. The shot is its first 0.2 s, the rest the reload. */
#define OSK_XBOW_FLIES_S 0.1333f
#define OSK_XBOW_LOOSE_S 0.2f
#define OSK_XBOW_BOLT_S 0.5333f
#define OSK_XBOW_RELOAD_S 2.6333f /* at weapon speed 1 */
#define OSK_BOW_AGAIN_S 0.58f  /* Bow_Release AttackWinStart */
#define OSK_BOW_DRAW_S 1.6667f /* bowDrawn */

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
/* 0 a bow, 1 the bound bow, 2 a crossbow, 3 a dwarven crossbow (each has clips of its own). A crossbow at REST or HOLD is
 * spanned; RELEASE lets the bolt go and leaves it slack; DRAW spans it. */
int osk_bow_kind(const OskBowSkin *s);
/* How far the string is from its rest, in units along the bow's own axes (tests). */
f32 osk_bow_string_pull(const OskBowSkin *s, OskBowState st, f32 t);

#ifdef __cplusplus
}
#endif
#endif
