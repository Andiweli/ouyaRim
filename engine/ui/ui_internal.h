/* engine/ui internals shared between ui.c and ui_inventory.c (Agent I1). */
#ifndef OSK_UI_INTERNAL_H
#define OSK_UI_INTERNAL_H

#include "ui/ui.h"

#define UI_GW 12
#define UI_LH 18
#define UI_SCREEN_W 960
#define UI_SCREEN_H 544

void ui_panel(const OskUiDraw *d, int x, int y, int cols, int rows, int layers);
void ui_bar(const OskUiDraw *d, int x, int y, int cols);
/* ui.c: switch to s; the inventory screens return to `back` (OSK_UI_PAUSE or OSK_UI_NONE = game) */
void ui_enter_screen(OskUiScreen s, OskUiScreen back);

/* ui_inventory.c */
void ui_inv_enter(OskUiScreen s);
int ui_inv_update(OskUiScreen s, u32 pressed, f32 dt); /* 1 = close */
void ui_inv_draw(OskUiScreen s, const OskUiDraw *d);

#endif
