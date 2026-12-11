/* Inventories, the player's equipment, consumables and the INVT save blob (see inventory.h). Agent I1. */
#include "inventory/inventory.h"
#include "inventory/inv_internal.h"

#include <string.h>

#include "core/log.h"

/* ------------------------------------------------------------------ generic inventory */
void osk_inv_init(OskInventory *inv, OskInvStack *storage, u32 cap) {
    inv->s = storage;
    inv->cap = (u16)(cap > 0xFFFFu ? 0xFFFFu : cap);
    inv->n = 0;
    inv->revision = 1;
}

void osk_inv_clear(OskInventory *inv) {
    inv->n = 0;
    inv->revision++;
}

static int stack_of(const OskInventory *inv, u32 form, u16 flags) {
    const u16 key = flags & (OSK_INVF_STOLEN | OSK_INVF_QUEST);
    for (u32 i = 0; i < inv->n; i++)
        if (inv->s[i].form == form && (inv->s[i].flags & (OSK_INVF_STOLEN | OSK_INVF_QUEST)) == key) return (int)i;
    return -1;
}

s32 osk_inv_add(OskInventory *inv, u32 form, s32 count, u16 flags) {
    if (!inv || !form || count <= 0) return 0;
    flags &= (u16)(OSK_INVF_STOLEN | OSK_INVF_QUEST);
    int i = stack_of(inv, form, flags);
    if (i < 0) {
        if (inv->n >= inv->cap) return 0;
        i = inv->n++;
        OskInvStack *s = &inv->s[i];
        s->form = form;
        s->count = 0;
        s->flags = flags;
        u8 k = osk_items_kind(form);
        s->kind = k ? k : (u8)OSK_ITEM_MISC;
        s->pad = 0;
    }
    if (inv->s[i].count > 0x3FFFFFFF - count) count = 0x3FFFFFFF - inv->s[i].count;
    inv->s[i].count += count;
    inv->revision++;
    return count;
}

static void drop_stack(OskInventory *inv, u32 i) {
    if (inv->s[i].flags & OSK_INVF_EQUIPPED) inv_player_mark_dirty();
    memmove(&inv->s[i], &inv->s[i + 1], sizeof(OskInvStack) * (inv->n - i - 1));
    inv->n--;
}

/* The thing itself or what the player made of it. */
static int is(const OskInvStack *s, u32 form) { return s->form == form || osk_item_base(s->form) == form; }

s32 osk_inv_remove(OskInventory *inv, u32 form, s32 count) {
    if (!inv || count <= 0) return 0;
    s32 left = count;
    /* plain stacks first, quest/stolen after (scripts remove what they gave), improved ones last */
    for (int pass = 0; pass < 4 && left > 0; pass++)
        for (u32 i = inv->n; i-- > 0 && left > 0;) {
            OskInvStack *s = &inv->s[i];
            if (!is(s, form) || (s->form != form) != pass >> 1 || ((s->flags & (OSK_INVF_STOLEN | OSK_INVF_QUEST)) != 0) != (pass & 1)) continue;
            s32 take = s->count < left ? s->count : left;
            s->count -= take;
            left -= take;
            if (s->count <= 0) drop_stack(inv, i);
        }
    if (left != count) inv->revision++;
    return count - left;
}

s32 osk_inv_count(const OskInventory *inv, u32 form) {
    s32 n = 0;
    for (u32 i = 0; inv && i < inv->n; i++)
        if (is(&inv->s[i], form)) n += inv->s[i].count;
    return n;
}

int osk_inv_find(const OskInventory *inv, u32 form) {
    for (u32 i = 0; inv && i < inv->n; i++)
        if (inv->s[i].form == form) return (int)i;
    return -1;
}

f32 osk_inv_weight(const OskInventory *inv) {
    f32 w = 0.f;
    for (u32 i = 0; inv && i < inv->n; i++) {
        if (inv->s[i].kind == OSK_ITEM_GOLD) continue;
        OskItemInfo it;
        osk_items_get(inv->s[i].form, &it);
        w += it.weight * (f32)inv->s[i].count;
    }
    return w;
}

u32 osk_inv_list(const OskInventory *inv, u32 cat, u16 *out, u32 cap) {
    u32 n = 0;
    for (u32 i = 0; inv && i < inv->n && n < cap; i++)
        if (osk_item_in_category(inv->s[i].kind, cat)) out[n++] = (u16)i;
    /* insertion sort: equipped first, then name, then form (stable for equal names) */
    for (u32 i = 1; i < n; i++) {
        u16 v = out[i];
        const OskInvStack *a = &inv->s[v];
        OskItemInfo ia;
        osk_items_get(a->form, &ia);
        u32 j = i;
        while (j > 0) {
            const OskInvStack *b = &inv->s[out[j - 1]];
            int ea = (a->flags & OSK_INVF_EQUIPPED) != 0, eb = (b->flags & OSK_INVF_EQUIPPED) != 0;
            int less;
            if (ea != eb) less = ea > eb;
            else {
                OskItemInfo ib;
                osk_items_get(b->form, &ib);
                int c = strcmp(ia.name, ib.name);
                less = c < 0 || (c == 0 && a->form < b->form);
            }
            if (!less) break;
            out[j] = out[j - 1];
            j--;
        }
        out[j] = v;
    }
    return n;
}

s32 osk_inv_transfer(OskInventory *src, u32 idx, s32 count, OskInventory *dst, u16 add_flags) {
    if (!src || !dst || idx >= src->n || count <= 0) return 0;
    OskInvStack s = src->s[idx];
    if (count > s.count) count = s.count;
    u16 fl = (u16)((s.flags & (OSK_INVF_STOLEN | OSK_INVF_QUEST)) | add_flags);
    s32 moved = osk_inv_add(dst, s.form, count, fl);
    if (moved <= 0) return 0;
    OskInvStack *ss = &src->s[idx];
    ss->count -= moved;
    if (ss->count <= 0) drop_stack(src, idx);
    src->revision++;
    return moved;
}

/* ------------------------------------------------------------------ player */
#define FORM_IRON_SWORD 0x00012EB7u
#define FORM_IRON_SHIELD 0x00012EB6u
static const u32 kStartArmor[] = {0x00012E49u /* cuirass */, 0x00012E46u /* gauntlets */, 0x00012E4Bu /* boots */,
                                  0x00012E4Du /* helmet */, FORM_IRON_SHIELD};
/* UESP values for the G1 starting set, used when the records are not mounted (synthetic tests) */
static f32 fallback_ar(u32 form) {
    switch (form) {
    case 0x00012E49u: return 25.f;
    case 0x00012E46u: return 10.f;
    case 0x00012E4Bu: return 10.f;
    case 0x00012E4Du: return 15.f;
    case FORM_IRON_SHIELD: return 20.f;
    default: return 0.f;
    }
}
static u32 fallback_biped(u32 form) {
    switch (form) {
    case 0x00012E49u: return 1u << 2;
    case 0x00012E46u: return 1u << 3;
    case 0x00012E4Bu: return 1u << 7;
    case 0x00012E4Du: return (1u << 0) | (1u << 1);
    case FORM_IRON_SHIELD: return 1u << 9;
    default: return 0u;
    }
}

#define MAX_EFFECTS 8
typedef struct ActiveEffect {
    u32 av;
    f32 per_s;      /* restore per second (duration effects) */
    f32 left;       /* seconds left */
    f32 instant;    /* applied on the next tick */
} ActiveEffect;

static struct {
    int init;
    OskInvStack st[OSK_INV_PLAYER_CAP];
    OskInventory inv;
    u32 equip_rev;
    ActiveEffect fx[MAX_EFFECTS];
    u32 nfx;
} P;

static void player_init_once(void) {
    if (P.init) return;
    memset(&P, 0, sizeof P);
    osk_inv_init(&P.inv, P.st, OSK_INV_PLAYER_CAP);
    P.equip_rev = 1;
    P.init = 1;
}

OskInventory *osk_inv_player(void) {
    player_init_once();
    return &P.inv;
}

void inv_player_mark_dirty(void) {
    player_init_once();
    P.equip_rev++;
}

u32 osk_inv_equip_revision(void) {
    player_init_once();
    return P.equip_rev;
}

static int is_two_handed(u8 anim) { return anim == 5 || anim == 6 || anim == 7 || anim == 9; }

static void info_of(u32 form, OskItemInfo *it) {
    if (!osk_items_get(form, it)) { /* unknown: keep the G1 fallbacks for the starting set */
        if (form == FORM_IRON_SWORD) it->kind = OSK_ITEM_WEAPON, it->anim_type = 1, it->damage = 7.f, it->weight = 9.f, it->reach = 1.f;
        else if (fallback_biped(form)) it->kind = OSK_ITEM_ARMOR, it->biped = fallback_biped(form), it->armor_rating = fallback_ar(form);
    }
}

void osk_inv_player_reset(void) {
    player_init_once();
    osk_inv_clear(&P.inv);
    P.nfx = 0;
    osk_inv_add(&P.inv, FORM_IRON_SWORD, 1, 0);
    for (u32 i = 0; i < sizeof kStartArmor / sizeof kStartArmor[0]; i++) osk_inv_add(&P.inv, kStartArmor[i], 1, 0);
    for (u32 i = 0; i < P.inv.n; i++) {
        OskItemInfo it;
        info_of(P.inv.s[i].form, &it); /* fallback kinds when the rows are missing */
        P.inv.s[i].kind = it.kind;
        P.inv.s[i].flags |= OSK_INVF_EQUIPPED;
    }
    P.equip_rev++;
}


int osk_inv_is_equipped(u32 form) {
    player_init_once();
    for (u32 i = 0; i < P.inv.n; i++)
        if (P.inv.s[i].form == form && (P.inv.s[i].flags & OSK_INVF_EQUIPPED)) return 1;
    return 0;
}

OskResult osk_inv_equip(u32 form, int on) {
    player_init_once();
    int idx = -1;
    for (u32 i = 0; i < P.inv.n && idx < 0; i++) /* prefer the equipped stack when unequipping */
        if (P.inv.s[i].form == form && (on || (P.inv.s[i].flags & OSK_INVF_EQUIPPED))) idx = (int)i;
    if (idx < 0) idx = osk_inv_find(&P.inv, form);
    if (idx < 0) return OSK_ERR_NOT_FOUND;
    OskInvStack *s = &P.inv.s[idx];
    if (!on) {
        if (s->flags & OSK_INVF_EQUIPPED) { s->flags &= (u16)~OSK_INVF_EQUIPPED; P.equip_rev++; P.inv.revision++; }
        return OSK_OK;
    }
    OskItemInfo it;
    info_of(form, &it);
    if (it.kind == OSK_ITEM_WEAPON) {
        if (it.anim_type > 8) return OSK_ERR_UNSUPPORTED; /* crossbows */
        for (u32 i = 0; i < P.inv.n; i++) {
            OskInvStack *o = &P.inv.s[i];
            if (!(o->flags & OSK_INVF_EQUIPPED) || (int)i == idx) continue;
            if (o->kind == OSK_ITEM_WEAPON) o->flags &= (u16)~OSK_INVF_EQUIPPED;
            else if (is_two_handed(it.anim_type) && o->kind == OSK_ITEM_ARMOR) {
                OskItemInfo oi;
                info_of(o->form, &oi);
                if (oi.biped & (1u << 9)) o->flags &= (u16)~OSK_INVF_EQUIPPED;
            }
        }
    } else if (it.kind == OSK_ITEM_ARMOR) {
        for (u32 i = 0; i < P.inv.n; i++) {
            OskInvStack *o = &P.inv.s[i];
            if (!(o->flags & OSK_INVF_EQUIPPED) || (int)i == idx) continue;
            OskItemInfo oi;
            info_of(o->form, &oi);
            if (o->kind == OSK_ITEM_ARMOR && (oi.biped & it.biped)) o->flags &= (u16)~OSK_INVF_EQUIPPED;
            if ((it.biped & (1u << 9)) && o->kind == OSK_ITEM_WEAPON && is_two_handed(oi.anim_type))
                o->flags &= (u16)~OSK_INVF_EQUIPPED;
        }
    } else if (it.kind == OSK_ITEM_AMMO) {
        for (u32 i = 0; i < P.inv.n; i++)
            if ((int)i != idx && P.inv.s[i].kind == OSK_ITEM_AMMO) P.inv.s[i].flags &= (u16)~OSK_INVF_EQUIPPED;
    } else {
        return OSK_ERR_UNSUPPORTED;
    }
    s->flags |= OSK_INVF_EQUIPPED;
    P.equip_rev++;
    P.inv.revision++;
    return OSK_OK;
}

void osk_inv_equip_stats(OskInvEquipStats *o) {
    player_init_once();
    memset(o, 0, sizeof *o);
    for (u32 i = 0; i < P.inv.n; i++) {
        const OskInvStack *s = &P.inv.s[i];
        if (!(s->flags & OSK_INVF_EQUIPPED)) continue;
        OskItemInfo it;
        info_of(s->form, &it);
        if (it.kind == OSK_ITEM_WEAPON) {
            o->weapon = s->form;
            o->weapon_damage = it.damage;
            o->weapon_weight = it.weight;
            o->weapon_reach = it.reach > 0.f ? it.reach : 1.f;
            o->weapon_speed = it.speed;
            o->weapon_anim = it.anim_type;
            o->equip_weight += it.weight;
        } else if (it.kind == OSK_ITEM_ARMOR) {
            o->armor_rating += it.armor_rating;
            if (it.armor_rating > 0.f) o->armor_pieces++;
            o->equip_weight += it.weight;
            if (it.biped & (1u << 9)) o->shield = s->form;
            else if (o->worn_count < 8) o->worn[o->worn_count++] = s->form;
        } else if (it.kind == OSK_ITEM_AMMO) {
            o->ammo = s->form;
            o->ammo_damage = it.damage;
            o->ammo_count = s->count;
        }
    }
    o->revision = P.equip_rev;
}

/* ------------------------------------------------------------------ consumables */
static void add_effect(u32 av, f32 mag, u32 dur) {
    if (mag <= 0.f) return;
    for (u32 i = 0; i < P.nfx; i++) /* same AV over time: refresh (Skyrim does not stack identical effects) */
        if (dur && P.fx[i].av == av && P.fx[i].left > 0.f) { P.fx[i].per_s = mag, P.fx[i].left = (f32)dur; return; }
    if (P.nfx >= MAX_EFFECTS) return;
    ActiveEffect *e = &P.fx[P.nfx++];
    memset(e, 0, sizeof *e);
    e->av = av;
    if (dur) e->per_s = mag, e->left = (f32)dur;
    else e->instant = mag;
}

OskResult osk_inv_use(u32 form) {
    player_init_once();
    if (osk_inv_find(&P.inv, form) < 0) return OSK_ERR_NOT_FOUND;
    OskItemInfo it;
    osk_items_get(form, &it);
    if (it.kind != OSK_ITEM_POTION && it.kind != OSK_ITEM_FOOD && it.kind != OSK_ITEM_INGREDIENT) return OSK_ERR_UNSUPPORTED;
    u32 n = it.kind == OSK_ITEM_INGREDIENT ? (it.effect_count ? 1u : 0u) : it.effect_count; /* eating: first effect */
    for (u32 i = 0; i < n; i++) {
        int av = osk_item_effect_av(it.effects[i].mgef);
        if (av >= 0) add_effect((u32)av, it.effects[i].magnitude, it.effects[i].duration);
    }
    if (it.kind == OSK_ITEM_INGREDIENT) osk_ingr_learn(form, n);
    osk_inv_remove(&P.inv, form, 1);
    OSK_LOGI("items: used %s (%08x), %u effects active", it.name, (unsigned)form, (unsigned)P.nfx);
    return OSK_OK;
}

u32 osk_inv_effects_tick(f32 dt, f32 delta[3]) {
    player_init_once();
    u32 w = 0;
    for (u32 i = 0; i < P.nfx; i++) {
        ActiveEffect *e = &P.fx[i];
        if (e->av < 3) {
            delta[e->av] += e->instant;
            e->instant = 0.f;
            if (e->left > 0.f) {
                f32 t = dt < e->left ? dt : e->left;
                delta[e->av] += e->per_s * t;
                e->left -= t;
            }
        }
        if (e->left > 0.f || e->instant > 0.f) P.fx[w++] = *e;
    }
    P.nfx = w;
    return w;
}

/* ------------------------------------------------------------------ INVT blob */
#define INVT_MAGIC OSK_FOURCC('O', 'S', 'I', 'N')
u32 osk_inv_save(void *dst, u32 cap) {
    player_init_once();
    u32 need = 16u + P.inv.n * (u32)sizeof(OskInvStack) + P.nfx * (u32)sizeof(ActiveEffect);
    if (cap < need) return 0;
    u8 *p = (u8 *)dst;
    u32 magic = INVT_MAGIC, ver = 1, n = P.inv.n, nfx = P.nfx;
    INV_PUT(p, magic);
    INV_PUT(p, ver);
    INV_PUT(p, n);
    INV_PUT(p, nfx);
    memcpy(p, P.inv.s, n * sizeof(OskInvStack));
    p += n * sizeof(OskInvStack);
    memcpy(p, P.fx, nfx * sizeof(ActiveEffect));
    p += nfx * sizeof(ActiveEffect);
    return (u32)(p - (u8 *)dst);
}

OskResult osk_inv_load(const void *src, u32 size) {
    player_init_once();
    const u8 *p = (const u8 *)src;
    u32 magic, ver, n, nfx;
    if (size < 16) return OSK_ERR_FORMAT;
    INV_GET(p, magic);
    INV_GET(p, ver);
    INV_GET(p, n);
    INV_GET(p, nfx);
    if (magic != INVT_MAGIC || ver != 1 || n > OSK_INV_PLAYER_CAP || nfx > MAX_EFFECTS ||
        size < 16u + n * sizeof(OskInvStack) + nfx * sizeof(ActiveEffect))
        return OSK_ERR_FORMAT;
    memcpy(P.inv.s, p, n * sizeof(OskInvStack));
    p += n * sizeof(OskInvStack);
    P.inv.n = (u16)n;
    P.inv.revision++;
    memcpy(P.fx, p, nfx * sizeof(ActiveEffect));
    P.nfx = nfx;
    for (u32 i = 0; i < n; i++) { /* refresh kinds against this build's tables */
        OskInvStack *s = &P.inv.s[i];
        u8 k = osk_items_kind(s->form);
        if (k) s->kind = k;
        else if (!s->kind || s->kind >= OSK_ITEM_KIND_COUNT) s->kind = OSK_ITEM_MISC;
        if (s->count <= 0) s->count = 1;
    }
    for (u32 i = 0; i < nfx; i++) /* effects on unknown actor values are dropped by the tick */
        if (P.fx[i].left < 0.f || P.fx[i].left > 3600.f) P.fx[i].left = 0.f;
    P.equip_rev++;
    return OSK_OK;
}
