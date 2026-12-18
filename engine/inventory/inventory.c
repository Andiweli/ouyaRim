/* Inventories, the player's equipment, consumables, poisons, runtime enchantments and the INVT save blob. */
#include "inventory/inventory.h"
#include "inventory/inv_internal.h"

#include <math.h>
#include <stdio.h>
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
    if (inv->s[i].flags & (OSK_INVF_EQUIPPED | OSK_INVF_EQUIP_R | OSK_INVF_EQUIP_L)) inv_player_mark_dirty();
    memmove(&inv->s[i], &inv->s[i + 1], sizeof(OskInvStack) * (inv->n - i - 1));
    inv->n--;
}

/* The thing itself or what the player made of it. */
static int is(const OskInvStack *s, u32 form) { return s->form == form || osk_item_base(s->form) == form; }

s32 osk_inv_remove_at(OskInventory *inv, u32 idx, s32 count) {
    if (!inv || idx >= inv->n || count <= 0) return 0;
    OskInvStack *s = &inv->s[idx];
    s32 take = s->count < count ? s->count : count;
    s->count -= take;
    if (s->count <= 0) {
        drop_stack(inv, idx);
    } else if (s->count == 1 && (s->flags & OSK_INVF_EQUIP_R) && (s->flags & OSK_INVF_EQUIP_L)) {
        /* Can no longer dual-wield two copies from a single-item stack. */
        s->flags &= (u16)~OSK_INVF_EQUIP_L;
        inv_player_mark_dirty();
    }
    inv->revision++;
    return take;
}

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
            else if (s->count == 1 && (s->flags & OSK_INVF_EQUIP_R) && (s->flags & OSK_INVF_EQUIP_L)) {
                s->flags &= (u16)~OSK_INVF_EQUIP_L;
                inv_player_mark_dirty();
            }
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

f32 osk_inv_carry_weight(const OskInventory *inv, int weightless_heavy, int weightless_light) {
    f32 w = 0.f;
    for (u32 i = 0; inv && i < inv->n; i++) {
        if (inv->s[i].kind == OSK_ITEM_GOLD) continue;
        OskItemInfo it;
        osk_items_get(inv->s[i].form, &it);
        s32 cnt = inv->s[i].count;
        if ((inv->s[i].flags & OSK_INVF_EQUIPPED) && it.kind == OSK_ITEM_ARMOR && cnt > 0) {
            int free_worn = (it.armor_type == 1 && weightless_heavy) || (it.armor_type == 0 && weightless_light);
            if (free_worn) cnt -= 1;
        }
        if (cnt > 0) w += it.weight * (f32)cnt;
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
    osk_inv_remove_at(src, idx, moved);
    return moved;
}

/* ------------------------------------------------------------------ player */
#define FORM_IRON_SWORD 0x00012EB7u
#define FORM_IRON_SHIELD 0x00012EB6u
#define FORM_AZURAS_STAR 0x00063B27u
#define FORM_BLACK_STAR 0x00063B29u
#define PERK_EXPERIMENTER_1 0x00058218u
#define PERK_EXPERIMENTER_2 0x00105F2Au
#define PERK_EXPERIMENTER_3 0x00105F2Bu
#define PERK_CONCENTRATED_POISON 0x00105F2Fu

static const u32 kStartArmor[] = {0x00012E49u /* cuirass */, 0x00012E46u /* gauntlets */, 0x00012E4Bu /* boots */,
                                  0x00012E4Du /* helmet */, FORM_IRON_SHIELD};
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

#define MAX_EFFECTS_V1 8
#define MAX_EFFECTS 32
#define MAX_WEAP_CHARGES 64
#define MAX_WEAP_POISONS 8

enum { FX_VITAL = 0, FX_MOD = 1, FX_INVIS = 2, FX_WATERBREATHE = 3 };

typedef struct ActiveEffectV1 {
    u32 av;
    f32 per_s;
    f32 left;
    f32 instant;
} ActiveEffectV1;

typedef struct ActiveEffect {
    u32 mgef;
    s16 av;          /* FX_VITAL: 0/1/2 (HP/MP/SP); FX_MOD: Skyrim AV index */
    u8 kind;         /* FX_* */
    u8 detrimental;
    f32 per_s;       /* FX_VITAL: signed per second; FX_MOD: signed magnitude */
    f32 left;        /* seconds left */
    f32 instant;     /* FX_VITAL: applied on next tick */
} ActiveEffect;

typedef struct ActivePoison {
    u32 form;
    u32 charges;
    u32 nfx;
    OskItemEffect fx[OSK_ITEM_EFFECTS];
} ActivePoison;

typedef struct WeaponPoisonSlot {
    u32 weapon_form;
    ActivePoison poison;
} WeaponPoisonSlot;

typedef struct WeapCharge {
    u32 form;
    f32 cur, max, cost;
} WeapCharge;

static int (*s_perk_fn)(u32 perk);
void osk_inv_set_perk_fn(int (*fn)(u32 perk)) { s_perk_fn = fn; }
static int player_has_perk(u32 perk) { return s_perk_fn ? s_perk_fn(perk) : 0; }

static f32 (*s_skill_fn)(int av);
void osk_inv_set_skill_fn(f32 (*fn)(int av)) { s_skill_fn = fn; }
static f32 player_skill(int av) { return s_skill_fn ? s_skill_fn(av) : 0.f; }

static struct {
    int init;
    OskInvStack st[OSK_INV_PLAYER_CAP];
    OskInventory inv;
    u32 equip_rev;
    ActiveEffect fx[MAX_EFFECTS];
    u32 nfx;
    WeaponPoisonSlot poisons[MAX_WEAP_POISONS];
    u32 npoisons;
    u32 cured_disease, cured_poison;
    WeapCharge charges[MAX_WEAP_CHARGES];
    u32 ncharges;
    s8 star_soul[2]; /* -1 = read base SLGM once, 0 = empty, 1..5 = filled soul level ([0]=Azura, [1]=Black Star) */
} P;

static void player_init_once(void) {
    if (P.init) return;
    memset(&P, 0, sizeof P);
    osk_inv_init(&P.inv, P.st, OSK_INV_PLAYER_CAP);
    P.equip_rev = 1;
    P.star_soul[0] = P.star_soul[1] = -1;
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
    memset(P.poisons, 0, sizeof P.poisons);
    P.npoisons = 0;
    P.cured_disease = P.cured_poison = 0;
    P.ncharges = 0;
    P.star_soul[0] = P.star_soul[1] = -1;
    osk_inv_add(&P.inv, FORM_IRON_SWORD, 1, 0);
    for (u32 i = 0; i < sizeof kStartArmor / sizeof kStartArmor[0]; i++) osk_inv_add(&P.inv, kStartArmor[i], 1, 0);
    for (u32 i = 0; i < P.inv.n; i++) {
        OskItemInfo it;
        info_of(P.inv.s[i].form, &it); /* fallback kinds when the rows are missing */
        P.inv.s[i].kind = it.kind;
        P.inv.s[i].flags |= OSK_INVF_EQUIPPED;
        if (it.kind == OSK_ITEM_WEAPON) P.inv.s[i].flags |= OSK_INVF_EQUIP_R;
        else if (it.kind == OSK_ITEM_ARMOR && (it.biped & (1u << 9))) P.inv.s[i].flags |= OSK_INVF_EQUIP_L;
    }
    P.equip_rev++;
}

int osk_inv_is_equipped(u32 form) {
    player_init_once();
    for (u32 i = 0; i < P.inv.n; i++)
        if (P.inv.s[i].form == form && (P.inv.s[i].flags & OSK_INVF_EQUIPPED)) return 1;
    return 0;
}

static void clear_hand_flag(OskInvStack *o, u16 hand_bit) {
    o->flags &= (u16)~hand_bit;
    if (!(o->flags & (OSK_INVF_EQUIP_R | OSK_INVF_EQUIP_L))) o->flags &= (u16)~OSK_INVF_EQUIPPED;
}

static void unequip_left_hand_items(int skip_idx) {
    for (u32 i = 0; i < P.inv.n; i++) {
        OskInvStack *o = &P.inv.s[i];
        if (!(o->flags & OSK_INVF_EQUIPPED) || (int)i == skip_idx) continue;
        OskItemInfo oi;
        info_of(o->form, &oi);
        if (o->kind == OSK_ITEM_WEAPON) {
            if (is_two_handed(oi.anim_type)) o->flags &= (u16)~(OSK_INVF_EQUIPPED | OSK_INVF_EQUIP_R | OSK_INVF_EQUIP_L);
            else if (o->flags & OSK_INVF_EQUIP_L) clear_hand_flag(o, OSK_INVF_EQUIP_L);
        } else if (o->kind == OSK_ITEM_ARMOR && (oi.biped & (1u << 9))) {
            o->flags &= (u16)~(OSK_INVF_EQUIPPED | OSK_INVF_EQUIP_L);
        } else if (o->kind == OSK_ITEM_LIGHT) {
            o->flags &= (u16)~(OSK_INVF_EQUIPPED | OSK_INVF_EQUIP_L);
        } else if (o->kind == OSK_ITEM_SCROLL && (o->flags & OSK_INVF_EQUIP_L)) {
            clear_hand_flag(o, OSK_INVF_EQUIP_L);
        }
    }
}

static void unequip_right_hand_items(int skip_idx) {
    for (u32 i = 0; i < P.inv.n; i++) {
        OskInvStack *o = &P.inv.s[i];
        if (!(o->flags & OSK_INVF_EQUIPPED) || (int)i == skip_idx) continue;
        OskItemInfo oi;
        info_of(o->form, &oi);
        if (o->kind == OSK_ITEM_WEAPON) {
            if (is_two_handed(oi.anim_type)) o->flags &= (u16)~(OSK_INVF_EQUIPPED | OSK_INVF_EQUIP_R | OSK_INVF_EQUIP_L);
            else if ((o->flags & OSK_INVF_EQUIP_R) || !(o->flags & OSK_INVF_EQUIP_L)) clear_hand_flag(o, OSK_INVF_EQUIP_R);
        } else if (o->kind == OSK_ITEM_SCROLL && ((o->flags & OSK_INVF_EQUIP_R) || !(o->flags & OSK_INVF_EQUIP_L))) {
            clear_hand_flag(o, OSK_INVF_EQUIP_R);
        }
    }
}

OskResult osk_inv_equip_hand(u32 form, int hand, int on) {
    player_init_once();
    const int left = hand != 0;
    int idx = -1;
    for (u32 i = 0; i < P.inv.n && idx < 0; i++) /* prefer the equipped stack when unequipping */
        if (P.inv.s[i].form == form && (on || (P.inv.s[i].flags & OSK_INVF_EQUIPPED))) idx = (int)i;
    if (idx < 0) idx = osk_inv_find(&P.inv, form);
    if (idx < 0) return OSK_ERR_NOT_FOUND;
    OskInvStack *s = &P.inv.s[idx];
    if (!on) {
        if (s->flags & OSK_INVF_EQUIPPED) {
            if (s->kind == OSK_ITEM_WEAPON || s->kind == OSK_ITEM_SCROLL) {
                const u16 bit = left ? OSK_INVF_EQUIP_L : OSK_INVF_EQUIP_R;
                if (s->flags & bit) clear_hand_flag(s, bit);
                else s->flags &= (u16)~(OSK_INVF_EQUIPPED | OSK_INVF_EQUIP_R | OSK_INVF_EQUIP_L);
            } else {
                s->flags &= (u16)~(OSK_INVF_EQUIPPED | OSK_INVF_EQUIP_R | OSK_INVF_EQUIP_L);
            }
            P.equip_rev++;
            P.inv.revision++;
        }
        return OSK_OK;
    }
    OskItemInfo it;
    info_of(form, &it);
    if (it.kind == OSK_ITEM_WEAPON) {
        if (is_two_handed(it.anim_type)) {
            unequip_right_hand_items(idx);
            unequip_left_hand_items(idx);
            s->flags &= (u16)~OSK_INVF_EQUIP_L;
            s->flags |= (u16)(OSK_INVF_EQUIPPED | OSK_INVF_EQUIP_R);
        } else if (left) {
            unequip_left_hand_items(idx);
            if ((s->flags & OSK_INVF_EQUIP_R) && s->count < 2) s->flags &= (u16)~OSK_INVF_EQUIP_R;
            s->flags |= (u16)(OSK_INVF_EQUIPPED | OSK_INVF_EQUIP_L);
        } else {
            unequip_right_hand_items(idx);
            if ((s->flags & OSK_INVF_EQUIP_L) && s->count < 2) s->flags &= (u16)~OSK_INVF_EQUIP_L;
            s->flags |= (u16)(OSK_INVF_EQUIPPED | OSK_INVF_EQUIP_R);
        }
    } else if (it.kind == OSK_ITEM_ARMOR) {
        for (u32 i = 0; i < P.inv.n; i++) {
            OskInvStack *o = &P.inv.s[i];
            if (!(o->flags & OSK_INVF_EQUIPPED) || (int)i == idx) continue;
            OskItemInfo oi;
            info_of(o->form, &oi);
            if (o->kind == OSK_ITEM_ARMOR && (oi.biped & it.biped))
                o->flags &= (u16)~(OSK_INVF_EQUIPPED | OSK_INVF_EQUIP_R | OSK_INVF_EQUIP_L);
        }
        if (it.biped & (1u << 9)) {
            unequip_left_hand_items(idx);
            s->flags |= (u16)(OSK_INVF_EQUIPPED | OSK_INVF_EQUIP_L);
        } else {
            s->flags |= OSK_INVF_EQUIPPED;
        }
    } else if (it.kind == OSK_ITEM_AMMO) {
        for (u32 i = 0; i < P.inv.n; i++)
            if ((int)i != idx && P.inv.s[i].kind == OSK_ITEM_AMMO) P.inv.s[i].flags &= (u16)~OSK_INVF_EQUIPPED;
        s->flags |= OSK_INVF_EQUIPPED;
    } else if (it.kind == OSK_ITEM_LIGHT) {
        unequip_left_hand_items(idx);
        s->flags |= (u16)(OSK_INVF_EQUIPPED | OSK_INVF_EQUIP_L);
    } else if (it.kind == OSK_ITEM_SCROLL) {
        if (left) {
            unequip_left_hand_items(idx);
            if ((s->flags & OSK_INVF_EQUIP_R) && s->count < 2) s->flags &= (u16)~OSK_INVF_EQUIP_R;
            s->flags |= (u16)(OSK_INVF_EQUIPPED | OSK_INVF_EQUIP_L);
        } else {
            unequip_right_hand_items(idx);
            if ((s->flags & OSK_INVF_EQUIP_L) && s->count < 2) s->flags &= (u16)~OSK_INVF_EQUIP_L;
            s->flags |= (u16)(OSK_INVF_EQUIPPED | OSK_INVF_EQUIP_R);
        }
    } else {
        return OSK_ERR_UNSUPPORTED;
    }
    P.equip_rev++;
    P.inv.revision++;
    return OSK_OK;
}

OskResult osk_inv_equip(u32 form, int on) {
    player_init_once();
    if (!on) {
        int idx = -1;
        for (u32 i = 0; i < P.inv.n && idx < 0; i++)
            if (P.inv.s[i].form == form && (P.inv.s[i].flags & OSK_INVF_EQUIPPED)) idx = (int)i;
        if (idx < 0) idx = osk_inv_find(&P.inv, form);
        if (idx < 0) return OSK_ERR_NOT_FOUND;
        if (P.inv.s[idx].flags & OSK_INVF_EQUIPPED) {
            P.inv.s[idx].flags &= (u16)~(OSK_INVF_EQUIPPED | OSK_INVF_EQUIP_R | OSK_INVF_EQUIP_L);
            P.equip_rev++;
            P.inv.revision++;
        }
        return OSK_OK;
    }
    return osk_inv_equip_hand(form, 0, 1);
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
            const int in_r = (s->flags & OSK_INVF_EQUIP_R) || !(s->flags & OSK_INVF_EQUIP_L);
            const int in_l = (s->flags & OSK_INVF_EQUIP_L) != 0;
            if (in_r) {
                o->weapon = s->form;
                o->weapon_damage = it.damage;
                o->weapon_weight = it.weight;
                o->weapon_reach = it.reach > 0.f ? it.reach : 1.f;
                o->weapon_speed = it.speed;
                o->weapon_anim = it.anim_type;
                o->equip_weight += it.weight;
            }
            if (in_l) {
                o->offhand_weapon = s->form;
                o->offhand_damage = it.damage;
                o->offhand_weight = it.weight;
                o->offhand_reach = it.reach > 0.f ? it.reach : 1.f;
                o->offhand_speed = it.speed;
                o->offhand_anim = it.anim_type;
                o->equip_weight += it.weight;
            }
        } else if (it.kind == OSK_ITEM_ARMOR) {
            o->armor_rating += it.armor_rating;
            if (it.armor_rating > 0.f) o->armor_pieces++;
            o->equip_weight += it.weight;
            if (it.biped & (1u << 9)) o->shield = s->form;
            else if (o->worn_count < OSK_INV_WORN_MAX) o->worn[o->worn_count++] = s->form;
        } else if (it.kind == OSK_ITEM_AMMO) {
            o->ammo = s->form;
            o->ammo_damage = it.damage;
            o->ammo_count = (u32)s->count;
        } else if (it.kind == OSK_ITEM_LIGHT) {
            o->torch = s->form;
            o->equip_weight += it.weight;
        } else if (it.kind == OSK_ITEM_SCROLL) {
            o->scroll = s->form;
        }
    }
    o->dual_wield = (u8)(o->weapon != 0 && o->offhand_weapon != 0);
    o->revision = P.equip_rev;
}

/* ------------------------------------------------------------------ enchantment & modifier aggregation */
static void accumulate_effect_bonus(OskInvEnchBonuses *b, u32 mgef, f32 mag, int force_detrimental) {
    OskRecMgef gm;
    if (!inv_read_mgef(mgef, &gm)) return;
    const int det = force_detrimental || ((gm.flags & OSK_MGEF_F_DETRIMENTAL) != 0);
    if (gm.archetype == OSK_MGEF_ARCH_INVISIBILITY || gm.actor_value == 54) {
        if (!det) b->invisibility = 1;
        return;
    }
    if (gm.actor_value == 57) { /* WaterBreathing */
        if (!det) b->waterbreathing = 1;
        return;
    }
    if (gm.actor_value == 92) { /* MovementNoiseMult (Muffle) */
        f32 m = (gm.flags & OSK_MGEF_F_NO_MAGNITUDE) ? 1.f : (mag > 1.f ? mag * 0.01f : mag);
        if (m <= 0.f) m = 0.5f;
        b->muffle += m;
        if (b->muffle > 1.f) b->muffle = 1.f;
        return;
    }
    const f32 s = det ? -mag : mag;
    const s32 av = gm.actor_value;
    if (av >= 0 && av < OSK_AV_NAMED_COUNT) {
        b->av_mod[av] += s;
        if (av == OSK_AV_SMITHING) b->fortify_smithing += s;
        else if (av == OSK_AV_ALCHEMY) b->fortify_alchemy += s;
        else if (av == OSK_AV_ENCHANTING) b->fortify_enchanting += s;
        else if (av == OSK_AV_SPEECHCRAFT) b->fortify_barter += s;
        else if (av == OSK_AV_BLOCK) b->fortify_block += s;
        else if (av == OSK_AV_SNEAK) b->fortify_sneak += s;
        else if (av == OSK_AV_LOCKPICKING) b->fortify_lockpicking += s;
        else if (av == OSK_AV_PICKPOCKET) b->fortify_pickpocket += s;
    } else if (av >= 97 && av <= 114) {
        switch (av) {
        case 97: b->weapon_dmg_pct[0] += s; break;  /* OneHandedMod */
        case 98: b->weapon_dmg_pct[1] += s; break;  /* TwoHandedMod */
        case 99: b->weapon_dmg_pct[2] += s; break;  /* MarksmanMod */
        case 100: b->fortify_block += s; break;     /* BlockMod */
        case 101: b->fortify_smithing += s; break;  /* SmithingMod */
        case 102: b->av_mod[OSK_AV_HEAVY_ARMOR] += s; break;
        case 103: b->av_mod[OSK_AV_LIGHT_ARMOR] += s; break;
        case 104: b->fortify_pickpocket += s; break;
        case 105: b->fortify_lockpicking += s; break;
        case 106: b->fortify_sneak += s; break;
        case 107: b->fortify_alchemy += s; break;   /* AlchemyMod */
        case 108: b->fortify_barter += s; break;    /* SpeechcraftMod */
        case 109: case 110: case 111: case 112: case 113:
            b->school_cost_pct[av - 109] += s;      /* AlterationMod..RestorationMod */
            break;
        case 114: b->fortify_enchanting += s; break;/* EnchantingMod */
        default: break;
        }
    } else if (av >= 155 && av <= 157) {
        b->regen_mult_pct[av - 155] += s;           /* Heal/Magicka/StaminaRateMult */
    }
    if (gm.archetype == OSK_MGEF_ARCH_DUAL_VALUE_MOD && gm.second_av >= 0) {
        const f32 s2 = s * gm.second_av_weight;
        if (gm.second_av < OSK_AV_NAMED_COUNT) b->av_mod[gm.second_av] += s2;
        else if (gm.second_av >= 155 && gm.second_av <= 157) b->regen_mult_pct[gm.second_av - 155] += s2;
    }
}

void osk_inv_ench_bonuses(OskInvEnchBonuses *out) {
    player_init_once();
    memset(out, 0, sizeof *out);
    for (u32 i = 0; i < P.inv.n; i++) {
        const OskInvStack *s = &P.inv.s[i];
        if (!(s->flags & OSK_INVF_EQUIPPED) || s->kind != OSK_ITEM_ARMOR) continue;
        const OskMadeItem *made = osk_item_made(s->form);
        if (made && made->n > 0) {
            for (u32 k = 0; k < made->n; k++)
                accumulate_effect_bonus(out, made->fx[k].mgef, made->fx[k].magnitude, 0);
        } else {
            OskItemInfo it;
            info_of(s->form, &it);
            if (it.enchantment) {
                OskItemEffect fx[OSK_ITEM_EFFECTS];
                u32 nfx = 0;
                if (inv_read_ench(it.enchantment, NULL, fx, OSK_ITEM_EFFECTS, &nfx)) {
                    for (u32 k = 0; k < nfx; k++)
                        accumulate_effect_bonus(out, fx[k].mgef, fx[k].magnitude, 0);
                }
            }
        }
    }
}

void osk_inv_consumable_bonuses(OskInvEnchBonuses *out) {
    player_init_once();
    memset(out, 0, sizeof *out);
    for (u32 i = 0; i < P.nfx; i++) {
        const ActiveEffect *e = &P.fx[i];
        if (e->left <= 0.f) continue;
        if (e->kind == FX_INVIS) { out->invisibility = 1; continue; }
        if (e->kind == FX_WATERBREATHE) { out->waterbreathing = 1; continue; }
        if (e->kind == FX_MOD) {
            if (e->mgef && inv_read_mgef(e->mgef, &(OskRecMgef){0})) {
                accumulate_effect_bonus(out, e->mgef, fabsf(e->per_s), e->detrimental);
            } else if (e->av >= 0 && e->av < OSK_AV_NAMED_COUNT) {
                out->av_mod[e->av] += e->per_s;
            }
        }
    }
}

void osk_inv_total_bonuses(OskInvEnchBonuses *out) {
    OskInvEnchBonuses c;
    osk_inv_ench_bonuses(out);
    osk_inv_consumable_bonuses(&c);
    for (u32 i = 0; i < OSK_AV_NAMED_COUNT; i++) out->av_mod[i] += c.av_mod[i];
    for (int i = 0; i < 5; i++) out->school_cost_pct[i] += c.school_cost_pct[i];
    for (int i = 0; i < 3; i++) out->weapon_dmg_pct[i] += c.weapon_dmg_pct[i];
    for (int i = 0; i < 3; i++) out->regen_mult_pct[i] += c.regen_mult_pct[i];
    out->fortify_smithing += c.fortify_smithing;
    out->fortify_alchemy += c.fortify_alchemy;
    out->fortify_enchanting += c.fortify_enchanting;
    out->fortify_barter += c.fortify_barter;
    out->fortify_block += c.fortify_block;
    out->fortify_sneak += c.fortify_sneak;
    out->fortify_lockpicking += c.fortify_lockpicking;
    out->fortify_pickpocket += c.fortify_pickpocket;
    out->muffle += c.muffle;
    if (out->muffle > 1.f) out->muffle = 1.f;
    out->waterbreathing |= c.waterbreathing;
    out->invisibility |= c.invisibility;
}

void osk_inv_consume_cures(u32 *cured_disease, u32 *cured_poison) {
    player_init_once();
    if (cured_disease) *cured_disease = P.cured_disease;
    if (cured_poison) *cured_poison = P.cured_poison;
    P.cured_disease = P.cured_poison = 0;
}

void osk_inv_break_invisibility(void) {
    player_init_once();
    for (u32 i = 0; i < P.nfx; i++)
        if (P.fx[i].kind == FX_INVIS) P.fx[i].left = 0.f;
}

/* ------------------------------------------------------------------ consumables & poisons */
static void add_vital_effect(u32 mgef, u32 av, f32 mag, u32 dur, int detrimental) {
    if (mag <= 0.f) return;
    const f32 signed_mag = detrimental ? -mag : mag;
    for (u32 i = 0; i < P.nfx; i++) {
        if (dur && P.fx[i].kind == FX_VITAL && P.fx[i].av == (s16)av && P.fx[i].detrimental == (u8)detrimental && P.fx[i].left > 0.f) {
            P.fx[i].per_s = signed_mag;
            P.fx[i].left = (f32)dur;
            return;
        }
    }
    if (P.nfx >= MAX_EFFECTS) return;
    ActiveEffect *e = &P.fx[P.nfx++];
    memset(e, 0, sizeof *e);
    e->mgef = mgef;
    e->av = (s16)av;
    e->kind = FX_VITAL;
    e->detrimental = (u8)detrimental;
    if (dur) e->per_s = signed_mag, e->left = (f32)dur;
    else e->instant = signed_mag;
}

static void add_mod_effect(u32 mgef, u8 kind, s16 av, f32 mag, u32 dur, int detrimental) {
    const f32 duration = dur > 0 ? (f32)dur : 60.f;
    const f32 signed_mag = detrimental ? -mag : mag;
    for (u32 i = 0; i < P.nfx; i++) {
        if (P.fx[i].kind == kind && P.fx[i].mgef == mgef && P.fx[i].av == av && P.fx[i].left > 0.f) {
            P.fx[i].per_s = signed_mag;
            P.fx[i].left = duration;
            return;
        }
    }
    if (P.nfx >= MAX_EFFECTS) return;
    ActiveEffect *e = &P.fx[P.nfx++];
    memset(e, 0, sizeof *e);
    e->mgef = mgef;
    e->av = av;
    e->kind = kind;
    e->detrimental = (u8)detrimental;
    e->per_s = signed_mag;
    e->left = duration;
}

static void apply_consumable_effect(const OskItemEffect *ef) {
    OskRecMgef gm;
    if (inv_read_mgef(ef->mgef, &gm)) {
        if (gm.archetype == OSK_MGEF_ARCH_CURE_DISEASE) { P.cured_disease++; return; }
        if (gm.archetype == OSK_MGEF_ARCH_CURE_POISON) { P.cured_poison++; return; }
        if (gm.archetype == OSK_MGEF_ARCH_INVISIBILITY || gm.actor_value == 54) {
            add_mod_effect(ef->mgef, FX_INVIS, 54, 1.f, ef->duration ? ef->duration : 30u, 0);
            return;
        }
        if (gm.actor_value == 57) { /* WaterBreathing */
            add_mod_effect(ef->mgef, FX_WATERBREATHE, 57, 1.f, ef->duration ? ef->duration : 60u, 0);
            return;
        }
        const int det = (gm.flags & OSK_MGEF_F_DETRIMENTAL) != 0;
        const int rec = (gm.flags & OSK_MGEF_F_RECOVER) != 0;
        const int is_vital = gm.actor_value == OSK_AV_IDX_HEALTH || gm.actor_value == OSK_AV_IDX_MAGICKA || gm.actor_value == OSK_AV_IDX_STAMINA;
        if (is_vital && !rec) {
            add_vital_effect(ef->mgef, (u32)(gm.actor_value - OSK_AV_IDX_HEALTH), ef->magnitude, ef->duration, det);
            return;
        }
        if (gm.actor_value >= 0) {
            add_mod_effect(ef->mgef, FX_MOD, (s16)gm.actor_value, ef->magnitude, ef->duration, det);
            return;
        }
    }
    int av = osk_item_effect_av(ef->mgef);
    if (av >= 0) add_vital_effect(ef->mgef, (u32)av, ef->magnitude, ef->duration, 0);
}

static WeaponPoisonSlot *find_poison_slot(u32 weapon_form) {
    if (!weapon_form) return NULL;
    for (u32 i = 0; i < P.npoisons; i++)
        if (P.poisons[i].weapon_form == weapon_form && P.poisons[i].poison.charges > 0 && P.poisons[i].poison.form)
            return &P.poisons[i];
    return NULL;
}

static u32 active_poison_weapon(void) {
    OskInvEquipStats es;
    osk_inv_equip_stats(&es);
    return es.weapon ? es.weapon : es.offhand_weapon;
}

OskResult osk_inv_apply_poison(u32 weapon_form, u32 poison_form) {
    player_init_once();
    if (!weapon_form) return OSK_ERR_UNSUPPORTED;
    if (osk_inv_find(&P.inv, poison_form) < 0) return OSK_ERR_NOT_FOUND;
    OskItemInfo it;
    osk_items_get(poison_form, &it);
    if (it.kind != OSK_ITEM_POISON) return OSK_ERR_UNSUPPORTED;
    WeaponPoisonSlot *slot = NULL;
    for (u32 i = 0; i < P.npoisons; i++) {
        if (P.poisons[i].weapon_form == weapon_form) { slot = &P.poisons[i]; break; }
    }
    if (!slot) {
        for (u32 i = 0; i < P.npoisons; i++) {
            if (P.poisons[i].poison.charges == 0 || !P.poisons[i].poison.form) { slot = &P.poisons[i]; break; }
        }
    }
    if (!slot) slot = P.npoisons < MAX_WEAP_POISONS ? &P.poisons[P.npoisons++] : &P.poisons[0];
    memset(slot, 0, sizeof *slot);
    slot->weapon_form = weapon_form;
    slot->poison.form = poison_form;
    slot->poison.charges = player_has_perk(PERK_CONCENTRATED_POISON) ? 2u : 1u;
    slot->poison.nfx = it.effect_count < OSK_ITEM_EFFECTS ? it.effect_count : OSK_ITEM_EFFECTS;
    memcpy(slot->poison.fx, it.effects, slot->poison.nfx * sizeof(OskItemEffect));
    osk_inv_remove(&P.inv, poison_form, 1);
    OSK_LOGI("items: applied poison %s (%08x) to %08x, %u charges", it.name, (unsigned)poison_form,
             (unsigned)weapon_form, (unsigned)slot->poison.charges);
    return OSK_OK;
}

OskResult osk_inv_use(u32 form) {
    player_init_once();
    if (osk_inv_find(&P.inv, form) < 0) return OSK_ERR_NOT_FOUND;
    OskItemInfo it;
    osk_items_get(form, &it);
    if (it.kind == OSK_ITEM_POISON) {
        u32 wf = active_poison_weapon();
        if (!wf) return OSK_ERR_UNSUPPORTED;
        return osk_inv_apply_poison(wf, form);
    }
    if (it.kind != OSK_ITEM_POTION && it.kind != OSK_ITEM_FOOD && it.kind != OSK_ITEM_INGREDIENT) return OSK_ERR_UNSUPPORTED;
    u32 n = it.effect_count;
    if (it.kind == OSK_ITEM_INGREDIENT) {
        u32 reveal = 1u + (u32)player_has_perk(PERK_EXPERIMENTER_1) + (u32)player_has_perk(PERK_EXPERIMENTER_2) +
                     (u32)player_has_perk(PERK_EXPERIMENTER_3);
        if (reveal > it.effect_count) reveal = it.effect_count;
        if (reveal > OSK_ITEM_EFFECTS) reveal = OSK_ITEM_EFFECTS;
        n = reveal;
    }
    for (u32 i = 0; i < n; i++) apply_consumable_effect(&it.effects[i]);
    if (it.kind == OSK_ITEM_INGREDIENT && n > 0) osk_ingr_learn(form, (1u << n) - 1u);
    osk_inv_remove(&P.inv, form, 1);
    OSK_LOGI("items: used %s (%08x), %u effects active", it.name, (unsigned)form, (unsigned)P.nfx);
    return OSK_OK;
}

u32 osk_inv_effects_tick(f32 dt, f32 delta[3]) {
    player_init_once();
    if (dt < 0.f) dt = 0.f;
    u32 w = 0;
    for (u32 i = 0; i < P.nfx; i++) {
        ActiveEffect *e = &P.fx[i];
        if (e->kind == FX_VITAL && e->av >= 0 && e->av < 3) {
            if (delta) delta[e->av] += e->instant;
            e->instant = 0.f;
            if (e->left > 0.f) {
                f32 t = dt < e->left ? dt : e->left;
                if (delta) delta[e->av] += e->per_s * t;
                e->left -= t;
            }
        } else if (e->left > 0.f) {
            e->left -= dt;
            if (e->left < 0.f) e->left = 0.f;
        }
        if (e->left > 0.f || fabsf(e->instant) > 1e-6f) P.fx[w++] = *e;
    }
    P.nfx = w;
    return w;
}

u32 osk_inv_weapon_poison_for(u32 weapon_form, u32 *poison_form, u32 *charges_left, OskItemEffect *out_fx, u32 max_fx) {
    player_init_once();
    WeaponPoisonSlot *slot = find_poison_slot(weapon_form);
    if (!slot) {
        if (poison_form) *poison_form = 0;
        if (charges_left) *charges_left = 0;
        return 0;
    }
    if (poison_form) *poison_form = slot->poison.form;
    if (charges_left) *charges_left = slot->poison.charges;
    u32 n = slot->poison.nfx;
    if (out_fx && max_fx > 0) {
        if (n > max_fx) n = max_fx;
        memcpy(out_fx, slot->poison.fx, n * sizeof(OskItemEffect));
    }
    return n;
}

u32 osk_inv_weapon_poison(u32 *poison_form, u32 *charges_left, OskItemEffect *out_fx, u32 max_fx) {
    player_init_once();
    return osk_inv_weapon_poison_for(active_poison_weapon(), poison_form, charges_left, out_fx, max_fx);
}

static u32 consume_poison_for(u32 weapon_form, OskItemEffect *out_fx, u32 max_fx) {
    WeaponPoisonSlot *slot = find_poison_slot(weapon_form);
    if (!slot) return 0;
    u32 n = slot->poison.nfx;
    if (out_fx && max_fx > 0) {
        if (n > max_fx) n = max_fx;
        memcpy(out_fx, slot->poison.fx, n * sizeof(OskItemEffect));
    }
    slot->poison.charges--;
    if (slot->poison.charges == 0) memset(slot, 0, sizeof *slot);
    return n;
}

u32 osk_inv_weapon_consume_poison(OskItemEffect *out_fx, u32 max_fx) {
    player_init_once();
    return consume_poison_for(active_poison_weapon(), out_fx, max_fx);
}

/* ------------------------------------------------------------------ weapon enchantment charge & strike */
static u32 weapon_ench_effects(u32 weapon_form, OskItemEffect *out, u32 max_fx, f32 *default_max, f32 *default_cost) {
    if (default_max) *default_max = 0.f;
    if (default_cost) *default_cost = 0.f;
    const OskMadeItem *made = osk_item_made(weapon_form);
    if (made && made->n > 0 && made->ench) {
        u32 n = made->n < max_fx ? made->n : max_fx;
        memcpy(out, made->fx, n * sizeof(OskItemEffect));
        OskRecEnch e;
        f32 mx = made->max_charge > 0.f ? made->max_charge : (inv_read_ench(made->ench, &e, NULL, 0, NULL) && e.charge > 0 ? (f32)e.charge : 1000.f);
        f32 cst = made->charge_cost > 0.f ? made->charge_cost : (inv_read_ench(made->ench, &e, NULL, 0, NULL) && e.cost > 0 ? (f32)e.cost : 50.f);
        if (default_max) *default_max = mx;
        if (default_cost) *default_cost = cst;
        return n;
    }
    OskItemInfo it;
    info_of(weapon_form, &it);
    if (!it.enchantment) return 0;
    OskRecEnch e;
    u32 nfx = 0;
    if (!inv_read_ench(it.enchantment, &e, out, max_fx, &nfx) || !nfx) return 0;
    if (default_max) *default_max = e.charge > 0 ? (f32)e.charge : 1000.f;
    if (default_cost) *default_cost = e.cost > 0 ? (f32)e.cost : 50.f;
    return nfx;
}

static WeapCharge *find_or_init_charge(u32 form, int create) {
    for (u32 i = 0; i < P.ncharges; i++)
        if (P.charges[i].form == form) return &P.charges[i];
    if (!create) return NULL;
    OskItemEffect fx[OSK_ITEM_EFFECTS];
    f32 mx = 0.f, cst = 0.f;
    if (!weapon_ench_effects(form, fx, OSK_ITEM_EFFECTS, &mx, &cst) || mx <= 0.f) return NULL;
    WeapCharge *slot = P.ncharges < MAX_WEAP_CHARGES ? &P.charges[P.ncharges++] : &P.charges[0];
    slot->form = form;
    slot->max = mx;
    slot->cur = mx;
    slot->cost = cst > 0.f ? cst : 50.f;
    return slot;
}

int osk_inv_weapon_charge(u32 weapon_form, f32 *cur, f32 *max_charge, f32 *cost_per_use) {
    player_init_once();
    if (!weapon_form) return 0;
    WeapCharge *wc = find_or_init_charge(weapon_form, 1);
    if (!wc) return 0;
    if (cur) *cur = wc->cur;
    if (max_charge) *max_charge = wc->max;
    if (cost_per_use) *cost_per_use = wc->cost;
    return 1;
}

static void classify_strike_effect(OskWeaponStrikeResult *r, const OskItemEffect *ef) {
    if (r->effect_count < OSK_ITEM_EFFECTS * 2) r->effects[r->effect_count++] = *ef;
    OskRecMgef gm;
    if (!inv_read_mgef(ef->mgef, &gm)) {
        r->health_dmg += ef->magnitude;
        return;
    }
    switch (gm.archetype) {
    case OSK_MGEF_ARCH_ABSORB:
        if (gm.actor_value == OSK_AV_IDX_HEALTH) r->health_dmg += ef->magnitude, r->absorb_health += ef->magnitude;
        else if (gm.actor_value == OSK_AV_IDX_MAGICKA) r->magicka_dmg += ef->magnitude, r->absorb_magicka += ef->magnitude;
        else if (gm.actor_value == OSK_AV_IDX_STAMINA) r->stamina_dmg += ef->magnitude, r->absorb_stamina += ef->magnitude;
        break;
    case OSK_MGEF_ARCH_SOUL_TRAP:
        if ((f32)ef->duration > r->soul_trap_s) r->soul_trap_s = ef->duration ? (f32)ef->duration : 1.f;
        break;
    case OSK_MGEF_ARCH_PARALYSIS:
        if ((f32)ef->duration > r->paralyze_s) r->paralyze_s = ef->duration ? (f32)ef->duration : 2.f;
        break;
    case OSK_MGEF_ARCH_DEMORALIZE:
        if (ef->magnitude > r->fear_level) r->fear_level = ef->magnitude;
        break;
    case OSK_MGEF_ARCH_TURN_UNDEAD:
        if (ef->magnitude > r->turn_undead_level) r->turn_undead_level = ef->magnitude;
        break;
    default:
        if (gm.flags & OSK_MGEF_F_DETRIMENTAL) {
            if (gm.resist_av == 41) r->fire_dmg += ef->magnitude;
            else if (gm.resist_av == 43) r->frost_dmg += ef->magnitude;
            else if (gm.resist_av == 42) r->shock_dmg += ef->magnitude;
            else if (gm.actor_value == OSK_AV_IDX_MAGICKA) r->magicka_dmg += ef->magnitude;
            else if (gm.actor_value == OSK_AV_IDX_STAMINA) r->stamina_dmg += ef->magnitude;
            else if (gm.actor_value == OSK_AV_IDX_HEALTH) r->health_dmg += ef->magnitude;
            if (gm.archetype == OSK_MGEF_ARCH_DUAL_VALUE_MOD) {
                const f32 s2 = ef->magnitude * gm.second_av_weight;
                if (gm.second_av == OSK_AV_IDX_MAGICKA) r->magicka_dmg += s2;
                else if (gm.second_av == OSK_AV_IDX_STAMINA) r->stamina_dmg += s2;
                else if (gm.second_av == OSK_AV_IDX_HEALTH) r->health_dmg += s2;
            }
        }
        break;
    }
}

int osk_inv_weapon_strike(u32 weapon_form, OskWeaponStrikeResult *out) {
    player_init_once();
    if (!out) return 0;
    memset(out, 0, sizeof *out);
    if (weapon_form) {
        OskItemEffect fx[OSK_ITEM_EFFECTS];
        f32 mx = 0.f, cst = 0.f;
        u32 nfx = weapon_ench_effects(weapon_form, fx, OSK_ITEM_EFFECTS, &mx, &cst);
        if (nfx > 0) {
            WeapCharge *wc = find_or_init_charge(weapon_form, 1);
            if (wc && (wc->cur > 0.f || wc->cost <= 0.f)) {
                /* Scale weapon charge drain by enchantment school skill level (FUN_0059be10) AND Fortify <School>. */
                int school_av = OSK_AV_DESTRUCTION;
                OskRecMgef gm;
                if (inv_read_mgef(fx[0].mgef, &gm) && gm.skill >= OSK_AV_ALTERATION && gm.skill <= OSK_AV_RESTORATION)
                    school_av = gm.skill;
                const int sidx = school_av - OSK_AV_ALTERATION;
                f32 sk = player_skill(school_av);
                if (sk < 0.f) sk = 0.f;
                f32 x = sk * 0.0025f; /* fMagicCasterPCSkillCostBase */
                f32 skill_mult = 1.f - (x > 0.f ? powf(x, 0.65f) : 0.f); /* fMagicPCSkillCostScale */
                if (skill_mult < 0.f) skill_mult = 0.f;
                OskInvEnchBonuses eb;
                osk_inv_total_bonuses(&eb);
                f32 red = (sidx >= 0 && sidx < 5) ? eb.school_cost_pct[sidx] * 0.01f : 0.f;
                if (red < 0.f) red = 0.f;
                if (red > 1.f) red = 1.f;
                f32 drain = wc->cost * skill_mult * (1.f - red);
                wc->cur -= drain;
                if (wc->cur <= 0.f) { wc->cur = 0.f; out->depleted = 1; }
                out->triggered_ench = 1;
                for (u32 i = 0; i < nfx; i++) classify_strike_effect(out, &fx[i]);
            } else if (wc) {
                out->depleted = 1;
            }
        }
    }
    if (weapon_form) {
        OskItemEffect pfx[OSK_ITEM_EFFECTS];
        u32 np = consume_poison_for(weapon_form, pfx, OSK_ITEM_EFFECTS);
        if (np > 0) {
            out->triggered_poison = 1;
            for (u32 i = 0; i < np; i++) classify_strike_effect(out, &pfx[i]);
        }
    }
    return out->triggered_ench || out->triggered_poison;
}

/* ------------------------------------------------------------------ soul gems & Azura's Star */
#define FORM_SLGM_PETTY_EMPTY    0x0002E4E2u
#define FORM_SLGM_PETTY_FILLED   0x0002E4E3u
#define FORM_SLGM_LESSER_EMPTY   0x0002E4E4u
#define FORM_SLGM_LESSER_FILLED  0x0002E4E5u
#define FORM_SLGM_COMMON_EMPTY   0x0002E4E6u
#define FORM_SLGM_COMMON_FILLED  0x0002E4F3u
#define FORM_SLGM_GREATER_EMPTY  0x0002E4F4u
#define FORM_SLGM_GREATER_FILLED 0x0002E4FBu
#define FORM_SLGM_GRAND_EMPTY    0x0002E4FCu
#define FORM_SLGM_GRAND_FILLED   0x0002E4FFu
#define FORM_SLGM_BLACK_EMPTY    0x0002E500u
#define FORM_SLGM_BLACK_FILLED   0x0002E504u

static u8 fallback_slgm_cap(u32 form, int *is_black) {
    if (is_black) *is_black = 0;
    switch (form) {
    case FORM_SLGM_PETTY_EMPTY:   case FORM_SLGM_PETTY_FILLED:   return 1;
    case FORM_SLGM_LESSER_EMPTY:  case FORM_SLGM_LESSER_FILLED:  return 2;
    case FORM_SLGM_COMMON_EMPTY:  case FORM_SLGM_COMMON_FILLED:  return 3;
    case FORM_SLGM_GREATER_EMPTY: case FORM_SLGM_GREATER_FILLED: return 4;
    case FORM_SLGM_GRAND_EMPTY:   case FORM_SLGM_GRAND_FILLED:   return 5;
    case FORM_SLGM_BLACK_EMPTY:   case FORM_SLGM_BLACK_FILLED:   if (is_black) *is_black = 1; return 5;
    case FORM_AZURAS_STAR: return 5;
    case FORM_BLACK_STAR:  if (is_black) *is_black = 1; return 5;
    default: return 0;
    }
}

static u8 fallback_slgm_soul(u32 form) {
    switch (form) {
    case FORM_SLGM_PETTY_FILLED:   return 1;
    case FORM_SLGM_LESSER_FILLED:  return 2;
    case FORM_SLGM_COMMON_FILLED:  return 3;
    case FORM_SLGM_GREATER_FILLED: return 4;
    case FORM_SLGM_GRAND_FILLED:   return 5;
    case FORM_SLGM_BLACK_FILLED:   return 5;
    default: return 0;
    }
}

static u32 vanilla_filled_gem_for(u32 empty_form, u32 soul_level) {
    if (empty_form == FORM_SLGM_PETTY_EMPTY && soul_level == 1u) return FORM_SLGM_PETTY_FILLED;
    if (empty_form == FORM_SLGM_LESSER_EMPTY && soul_level == 2u) return FORM_SLGM_LESSER_FILLED;
    if (empty_form == FORM_SLGM_COMMON_EMPTY && soul_level == 3u) return FORM_SLGM_COMMON_FILLED;
    if (empty_form == FORM_SLGM_GREATER_EMPTY && soul_level == 4u) return FORM_SLGM_GREATER_FILLED;
    if (empty_form == FORM_SLGM_GRAND_EMPTY && soul_level == 5u) return FORM_SLGM_GRAND_FILLED;
    if (empty_form == FORM_SLGM_BLACK_EMPTY && soul_level == 5u) return FORM_SLGM_BLACK_FILLED;
    return 0u;
}

u8 osk_inv_soulgem_soul_level(u32 soulgem_form) {
    player_init_once();
    if (!soulgem_form) return 0;
    if (soulgem_form == FORM_AZURAS_STAR || soulgem_form == FORM_BLACK_STAR) {
        const int si = soulgem_form == FORM_BLACK_STAR ? 1 : 0;
        if (P.star_soul[si] < 0) {
            OskRecSlgm sg;
            P.star_soul[si] = inv_read_slgm(soulgem_form, &sg) ? (s8)(sg.soul < 6 ? sg.soul : 5) : 0;
        }
        return (u8)P.star_soul[si];
    }
    const OskMadeItem *made = osk_item_made(soulgem_form);
    if (made && made->kind == OSK_ITEM_SOULGEM) return made->quality < 6 ? made->quality : 5;
    OskRecSlgm sg;
    if (inv_read_slgm(soulgem_form, &sg)) return sg.soul < 6 ? sg.soul : 5;
    return fallback_slgm_soul(soulgem_form);
}

int osk_inv_soulgem_consume(u32 soulgem_form) {
    player_init_once();
    if (!soulgem_form || osk_inv_count(&P.inv, soulgem_form) <= 0) return 0;
    if (soulgem_form == FORM_AZURAS_STAR || soulgem_form == FORM_BLACK_STAR) {
        if (osk_inv_soulgem_soul_level(soulgem_form) == 0) return 0;
        P.star_soul[soulgem_form == FORM_BLACK_STAR ? 1 : 0] = 0; /* empty in place; reusable! */
        P.inv.revision++;
        return 1;
    }
    return osk_inv_remove(&P.inv, soulgem_form, 1) > 0;
}

int osk_inv_soul_trap_capture(u32 soul_level, int is_black, u32 *out_gem_form) {
    player_init_once();
    if (out_gem_form) *out_gem_form = 0;
    if (soul_level < 1u) soul_level = 1u;
    if (soul_level > 5u) soul_level = 5u;
    if (is_black) soul_level = 5u; /* Humanoid/NPC black souls are always Grand (5) */

    int best_idx = -1;
    u8 best_cap = 255;
    int best_black = 2;
    for (u32 i = 0; i < P.inv.n; i++) {
        const u32 form = P.inv.s[i].form;
        if (P.inv.s[i].count <= 0) continue;
        int is_sg = P.inv.s[i].kind == OSK_ITEM_SOULGEM || fallback_slgm_cap(form, NULL) > 0;
        if (!is_sg) continue;
        if (osk_inv_soulgem_soul_level(form) != 0) continue; /* already filled */
        int gem_black = 0;
        u8 cap = fallback_slgm_cap(form, &gem_black);
        OskRecSlgm sg;
        if (inv_read_slgm(form, &sg)) {
            if (sg.capacity > 0) cap = sg.capacity < 6 ? sg.capacity : 5;
            if (form == FORM_SLGM_BLACK_EMPTY || form == FORM_BLACK_STAR) gem_black = 1;
        }
        if (cap < soul_level) continue;
        if (is_black && !gem_black) continue; /* black souls require Black Soul Gem or The Black Star */
        /* Prefer smallest fitting gem; for white souls prefer non-black gems over black gems at equal capacity. */
        if (best_idx < 0 || cap < best_cap || (!is_black && cap == best_cap && gem_black < best_black)) {
            best_idx = (int)i;
            best_cap = cap;
            best_black = gem_black;
        }
    }
    if (best_idx < 0) return 0;

    const u32 gem = P.inv.s[best_idx].form;
    if (gem == FORM_AZURAS_STAR || gem == FORM_BLACK_STAR) {
        P.star_soul[gem == FORM_BLACK_STAR ? 1 : 0] = (s8)soul_level;
        P.inv.revision++;
        if (out_gem_form) *out_gem_form = gem;
        return 1;
    }

    u32 filled = vanilla_filled_gem_for(gem, soul_level);
    if (!filled) {
        static const char *const kSName[6] = {"Empty", "Petty", "Lesser", "Common", "Greater", "Grand"};
        OskItemInfo it;
        osk_items_get(gem, &it);
        OskMadeItem m;
        memset(&m, 0, sizeof m);
        m.base = osk_item_base(gem);
        m.kind = OSK_ITEM_SOULGEM;
        m.quality = (u8)soul_level;
        m.value = it.value + (s32)(soul_level * 25u);
        snprintf(m.name, sizeof m.name, "%.28s (%s)", it.name, kSName[soul_level]);
        filled = osk_items_make(&m);
        if (!filled) return 0;
    }
    const u16 keep = (u16)(P.inv.s[best_idx].flags & (OSK_INVF_STOLEN | OSK_INVF_QUEST));
    if (osk_inv_add(&P.inv, filled, 1, keep) <= 0) return 0;
    osk_inv_remove_at(&P.inv, (u32)best_idx, 1);
    if (out_gem_form) *out_gem_form = filled;
    return 1;
}

OskResult osk_inv_weapon_recharge(u32 weapon_form, u32 soulgem_form) {
    player_init_once();
    if (!weapon_form || !soulgem_form) return OSK_ERR_NOT_FOUND;
    if (osk_inv_count(&P.inv, soulgem_form) <= 0) return OSK_ERR_NOT_FOUND;
    WeapCharge *wc = find_or_init_charge(weapon_form, 1);
    if (!wc || wc->cur >= wc->max - 0.01f) return OSK_ERR_UNSUPPORTED;
    const u8 soul_lv = osk_inv_soulgem_soul_level(soulgem_form);
    if (soul_lv == 0) return OSK_ERR_UNSUPPORTED;
    static const f32 kSoulCharge[6] = {0.f, 250.f, 500.f, 1000.f, 2000.f, 3000.f};
    wc->cur += kSoulCharge[soul_lv < 6 ? soul_lv : 5];
    if (wc->cur > wc->max) wc->cur = wc->max;
    osk_inv_soulgem_consume(soulgem_form);
    P.inv.revision++;
    return OSK_OK;
}

/* ------------------------------------------------------------------ INVT blob */
#define INVT_MAGIC OSK_FOURCC('O', 'S', 'I', 'N')
#define INVT_VER_V1 1u
#define INVT_VER_V2 2u
#define INVT_VER_V3 3u

u32 osk_inv_save(void *dst, u32 cap) {
    player_init_once();
    u32 np = 0;
    for (u32 i = 0; i < P.npoisons; i++)
        if (P.poisons[i].weapon_form && P.poisons[i].poison.charges > 0 && P.poisons[i].poison.form) np++;
    u32 need = 28u + P.inv.n * (u32)sizeof(OskInvStack) + P.nfx * (u32)sizeof(ActiveEffect) +
               np * (u32)sizeof(WeaponPoisonSlot) + P.ncharges * (u32)sizeof(WeapCharge);
    if (cap < need) return 0;
    u8 *p = (u8 *)dst;
    u32 magic = INVT_MAGIC, ver = INVT_VER_V3, n = P.inv.n, nfx = P.nfx, nch = P.ncharges;
    u32 star_packed = ((u32)(u8)P.star_soul[0]) | (((u32)(u8)P.star_soul[1]) << 8);
    INV_PUT(p, magic);
    INV_PUT(p, ver);
    INV_PUT(p, n);
    INV_PUT(p, nfx);
    INV_PUT(p, nch);
    INV_PUT(p, np);
    INV_PUT(p, star_packed);
    memcpy(p, P.inv.s, n * sizeof(OskInvStack));
    p += n * sizeof(OskInvStack);
    memcpy(p, P.fx, nfx * sizeof(ActiveEffect));
    p += nfx * sizeof(ActiveEffect);
    for (u32 i = 0; i < P.npoisons; i++) {
        if (P.poisons[i].weapon_form && P.poisons[i].poison.charges > 0 && P.poisons[i].poison.form) {
            memcpy(p, &P.poisons[i], sizeof(WeaponPoisonSlot));
            p += sizeof(WeaponPoisonSlot);
        }
    }
    memcpy(p, P.charges, nch * sizeof(WeapCharge));
    p += nch * sizeof(WeapCharge);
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
    if (magic != INVT_MAGIC || n > OSK_INV_PLAYER_CAP) return OSK_ERR_FORMAT;
    memset(P.poisons, 0, sizeof P.poisons);
    P.npoisons = 0;
    P.star_soul[0] = P.star_soul[1] = -1;
    if (ver == INVT_VER_V1) {
        if (nfx > MAX_EFFECTS_V1 || size < 16u + n * sizeof(OskInvStack) + nfx * sizeof(ActiveEffectV1))
            return OSK_ERR_FORMAT;
        memcpy(P.inv.s, p, n * sizeof(OskInvStack));
        p += n * sizeof(OskInvStack);
        P.inv.n = (u16)n;
        P.inv.revision++;
        P.nfx = nfx;
        for (u32 i = 0; i < nfx; i++) {
            ActiveEffectV1 v1;
            memcpy(&v1, p + i * sizeof(ActiveEffectV1), sizeof v1);
            ActiveEffect *e = &P.fx[i];
            memset(e, 0, sizeof *e);
            e->av = (s16)v1.av;
            e->kind = FX_VITAL;
            e->per_s = v1.per_s;
            e->left = (v1.left < 0.f || v1.left > 3600.f) ? 0.f : v1.left;
            e->instant = v1.instant;
        }
        P.ncharges = 0;
    } else if (ver == INVT_VER_V2) {
        u32 nch = 0;
        if (size < 20u) return OSK_ERR_FORMAT;
        INV_GET(p, nch);
        if (nfx > MAX_EFFECTS || nch > MAX_WEAP_CHARGES ||
            size < 20u + n * sizeof(OskInvStack) + nfx * sizeof(ActiveEffect) + sizeof(ActivePoison) + nch * sizeof(WeapCharge))
            return OSK_ERR_FORMAT;
        memcpy(P.inv.s, p, n * sizeof(OskInvStack));
        p += n * sizeof(OskInvStack);
        P.inv.n = (u16)n;
        P.inv.revision++;
        memcpy(P.fx, p, nfx * sizeof(ActiveEffect));
        p += nfx * sizeof(ActiveEffect);
        P.nfx = nfx;
        ActivePoison leg;
        memcpy(&leg, p, sizeof leg);
        p += sizeof leg;
        if (leg.form && leg.charges > 0) {
            P.poisons[0].weapon_form = active_poison_weapon();
            P.poisons[0].poison = leg;
            P.npoisons = P.poisons[0].weapon_form ? 1u : 0u;
        }
        memcpy(P.charges, p, nch * sizeof(WeapCharge));
        P.ncharges = nch;
        for (u32 i = 0; i < nfx; i++)
            if (P.fx[i].left < 0.f || P.fx[i].left > 86400.f) P.fx[i].left = 0.f;
    } else if (ver == INVT_VER_V3) {
        u32 nch = 0, np = 0, star_packed = 0;
        if (size < 28u) return OSK_ERR_FORMAT;
        INV_GET(p, nch);
        INV_GET(p, np);
        INV_GET(p, star_packed);
        if (nfx > MAX_EFFECTS || nch > MAX_WEAP_CHARGES || np > MAX_WEAP_POISONS ||
            size < 28u + n * sizeof(OskInvStack) + nfx * sizeof(ActiveEffect) + np * sizeof(WeaponPoisonSlot) + nch * sizeof(WeapCharge))
            return OSK_ERR_FORMAT;
        memcpy(P.inv.s, p, n * sizeof(OskInvStack));
        p += n * sizeof(OskInvStack);
        P.inv.n = (u16)n;
        P.inv.revision++;
        memcpy(P.fx, p, nfx * sizeof(ActiveEffect));
        p += nfx * sizeof(ActiveEffect);
        P.nfx = nfx;
        memcpy(P.poisons, p, np * sizeof(WeaponPoisonSlot));
        p += np * sizeof(WeaponPoisonSlot);
        P.npoisons = np;
        memcpy(P.charges, p, nch * sizeof(WeapCharge));
        P.ncharges = nch;
        P.star_soul[0] = (s8)(star_packed & 0xFFu);
        P.star_soul[1] = (s8)((star_packed >> 8) & 0xFFu);
        for (u32 i = 0; i < nfx; i++)
            if (P.fx[i].left < 0.f || P.fx[i].left > 86400.f) P.fx[i].left = 0.f;
    } else {
        return OSK_ERR_FORMAT;
    }
    for (u32 i = 0; i < n; i++) { /* refresh kinds against this build's tables */
        OskInvStack *s = &P.inv.s[i];
        u8 k = osk_items_kind(s->form);
        if (k) s->kind = k;
        else if (!s->kind || s->kind >= OSK_ITEM_KIND_COUNT) s->kind = OSK_ITEM_MISC;
        if (s->count <= 0) s->count = 1;
    }
    P.equip_rev++;
    return OSK_OK;
}
