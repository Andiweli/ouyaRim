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

static void fill(void) {
    OskUiSpell sp[64];
    const u32 ns = W.ctx->magic ? W.ctx->magic->list(sp, 64) : 0, *f, n = osk_favorites(&f);
    const OskInventory *inv = osk_inv_player();
    SwfVal a = swf_array(W.p);
    s_n = 0;
    for (u32 i = 0; i < n; i++) {
        char name[48] = "";
        int equip = 0, magic = 0;
        for (u32 k = 0; k < inv->n && !name[0]; k++) {
            OskItemInfo it;
            if (inv->s[k].form != f[i]) continue;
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
        swfm_setn(e, "hotkey", -1);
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
static void choose(int left) {
    const double i = swfm_getn("MenuHolder.Menu_mc.selectedIndex");
    if (!(i >= 0 && i < s_n)) return;
    const u32 form = s_form[(int)i], at = osk_inv_player()->n;
    if (s_magic[(int)i] && W.ctx->magic) W.ctx->magic->select(form, left);
    else
        for (u32 k = 0; k < at; k++)
            if (osk_inv_player()->s[k].form == form) {
                ui_inv_activate_stack(k);
                break;
            }
    fill();
}
static void favs_request(const char *n, SwfVal id, int argc, const SwfVal *argv) {
    (void)id, (void)argc, (void)argv;
    if (!strcmp(n, "ItemSelect")) choose(0);
    else if (!strcmp(n, "FadeDone")) swfm_go(OSK_UI_NONE);
}
static int favs_buttons(u32 pressed) {
    if (pressed & (OSK_BTN_L | OSK_BTN_R)) choose((pressed & OSK_BTN_L) != 0);
    if (pressed & (OSK_BTN_CIRCLE | OSK_BTN_START)) swfm_call("MenuHolder.Menu_mc.startFadeOut", 0, NULL);
    return (pressed & (OSK_BTN_CIRCLE | OSK_BTN_START)) != 0;
}
const SwfMenu swf_menu_favs = {favs_open, favs_request, favs_buttons, NULL, NULL, NULL};
