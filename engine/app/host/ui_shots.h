#ifndef OSK_UI_SHOTS_H
#define OSK_UI_SHOTS_H
#include "ui/ui.h"
#ifdef __cplusplus
extern "C" {
#endif
int ui_shots_init(const char *script, const char *root);
int ui_shots_frame(const OskUiContext *ctx, f32 dt); /* 0 when the script is done */
#ifdef __cplusplus
}
#endif
#endif
