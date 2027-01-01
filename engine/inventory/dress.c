/* What somebody from a levelled list wears and holds (inventory.h): the rules of the converter's 'NPCA' and 'ATTA'
 * (tools/oskc/actor_records.cpp, package_records.cpp), on what the lists give at the level it is met at. */
#include "inventory/inv_internal.h"
#include "asset/pak.h"

#include <osk/anim.h>

#include <string.h>

#define ROLLED 96
#define SHIELD_SLOT 0x200u
#define BODY_SLOT 0x4u

/* Is it still on somebody who was robbed? What is not playable nobody can take (the hole in a Briarheart's chest). */
static int left(const OskDressWho *w, u32 form, OskDress *o) {
    if (!w->left || !osk_item_shown(form) || (osk_loot_has(w->ref, form) && !osk_loot_laid(w->ref, form))) return 1; /* (what was put with a body lies there, its own kind as well) */
    o->missing++;
    return 0;
}

static int gear_in(u32 form, int depth) {
    if (!inv_is_lvli(form)) {
        const u8 k = osk_items_kind(form);
        return k == OSK_ITEM_WEAPON || k == OSK_ITEM_ARMOR;
    }
    OskRecLvl l;
    u32 e[64 * 3], n;
    if (depth > 8 || !osk_rec_lookup_row(inv_tab(INV_TAB_LVLI), form, &l, sizeof l)) return 0;
    n = osk_rec_lookup_list(inv_tab(INV_TAB_LVLI), l.entries, 3, e, 64);
    for (u32 i = 0; i < n; i++) if (gear_in(e[i * 3 + 1], depth + 1)) return 1;
    return 0;
}
int osk_items_levelled_gear(u32 npc) {
    static struct { u32 npc; int gear; } last[64]; /* asked for at every one that comes into sight */
    const u32 at = osk_loot_seed(npc) % OSK_ARRAY_COUNT(last);
    if (last[at].npc == npc) return last[at].gear;
    OskRecNpc n;
    OskRecOtft o;
    u32 e[64 * 2], k;
    int gear = 0;
    if (!npc || !osk_rec_lookup_row(inv_tab(INV_TAB_NPC), npc, &n, sizeof n)) return 0;
    k = osk_rec_lookup_list(inv_tab(INV_TAB_NPC), n.inventory, 2, e, 64);
    for (u32 i = 0; i < k && !gear; i++) gear = inv_is_lvli(e[i * 2]) && gear_in(e[i * 2], 0);
    if (!gear && n.outfit && osk_rec_lookup_row(inv_tab(INV_TAB_OTFT), n.outfit, &o, sizeof o)) {
        k = osk_rec_lookup_list(inv_tab(INV_TAB_OTFT), o.items, 1, e, 32);
        for (u32 i = 0; i < k && !gear; i++) gear = inv_is_lvli(e[i]);
    }
    last[at].npc = npc, last[at].gear = gear;
    return gear;
}

static int made_for(const OskRecArma *a, u32 race) {
    if (a->race == race) return 1;
    u32 r[64];
    const u32 n = osk_rec_lookup_list(inv_tab(INV_TAB_ARMA), a->races, 1, r, 64);
    for (u32 i = 0; i < n; i++) if (r[i] == race) return 1;
    return 0;
}
/* The addons of a piece that one of this race wears, else of the race whose armour it wears. */
static void put_on(const OskDressWho *w, const OskRecArmo *p, OskDress *o, u8 prio[OSK_DRESS_WORN]) {
    u32 ad[24];
    const u32 n = osk_rec_lookup_list(inv_tab(INV_TAB_ARMO), p->addons, 1, ad, 24);
    for (int pass = 0, any = 0; pass < 2 && !any; pass++) {
        const u32 race = pass ? w->armor_race : w->race;
        OskRecArma a;
        for (u32 i = 0; race && i < n; i++) {
            if (!osk_rec_lookup_row(inv_tab(INV_TAB_ARMA), ad[i], &a, sizeof a) || !made_for(&a, race)) continue;
            any = 1;
            o->covered |= a.biped_flags;
            const u64 k = inv_arma_key(&a, w->female, w->weight);
            if (!k || o->worn_n >= OSK_DRESS_WORN) continue;
            const u8 pr = a.priority[w->female ? 1 : 0];
            u32 at = o->worn_n++;
            for (; at && prio[at - 1] < pr; at--) { /* the highest first */
                memcpy(o->worn[at], o->worn[at - 1], sizeof o->worn[0]);
                prio[at] = prio[at - 1];
            }
            prio[at] = pr;
            o->worn[at][0] = (u32)k, o->worn[at][1] = (u32)(k >> 32), o->worn[at][2] = a.biped_flags, o->worn[at][3] = ad[i];
        }
    }
}

static const char *bone_for(u8 anim) {
    static const char *const kBone[10] = {NULL, "WeaponSword", "WeaponDagger", "WeaponAxe", "WeaponMace", "WeaponBack", "WeaponBack",
                                          "WeaponBow", NULL, "WeaponBow"};
    return anim < 10 ? kBone[anim] : NULL;
}
static void hold(OskDress *o, u64 key, const char *bone, u32 form) {
    u32 *h = o->held[o->held_n++];
    h[0] = (u32)key, h[1] = (u32)(key >> 32), h[2] = bone ? osk_anim_name_hash(bone) : 0, h[3] = form;
}
/* The static model of a shield: its first addon's that has one. */
static u64 shield_key(u32 form) {
    OskRecArmo p;
    OskRecArma a;
    u32 ad[24];
    if (!osk_rec_lookup_row(inv_tab(INV_TAB_ARMO), form, &p, sizeof p) || !(p.biped_flags & SHIELD_SLOT) || p.biped_flags & BODY_SLOT) return 0;
    const u32 n = osk_rec_lookup_list(inv_tab(INV_TAB_ARMO), p.addons, 1, ad, 24);
    for (u32 i = 0; i < n; i++)
        if (osk_rec_lookup_row(inv_tab(INV_TAB_ARMA), ad[i], &a, sizeof a) && a.model_key[0]) return a.model_key[0];
    return 0;
}
/* The one that hurts most, a bow for who fights with one; then the best shield with a one-handed weapon, the best arrows with
 * a bow, the best bolts (AMMO without "non-bolt") with a crossbow. The first of equals. */
static int arm_weapon(const OskDressWho *w, const u32 *form, u32 n, OskDress *o) {
    OskItemInfo best[2], it;
    int have[2] = {0, 0};
    for (u32 i = 0; i < n; i++) {
        if (osk_items_kind(form[i]) != OSK_ITEM_WEAPON || !osk_items_get(form[i], &it) || !it.model_key || !bone_for(it.anim_type)) continue;
        const int b = it.anim_type == 7 || it.anim_type == 9;
        if (!have[b] || it.damage > best[b].damage) best[b] = it, have[b] = 1;
    }
    const int b = have[w->bow ? 1 : 0] ? w->bow != 0 : !w->bow;
    if (!have[b]) return 0;
    const OskItemInfo *wp = &best[b];
    o->weapon = wp->form;
    hold(o, wp->model_key, bone_for(wp->anim_type), wp->form);
    f32 top = 0.f;
    u32 with = 0;
    u64 key = 0;
    if (b) {
        for (u32 i = 0; i < n; i++)
            if (osk_items_kind(form[i]) == OSK_ITEM_AMMO && osk_items_get(form[i], &it) && !(wp->anim_type == 9 && it.flags & 4u) && (!with || it.damage > top)) with = form[i], top = it.damage;
        if (with) hold(o, 0, NULL, o->ammo = with);
    } else if (wp->anim_type <= 4 && !(o->covered & SHIELD_SLOT)) {
        for (u32 i = 0; i < n; i++) {
            u64 k;
            if (osk_items_kind(form[i]) == OSK_ITEM_ARMOR && osk_items_get(form[i], &it) && (!with || it.armor_rating > top) &&
                (k = shield_key(form[i])) != 0)
                with = form[i], top = it.armor_rating, key = k;
        }
        if (with) hold(o, key, "SHIELD", o->shield = with);
    }
    return 1;
}

static int arm(const OskDressWho *w, const u32 *form, u32 n, OskDress *o) {
    const int got = arm_weapon(w, form, n, o);
    OskItemInfo it;
    for (u32 i = 0; i < n && !o->staff; i++) /* a staff besides: it hangs from nothing, its holder takes it up to use it */
        if (osk_items_kind(form[i]) == OSK_ITEM_WEAPON && osk_items_get(form[i], &it) && it.anim_type == 8 && it.model_key && it.enchantment)
            hold(o, it.model_key, NULL, o->staff = it.form);
    return got;
}

/* What it was given goes on where it is better than what it has in those places (a robe over nothing, no rag over a cuirass), as
 * long as it follows the player: seen in the original, Nazeem, a bandit and a housecarl at home keep their own clothes on. */
static u32 better(const OskDressWho *w, u32 *piece, u32 n) {
    for (u32 g = 0; w->follows && g < w->given_n; g++) {
        OskRecArmo p, q;
        if (!osk_rec_lookup_row(inv_tab(INV_TAB_ARMO), w->given[g], &p, sizeof p)) continue;
        const f32 is = osk_armo_rating(&p);
        f32 has = -1.f;
        u32 k = 0;
        for (u32 i = 0; i < n; i++)
            if (osk_rec_lookup_row(inv_tab(INV_TAB_ARMO), piece[i], &q, sizeof q) && q.biped_flags & p.biped_flags && osk_armo_rating(&q) > has) has = osk_armo_rating(&q);
        if (is <= has) continue;
        for (u32 i = 0; i < n; i++)
            if (!osk_rec_lookup_row(inv_tab(INV_TAB_ARMO), piece[i], &q, sizeof q) || !(q.biped_flags & p.biped_flags)) piece[k++] = piece[i];
        n = k;
        if (n < OSK_DRESS_WORN && !shield_key(w->given[g])) piece[n++] = w->given[g]; /* (a shield: arm_weapon takes it up) */
    }
    return n;
}
/* What a script puts on somebody goes over whatever is in its places (the dress an adopted child was given). */
static int shown(u32 form) {
    OskRecArmo p;
    OskRecArma a;
    u32 ad[24];
    const u32 n = osk_rec_lookup_row(inv_tab(INV_TAB_ARMO), form, &p, sizeof p) ? osk_rec_lookup_list(inv_tab(INV_TAB_ARMO), p.addons, 1, ad, 24) : 0;
    for (u32 i = 0; i < n; i++)
        if (osk_rec_lookup_row(inv_tab(INV_TAB_ARMA), ad[i], &a, sizeof a) && (osk_assets_find(a.model_key[0], NULL) || osk_assets_find(a.model_key[1], NULL))) return 1;
    return 0;
}
static u32 scripts_say(const OskDressWho *w, u32 *piece, u32 n) {
    for (u32 g = 0; g < w->on_n; g++) {
        OskRecArmo p, q;
        u32 k = 0;
        if (!osk_rec_lookup_row(inv_tab(INV_TAB_ARMO), w->on[g], &p, sizeof p) || shield_key(w->on[g]) || !shown(w->on[g])) continue;
        for (u32 i = 0; i < n; i++)
            if (!osk_rec_lookup_row(inv_tab(INV_TAB_ARMO), piece[i], &q, sizeof q) || !(q.biped_flags & p.biped_flags)) piece[k++] = piece[i];
        n = k;
        if (n < OSK_DRESS_WORN) piece[n++] = w->on[g];
    }
    return n;
}
static int is_off(const OskDressWho *w, u32 form) {
    for (u32 g = 0; form && g < w->off_n; g++) if (w->off[g] == form) return 1;
    return 0;
}
static int is_given(const OskDressWho *w, u32 form) {
    for (u32 g = 0; form && g < w->given_n; g++) if (w->given[g] == form) return 1;
    return 0;
}

int osk_loot_dress(const OskDressWho *w, OskDress *o) {
    u32 form[ROLLED], outfit = 0, taken = 0, own = 0;
    u8 prio[OSK_DRESS_WORN];
    memset(o, 0, sizeof *o);
    u32 n = inv_roll_person(w->inventory, w->ref, w->level, form, ROLLED, &outfit);
    for (u32 i = outfit; i < n; i++) { /* two pieces for one place: the first */
        OskRecArmo p;
        if (!osk_rec_lookup_row(inv_tab(INV_TAB_ARMO), form[i], &p, sizeof p) || p.biped_flags & taken || is_off(w, form[i])) continue;
        taken |= p.biped_flags;
        if (left(w, form[i], o) && own < OSK_DRESS_WORN) o->wears[own++] = form[i];
    }
    o->wears_n = scripts_say(w, o->wears, better(w, o->wears, own));
    for (u32 i = 0; i < o->wears_n; i++) {
        OskRecArmo p;
        if (!osk_rec_lookup_row(inv_tab(INV_TAB_ARMO), o->wears[i], &p, sizeof p)) continue;
        put_on(w, &p, o, prio);
        o->gained += is_given(w, o->wears[i]);
    }
    for (u32 i = 0; i < n; i++) if (osk_items_kind(form[i]) == OSK_ITEM_WEAPON && !left(w, form[i], o)) form[i] = 0;
    for (u32 i = 0; i < n; i++) if (form[i] && shield_key(form[i]) && !left(w, form[i], o)) form[i] = 0;
    for (u32 g = 0; g < w->given_n && n < ROLLED; g++)
        if (w->follows || osk_items_kind(w->given[g]) != OSK_ITEM_ARMOR) form[n++] = w->given[g];
    if (!arm(w, form, n, o) && w->own_level > w->level) {
        n = inv_roll_person(w->inventory, w->ref, w->own_level, form, ROLLED, &outfit);
        for (u32 i = 0; w->left && i < n; i++) if (osk_items_kind(form[i]) == OSK_ITEM_WEAPON && (!osk_loot_has(w->ref, form[i]) || osk_loot_laid(w->ref, form[i]))) form[i] = 0;
        arm(w, form, n, o);
    }
    o->gained += is_given(w, o->weapon) + is_given(w, o->shield) + is_given(w, o->ammo);
    return 1;
}

u32 osk_items_worn_by(u32 armo, u32 race, int female, u32 (*out)[4], u32 cap, u32 *covered) {
    OskRecArmo p;
    if (osk_items_kind(armo) != OSK_ITEM_ARMOR || !osk_rec_lookup_row(inv_tab(INV_TAB_ARMO), armo, &p, sizeof p)) return 0;
    static OskDress d; /* (big; the game's thread) */
    u8 prio[OSK_DRESS_WORN];
    const OskDressWho w = {.race = race, .female = female != 0, .weight = 100.f};
    d.worn_n = d.covered = 0;
    put_on(&w, &p, &d, prio);
    const u32 n = d.worn_n < cap ? d.worn_n : cap;
    memcpy(out, d.worn, n * sizeof d.worn[0]);
    *covered |= d.covered | p.biped_flags;
    return n;
}
