#include "ui/menu_art.h"
#include <stdio.h>
#include <stdlib.h>

static OskHudView V;
const OskHudView *ui_menu_art(void) { return V.hdr ? &V : NULL; }
int osk_ui_set_art(const void *file, u32 size) {
    return osk_hud_view_init(&V, file, size, 0);
}
void ui_menu_sprite(OskHudList *o, const char *name) {
    osk_hud_view_sprite_at(&V, o, osk_hud_view_sprite(&V, name), 0, 0, 0xffffffffu);
}
void ui_menu_anchor(OskHudList *o, const char *name, f32 alpha, const char *text) {
    osk_hud_view_anchor(&V, o, name, 0, alpha, 0, text);
}
void ui_menu_title(OskHudList *o, const char *const *labels, int count, int selected, const int *enabled) {
    osk_hud_rect(o, 0, 0, 960, 544, 0xff000000u);
    ui_menu_sprite(o, "title_logo");
    ui_menu_sprite(o, "title_arrow");
    // CenteredScrollingList: Entry5 stays selected. Rows fill outwards without wrapping.
    for (int i = 0; i < count; i++) {
        int slot = 5 + i - selected;
        if (slot < 0 || slot > 10) continue;
        char name[32];
        snprintf(name, sizeof name, "text_title_%d", slot);
        f32 alpha = enabled && !enabled[i] ? .25f : i == selected ? 1.f : .6f - .04f * abs(i - selected);
        ui_menu_anchor(o, name, alpha, labels[i]);
    }
}
