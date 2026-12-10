/* What each interface movie is told and asked (ui_swf.h). The names are the movies' own. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "game/favorites.h"
#include "game/skills.h"
#include "inventory/inventory.h"
#include "ui/ui_data.h"
#include "ui/ui_internal.h"
#include "ui/ui_swf_int.h"

#define W ui_swf
#define PLAYER_SHIFT 10 /* in a container menu the player's categories have the next ten bits */
#define ITEMS "Menu_mc.InventoryLists_mc.ItemsListHolder.List_mc"

/* ---- items -------------------------------------------------------------------------------------------------------- */
enum { F_FAV = 1, F_WEAPON = 2, F_APPAREL = 4, F_POTION = 8, F_SCROLL = 16, F_FOOD = 32, F_INGR = 64, F_BOOK = 128, F_KEY = 256, F_MISC = 512 };
static u32 item_flag(u8 kind) {
    switch (kind) {
    case OSK_ITEM_WEAPON: case OSK_ITEM_AMMO: return F_WEAPON;
    case OSK_ITEM_ARMOR: return F_APPAREL;
    case OSK_ITEM_POTION: case OSK_ITEM_POISON: return F_POTION;
    case OSK_ITEM_FOOD: return F_FOOD;
    case OSK_ITEM_INGREDIENT: return F_INGR;
    case OSK_ITEM_BOOK: return F_BOOK;
    case OSK_ITEM_KEY: return F_KEY;
    default: return F_MISC;
    }
}
static int item_card(u8 kind) { /* InventoryDefines.ICT_* */
    switch (kind) {
    case OSK_ITEM_WEAPON: case OSK_ITEM_AMMO: return 2;
    case OSK_ITEM_ARMOR: return 1;
    case OSK_ITEM_POTION: case OSK_ITEM_POISON: return 6;
    case OSK_ITEM_FOOD: return 5;
    case OSK_ITEM_INGREDIENT: return 8;
    case OSK_ITEM_BOOK: return 4;
    case OSK_ITEM_KEY: return 9;
    case OSK_ITEM_SOULGEM: return 12;
    default: return 3;
    }
}
static f32 skill(int av) { return W.ctx && W.ctx->skills ? W.ctx->skills->base[av - OSK_AV_FIRST_SKILL] : 15.f; }
static f32 shown_damage(const OskItemInfo *it) {
    if (it->kind != OSK_ITEM_WEAPON) return it->damage;
    int av = it->anim_type == 7 || it->anim_type == 9 ? OSK_AV_MARKSMAN : it->anim_type == 5 || it->anim_type == 6 ? OSK_AV_TWO_HANDED : OSK_AV_ONE_HANDED;
    return it->damage * (1.f + 0.005f * skill(av));
}
static f32 shown_armor(const OskItemInfo *it) {
    if (it->armor_type > 1) return it->armor_rating;
    return it->armor_rating * (1.f + 0.004f * skill(it->armor_type ? OSK_AV_HEAVY_ARMOR : OSK_AV_LIGHT_ARMOR));
}
static double tenth(f32 v) { return floor((double)v * 10.0 + 0.5) / 10.0; }

static void effects_text(const OskItemInfo *it, char *out, u32 cap) {
    UiEffect e[OSK_ITEM_EFFECTS];
    if (!it->effect_count && (it->kind == OSK_ITEM_WEAPON || it->kind == OSK_ITEM_ARMOR)) {
        ui_effects_text(e, ui_ench_effects(ui_item_ench(it->form), e, OSK_ARRAY_COUNT(e)), out, cap);
        return;
    }
    for (u32 i = 0; i < it->effect_count; i++) e[i] = (UiEffect){it->effects[i].mgef, it->effects[i].magnitude, 0, it->effects[i].duration};
    ui_effects_text(e, it->effect_count, out, cap);
}

static f32 worn_armor(u32 biped) { /* rating of what wearing this would replace */
    const OskInventory *inv = osk_inv_player();
    f32 sum = 0;
    for (u32 i = 0; i < inv->n; i++) {
        OskItemInfo it;
        if (!(inv->s[i].flags & OSK_INVF_EQUIPPED) || inv->s[i].kind != OSK_ITEM_ARMOR) continue;
        osk_items_get(inv->s[i].form, &it);
        if (it.biped & biped) sum += ceilf(shown_armor(&it));
    }
    return sum;
}
SwfVal ui_swf_item_card(const OskItemInfo *info, s32 count, u16 flags) {
    const OskItemInfo it = *info;
    SwfVal o = swf_object(W.p);
    char fx[400];
    effects_text(&it, fx, sizeof fx);
    swfm_setn(o, "type", item_card(it.kind));
    swfm_sets(o, "name", it.name);
    swfm_setn(o, "count", count);
    swfm_setn(o, "weight", tenth(it.weight));
    swfm_setn(o, "value", it.value);
    swfm_sets(o, "effects", fx);
    swfm_sets(o, "skillText", "");
    swfm_setb(o, "stolen", (flags & OSK_INVF_STOLEN) != 0);
    if (it.kind == OSK_ITEM_WEAPON || it.kind == OSK_ITEM_AMMO) {
        const f32 d = floorf(shown_damage(&it) + 0.5f);
        swfm_setn(o, "damage", d);
        swfm_setb(o, "poisoned", 0);
        if (fx[0]) swfm_setn(o, "usedCharge", 100), swfm_setn(o, "charge", 100);
        if (it.kind == OSK_ITEM_WEAPON && !(flags & OSK_INVF_EQUIPPED)) {
            OskInvEquipStats es;
            osk_inv_equip_stats(&es);
            OskItemInfo w;
            if (es.weapon && osk_items_get(es.weapon, &w)) swfm_setn(o, "damageChange", d - floorf(shown_damage(&w) + 0.5f));
        }
    } else if (it.kind == OSK_ITEM_ARMOR) {
        const f32 a = ceilf(shown_armor(&it));
        swfm_setn(o, "armor", a);
        swfm_sets(o, "skillText", it.armor_type == 0 ? "Light Armor" : it.armor_type == 1 ? "Heavy Armor" : "");
        if (!(flags & OSK_INVF_EQUIPPED)) swfm_setn(o, "armorChange", a - worn_armor(it.biped));
    } else if (it.kind == OSK_ITEM_POTION || it.kind == OSK_ITEM_FOOD) {
        int a = it.effect_count ? osk_item_effect_av(it.effects[0].mgef) : -1;
        if (a >= 0) swfm_setn(o, "potionType", a);
    } else if (it.kind == OSK_ITEM_INGREDIENT) {
        static const char *const k[] = {"itemEffect0", "itemEffect1", "itemEffect2", "itemEffect3"};
        const u32 known = osk_ingr_known(it.form);
        swfm_setn(o, "numItemEffects", it.effect_count);
        for (u32 i = 0; i < 4; i++) {
            char name[64] = "";
            if (known >> i & 1 && i < it.effect_count) ui_mgef_name(it.effects[i].mgef, name, sizeof name);
            swfm_sets(o, k[i], name);
        }
    } else if (it.kind == OSK_ITEM_BOOK) {
        swfm_sets(o, "description", "");
    }
    return o;
}
SwfVal ui_swf_item_info(const OskInvStack *s) {
    OskItemInfo it;
    osk_items_get(s->form, &it);
    return ui_swf_item_card(&it, s->count, s->flags);
}

static s32 ui_swf_shop(const char **name);
void ui_swf_player_info(void) {
    const OskInventory *inv = osk_inv_player();
    OskInvEquipStats es;
    osk_inv_equip_stats(&es);
    f32 armor = 0, damage = 0;
    for (u32 i = 0; i < inv->n; i++) {
        OskItemInfo it;
        if (!(inv->s[i].flags & OSK_INVF_EQUIPPED)) continue;
        osk_items_get(inv->s[i].form, &it);
        if (it.kind == OSK_ITEM_ARMOR) armor += shown_armor(&it);
        if (it.form == es.weapon) damage = floorf(shown_damage(&it) + 0.5f);
    }
    SwfVal o = swf_object(W.p);
    static const char *const cur[] = {"health", "magicka", "stamina"}, *const max[] = {"maxHealth", "maxMagicka", "maxStamina"};
    for (int i = 0; i < 3; i++) {
        swfm_setn(o, cur[i], W.ctx->av_max[i] > 0 ? W.ctx->av[i] : 100);
        swfm_setn(o, max[i], W.ctx->av_max[i] > 0 ? W.ctx->av_max[i] : 100);
    }
    swfm_setn(o, "gold", osk_inv_count(inv, OSK_FORM_GOLD));
    swfm_setn(o, "encumbrance", osk_inv_weight(inv));
    swfm_setn(o, "maxEncumbrance", 300 + 5 * (W.ctx->skills ? (int)W.ctx->skills->attribute_ups[2] : 0));
    swfm_setn(o, "armor", armor);
    swfm_setn(o, "damage", damage);
    swfm_sets(o, "dragonSoulText", "0 Dragon Souls");
    const char *shop = NULL;
    const s32 theirs = ui_swf_shop(&shop);
    if (shop) {
        SwfVal a[4] = {swf_num(osk_inv_count(inv, OSK_FORM_GOLD)), swf_num(theirs), swfm_str(shop), o};
        swf_delegate(W.p, "UpdatePlayerInfo", 4, a);
        return;
    }
    swf_delegate(W.p, "UpdatePlayerInfo", 1, &o);
}

/* The list as the movie has it: where each entry comes from. */
typedef struct Row { u16 idx; u16 cont; } Row; /* stack; 1 = in the container */
static struct {
    Row row[OSK_INV_PLAYER_CAP + OSK_CONT_STACKS];
    u32 n, rev, crev;
    OskInventory *cont;
    double saved[16];
    int nsaved, to_tween;
    int barter;
    f32 rate;    /* what the merchant asks for a thing of value 1, and the other way */
} V;
static s32 ui_swf_shop(const char **name) { /* a merchant's gold */
    if (!V.barter || !V.cont) return 0;
    *name = ui_inv_barter()->name;
    return osk_inv_count(V.cont, OSK_FORM_GOLD);
}
static const OskInventory *s_sort;
static int by_name(const void *a, const void *b) {
    const u32 x = ((const Row *)a)->idx, y = ((const Row *)b)->idx;
    OskItemInfo p, q;
    osk_items_get(s_sort->s[x].form, &p);
    osk_items_get(s_sort->s[y].form, &q);
    int c = strcasecmp(p.name, q.name);
    return c ? c : (int)x - (int)y;
}
static int traded(const OskInvStack *s, int cont) { /* merchants show neither their gold nor what they do not want */
    if (s->kind == OSK_ITEM_GOLD) return 0;
    if (cont) return 1;
    const OskUiBarter *b = ui_inv_barter();
    OskItemInfo it;
    osk_items_get(s->form, &it);
    if (s->flags & OSK_INVF_QUEST || it.value <= 0 || (!!(s->flags & OSK_INVF_STOLEN)) != !!b->only_stolen) return 0;
    if (!b->list) return 1;
    const char type[5] = {(char)it.fourcc, (char)(it.fourcc >> 8), (char)(it.fourcc >> 16), (char)(it.fourcc >> 24), 0};
    return ui_item_in_list(s->form, type, b->list) != !!b->not_list;
}
static u32 rows_of(const OskInventory *inv, Row *out, int cont) {
    static u16 idx[OSK_INV_PLAYER_CAP];
    const u32 all = osk_inv_list(inv, OSK_ICAT_ALL, idx, OSK_ARRAY_COUNT(idx));
    u32 n = 0;
    for (u32 i = 0; i < all; i++)
        if (!V.barter || traded(&inv->s[idx[i]], cont)) out[n++] = (Row){idx[i], (u16)cont};
    s_sort = inv;
    qsort(out, n, sizeof *out, by_name);
    return n;
}
static const OskInvStack *stack_of(int row) {
    if (row < 0 || row >= (int)V.n) return NULL;
    const OskInventory *inv = V.row[row].cont ? V.cont : osk_inv_player();
    return inv && V.row[row].idx < inv->n ? &inv->s[V.row[row].idx] : NULL;
}
static int selected(void) { /* row, -1 */
    double d = swfm_getn(ITEMS ".iSelectedIndex");
    return d >= 0 && d < V.n ? (int)d : -1;
}

/* Best of each kind the player carries (the original's triangle): per weapon type, per armour slot and weight. */
static int best(const OskInventory *inv, u32 i) {
    OskItemInfo a, b;
    osk_items_get(inv->s[i].form, &a);
    if (a.kind != OSK_ITEM_WEAPON && a.kind != OSK_ITEM_ARMOR && a.kind != OSK_ITEM_AMMO) return 0;
    if (a.kind == OSK_ITEM_ARMOR && a.armor_rating <= 0) return 0;
    for (u32 k = 0; k < inv->n; k++) {
        if (k == i || inv->s[k].kind != a.kind) continue;
        osk_items_get(inv->s[k].form, &b);
        if (a.kind == OSK_ITEM_ARMOR) {
            if ((a.biped & b.biped) && a.armor_type == b.armor_type && b.armor_rating > a.armor_rating) return 0;
        } else if ((a.kind == OSK_ITEM_AMMO || a.anim_type == b.anim_type) && b.damage > a.damage)
            return 0;
    }
    return 1;
}

static void fill_list(void) {
    const OskInventory *inv = osk_inv_player();
    V.n = V.cont ? rows_of(V.cont, V.row, 1) : 0;
    V.n += rows_of(inv, V.row + V.n, 0);
    V.rev = inv->revision;
    V.crev = V.cont ? V.cont->revision : 0;
    SwfVal a = swf_array(W.p);
    for (u32 i = 0; i < V.n; i++) {
        const int cont = V.row[i].cont;
        const OskInvStack *s = stack_of((int)i);
        OskItemInfo it;
        osk_items_get(s->form, &it);
        SwfVal e = swf_object(W.p);
        swfm_sets(e, "text", it.name);
        swfm_setn(e, "count", s->count);
        swfm_setn(e, "equipState", cont || !(s->flags & OSK_INVF_EQUIPPED) ? 0 : it.kind == OSK_ITEM_WEAPON && it.anim_type >= 1 && it.anim_type <= 4 ? 3 : 1);
        const int fav = !V.cont && osk_favorite(s->form);
        swfm_setn(e, "filterFlag", (item_flag(it.kind) | (fav ? F_FAV : 0)) << (V.cont && !cont ? PLAYER_SHIFT : 0));
        swfm_setb(e, "enabled", cont || !V.cont || !(s->flags & OSK_INVF_QUEST));
        swfm_setb(e, "favorite", fav);
        swfm_setb(e, "bestInClass", !cont && best(inv, V.row[i].idx));
        swf_push(W.p, a, e);
    }
    swf_set(W.p, swf_path(W.p, ITEMS), "entryList", a);
    swf_delegate(W.p, "InvalidateListData", 0, NULL);
    ui_swf_player_info();
}

/* Opens the two lists: categories (the container's, a divider, the player's) and the items. */
typedef struct Cat { const char *name; u32 flag; int keep; } Cat;
static u32 add_cats(SwfVal *a, const char *all, int favorites, u32 shift, u32 max) {
    const Cat cat[] = {
        {"FAVORITES", F_FAV, 0}, {all, 1023 & ~F_FAV, 1}, {"WEAPONS", F_WEAPON, 0}, {"APPAREL", F_APPAREL, 0}, {"POTIONS", F_POTION, 0},
        {"SCROLLS", F_SCROLL, 0}, {"FOOD", F_FOOD, 0}, {"INGREDIENTS", F_INGR, 0}, {"BOOKS", F_BOOK, 0}, {"KEYS", F_KEY, 0}, {"MISC", F_MISC, 0},
    };
    u32 n = 0;
    for (u32 i = favorites ? 0 : 1; i < OSK_ARRAY_COUNT(cat) && n < max * 3; i++) {
        a[n++] = swfm_str(cat[i].name);
        a[n++] = swf_num((double)(cat[i].flag << shift));
        a[n++] = swf_bool(cat[i].keep);
    }
    return n;
}
static void open_lists(OskInventory *cont) {
    V.cont = cont;
    V.to_tween = 0;
    SwfVal plat[2] = {swf_num(3), swf_bool(0)}, mouse = swfm_str("Mouse");
    swfm_call("SetPlatform", 2, plat);
    swfm_call("Menu_mc.InitExtensions", 0, NULL);
    /* the panels without the console's arrows, as on the desktop */
    swfm_call("Menu_mc.InventoryLists_mc.CategoriesListHolder.ListBackground.gotoAndStop", 1, &mouse);
    swfm_call("Menu_mc.InventoryLists_mc.ItemsListHolder.ListBackground.gotoAndStop", 1, &mouse);
    SwfVal a[72];
    u32 n = 0;
    const char *from = "", *me = W.ctx->player_name && W.ctx->player_name[0] ? W.ctx->player_name : "Prisoner";
    if (cont) {
        ui_inv_container(&from);
        n = add_cats(a, from, 0, 0, 1);
        a[n++] = swfm_str("");
        a[n++] = swf_num(0);
        a[n++] = swf_bool(1);
    }
    n += add_cats(a + n, cont ? me : "ALL", !cont, cont ? PLAYER_SHIFT : 0, 99);
    swf_delegate(W.p, "SetCategoriesList", (int)n, a);
    fill_list();
}

/* ---- inventory ---- */
static void inv_open(void) {
    ui_swf_sound("UIInventoryOpenSD");
    V.barter = 0;
    open_lists(NULL);
    if (V.nsaved) {
        SwfVal s[16];
        for (int i = 0; i < V.nsaved; i++) s[i] = swf_num(V.saved[i]);
        swf_delegate(W.p, "RestoreIndices", V.nsaved, s);
    }
}
int ui_swf_numbers(SwfVal a, double *out, int cap) { /* an array's numbers */
    const double len = swf_tonum(W.p, swf_get(W.p, a, "length"));
    int n = 0;
    for (; n < cap && n < (int)len; n++) {
        char k[8];
        snprintf(k, sizeof k, "%d", n);
        out[n] = swf_tonum(W.p, swf_get(W.p, a, k));
    }
    return n;
}
static int item_request(const char *n, SwfVal id, int argc, const SwfVal *argv) { /* what every item menu asks */
    const OskInvStack *s = stack_of(selected());
    if (!strcmp(n, "RequestItemCardInfo")) {
        if (s) {
            SwfVal o = ui_swf_item_info(s);
            swf_respond(W.p, id, 1, &o);
        }
    } else if (!strcmp(n, "UpdateItem3D")) {
        W.item = argc && swf_tobool(W.p, argv[0]) && s ? s->form : 0;
    } else
        return 0;
    return 1;
}
static void inv_request(const char *n, SwfVal id, int argc, const SwfVal *argv) {
    if (item_request(n, id, argc, argv)) return;
    const int sel = selected();
    if (!strcmp(n, "ItemSelect")) {
        if (sel >= 0) ui_inv_activate_stack(V.row[sel].idx);
    } else if (!strcmp(n, "ItemDrop")) {
        if (sel >= 0) ui_inv_drop_stack(V.row[sel].idx, argc ? (s32)swf_tonum(W.p, argv[0]) : 1);
    } else if (!strcmp(n, "ShowTweenMenu")) {
        V.to_tween = 1;
    } else if (!strcmp(n, "CloseMenu")) {
        swfm_go(V.to_tween ? OSK_UI_TWEEN : OSK_UI_NONE);
    } else if (!strcmp(n, "SaveIndices") && argc) {
        V.nsaved = ui_swf_numbers(argv[0], V.saved, 16);
    }
}
void ui_swf_hands(u32 pressed) { /* L / R: left or right hand */
    if (pressed & (OSK_BTN_L | OSK_BTN_R)) {
        SwfVal slot = swf_num(pressed & OSK_BTN_L ? 1 : 0);
        swf_delegate(W.p, "AttemptEquip", 1, &slot);
    }
}
static int inv_start(u32 pressed) {
    if (pressed & OSK_BTN_START) swfm_go(OSK_UI_NONE);
    return (pressed & OSK_BTN_START) != 0;
}
static int inv_buttons(u32 pressed) {
    if (pressed & OSK_BTN_START) {
        swfm_go(OSK_UI_NONE);
        return 1;
    }
    ui_swf_hands(pressed);
    if (pressed & OSK_BTN_SQUARE) swf_delegate(W.p, "DropItem", 0, NULL);
    const OskInvStack *s = stack_of(selected());
    if (pressed & OSK_BTN_TRIANGLE && s) {
        if (s->kind == OSK_ITEM_KEY || s->kind == OSK_ITEM_MISC || s->kind == OSK_ITEM_GOLD) osk_ui_notice("You cannot favorite that item.");
        else osk_favorite_toggle(s->form), fill_list();
    }
    return 0;
}
static void inv_tick(f32 dt) {
    (void)dt;
    if (V.rev != osk_inv_player()->revision) fill_list();
}
const SwfMenu swf_menu_inventory = {inv_open, inv_request, inv_buttons, inv_tick, NULL, NULL};

/* ---- containers ---- */
static void cont_open(void) {
    V.barter = 0;
    open_lists(ui_inv_container(NULL));
    swfm_call("Menu_mc.ShowItemsList", 0, NULL);
}
static void cont_request(const char *n, SwfVal id, int argc, const SwfVal *argv) {
    if (item_request(n, id, argc, argv)) return;
    const int sel = selected();
    const OskInvStack *s = stack_of(sel);
    if (!strcmp(n, "ItemTransfer")) {
        if (s) ui_inv_move(V.row[sel].cont, V.row[sel].idx, argc ? (s32)swf_tonum(W.p, argv[0]) : 1);
    } else if (!strcmp(n, "EquipItem")) {
        if (!s) return;
        const u32 form = s->form;
        if (V.row[sel].cont && ui_inv_move(1, V.row[sel].idx, argc > 1 ? (s32)swf_tonum(W.p, argv[1]) : 1) <= 0) return;
        const OskInventory *p = osk_inv_player();
        for (u32 i = 0; i < p->n; i++)
            if (p->s[i].form == form) {
                ui_inv_activate_stack(i);
                break;
            }
    } else if (!strcmp(n, "TakeAllItems")) {
        ui_inv_take_all();
        swfm_go(OSK_UI_NONE);
    } else if (!strcmp(n, "CloseMenu")) {
        swfm_go(OSK_UI_NONE);
    }
}
static int cont_buttons(u32 pressed) {
    if (pressed & OSK_BTN_START) {
        swfm_go(OSK_UI_NONE);
        return 1;
    }
    ui_swf_hands(pressed);
    if (pressed & OSK_BTN_SQUARE) swf_delegate(W.p, "XButtonPress", 0, NULL);
    return 0;
}
static void cont_tick(f32 dt) {
    if (!V.cont || ui_inv_update(OSK_UI_CONTAINER, 0, dt)) swfm_go(OSK_UI_NONE); /* a capture's automatic close */
    else if (V.rev != osk_inv_player()->revision || V.crev != V.cont->revision) fill_list();
}
const SwfMenu swf_menu_container = {cont_open, cont_request, cont_buttons, cont_tick, NULL, NULL};

/* ---- buying and selling ---- */
static void barter_open(void) {
    const f32 sk = skill(OSK_AV_SPEECHCRAFT);
    V.barter = 1;
    V.rate = 3.3f - (3.3f - 2.f) * (sk < 100.f ? sk : 100.f) / 100.f; /* fBarterMax, fBarterMin */
    open_lists(ui_inv_container(NULL));
    SwfVal a[2] = {swf_num(V.rate), swf_num(1.f / V.rate)};
    swf_delegate(W.p, "SetBarterMultipliers", 2, a);
    swfm_call("Menu_mc.ShowItemsList", 0, NULL);
}
static void barter_request(const char *n, SwfVal id, int argc, const SwfVal *argv) {
    if (item_request(n, id, argc, argv)) return;
    const int sel = selected();
    if (!strcmp(n, "ItemSelect") && argc > 1) {
        const s32 count = (s32)swf_tonum(W.p, argv[0]), each = (s32)swf_tonum(W.p, argv[1]);
        if (sel >= 0 && ui_inv_trade(V.row[sel].cont, V.row[sel].idx, count, count * each)) fill_list();
    } else if (!strcmp(n, "GetRawDealWarningString") && argc) {
        char t[96];
        const char *shop;
        snprintf(t, sizeof t, "Transaction value: %d gold.\nVendor only has %d gold.", (int)swf_tonum(W.p, argv[0]), (int)ui_swf_shop(&shop));
        SwfVal s = swfm_str(t);
        swf_respond(W.p, id, 1, &s);
    } else if (!strcmp(n, "CloseMenu")) {
        swfm_go(OSK_UI_NONE);
    }
}
static void barter_tick(f32 dt) {
    (void)dt;
    if (!V.cont) swfm_go(OSK_UI_NONE);
    else if (V.rev != osk_inv_player()->revision || V.crev != V.cont->revision) fill_list();
}
const SwfMenu swf_menu_barter = {barter_open, barter_request, inv_start, barter_tick, NULL, NULL};

/* ---- the four-way menu -------------------------------------------------------------------------------------------- */
static void tween_open(void) {
    ui_swf_sound("UIMenuActive");
    char date[96];
    swfm_date(date, sizeof date, W.ctx->hour, W.ctx->day);
    swfm_call("TweenMenu_mc.InitExtensions", 0, NULL);
    const OskPlayerSkills *sk = W.ctx->skills;
    SwfVal a[4] = {swf_bool(sk && osk_skills_level_waiting(sk)), swfm_str(date), swf_num(sk ? sk->level : 1), swf_num(0)};
    if (sk) {
        a[3] = swf_num(100.0 * (double)osk_skills_level_progress(sk));
    }
    swf_delegate(W.p, "StartOpenMenuAnim", 4, a);
}
static void tween_request(const char *n, SwfVal id, int argc, const SwfVal *argv) {
    (void)id;
    if (!strcmp(n, "OpenHighlightedMenu") && argc) {
        switch ((int)swf_tonum(W.p, argv[0])) {
        case 1: swfm_go(OSK_UI_SKILLS); break;
        case 2:
            swfm_go(OSK_UI_MAGIC);
            break;
        case 3: swfm_go(OSK_UI_INVENTORY); break;
        case 4: swfm_go(OSK_UI_MAP); break;
        default: break;
        }
    } else if (!strcmp(n, "CloseMenu")) {
        swfm_go(OSK_UI_NONE);
    }
}
static int tween_buttons(u32 pressed) {
    if (pressed & OSK_BTN_START) {
        swfm_go(OSK_UI_NONE);
        return 1;
    }
    return 0;
}
const SwfMenu swf_menu_tween = {tween_open, tween_request, tween_buttons, NULL, NULL, NULL};
