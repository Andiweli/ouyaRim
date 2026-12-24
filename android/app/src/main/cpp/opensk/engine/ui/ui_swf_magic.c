/* The magic menu's movie: spells, powers, shouts and what the player is under. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "game/favorites.h"
#include "game/skills.h"
#include "ui/ui_data.h"
#include "ui/ui_internal.h"
#include "ui/ui_swf_int.h"

#define W ui_swf
#define ITEMS "Menu_mc.InventoryLists_mc.ItemsListHolder.List_mc"
enum { F_FAV = 1, F_SCHOOL = 2, F_SHOUT = 64, F_POWER = 128, F_ACTIVE = 256 }; /* F_SCHOOL << k, k as k_school */
static const struct { int av; const char *name; } k_school[] = {
    {18, "Alteration"}, {21, "Illusion"}, {20, "Destruction"}, {19, "Conjuration"}, {22, "Restoration"}};

typedef struct Row { OskUiSpell s; char name[48]; int av; u32 min_skill; u8 concentration, spel_type; } Row;
static struct {
    Row row[192];
    u32 n;
    int to_tween, nsaved;
    double saved[16];
} V;

static int by_name(const void *a, const void *b) { return strcasecmp(((const Row *)a)->name, ((const Row *)b)->name); }

static u32 list(OskUiSpell *s, u32 cap) { return W.ctx->magic ? W.ctx->magic->list(s, cap) : 0; }

static void fmt_duration(f32 sec, char *out, size_t cap) {
    if (sec <= 0.f) {
        snprintf(out, cap, "%s", ui_say("Active"));
        return;
    }
    const int s = (int)(sec + 0.5f);
    if (s >= 3600) snprintf(out, cap, "%dh %dm", s / 3600, (s % 3600) / 60);
    else if (s >= 60) snprintf(out, cap, "%dm %ds", s / 60, s % 60);
    else snprintf(out, cap, "%ds", s);
}

static void fill(void) {
    OskUiSpell s[192];
    const u32 n = list(s, OSK_ARRAY_COUNT(s));
    V.n = 0;
    for (u32 i = 0; i < n && V.n < OSK_ARRAY_COUNT(V.row); i++) {
        Row *r = &V.row[V.n];
        memset(r, 0, sizeof *r);
        r->s = s[i];
        OskRecSpel sp;
        ui_spell_name(&s[i], r->name, sizeof r->name);
        if (s[i].kind != OSK_UI_SHOUT && ui_row("SPEL", s[i].form, &sp, sizeof sp)) {
            r->concentration = sp.cast_type == OSK_CAST_CONCENTRATION;
            r->spel_type = sp.type;
            UiEffect e[8];
            const u32 ne = ui_spell_effects(s[i].form, e, 8);
            f32 top = -1;
            char fx[256], desc[256];
            int any_visible = 0;
            for (u32 k = 0; k < ne; k++) { /* the costliest effect is the spell's school */
                OskRecMgef m;
                if (!ui_row("MGEF", e[k].mgef, &m, sizeof m)) continue;
                if (!(m.flags & OSK_MGEF_F_HIDE_IN_UI)) any_visible = 1;
                const f32 cost = m.base_cost * powf(e[k].mag > 1 ? e[k].mag : 1, 1.1f) * (e[k].dur > 10 ? (f32)e[k].dur * 0.1f : 1);
                if (cost > top) top = cost, r->av = m.skill, r->min_skill = m.min_skill;
            }
            if (s[i].kind == OSK_UI_ACTIVE) {
                const u32 shown = ui_effects_text(e, ne, fx, sizeof fx);
                desc[0] = 0;
                if (sp.desc) ui_strp(sp.desc, desc, sizeof desc);
                const int is_disease = sp.type == OSK_SPEL_DISEASE || sp.type == OSK_SPEL_ADDICTION;
                /* Keep all visible abilities, Standing Stones, blessings, diseases, and timed effects; only hide internal hidden abilities. */
                if (!shown && !desc[0] && !is_disease && (!r->name[0] || !any_visible)) continue;
                for (u32 k = 0; k < ne && !r->name[0]; k++) ui_mgef_name(e[k].mgef, r->name, sizeof r->name);
                if (!r->name[0]) snprintf(r->name, sizeof r->name, is_disease ? "Disease" : "Active Effect");
            }
        }
        V.n++;
    }
    qsort(V.row, V.n, sizeof V.row[0], by_name);
    SwfVal a = swf_array(W.p);
    for (u32 i = 0; i < V.n; i++) {
        const Row *r = &V.row[i];
        u32 flag = r->s.kind == OSK_UI_SHOUT ? F_SHOUT : r->s.kind == OSK_UI_POWER ? F_POWER : r->s.kind == OSK_UI_ACTIVE ? F_ACTIVE : 0;
        for (u32 k = 0; !flag && k < OSK_ARRAY_COUNT(k_school); k++)
            if (k_school[k].av == r->av) flag = F_SCHOOL << k;
        SwfVal e = swf_object(W.p);
        swfm_sets(e, "text", r->name);
        const int eq = r->s.kind == OSK_UI_POWER ? (r->s.equip ? 1 : 0) : (int)r->s.equip;
        swfm_setn(e, "equipState", eq);
        swfm_setb(e, "equipped", eq != 0);
        const int fav = flag != F_ACTIVE && osk_favorite(r->s.form);
        swfm_setn(e, "filterFlag", flag | (fav ? F_FAV : 0));
        swfm_setb(e, "enabled", r->s.kind != OSK_UI_SHOUT || r->s.words);
        swfm_setb(e, "favorite", fav);
        if (r->s.kind == OSK_UI_ACTIVE) {
            char tbuf[32];
            fmt_duration(r->s.left, tbuf, sizeof tbuf);
            swfm_setn(e, "timeRemaining", r->s.left);
            swfm_sets(e, "timeText", tbuf);
        }
        swf_push(W.p, a, e);
    }
    swf_set(W.p, swf_path(W.p, ITEMS), "entryList", a);
    swf_delegate(W.p, "InvalidateListData", 0, NULL);
    ui_swf_player_info();
}

static const Row *selected(void) {
    const double d = swfm_getn(ITEMS ".iSelectedIndex");
    return d >= 0 && d < V.n ? &V.row[(int)d] : NULL;
}

static SwfVal info(const Row *r) {
    SwfVal o = swf_object(W.p);
    char fx[700];
    UiEffect e[8];
    const OskPlayerSkills *sk = W.ctx->skills;
    swfm_sets(o, "name", r->name);
    if (r->s.kind == OSK_UI_SHOUT) {
        OskRecShou sh;
        ui_row("SHOU", r->s.form, &sh, sizeof sh);
        char secs[48] = "";
        for (int k = 0; k < 3; k++) {
            OskRecWoop w;
            char key[16], t[48];
            if (!sh.words[k] || !ui_row("WOOP", sh.words[k], &w, sizeof w)) continue;
            ui_strp(w.name, t, sizeof t);
            snprintf(key, sizeof key, "dragonWord%d", k);
            swfm_sets(o, key, t);
            ui_strp(w.translation, t, sizeof t);
            snprintf(key, sizeof key, "word%d", k);
            swfm_sets(o, key, t);
            snprintf(key, sizeof key, "unlocked%d", k);
            swfm_setb(o, key, k < r->s.words);
            snprintf(secs + strlen(secs), sizeof secs - strlen(secs), "%s%d", secs[0] ? ", " : "", (int)(sh.recovery[k] + 0.5f));
        }
        const u32 w = r->s.words ? r->s.words - 1u : 0;
        ui_strp(sh.desc, fx, sizeof fx);
        if (!fx[0]) ui_effects_text(e, ui_spell_effects(sh.spells[w], e, 8), fx, sizeof fx);
        swfm_setn(o, "type", 10);
        swfm_sets(o, "spellCost", secs);
    } else {
        OskRecSpel sp;
        const int have_sp = ui_row("SPEL", r->s.form, &sp, sizeof sp);
        const u32 ne = ui_spell_effects(r->s.form, e, 8);
        fx[0] = 0;
        ui_effects_text(e, ne, fx, sizeof fx);
        if (!fx[0] && have_sp && sp.desc) ui_strp(sp.desc, fx, sizeof fx);
        if (!fx[0] && ne > 0) ui_mgef_name(e[0].mgef, fx, sizeof fx);
        swfm_setn(o, "type", r->s.kind == OSK_UI_POWER ? 13 : r->s.kind == OSK_UI_ACTIVE ? 11 : 7);
        swfm_setn(o, "timeRemaining", r->s.left);
        swfm_setn(o, "equipState", r->s.equip);
        if (r->s.kind == OSK_UI_ACTIVE) {
            char tbuf[32];
            fmt_duration(r->s.left, tbuf, sizeof tbuf);
            swfm_sets(o, "timeText", tbuf);
            swfm_sets(o, "castLevel", r->spel_type == OSK_SPEL_DISEASE ? "Disease"
                                    : r->spel_type == OSK_SPEL_ADDICTION ? "Affliction" : tbuf);
            if (r->s.left <= 0.f) {
                if (!fx[0]) snprintf(fx, sizeof fx, "%s", ui_say("Active"));
                else if (strlen(fx) + 10 < sizeof fx) strcat(fx, ui_say(" (Active)"));
            }
        } else if (r->s.kind == OSK_UI_POWER) {
            const int lesser = r->spel_type == OSK_SPEL_LESSER_POWER;
            swfm_sets(o, "castLevel", lesser ? "Lesser Power" : "Power");
            swfm_sets(o, "spellCost", lesser ? "At Will" : "Once a day");
        } else if (r->s.kind == OSK_UI_SPELL) {
            static const char *const lvl[] = {"Novice", "Apprentice", "Adept", "Expert", "Master"};
            swfm_sets(o, "castLevel", lvl[r->min_skill >= 100 ? 4 : r->min_skill / 25]);
            swfm_setn(o, "spellCost", floorf(r->s.cost + 0.5f));
            swfm_setn(o, "castTime", r->concentration ? 0 : 1);
            for (u32 k = 0; k < OSK_ARRAY_COUNT(k_school); k++)
                if (k_school[k].av == r->av && sk) {
                    const int s = r->av - OSK_AV_FIRST_SKILL;
                    swfm_sets(o, "magicSchoolName", k_school[k].name);
                    swfm_setn(o, "magicSchoolLevel", floorf(osk_skills_value(sk, s)));
                    swfm_setn(o, "magicSchoolPct", (double)osk_skills_progress(sk, s) * 100.0);
                }
        }
    }
    swfm_sets(o, "effects", fx);
    return o;
}

static void magic_open(void) {
    ui_swf_sound("UIInventoryOpenSD");
    static const char *const cat[] = {"FAVORITES", "ALL", "ALTERATION", "ILLUSION", "DESTRUCTION", "CONJURATION", "RESTORATION", "SHOUTS", "POWERS", "ACTIVE EFFECTS"};
    static const u32 flag[] = {F_FAV, 2 | 4 | 8 | 16 | 32 | F_SHOUT | F_POWER, 2, 4, 8, 16, 32, F_SHOUT, F_POWER, F_ACTIVE};
    SwfVal plat[2] = {swf_num(3), swf_bool(0)}, mouse = swfm_str("Mouse"), a[30];
    V.to_tween = 0;
    swfm_call("SetPlatform", 2, plat);
    swfm_call("Menu_mc.InitExtensions", 0, NULL);
    swfm_call("Menu_mc.InventoryLists_mc.CategoriesListHolder.ListBackground.gotoAndStop", 1, &mouse);
    swfm_call("Menu_mc.InventoryLists_mc.ItemsListHolder.ListBackground.gotoAndStop", 1, &mouse);
    for (u32 i = 0; i < OSK_ARRAY_COUNT(cat); i++) {
        a[i * 3] = swfm_str(cat[i]);
        a[i * 3 + 1] = swf_num(flag[i]);
        a[i * 3 + 2] = swf_bool(i == 1); /* TESV.exe MagicMenu: only ALL is never hidden; the rest hide while empty */
    }
    swf_delegate(W.p, "SetCategoriesList", 30, a);
    swf_set(W.p, swf_path(W.p, "Menu_mc"), "iHideButtonFlag", swf_num(F_ACTIVE));
    fill();
    if (V.nsaved) {
        SwfVal s[16];
        for (int i = 0; i < V.nsaved; i++) s[i] = swf_num(V.saved[i]);
        swf_delegate(W.p, "RestoreIndices", V.nsaved, s);
    }
}

/* the STAT a spell or shout is shown by */
static u32 sign_of(const Row *r) {
    OskRecSpel sp;
    OskRecShou sh;
    if (r->s.kind == OSK_UI_SHOUT) return ui_row("SHOU", r->s.form, &sh, sizeof sh) ? sh.menu_object : 0;
    return ui_row("SPEL", r->s.form, &sp, sizeof sp) ? sp.menu_object : 0;
}

static void unlock_selected_shout(const Row *r) {
    if (!r || r->s.kind != OSK_UI_SHOUT) return;
    if (r->s.words >= 3) {
        osk_ui_notice("All words of this shout are already unlocked.");
        return;
    }
    if (!W.ctx || W.ctx->dragon_souls == 0) {
        osk_ui_notice("Dragon Souls are required to unlock shouts.");
        return;
    }
    if (W.ctx->magic && W.ctx->magic->unlock_shout && W.ctx->magic->unlock_shout(r->s.form)) {
        ui_swf_sound("UIShoutUnlock");
        fill();
    } else {
        osk_ui_notice("No learned words available to unlock.");
    }
}

static void magic_request(const char *n, SwfVal id, int argc, const SwfVal *argv) {
    const Row *r = selected();
    if (!strcmp(n, "RequestItemCardInfo")) {
        if (r) {
            SwfVal o = info(r);
            swf_respond(W.p, id, 1, &o);
        }
    } else if (!strcmp(n, "UpdateItem3D")) {
        W.item = r && argc && swf_tobool(W.p, argv[0]) ? sign_of(r) : 0;
    } else if (!strcmp(n, "ItemSelect")) {
        if (r && r->s.kind != OSK_UI_ACTIVE && W.ctx->magic) {
            W.ctx->magic->select(r->s.form, argc && swf_tonum(W.p, argv[0]) == 1);
            fill();
        }
    } else if (!strcmp(n, "UnlockShout") || !strcmp(n, "ShoutUnlock")) {
        unlock_selected_shout(r);
    } else if (!strcmp(n, "ShowTweenMenu")) {
        V.to_tween = 1;
    } else if (!strcmp(n, "CloseMenu")) {
        swfm_go(V.to_tween ? OSK_UI_TWEEN : OSK_UI_NONE);
    } else if (!strcmp(n, "SaveIndices") && argc) {
        V.nsaved = ui_swf_numbers(argv[0], V.saved, 16);
    }
}
static int magic_buttons(u32 pressed) {
    if (pressed & OSK_BTN_START) {
        swfm_go(OSK_UI_NONE);
        return 1;
    }
    ui_swf_hands(pressed);
    const Row *r = selected();
    if (pressed & OSK_BTN_SQUARE && r && r->s.kind == OSK_UI_SHOUT) {
        unlock_selected_shout(r);
        return 1;
    }
    if (pressed & OSK_BTN_TRIANGLE && r && r->s.kind != OSK_UI_ACTIVE) {
        osk_favorite_toggle(r->s.form);
        fill();
    }
    return 0;
}
const SwfMenu swf_menu_magic = {magic_open, magic_request, magic_buttons, NULL, NULL, NULL};
