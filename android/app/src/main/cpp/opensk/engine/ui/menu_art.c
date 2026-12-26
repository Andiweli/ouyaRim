#include "ui/menu_art.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static OskHudView V;
const OskHudView *ui_menu_art(void) { return V.hdr ? &V : NULL; }
int osk_ui_set_art(const void *file, u32 size) {
    return osk_hud_view_init(&V, file, size, 0);
}
void ui_menu_sprite(OskHudList *o, const char *name) {
    osk_hud_view_sprite_at(&V, o, osk_hud_view_sprite(&V, name), 0, 0, 0xffffffffu);
}
void ui_menu_anchor(OskHudList *o, const char *name, f32 alpha, const char *text) {
    const char *font = !strncmp(name, "text_title_", 11) || (!strncmp(name, "text_tween_", 11) && strcmp(name, "text_tween_date")) ||
        !strncmp(name, "text_sys_slot", 13) || !strncmp(name, "text_sys_setting", 16) ||
        !strcmp(name, "text_sys_info") || !strcmp(name, "text_sys_playtime") || !strcmp(name, "text_sys_savedate")
        ? "$EverywhereFont" : "$EverywhereMediumFont";
    if (!strncmp(name, "text_sys_value", 14)) font = "$EverywhereBoldFont";
    osk_hud_view_anchor_font(&V, o, name, font, 0, alpha, 0, text);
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

void ui_menu_system(OskHudList *o, const char *date) {
    ui_menu_sprite(o, "sys_chrome");
    ui_menu_sprite(o, "sys_divider");
    ui_menu_sprite(o, "sys_bottom");
    ui_menu_anchor(o, "text_sys_QuestsTab", .35f, "QUESTS");
    ui_menu_anchor(o, "text_sys_StatsTab", .35f, "GENERAL STATS");
    ui_menu_anchor(o, "text_sys_SystemTab", 1.f, "SYSTEM");
    ui_menu_anchor(o, "text_sys_date", 1.f, date);
}
void ui_menu_system_categories(OskHudList *o, const char *const *labels, int count, int selected) {
    for (int i = 0; i < count; i++) {
        int slot = 6 + i - selected;
        if (slot < 0 || slot > 12) continue;
        char name[32]; snprintf(name, sizeof name, "text_sys_cat%d", slot);
        ui_menu_anchor(o, name, i == selected ? 1.f : .6f - .04f * abs(i - selected), labels[i]);
    }
}
