/* engine/ui internals: the help boxes (ui_help.c knows the texts, ui_box.c shows them). */
#ifndef OSK_UI_HELP_H
#define OSK_UI_HELP_H

#include "ui/ui.h"

int ui_help_box(const char *title, const char *text); /* ui_box.c: 0 = no boxes now */
void ui_help_menu(OskUiScreen s);                     /* a menu's movie has opened */
void ui_help_bench(u32 keyword);                      /* ... a workbench's (its recipes' KYWD) */

#endif
