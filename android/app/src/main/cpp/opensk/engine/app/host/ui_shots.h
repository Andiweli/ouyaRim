#ifndef OSK_UI_SHOTS_H
#define OSK_UI_SHOTS_H
#include "common/draw.h"
#include "ui/ui.h"
#ifdef __cplusplus
extern "C" {
#endif
int ui_shots_init(const char *script, const char *root);
const void *ui_shots_texture(u32 h, u32 *size, u32 *first_mip); /* main_host.c: a texture as it was loaded */
int ui_shots_frame(const OskUiContext *ctx, const OskFrameView *view, f32 dt); /* 0 when the script is done */
/* OSK_SHOTS: a picture of the game frame (its draw list, skinned bodies included) through soft_draw.h; 0 = written */
int ui_shots_world(const OskFrameView *view, const OskDrawList *list, const char *png);
#ifdef __cplusplus
}
#endif
#endif
