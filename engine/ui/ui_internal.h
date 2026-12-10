/* engine/ui internals shared between ui.c and ui_inventory.c (Agent I1). */
#ifndef OSK_UI_INTERNAL_H
#define OSK_UI_INTERNAL_H

#include "common/draw.h"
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

/* ui_map.c: the world map's tables */
u32 ui_map_world(void);                /* the world the map shows */
int ui_map_covers(u32 world);          /* ... or a child of it */
int ui_map_marker(u32 ref, u32 *flags); /* TNAM of a map marker ref (-1 unknown), its OskMapMarker flags */
/* ui_map_fog.c: where the player has been (place = world or interior cell) */
void ui_fog_visit(u32 place, const f32 pos[3], int interior);
int ui_fog_seen(u32 place, const f32 pos[3]);
void ui_fog_reset(void);
void ui_fog_picture(u8 out[OSK_LOCAL_MAP_FOG_H][OSK_LOCAL_MAP_FOG_W], u32 place, const f32 centre[2], f32 width);
void ui_fog_write(OskSaveWriter *w);
void ui_fog_read(const OskSaveImage *img);
/* ui.c */
int ui_map_all(void);                  /* osk_ui_map_show_all */

/* ui_inventory.c */
void ui_inv_enter(OskUiScreen s);
int ui_inv_update(OskUiScreen s, u32 pressed, f32 dt); /* 1 = close */
void ui_inv_draw(OskUiScreen s, const OskUiDraw *d);

#endif
