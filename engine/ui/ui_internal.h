/* engine/ui internals shared between ui.c and ui_inventory.c (Agent I1). */
#ifndef OSK_UI_INTERNAL_H
#define OSK_UI_INTERNAL_H

#include "ui/ui.h"
#include "hud/hud.h"

#define UI_GW 12
#define UI_LH 18
#define UI_SCREEN_W 960
#define UI_SCREEN_H 544

void ui_panel(const OskUiDraw *d, int x, int y, int cols, int rows, int layers);
void ui_bar(const OskUiDraw *d, int x, int y, int cols);
/* ui.c: switch to s; inventory returns to `back` (PAUSE, TWEEN, or NONE = game). */
void ui_enter_screen(OskUiScreen s, OskUiScreen back);

/* ui_map.c (T-GLITCH3): the baked world map screen */
int ui_map_art_ready(void);        /* map.osk passed in and menus.osk art present */
int ui_map_covers(u32 world);      /* the map shows this world (its own or a child world) */
void ui_map_clamp(f32 centre[2]);  /* into the map's usable rect */
int ui_map_marker_type(u32 ref);   /* TNAM of a map marker ref, -1 unknown */
int ui_map_build(OskHudList *o, const OskUiContext *c, const f32 centre[2], f32 zoom, int show_all, int cursor);

/* ui_inventory.c */
void ui_inv_enter(OskUiScreen s);
int ui_inv_update(OskUiScreen s, u32 pressed, f32 dt); /* 1 = close */
void ui_inv_draw(OskUiScreen s, const OskUiDraw *d);

#endif
