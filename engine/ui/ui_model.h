/* The 3D model a menu shows: the selected item in the inventory and container menus, a spell's sign in the magic
 * menu. Placed as Skyrim places it (ui_records.osk 'INVM'); drawn after the backdrop and before the movie. Without
 * that table nothing is shown. Game thread. */
#ifndef OSK_UI_MODEL_H
#define OSK_UI_MODEL_H

#include <osk/records_ui.h>

#include "common/draw.h"
#include "platform/input.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Once a frame after osk_ui_swf_tick: which model, the right stick turns it, keeps it streaming. game: the frame's view;
 * the light around the player falls on the item too. */
void osk_ui_model_tick(const OskInput *in, const OskFrameView *game, f32 dt);
/* What to draw, as osk_gfx_submit takes it. 0 = nothing (or not loaded yet). */
int osk_ui_model_alone(void); /* 1 = it stands on black (the title), nothing else behind it */
int osk_ui_model_draws(const OskFrameView **view, OskDrawList **list);

/* The camera of the item menus, and an item's object -> world matrix in front of it (turn: 3x3, row-major). */
typedef struct OskUiModelPlace { f32 pos[3], scale; } OskUiModelPlace;
void osk_ui_model_camera(OskFrameView *v);
void osk_ui_model_matrix(const OskRecInvm *m, const OskUiModelPlace *p, const f32 turn[9], f32 out[12]);
/* The matrix of a submesh that faces the viewer, in a model standing at `world`. */
void osk_ui_model_face(const OskRecInvmFace *f, const f32 world[12], f32 out[12]);

#ifdef __cplusplus
}
#endif
#endif
