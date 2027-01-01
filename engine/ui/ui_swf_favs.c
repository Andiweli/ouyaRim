/* The favorites menu's movie. */
#include <stdio.h>
#include <string.h>

#include "game/favorites.h"
#include "ui/ui_data.h"
#include "ui/ui_internal.h"
#include "ui/ui_swf_int.h"

#define W ui_swf
#define LIST "MenuHolder.Menu_mc.ItemList"

static u32 s_form[OSK_FAVORITES_MAX], s_n; /* the entries' index -> form */
static u8 s_magic[OSK_FAVORITES_MAX];
/* As a vampire lord: what the form can do, nothing marked and no quick keys (FavoritesMenu, isVampire). */
static int form(void) { return W.ctx->form_powers != NULL; }

static void fill(void) {
    OskUiSpell sp[64];
    const u32 ns = W.ctx->magic ? W.ctx->magic->list(sp, 64) : 0, *f;
    u32 own[32], n = form() ? (f = own, W.ctx->form_powers(own, 32)) : osk_favorites(&f);
    const OskInventory *inv = osk_inv_player();
    SwfVal a = swf_array(W.p);
    s_n = 0;
    for (u32 i = 0; i < n; i++) {
        char name[OSK_NAME_LEN] = "";
        int equip = 0, magic = 0;
        for (u32 k = 0; k < inv->n && !name[0]; k++) {
            OskItemInfo it;
            if (inv->s[k].form != f[i] || !osk_item_shown(f[i])) continue;
            osk_items_get(f[i], &it);
            snprintf(name, sizeof name, "%s", it.name);
            if (inv->s[k].flags & OSK_INVF_EQUIPPED) equip = it.kind == OSK_ITEM_WEAPON && it.anim_type >= 1 && it.anim_type <= 4 ? 3 : 1;
        }
        for (u32 k = 0; k < ns && !name[0]; k++)
            if (sp[k].form == f[i] && sp[k].kind != OSK_UI_ACTIVE) ui_spell_name(&sp[k], name, sizeof name), equip = sp[k].equip, magic = 1;
        if (!name[0]) continue; /* no longer carried */
        SwfVal e = swf_object(W.p);
        swfm_sets(e, "text", name);
        swfm_setn(e, "index", s_n);
        swfm_setn(e, "equipState", equip);
        swfm_setn(e, "hotkey", form() ? -1 : osk_favorite_key(0) == f[i] ? 0 : osk_favorite_key(1) == f[i] ? 1 : -1);
        swf_push(W.p, a, e);
        s_magic[s_n] = (u8)magic;
        s_form[s_n++] = f[i];
    }
    swf_set(W.p, swf_path(W.p, LIST), "entryList", a);
    swfm_call(LIST ".InvalidateData", 0, NULL);
}
static void favs_open(void) {
    SwfVal plat[2] = {swf_num(3), swf_bool(0)};
    swfm_call("InitExtensions", 0, NULL);
    swfm_call("SetPlatform", 2, plat);
    fill();
}
static void choose(int left) { /* -1: neither shoulder button, just used */
    const double i = swfm_getn("MenuHolder.Menu_mc.selectedIndex");
    if (!(i >= 0 && i < s_n)) return;
    const u32 form = s_form[(int)i], at = osk_inv_player()->n;
    if (s_magic[(int)i] && W.ctx->magic) W.ctx->magic->select(form, left == 1);
    else
        for (u32 k = 0; k < at; k++)
            if (osk_inv_player()->s[k].form == form) {
                if (left < 0) ui_inv_activate_stack(k);
                else ui_inv_activate_stack_hand(k, left);
                break;
            }
    fill();
}
static void favs_request(const char *n, SwfVal id, int argc, const SwfVal *argv) {
    (void)id, (void)argc, (void)argv;
    if (!strcmp(n, "ItemSelect")) choose(-1);
    else if (!strcmp(n, "FadeDone")) swfm_go(OSK_UI_NONE);
}
static int favs_buttons(u32 pressed) {
    if (pressed & (OSK_BTN_L | OSK_BTN_R)) choose((pressed & OSK_BTN_L) != 0);
    if (!form() && pressed & (OSK_BTN_LEFT | OSK_BTN_RIGHT)) { /* on a quick key (SELECT + left / right in the game) */
        const double i = swfm_getn("MenuHolder.Menu_mc.selectedIndex");
        if (i >= 0 && i < s_n) osk_favorite_key_set((pressed & OSK_BTN_RIGHT) != 0, s_form[(int)i]), ui_swf_sound("UIFavorite"), fill();
    }
    if (pressed & (OSK_BTN_CIRCLE | OSK_BTN_START)) swfm_call("MenuHolder.Menu_mc.startFadeOut", 0, NULL);
    return (pressed & (OSK_BTN_CIRCLE | OSK_BTN_START)) != 0;
}
const SwfMenu swf_menu_favs = {favs_open, favs_request, favs_buttons, NULL, NULL, NULL};

void osk_ui_quick_key(const OskUiContext *c, int which) {
    const u32 form = osk_favorite_key(which);
    const OskInventory *inv = osk_inv_player();
    OskUiSpell sp[64];
    const u32 ns = form && c->magic ? c->magic->list(sp, 64) : 0;
    for (u32 k = 0; form && k < inv->n; k++)
        if (inv->s[k].form == form) {
            ui_inv_activate_stack(k);
            return;
        }
    for (u32 k = 0; k < ns; k++)
        if (sp[k].form == form && sp[k].kind != OSK_UI_ACTIVE) {
            c->magic->select(form, 0);
            return;
        }
}
