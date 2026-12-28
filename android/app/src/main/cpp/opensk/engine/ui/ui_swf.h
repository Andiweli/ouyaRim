/* Skyrim's own interface movies (<name>.oswf, `osk-hud swf`) as the game's menus: which movie each screen plays,
 * what it is told about the game and what its buttons do. Screens whose file is missing keep the built-in menus. */
#ifndef OSK_UI_SWF_H
#define OSK_UI_SWF_H

#include <osk/types.h>

#include "swf/swf.h"
#include "ui/ui.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct OskUiSwfHost {
    int (*image)(const SwfImage *im);  /* returns an id > 0, <= 0 = failed */
    void (*image_free)(int id);
    void (*poly)(int image /* 0 = plain colour */, const SwfQuad *q);
    void (*sound)(const char *editor_id); /* optional */
    void (*item_sound)(u32 form, int up); /* optional: taken or put on, let go or taken off */
    void (*sound_loop)(const char *editor_id, int on); /* optional: one at a time */
    void (*room)(void); /* optional: a menu's pictures or tables found no memory: let go of what nobody needs just now */
} OskUiSwfHost;

/* root: the data folder; the movies are there, else in ux0:data/opensk/. */
/* letters.osk of the data at `root` (Chinese, Japanese: osk/letters.h), if it is there; before anything draws text. */
void osk_ui_letters_load(const char *root, int (*image)(const SwfImage *im));
void osk_ui_swf_init(const char *root, const OskUiSwfHost *host);
/* Once a frame, whatever is on screen: lets go of the movie when its screen closed. */
void osk_ui_swf_tick(void);
/* A movie over the running game (conversations) when no menu is open: call every frame before the game gets the input.
 * Returns 1 while the movie is up: the buttons it uses are taken out of `in`. */
int osk_ui_swf_overlay(OskUiScreen s, int wanted, OskInput *in, const OskUiContext *ctx, f32 dt);
void osk_ui_swf_draw_box(void);        /* the message box, over everything */
int osk_ui_swf_draw(void);             /* 1 = the current screen is a movie (drawn, still loading, or starting next frame) */
/* The opening's titles (ui_swf_titles.c): the movie up or away; a sequence by name; every frame, over the game. */
void osk_ui_titles_prewarm(void);
void osk_ui_titles(int show);
void osk_ui_title(const char *name);
void osk_ui_titles_draw(f32 dt);
int osk_ui_swf_has(OskUiScreen s);    /* 1 = s has a movie (0: the data has none, or it would not come in since s was opened) */
u32 osk_ui_swf_item(void);             /* form of the item (a spell: the STAT it is shown by) the movie wants shown in 3D, 0 none */

#ifdef __cplusplus
}
#endif
#endif
