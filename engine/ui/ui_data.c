/* See ui_data.h. */
#include "ui/ui_data.h"

#include "inventory/inventory.h"

#include <stdio.h>
#include <string.h>

static struct { char type[5]; u8 open; OskRecLookup t; } s_tab[64];

const OskRecLookup *ui_tab(const char type[5]) {
    for (u32 i = 0; i < OSK_ARRAY_COUNT(s_tab); i++) {
        if (!s_tab[i].open) {
            memcpy(s_tab[i].type, type, 5);
            s_tab[i].open = 1;
            osk_rec_lookup_open(&s_tab[i].t, OSK_FOURCC(type[0], type[1], type[2], type[3]));
        }
        if (!memcmp(s_tab[i].type, type, 4)) return s_tab[i].t.ok ? &s_tab[i].t : NULL;
    }
    return NULL;
}
int ui_row(const char type[5], u32 form, void *out, u32 size) {
    const OskRecLookup *t = ui_tab(type);
    memset(out, 0, size);
    return t && form && osk_rec_lookup_row(t, form, out, size);
}
static void str_in(const char *pool, OskRecStr s, char *out, u32 cap) {
    const OskRecLookup *t = ui_tab(pool);
    out[0] = 0;
    if (t && s) osk_rec_lookup_str(t, s, out, cap);
}
void ui_strp(OskRecStr s, char *out, u32 cap) { str_in("STRP", s, out, cap); }
void ui_stru(OskRecStr s, char *out, u32 cap) { str_in("STRU", s, out, cap); }

static u32 forms_in(const OskRecLookup *t, OskRecList l, u32 *out, u32 cap) { return t ? osk_rec_lookup_list(t, l, 1, out, cap) : 0; }
int ui_item_in_list(u32 item, const char type[5], u32 flst) {
    OskRecItem it;
    OskRecList l;
    u32 kw[16], of[64];
    if (!ui_row("FLST", flst, &l, sizeof l)) return 0;
    const u32 n = forms_in(ui_tab("FLST"), l, of, 64);
    u8 row[96];
    if (!ui_row(type, item, row, sizeof row)) return 0;
    memcpy(&it, row, sizeof it);
    const u32 k = forms_in(ui_tab(type), it.keywords, kw, 16);
    for (u32 i = 0; i < n; i++) {
        if (of[i] == item) return 1;
        for (u32 j = 0; j < k; j++)
            if (kw[j] == of[i]) return 1;
    }
    return 0;
}

u32 ui_item_keywords(u32 item, u32 *out, u32 cap) {
    static const char k[][5] = {"WEAP", "ARMO", "AMMO", "MISC", "ALCH", "INGR", "BOOK", "SLGM"};
    for (u32 i = 0; i < OSK_ARRAY_COUNT(k); i++) {
        u8 row[96];
        OskRecItem it;
        if (!ui_row(k[i], item, row, sizeof row)) continue;
        memcpy(&it, row, sizeof it);
        return forms_in(ui_tab(k[i]), it.keywords, out, cap);
    }
    return 0;
}

void ui_spell_name(const OskUiSpell *s, char *out, u32 cap) {
    OskRecSpel sp;
    OskRecShou sh;
    out[0] = 0;
    if (s->kind == OSK_UI_SHOUT) {
        if (ui_row("SHOU", s->form, &sh, sizeof sh)) ui_strp(sh.name, out, cap);
    } else if (ui_row("SPEL", s->form, &sp, sizeof sp))
        ui_strp(sp.name, out, cap);
}
void ui_mgef_name(u32 mgef, char *out, u32 cap) {
    OskRecMgef m;
    out[0] = 0;
    if (ui_row("MGEF", mgef, &m, sizeof m)) ui_strp(m.name, out, cap);
}

typedef struct Out { char *s; u32 n, cap; } Out;
static void put(Out *o, const char *s, u32 len) {
    if (o->n + len + 1 > o->cap) return; /* whole pieces, so no tag is cut in half */
    memcpy(o->s + o->n, s, len);
    o->s[o->n += len] = 0;
}
static void number(Out *o, const char *s, u32 len) {
    char b[160];
    const int n = snprintf(b, sizeof b, UI_NUM_OPEN "%.*s" UI_NUM_CLOSE, (int)len, s);
    put(o, b, (u32)n);
}
static void numberf(Out *o, f32 v) {
    char b[24];
    number(o, b, (u32)snprintf(b, sizeof b, "%d", (int)(v + 0.5f)));
}

u32 ui_effects_text(const UiEffect *e, u32 n, char *out, u32 cap) {
    Out o = {out, 0, cap};
    u32 shown = 0;
    out[0] = 0;
    for (u32 i = 0; i < n; i++) {
        OskRecMgef m;
        OskRecMgtx x;
        char t[512];
        if (!ui_row("MGEF", e[i].mgef, &m, sizeof m) || (m.flags & OSK_MGEF_F_HIDE_IN_UI)) continue;
        t[0] = 0;
        if (ui_row("MGTX", e[i].mgef, &x, sizeof x)) ui_stru(x.desc, t, sizeof t);
        if (shown++) put(&o, " ", 1);
        if (!t[0]) { /* no sentence: "+3 Fire hazard 12 secs" */
            if (!(m.flags & OSK_MGEF_F_NO_MAGNITUDE) && e[i].mag > 0) {
                put(&o, m.flags & OSK_MGEF_F_DETRIMENTAL ? "-" : "+", 1);
                numberf(&o, e[i].mag);
                put(&o, " ", 1);
            }
            ui_strp(m.name, t, sizeof t);
            put(&o, t, (u32)strlen(t));
            if (!(m.flags & OSK_MGEF_F_NO_DURATION) && e[i].dur) {
                put(&o, " ", 1);
                numberf(&o, (f32)e[i].dur);
                put(&o, " secs", 5);
            }
            continue;
        }
        for (const char *p = t; *p;) {
            const char *a = strchr(p, '<'), *b = a ? strchr(a, '>') : NULL;
            if (!b) {
                put(&o, p, (u32)strlen(p));
                break;
            }
            put(&o, p, (u32)(a - p));
            if (!strncmp(a, "<mag>", 5) || !strncmp(a, "<Mag>", 5)) numberf(&o, e[i].mag);
            else if (!strncmp(a, "<dur>", 5) || !strncmp(a, "<Dur>", 5)) numberf(&o, (f32)e[i].dur);
            else if (!strncmp(a, "<area>", 6)) numberf(&o, (f32)e[i].area);
            else number(&o, a + 1, (u32)(b - a - 1));
            p = b + 1;
        }
    }
    return shown;
}

u32 ui_spell_effects(u32 spel, UiEffect *out, u32 cap) {
    OskRecSpel s;
    u32 raw[8 * 4];
    if (!ui_row("SPEL", spel, &s, sizeof s)) return 0;
    u32 n = osk_rec_lookup_list(ui_tab("SPEL"), s.effects, 4, raw, cap < 8 ? cap : 8), k = 0;
    for (u32 i = 0; i < n; i++) {
        if (s.cond_mask >> i & 1) continue; /* needs a perk */
        out[k].mgef = raw[i * 4];
        memcpy(&out[k].mag, &raw[i * 4 + 1], 4);
        out[k].area = raw[i * 4 + 2];
        out[k++].dur = raw[i * 4 + 3];
    }
    return k;
}

u32 ui_item_ench(u32 item) {
    const OskMadeItem *m = osk_item_made(item);
    OskRecWeap w;
    OskRecArmo a;
    if (m && m->ench) return m->ench;
    item = osk_item_base(item);
    if (ui_row("WEAP", item, &w, sizeof w)) return w.enchantment;
    return ui_row("ARMO", item, &a, sizeof a) ? a.enchantment : 0;
}
u32 ui_ench_effects(u32 ench, UiEffect *out, u32 cap) {
    OskRecEnch e;
    u32 raw[8 * 4];
    if (!ench || !ui_row("ENCH", ench, &e, sizeof e)) return 0;
    const u32 n = osk_rec_lookup_list(ui_tab("ENCH"), e.effects, 4, raw, cap < 8 ? cap : 8);
    for (u32 i = 0; i < n; i++) {
        out[i].mgef = raw[i * 4];
        memcpy(&out[i].mag, &raw[i * 4 + 1], 4);
        out[i].area = raw[i * 4 + 2];
        out[i].dur = raw[i * 4 + 3];
    }
    return n;
}
