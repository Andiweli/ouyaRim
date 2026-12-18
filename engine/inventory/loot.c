/* Levelled-list loot resolution and the container/corpse store (see inventory.h). Agent I1.
 *
 * LVLI rules: roll chance-none first (evaluating LVLG global when present, else LVLD); "use all" (0x4) resolves
 * every entry at or below the player/encounter level; otherwise one entry is picked uniformly among entries <= level,
 * restricted to the highest such level unless "calculate from all levels" (0x1) is set; "calculate for each item in
 * count" (0x2) repeats the roll count times instead of multiplying the result. Lists nest (depth cap 8). */
#include "inventory/inventory.h"
#include "inventory/inv_internal.h"

#include <osk/records.h>

#include <string.h>

#include "core/log.h"

#define LVL_MAX_ENTRIES 64
#define LVL_MAX_DEPTH 8

u32 osk_loot_seed(u32 ref) {
    u32 h = ref * 0x9E3779B1u ^ 0x85EBCA6Bu;
    h ^= h >> 15;
    h *= 0x2C1B3C6Du;
    h ^= h >> 12;
    return h ? h : 1u;
}

static u32 s_loot_level = 1u;
static OskLootGlobalFn s_global_fn;

void osk_loot_set_level(u32 level) { s_loot_level = level ? level : 1u; }
u32 osk_loot_level(void) { return s_loot_level ? s_loot_level : 1u; }
void osk_loot_set_global_fn(OskLootGlobalFn fn) { s_global_fn = fn; }

static u32 add_item(OskInventory *out, u32 form, s32 count) {
    if (count <= 0) return 0;
    u8 k = osk_items_kind(form);
    if (k == OSK_ITEM_NONE) return 0;
    OskItemInfo it;
    if (osk_items_get(form, &it) && !it.playable) return 0; /* unnamed = non-playable */
    return osk_inv_add(out, form, count, 0) > 0;
}

static u32 lvli_rec(u32 form, s32 count, u32 *seed, u32 level, OskInventory *out, int depth) {
    if (count <= 0) return 0;
    if (!inv_is_lvli(form)) return add_item(out, form, count);
    if (depth >= LVL_MAX_DEPTH) return 0;
    const OskRecLookup *t = inv_tab(INV_TAB_LVLI);
    OskRecLvl l;
    if (!osk_rec_lookup_row(t, form, &l, sizeof l)) return 0;
    u32 e[LVL_MAX_ENTRIES * 3];
    u32 n = osk_rec_lookup_list(t, l.entries, 3, e, LVL_MAX_ENTRIES);
    if (!n) return 0;
    u32 chance_none = l.chance_none;
    if (l.global) {
        f32 gv = -1.f;
        if (s_global_fn) gv = s_global_fn(l.global);
        else if (!inv_read_glob(l.global, &gv)) gv = -1.f;
        if (gv >= 0.f) chance_none = gv >= 100.f ? 100u : (u32)(gv + 0.5f);
    }
    int each = (l.flags & 0x2u) != 0, all = (l.flags & 0x4u) != 0, all_levels = (l.flags & 0x1u) != 0;
    u32 rolls = each ? (u32)(count > 32 ? 32 : count) : 1u;
    s32 mult = each ? 1 : count;
    u32 added = 0;
    for (u32 r = 0; r < rolls; r++) {
        if (chance_none && (inv_rand(seed) % 100u) < chance_none) continue;
        if (all) {
            for (u32 i = 0; i < n; i++)
                if (e[i * 3] <= level) added += lvli_rec(e[i * 3 + 1], (s32)e[i * 3 + 2] * mult, seed, level, out, depth + 1);
            continue;
        }
        u32 top = 0, cand = 0;
        for (u32 i = 0; i < n; i++)
            if (e[i * 3] <= level && e[i * 3] > top) top = e[i * 3];
        for (u32 i = 0; i < n; i++)
            if (e[i * 3] <= level && (all_levels || e[i * 3] == top)) cand++;
        if (!cand) continue;
        u32 pick = inv_rand(seed) % cand;
        for (u32 i = 0; i < n; i++) {
            if (!(e[i * 3] <= level && (all_levels || e[i * 3] == top))) continue;
            if (pick-- == 0) {
                added += lvli_rec(e[i * 3 + 1], (s32)e[i * 3 + 2] * mult, seed, level, out, depth + 1);
                break;
            }
        }
    }
    return added;
}

u32 osk_loot_resolve_lvli(u32 lvli, s32 count, u32 *seed, u32 level, OskInventory *out) {
    return lvli_rec(lvli, count, seed, level ? level : 1u, out, 0);
}

u32 osk_loot_add_entry(u32 form, s32 count, u32 *seed, u32 level, OskInventory *out) {
    return lvli_rec(form, count, seed, level ? level : 1u, out, 0);
}

u32 osk_loot_resolve_container(u32 cont, u32 seed, u32 level, OskInventory *out) {
    const OskRecLookup *t = inv_tab(INV_TAB_CONT);
    OskRecCont c;
    if (!t || !osk_rec_lookup_row(t, cont, &c, sizeof c)) return 0;
    u32 e[64 * 2];
    u32 n = osk_rec_lookup_list(t, c.items, 2, e, 64), added = 0;
    for (u32 i = 0; i < n; i++) added += osk_loot_add_entry(e[i * 2], (s32)e[i * 2 + 1], &seed, level, out);
    return added;
}

u32 osk_loot_resolve_npc(u32 npc, u32 seed, u32 level, OskInventory *out) {
    const OskRecLookup *t = inv_tab(INV_TAB_NPC);
    OskRecNpc n;
    if (!t || !osk_rec_lookup_row(t, npc, &n, sizeof n)) return 0;
    u32 death_item = n.death_item;
    /* "use inventory" template flag (ACBS template flags 0x100): inventory + outfit come from the template NPC_ */
    for (int d = 0; d < 4 && (n.template_flags & 0x100u) && n.template_form && osk_items_is_npc(n.template_form); d++) {
        OskRecNpc tn;
        if (!osk_rec_lookup_row(t, n.template_form, &tn, sizeof tn)) break;
        n = tn;
        if (!death_item) death_item = n.death_item;
    }
    u32 added = 0, e[64 * 2];
    u32 k = osk_rec_lookup_list(t, n.inventory, 2, e, 64);
    for (u32 i = 0; i < k; i++) added += osk_loot_add_entry(e[i * 2], (s32)e[i * 2 + 1], &seed, level, out);
    const OskRecLookup *ot = inv_tab(INV_TAB_OTFT);
    OskRecOtft o;
    if (n.outfit && ot && osk_rec_lookup_row(ot, n.outfit, &o, sizeof o)) {
        u32 items[32];
        u32 m = osk_rec_lookup_list(ot, o.items, 1, items, 32);
        for (u32 i = 0; i < m; i++) added += osk_loot_add_entry(items[i], 1, &seed, level, out);
    }
    if (death_item) added += osk_loot_add_entry(death_item, 1, &seed, level, out);
    return added;
}

/* ------------------------------------------------------------------ container store */
typedef struct ContSlot {
    u32 ref, base;
    u8 kind, modified, used, pad;
    u32 lru;
    OskInventory inv;
    OskInvStack st[OSK_CONT_STACKS];
} ContSlot;

static struct {
    ContSlot s[OSK_CONT_MAX];
    u32 clock;
} C;

void inv_loot_reset(void) { memset(&C, 0, sizeof C); }

static ContSlot *find(u32 ref) {
    for (u32 i = 0; i < OSK_CONT_MAX; i++)
        if (C.s[i].used && C.s[i].ref == ref) return &C.s[i];
    return NULL;
}

static int slot_has_quest(const ContSlot *s) {
    for (u32 i = 0; i < s->inv.n; i++)
        if (s->st[i].flags & OSK_INVF_QUEST) return 1;
    return 0;
}

static ContSlot *alloc_slot(void) {
    ContSlot *untouched = NULL, *empty_mod = NULL, *old_nonquest = NULL, *oldest = NULL;
    for (u32 i = 0; i < OSK_CONT_MAX; i++) {
        ContSlot *s = &C.s[i];
        if (!s->used) return s;
        if (!s->modified && (!untouched || s->lru < untouched->lru)) untouched = s;
        if (s->modified && s->inv.n == 0 && (!empty_mod || s->lru < empty_mod->lru)) empty_mod = s;
        if (s->modified && !slot_has_quest(s) && (!old_nonquest || s->lru < old_nonquest->lru)) old_nonquest = s;
        if (!oldest || s->lru < oldest->lru) oldest = s;
    }
    if (untouched) return untouched;
    if (empty_mod) return empty_mod;
    if (old_nonquest) return old_nonquest;
    return oldest;
}

int osk_loot_emptied(u32 ref) {
    const ContSlot *s = ref ? find(ref) : NULL;
    return s && !s->inv.n;
}
static OskLootExtraFn s_extra;
void osk_loot_set_extra(OskLootExtraFn fn) { s_extra = fn; }
OskInventory *osk_loot_open_level(u32 ref, u32 base, u32 kind, u32 level) {
    ContSlot *s = find(ref);
    if (!s) {
        s = alloc_slot();
        if (!s) {
            OSK_LOGW("items: container store full (%u modified containers)", OSK_CONT_MAX);
            return NULL;
        }
        memset(s, 0, sizeof *s);
        s->used = 1;
        s->ref = ref;
        s->base = base;
        s->kind = (u8)kind;
        osk_inv_init(&s->inv, s->st, OSK_CONT_STACKS);
        u32 seed = osk_loot_seed(ref);
        u32 lv = level ? level : osk_loot_level();
        if (kind == OSK_CONT_KIND_CORPSE) osk_loot_resolve_npc(base, seed, lv, &s->inv);
        else if (kind == OSK_CONT_KIND_CONTAINER) osk_loot_resolve_container(base, seed, lv, &s->inv);
        if (s_extra) s_extra(ref, &s->inv, &seed);
        s->inv.revision = 1;
    }
    s->lru = ++C.clock;
    return &s->inv;
}
OskInventory *osk_loot_open(u32 ref, u32 base, u32 kind) {
    return osk_loot_open_level(ref, base, kind, osk_loot_level());
}

void osk_loot_touch(u32 ref) {
    ContSlot *s = find(ref);
    if (s) s->modified = 1;
}

u32 osk_loot_stored(void) {
    u32 n = 0;
    for (u32 i = 0; i < OSK_CONT_MAX; i++) n += C.s[i].used && C.s[i].modified;
    return n;
}

#define LOOT_MAGIC OSK_FOURCC('O', 'S', 'L', 'T')
u32 osk_loot_save(void *dst, u32 cap) {
    u8 *p = (u8 *)dst, *end = p + cap;
    u32 magic = LOOT_MAGIC, ver = 1, n = osk_loot_stored();
    if (cap < 12) return 0;
    INV_PUT(p, magic);
    INV_PUT(p, ver);
    INV_PUT(p, n);
    for (u32 i = 0; i < OSK_CONT_MAX; i++) {
        const ContSlot *s = &C.s[i];
        if (!s->used || !s->modified) continue;
        u32 kind = s->kind, cnt = s->inv.n;
        if ((size_t)(end - p) < 16u + cnt * sizeof(OskInvStack)) return 0;
        INV_PUT(p, s->ref);
        INV_PUT(p, s->base);
        INV_PUT(p, kind);
        INV_PUT(p, cnt);
        memcpy(p, s->st, cnt * sizeof(OskInvStack));
        p += cnt * sizeof(OskInvStack);
    }
    return (u32)(p - (u8 *)dst);
}

OskResult osk_loot_load(const void *src, u32 size) {
    const u8 *p = (const u8 *)src, *end = p + size;
    u32 magic, ver, n;
    if (size < 12) return OSK_ERR_FORMAT;
    INV_GET(p, magic);
    INV_GET(p, ver);
    INV_GET(p, n);
    if (magic != LOOT_MAGIC || ver != 1 || n > OSK_CONT_MAX) return OSK_ERR_FORMAT;
    /* validate first, then apply */
    const u8 *q = p;
    for (u32 i = 0; i < n; i++) {
        u32 hdr[4];
        if ((size_t)(end - q) < sizeof hdr) return OSK_ERR_FORMAT;
        memcpy(hdr, q, sizeof hdr);
        if (hdr[3] > OSK_CONT_STACKS || (size_t)(end - q) < sizeof hdr + hdr[3] * sizeof(OskInvStack)) return OSK_ERR_FORMAT;
        q += sizeof hdr + hdr[3] * sizeof(OskInvStack);
    }
    inv_loot_reset();
    for (u32 i = 0; i < n; i++) {
        ContSlot *s = &C.s[i];
        u32 kind, cnt;
        INV_GET(p, s->ref);
        INV_GET(p, s->base);
        INV_GET(p, kind);
        INV_GET(p, cnt);
        s->kind = (u8)kind;
        s->used = s->modified = 1;
        osk_inv_init(&s->inv, s->st, OSK_CONT_STACKS);
        memcpy(s->st, p, cnt * sizeof(OskInvStack));
        p += cnt * sizeof(OskInvStack);
        s->inv.n = (u16)cnt;
        for (u32 k = 0; k < cnt; k++)
            if (s->st[k].count <= 0) s->st[k].count = 1;
        s->lru = ++C.clock;
    }
    return OSK_OK;
}
