/* Loading screens: one of Skyrim's (ui_records.osk 'LSCR') while the app changes places: its model on black, its tip and
 * the player's level in the loadingmenu movie. Without the table, the model or the movie that part is left out. */
#ifndef OSK_UI_LOADING_H
#define OSK_UI_LOADING_H

#include "ui/ui.h"

#ifdef __cplusplus
extern "C" {
#endif

enum { OSK_UI_LOAD_NONE = 0, OSK_UI_LOAD_SOON /* fading out: the model comes in */, OSK_UI_LOAD_ON, OSK_UI_LOAD_OVER /* fading in */ };
/* Every frame before osk_ui_swf_tick. A menu being open hides it. Returns 1 while it has the screen. */
int osk_ui_loading_tick(int state, OskInput *in, const OskUiContext *ctx, f32 dt);

void osk_ui_loading_next(u32 lscr); /* tests: the next one is this */

#ifdef __cplusplus
}
#endif
#endif
