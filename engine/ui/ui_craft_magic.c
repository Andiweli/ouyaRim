/* The alchemy lab and the enchanter (ui_swf_craft.h). */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <strings.h>

#include "game/skills.h"
#include "ui/ui_internal.h"
#include "ui/ui_swf_craft.h"

#define W ui_swf

static void names_of(u32 mgef, char *out, u32 cap) { ui_mgef_name(mgef, out, cap); }
static f32 ranks(const u32 *perk, u32 n, f32 each) { /* each of them adds this much */
    f32 k = 1.f;
    for (u32 i = 0; i < n; i++)
        if (craft_perk(perk[i])) k += each;
    return k;
}

/* ---- alchemy ------------------------------------------------------------------------------------------------------ */
#define PICKS 3
#define MAX_FX 60
#define ALL_INGREDIENTS 0xFFFFFFFFu
static struct {
    u32 pick[PICKS], n;      /* ingredients in the pot */
    u32 fx[MAX_FX], nfx;     /* the effects with a category: number i + 1 */
    char name[MAX_FX][40];
} A;

static u32 fx_number(u32 mgef) {
    char name[40];
    names_of(mgef, name, sizeof name);
    for (u32 i = 0; i < A.nfx; i++)
        if (!strcmp(A.name[i], name)) return i + 1;
    return 0;
}
static int picked(u32 form) {
    for (u32 i = 0; i < A.n; i++)
        if (A.pick[i] == form) return 1;
    return 0;
}
static int fx_order(const void *a, const void *b) { return strcasecmp(a, b); }
static void find_effects(void) { /* what the player knows of what they carry */
    const OskInventory *inv = osk_inv_player();
    A.nfx = 0;
    for (u32 i = 0; i < inv->n; i++) {
        OskItemInfo it;
        if (inv->s[i].kind != OSK_ITEM_INGREDIENT) continue;
        osk_items_get(inv->s[i].form, &it);
        for (u32 k = 0; k < it.effect_count && A.nfx < MAX_FX; k++)
            if (osk_ingr_known(it.form) >> k & 1 && !fx_number(it.effects[k].mgef)) names_of(it.effects[k].mgef, A.name[A.nfx++], sizeof A.name[0]);
    }
    qsort(A.name, A.nfx, sizeof A.name[0], fx_order);
}
static void alchemy_open(void) {
    A.n = 0;
    find_effects();
}
static void alchemy_categories(void) {
    SwfVal a[3 * (MAX_FX + 1)];
    int n = 0;
    for (u32 i = 0; i <= A.nfx; i++) {
        char up[40] = "INGREDIENTS";
        for (u32 k = 0; i && (up[k] = A.name[i - 1][k]); k++)
            if (up[k] >= 'a' && up[k] <= 'z') up[k] -= 32;
        a[n++] = swfm_str(up);
        a[n++] = swf_num(i ? i : ALL_INGREDIENTS);
        a[n++] = swf_bool(1);
    }
    swfm_call("Menu.InventoryLists.SetCategoriesList", n, a);
}
static void alchemy_rows(void) {
    const OskInventory *inv = osk_inv_player();
    for (u32 i = 0; i < inv->n; i++) {
        OskItemInfo it;
        if (inv->s[i].kind != OSK_ITEM_INGREDIENT) continue;
        osk_items_get(inv->s[i].form, &it);
        u32 flag = 0;
        for (u32 k = 0; k < it.effect_count && k < 4; k++)
            if (osk_ingr_known(it.form) >> k & 1) flag |= fx_number(it.effects[k].mgef) << (8 * k);
        CraftRow *r = craft_add(it.form, (u32)inv->s[i].count, flag);
        if (!r) break;
        r->on = (u8)picked(it.form);
        r->ok = r->on || A.n < PICKS;
    }
    craft_sort();
}

typedef struct Fx { u32 mgef, flags; f32 mag, cost; u32 dur; } Fx;
static const u32 k_alchemist[] = {0xBE127, 0xC07CA, 0xC07CB, 0xC07CC, 0xC07CD};
static Fx brewed(const OskItemEffect *e) {
    OskRecMgef m;
    Fx f = {e->mgef, 0, e->magnitude, 0, e->duration};
    if (!ui_row("MGEF", e->mgef, &m, sizeof m)) return f;
    const f32 power = 4.f * (1.f + 0.005f * craft_skill()) * ranks(k_alchemist, OSK_ARRAY_COUNT(k_alchemist), 0.2f);
    f.flags = m.flags;
    if (m.flags & OSK_MGEF_F_POWER_MAGNITUDE) f.mag = roundf(f.mag * power);
    if (m.flags & OSK_MGEF_F_POWER_DURATION) f.dur = (u32)roundf((f32)f.dur * power);
    f.cost = m.base_cost * powf(f.mag < 1.f ? 1.f : f.mag, 1.1f) * powf(f.dur ? (f32)f.dur / 10.f : 1.f, 1.1f);
    return f;
}
/* What the pot makes: 0 = nothing. known: the player knows why. */
static int brew(OskMadeItem *m, int *known) {
    OskItemInfo it[PICKS];
    Fx out[8];
    u32 n = 0;
    f32 value = 0.f;
    *known = 1;
    for (u32 i = 0; i < A.n; i++) osk_items_get(A.pick[i], &it[i]);
    for (u32 i = 0; i < A.n; i++)
        for (u32 k = 0; k < it[i].effect_count; k++) {
            const u32 mgef = it[i].effects[k].mgef;
            u32 seen = 0, knows = 0, at = 0;
            Fx best = {0};
            while (at < n && out[at].mgef != mgef) at++;
            if (at < n || n == OSK_ARRAY_COUNT(out)) continue;
            for (u32 j = 0; j < A.n; j++)
                for (u32 e = 0; e < it[j].effect_count; e++) {
                    if (it[j].effects[e].mgef != mgef) continue;
                    const Fx f = brewed(&it[j].effects[e]);
                    if (!seen || f.cost > best.cost) best = f;
                    seen++;
                    knows += osk_ingr_known(it[j].form) >> e & 1;
                    break;
                }
            if (seen < 2) continue;
            if (knows < 2) *known = 0;
            out[n++] = best;
            value += floorf(best.cost);
        }
    if (!n) return 0;
    for (u32 i = 1; i < n; i++) /* the strongest first */
        for (u32 k = i; k && out[k].cost > out[k - 1].cost; k--) {
            const Fx t = out[k];
            out[k] = out[k - 1];
            out[k - 1] = t;
        }
    const int bad = (out[0].flags & OSK_MGEF_F_HOSTILE) != 0;
    char name[40];
    names_of(out[0].mgef, name, sizeof name);
    memset(m, 0, sizeof *m);
    m->kind = bad ? OSK_ITEM_POISON : OSK_ITEM_POTION;
    m->n = (u8)(n < OSK_ITEM_EFFECTS ? n : OSK_ITEM_EFFECTS);
    for (u32 i = 0; i < m->n; i++) {
        m->fx[i].mgef = out[i].mgef;
        m->fx[i].magnitude = out[i].mag;
        m->fx[i].duration = out[i].dur;
    }
    m->value = value > 1.f ? (s32)value : 1;
    snprintf(m->name, sizeof m->name, "%s%.30s", bad ? "Poison of " : "Potion of ", name);
    return 1;
}
static u32 bottle(const OskMadeItem *m) { /* the game's own potion with that effect, for its looks */
    static u32 last, form;
    if (last == m->fx[0].mgef && form) return form;
    last = m->fx[0].mgef;
    form = m->kind == OSK_ITEM_POISON ? 0x00073F31u : 0x0003EADDu;
    const OskRecLookup *t = ui_tab("ALCH");
    for (u32 i = 0; t && i < t->hdr.count; i++) {
        OskItemInfo it;
        if (osk_items_get(t->keys[i], &it) && it.kind == m->kind && it.effect_count && it.effects[0].mgef == m->fx[0].mgef) {
            form = it.form;
            break;
        }
    }
    return form;
}
static void alchemy_show(const CraftRow *r) {
    OskMadeItem m;
    OskItemInfo it;
    int known;
    const int makes = A.n >= 2 && brew(&m, &known);
    craft_can(A.n >= 2);
    craft.item = 0;
    if (A.n >= 2) {
        memset(&it, 0, sizeof it);
        if (makes && known) {
            m.base = 0x0003EADDu;
            osk_item_preview(&m, &it);
        } else {
            it.kind = OSK_ITEM_POTION;
            it.weight = 0.5f;
            snprintf(it.name, sizeof it.name, "Potion of Unknown Effect");
        }
        SwfVal card = ui_swf_item_card(&it, 1, 0);
        if (!makes || !known) swfm_sets(card, "effects", "Unknown Effect");
        craft_card(card);
        ui_swf.item = craft.item = makes && known ? bottle(&m) : 0x0003EADDu;
    } else if (r) {
        osk_items_get(r->form, &it);
        craft_card(ui_swf_item_card(&it, (s32)r->count, 0));
    }
    craft_keys(r && r->on ? "Remove" : "Add", A.n > 0);
    OskItemInfo in[PICKS];
    CraftPart p[PICKS] = {{"Ingredient", 1, 0}, {"Ingredient", 1, 0}, {"Optional", 1, 0}};
    for (u32 i = 0; i < A.n; i++) {
        osk_items_get(A.pick[i], &in[i]);
        p[i] = (CraftPart){in[i].name, 1, 1};
    }
    craft_list("Requires", p, PICKS, 0);
}
static void alchemy_choose(CraftRow *r) {
    if (r->on) {
        u32 k = 0;
        for (u32 i = 0; i < A.n; i++)
            if (A.pick[i] != r->form) A.pick[k++] = A.pick[i];
        A.n = k;
    } else if (A.n < PICKS)
        A.pick[A.n++] = r->form;
    else
        return;
    for (u32 i = 0; i < craft.n; i++) craft.row[i].on = (u8)picked(craft.row[i].form), craft.row[i].ok = craft.row[i].on || A.n < PICKS;
    craft_redraw();
}
static void alchemy_clear(void) {
    A.n = 0;
    craft_refresh();
}
static void alchemy_craft(void) {
    OskMadeItem m;
    int known;
    if (A.n < 2) return;
    const int makes = brew(&m, &known);
    u32 form = 0;
    char found[900], fx[40];
    u32 f = (u32)snprintf(found, sizeof found, "<font color='#999999'>Created %s\n\nDiscovered effects:", makes ? m.name : "");
    const u32 none = f;
    if (makes) {
        m.base = bottle(&m);
        form = osk_items_make(&m);
        for (u32 i = 0; i < A.n; i++) {
            OskItemInfo it, o;
            osk_items_get(A.pick[i], &it);
            for (u32 e = 0; e < it.effect_count; e++)
                for (u32 j = 0; j < A.n; j++) {
                    osk_items_get(A.pick[j], &o);
                    for (u32 k = 0; j != i && k < o.effect_count; k++) {
                        if (o.effects[k].mgef != it.effects[e].mgef || osk_ingr_known(it.form) >> e & 1) continue;
                        osk_ingr_learn(it.form, 1u << e);
                        names_of(it.effects[e].mgef, fx, sizeof fx);
                        if (f < sizeof found) f += (u32)snprintf(found + f, sizeof found - f, "\n<font color='#FFFFFF'>%s</font> (%s)", fx, it.name);
                    }
                }
        }
    }
    for (u32 i = 0; i < A.n; i++) osk_inv_remove(osk_inv_player(), A.pick[i], 1);
    u32 k = 0;
    for (u32 i = 0; i < A.n; i++)
        if (osk_inv_count(osk_inv_player(), A.pick[i]) > 0) A.pick[k++] = A.pick[i];
    A.n = k;
    if (form) {
        osk_inv_add(osk_inv_player(), form, 1, 0);
        craft_done((f32)m.value, form, 1);
        if (f > none && f + 8 < sizeof found) {
            memcpy(found + f, "</font>", 8);
            osk_ui_box(found, NULL, 0, NULL, NULL);
        }
    } else
        osk_ui_notice("Potion creation failed");
    find_effects();
    alchemy_categories();
    craft_refresh();
}
const CraftMode craft_mode_alchemy = {"Alchemy", "Combine ingredients to make potions", "Add", 1, alchemy_open, alchemy_categories, alchemy_rows, alchemy_show, alchemy_choose, alchemy_craft, alchemy_clear};

/* ---- enchanting --------------------------------------------------------------------------------------------------- */
enum { TAKE, ITEM, ENCH, SOUL, KINDS }; /* categories; CraftRow.what */
static struct { u32 pick[KINDS]; } E;
static const char *const k_soul[] = {"", "Petty", "Lesser", "Common", "Greater", "Grand"};
static const f32 k_charge[] = {0, 250, 500, 1000, 2000, 3000};

static u32 base_of(u32 ench) {
    OskRecEnch e;
    if (!ench || !ui_row("ENCH", ench, &e, sizeof e)) return 0;
    return e.base_enchantment ? e.base_enchantment : ench;
}
static int fits(u32 ench, u32 item) {
    OskRecEnch e;
    if (!ench || !item) return 1;
    const int weapon = osk_items_kind(item) == OSK_ITEM_WEAPON;
    if (!ui_row("ENCH", ench, &e, sizeof e) || weapon != (e.delivery == 1)) return 0;
    return !e.worn_restrictions || ui_item_in_list(osk_item_base(item), weapon ? "WEAP" : "ARMO", e.worn_restrictions);
}
static void enchant_open(void) { memset(&E, 0, sizeof E); }
static void enchant_categories(void) {
    SwfVal a[] = {swfm_str("Disenchant"), swf_num(1 << TAKE), swf_bool(1), swfm_str(""), swf_num(0), swf_bool(1), swfm_str("Item"), swf_num(1 << ITEM), swf_bool(1),
                  swfm_str("Enchantment"), swf_num(1 << ENCH), swf_bool(1), swfm_str("Soul Gem"), swf_num(1 << SOUL), swf_bool(1)};
    swfm_call("Menu.InventoryLists.SetCategoriesList", (int)OSK_ARRAY_COUNT(a), a);
}
static void state(CraftRow *r) {
    r->on = r->what != TAKE && E.pick[r->what] == r->form;
    r->ok = r->what == TAKE ? !osk_ench_known(base_of(ui_item_ench(r->form))) : r->what == ITEM ? fits(E.pick[ENCH], r->form) : r->what == ENCH ? fits(r->form, E.pick[ITEM]) : 1;
}
static void enchant_rows(void) {
    const OskInventory *inv = osk_inv_player();
    for (u32 i = 0; i < inv->n; i++) {
        const OskInvStack *s = &inv->s[i];
        const OskMadeItem *made = osk_item_made(s->form);
        int what = -1;
        OskRecSlgm g;
        if (s->kind == OSK_ITEM_WEAPON || s->kind == OSK_ITEM_ARMOR) {
            const u32 e = ui_item_ench(s->form);
            OskRecEnch r;
            if (!e) what = ITEM;
            else if (!(made && made->ench) && ui_row("ENCH", e, &r, sizeof r) && r.base_enchantment) what = TAKE;
        } else if (s->kind == OSK_ITEM_SOULGEM && ui_row("SLGM", s->form, &g, sizeof g) && g.soul)
            what = SOUL;
        CraftRow *r = what >= 0 ? craft_add(s->form, (u32)s->count, 1u << what) : NULL;
        if (!r) continue;
        r->what = (u8)what;
        if (what == SOUL) {
            OskItemInfo it;
            osk_items_get(s->form, &it);
            snprintf(r->name, sizeof r->name, "%.40s (%s)", it.name, k_soul[g.soul < 6 ? g.soul : 5]);
        }
        state(r);
    }
    u32 ench[128];
    const u32 n = osk_ench_list(ench, OSK_ARRAY_COUNT(ench));
    for (u32 i = 0; i < n; i++) {
        OskRecEnch e;
        CraftRow *r = ui_row("ENCH", ench[i], &e, sizeof e) ? craft_add(ench[i], 1, 1u << ENCH) : NULL;
        if (!r) continue;
        r->what = ENCH;
        ui_strp(e.name, r->name, sizeof r->name);
        state(r);
    }
    craft_sort();
}
static const u32 k_enchanter[] = {0xBEE97, 0xC367C, 0xC367D, 0xC367E, 0xC367F};
static u32 effects_of(u32 ench, f32 strength, OskItemEffect *out) {
    OskRecEnch e;
    u32 raw[OSK_ITEM_EFFECTS * 4];
    if (!ui_row("ENCH", ench, &e, sizeof e)) return 0;
    const u32 n = osk_rec_lookup_list(ui_tab("ENCH"), e.effects, 4, raw, OSK_ITEM_EFFECTS);
    for (u32 i = 0; i < n; i++) {
        f32 mag;
        memcpy(&mag, &raw[i * 4 + 1], 4);
        mag *= strength;
        out[i] = (OskItemEffect){0};
        out[i].mgef = raw[i * 4];
        out[i].magnitude = mag > 1.f ? floorf(mag) : mag > 0.f ? 1.f : 0.f;
        out[i].duration = raw[i * 4 + 3];
    }
    return n;
}
static u32 soul(void) {
    OskRecSlgm g;
    return E.pick[SOUL] && ui_row("SLGM", E.pick[SOUL], &g, sizeof g) ? g.soul < 6 ? g.soul : 5 : 0;
}
static int enchanted(OskMadeItem *m) {
    if (!E.pick[ITEM] || !E.pick[ENCH]) return 0;
    const OskMadeItem *was = osk_item_made(E.pick[ITEM]);
    const int weapon = osk_items_kind(E.pick[ITEM]) == OSK_ITEM_WEAPON;
    const f32 fill = weapon || !soul() ? 1.f : k_charge[soul()] / k_charge[5];
    memset(m, 0, sizeof *m);
    if (was) *m = *was;
    m->base = osk_item_base(E.pick[ITEM]);
    m->ench = E.pick[ENCH];
    m->n = (u8)effects_of(m->ench, fill * (1.f + 0.0025f * craft_skill()) * ranks(k_enchanter, OSK_ARRAY_COUNT(k_enchanter), 0.2f), m->fx);
    OskItemInfo it;
    osk_items_get(E.pick[ITEM], &it);
    f32 value = (f32)it.value;
    for (u32 i = 0; i < m->n; i++) {
        OskRecMgef g;
        if (ui_row("MGEF", m->fx[i].mgef, &g, sizeof g)) value += 8.f * g.base_cost * powf(m->fx[i].magnitude < 1.f ? 1.f : m->fx[i].magnitude, 1.1f);
    }
    m->value = (s32)value;
    return 1;
}
static void enchant_show(const CraftRow *r) {
    const int all = E.pick[ITEM] && E.pick[ENCH] && E.pick[SOUL];
    OskMadeItem m;
    OskItemInfo it;
    static const CraftRow none = {.what = ENCH};
    static const char *const part[] = {"Item", "Enchantment", "Soul Gem"};
    char names[3][64];
    CraftPart p[3];
    craft_can(all);
    for (u32 i = 0; i < 3; i++) {
        OskRecEnch e;
        const u32 on = E.pick[ITEM + i];
        snprintf(names[i], sizeof names[i], "%s", part[i]);
        if (on && ITEM + i == ENCH) {
            if (ui_row("ENCH", on, &e, sizeof e)) ui_strp(e.name, names[i], sizeof names[i]);
        } else if (on)
            osk_items_get(on, &it), snprintf(names[i], sizeof names[i], "%s", it.name);
        p[i] = (CraftPart){names[i], 1, on != 0};
    }
    craft_list("Requires", p, 3, 0);
    craft.item = E.pick[ITEM] && (!r || r->what == ENCH || r->what == SOUL) ? E.pick[ITEM] : 0; /* what is in the making */
    if (craft.item) W.item = craft.item;
    if (!r && E.pick[ITEM]) r = &none;
    if (!r || r->what == TAKE) {
        if (!r) return;
        osk_items_get(r->form, &it);
        craft_card(ui_swf_item_card(&it, 1, 0));
        return;
    }
    /* what is picked, and over it what the list is on */
    const u32 form = r->what == ITEM && !E.pick[ITEM] ? r->form : E.pick[ITEM];
    if (form && !E.pick[ENCH] && !E.pick[SOUL] && (r->what == ITEM || r == &none)) {
        osk_items_get(form, &it);
        craft_card(ui_swf_item_card(&it, 1, 0));
        return;
    }
    SwfVal o = swf_object(W.p);
    char fx[400] = "", name[64] = "";
    UiEffect e[OSK_ITEM_EFFECTS];
    OskItemEffect f[OSK_ITEM_EFFECTS];
    u32 n = 0;
    if (enchanted(&m)) memcpy(f, m.fx, sizeof f), n = m.n;
    else if ((E.pick[ENCH] || r->what == ENCH) && r != &none) n = effects_of(E.pick[ENCH] ? E.pick[ENCH] : r->form, 1.f + 0.0025f * craft_skill(), f);
    for (u32 i = 0; i < n; i++) e[i] = (UiEffect){f[i].mgef, f[i].magnitude, 0, f[i].duration};
    if (n) ui_effects_text(e, n, fx, sizeof fx);
    if (form) {
        osk_items_get(form, &it);
        snprintf(name, sizeof name, "%s", it.name);
    } else if (r->name[0])
        snprintf(name, sizeof name, "%s", r->name);
    swfm_setn(o, "type", 15);
    swfm_sets(o, "name", name);
    if (form && it.kind == OSK_ITEM_WEAPON) swfm_setn(o, "damage", swf_tonum(W.p, swf_get(W.p, ui_swf_item_card(&it, 1, 0), "damage")));
    else if (form) {
        SwfVal card = ui_swf_item_card(&it, 1, 0);
        swfm_setn(o, "armor", swf_tonum(W.p, swf_get(W.p, card, "armor")));
        swfm_sets(o, "skillText", swf_tostr(W.p, swf_get(W.p, card, "skillText")));
    } else if (r->what == SOUL || E.pick[SOUL]) {
        OskRecSlgm g;
        if (ui_row("SLGM", E.pick[SOUL] ? E.pick[SOUL] : r->form, &g, sizeof g)) swfm_sets(o, "soulLVL", k_soul[g.soul < 6 ? g.soul : 5]);
    }
    swfm_sets(o, "effects", fx);
    swfm_setn(o, "usedCharge", E.pick[SOUL] ? (double)(k_charge[soul()] / k_charge[5]) * 100.0 : 0.0);
    if (!form && r->what == SOUL) osk_items_get(r->form, &it);
    if (form || r->what == SOUL) swfm_setn(o, "weight", (double)it.weight), swfm_setn(o, "value", all ? m.value : it.value);
    craft_card(o);
}
static u32 s_take;
static void take(void *user, int button) {
    (void)user, (void)button;
    char t[128], name[64];
    const u32 ench = ui_item_ench(s_take), base = base_of(ench);
    OskRecEnch e;
    OskItemInfo it;
    if (!base || osk_inv_count(osk_inv_player(), s_take) < 1 || !ui_row("ENCH", base, &e, sizeof e)) return;
    osk_items_get(s_take, &it);
    osk_ench_learn(base);
    osk_inv_remove(osk_inv_player(), s_take, 1);
    ui_strp(e.name, name, sizeof name);
    snprintf(t, sizeof t, "You learned the %s enchantment from destroying this item.", name);
    osk_ui_notice(t);
    craft_done((f32)it.value * 0.0025f, 0, 0);
}
static void enchant_choose(CraftRow *r) {
    if (r->what == TAKE) {
        s_take = r->form;
        if (r->ok) craft_ask("Are you sure you want to destroy this item and learn its effects?", take);
        else osk_ui_notice("The enchantment on this item is already known");
        return;
    }
    if (!r->ok) {
        osk_ui_notice("Chosen enchantment cannot be applied to this item");
        return;
    }
    E.pick[r->what] = r->on ? 0 : r->form;
    for (u32 i = 0; i < craft.n; i++) state(&craft.row[i]);
    craft_redraw();
}
static void enchant(void *user, int button) {
    (void)user, (void)button;
    OskMadeItem m;
    if (!E.pick[SOUL] || !enchanted(&m)) return;
    const u32 form = osk_items_make(&m);
    if (!form) return;
    const int worn = osk_inv_is_equipped(E.pick[ITEM]);
    const f32 xp = k_charge[soul()] * 0.0002f;
    osk_inv_remove(osk_inv_player(), E.pick[ITEM], 1);
    osk_inv_remove(osk_inv_player(), E.pick[SOUL], 1);
    osk_inv_add(osk_inv_player(), form, 1, 0);
    if (worn) osk_inv_equip(form, 1);
    memset(&E, 0, sizeof E);
    craft_done(xp, form, 1);
}
static void enchant_craft(void) { craft_ask("Enchant item?", enchant); }
const CraftMode craft_mode_enchant = {"EnchantConstruct", "Choose an item to destroy and learn its Enchantment, or combine an Item, Enchantment, and Soul Gem to create magic items", "Select", 0, enchant_open, enchant_categories, enchant_rows, enchant_show, enchant_choose, enchant_craft, NULL};
