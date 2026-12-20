/* engine/game/combat_perks: see combat_perks.h. The order of the entry points is that of TESV.exe's hit data. */
#include "game/combat_perks.h"

#include "game/stealth.h"

static f32 at_least_0(f32 v) { return v > 0.f ? v : 0.f; }

f32 osk_cperk_weapon_damage(const OskPerkOwner *a, u32 weapon, u32 target, int power, f32 v) {
    if (!a) return v;
    if (power) v = osk_perk_value3(a, OSK_EP_MOD_POWER_ATTACK_DAMAGE, weapon, target, v);
    return osk_perk_value3(a, OSK_EP_CALCULATE_WEAPON_DAMAGE, weapon, target, v);
}

f32 osk_cperk_attack_damage(const OskBlow *b, f32 v) {
    if (b->attacker) v = osk_perk_value3(b->attacker, OSK_EP_MOD_ATTACK_DAMAGE, b->weapon, b->target_ref, v);
    if (b->target) v = osk_perk_value3(b->target, OSK_EP_MOD_INCOMING_DAMAGE, b->attacker_ref, b->weapon, v);
    return v;
}

f32 osk_cperk_crit_chance(const OskBlow *b, f32 v) {
    if (b->attacker) v = osk_perk_value3(b->attacker, OSK_EP_CALCULATE_MY_CRITICAL_HIT_CHANCE, b->weapon, b->target_ref, v);
    v *= b->crit_chance_mult;
    if (b->target) v = osk_perk_value3(b->target, OSK_EP_MODIFY_ENEMY_CRITICAL_HIT_CHANCE, b->weapon, b->attacker_ref, v);
    return v > 0.f ? (v < 100.f ? v * 0.01f : 1.f) : 0.f;
}

f32 osk_cperk_crit_damage(const OskBlow *b, f32 v) {
    if (b->attacker) v = osk_perk_value3(b->attacker, OSK_EP_CALCULATE_MY_CRITICAL_HIT_DAMAGE, b->weapon, b->target_ref, v);
    return at_least_0(v);
}

f32 osk_cperk_bash_damage(const OskPerkOwner *a, u32 target, f32 v) {
    return a ? osk_perk_value2(a, OSK_EP_MOD_BASHING_DAMAGE, target, v) : v;
}

f32 osk_cperk_power_attack_cost(const OskPerkOwner *a, u32 weapon, f32 weight, f32 attack_mult, const OskCombatGmst *g) {
    f32 v = osk_combat_power_attack_cost(weight, g);
    if (a) v = osk_perk_value2(a, OSK_EP_MOD_POWER_ATTACK_STAMINA, weapon, v);
    return at_least_0(v * (attack_mult > 0.f ? attack_mult : 1.f));
}

f32 osk_cperk_stagger(const OskBlow *b, f32 v) {
    if (b->attacker) v = osk_perk_value2(b->attacker, OSK_EP_MOD_TARGET_STAGGER, b->target_ref, v);
    if (b->target) v = osk_perk_value2(b->target, OSK_EP_MOD_INCOMING_STAGGER, b->attacker_ref, v);
    return at_least_0(v);
}

f32 osk_cperk_armor_fraction(const OskBlow *b) {
    const f32 v = b->attacker ? osk_perk_value3(b->attacker, OSK_EP_MOD_TARGET_DAMAGE_RESISTANCE, b->weapon, b->target_ref, 1.f) : 1.f;
    return v < 0.f ? 0.f : v > 1.f ? 1.f : v;
}

f32 osk_cperk_block_fraction(const OskPerkOwner *o, f32 v, const OskCombatGmst *g) {
    const f32 cap = g->player_max_resistance * 0.01f;
    if (o) v = osk_perk_value1(o, OSK_EP_MOD_PERCENT_BLOCKED, v);
    return v > cap ? cap : at_least_0(v);
}

f32 osk_cperk_fall_damage(const OskPerkOwner *o, f32 v) {
    return at_least_0(o && v > 0.f ? osk_perk_value1(o, OSK_EP_MODIFY_FALLING_DAMAGE, v) : v);
}

f32 osk_cperk_armor_rating(const OskPerkOwner *o, u32 armor, f32 v) {
    return at_least_0(o ? osk_perk_value2(o, OSK_EP_MODIFY_ARMOR_RATING, armor, v) : v);
}

void osk_cperk_prepare_hit(const OskBlow *b, OskHit *h, OskDefense *d, const OskCombatGmst *g) {
    if (!b || !h || !g) return;
    const int arrow = h->kind == OSK_HIT_ARROW;
    if (h->kind == OSK_HIT_MELEE || arrow || h->kind == OSK_HIT_BASH) {
        /* the entries see the blow's damage with skill and power attack in it; resolve() multiplies those in again */
        const f32 k = h->kind == OSK_HIT_BASH ? 1.f
                      : (h->unarmed ? 1.f : osk_combat_weapon_damage(1.f, h->skill, 0, g)) *
                            (!h->power ? 1.f : h->power_mult > 0.f ? h->power_mult : 1.f + g->power_attack_bonus);
        f32 v = h->weapon_damage * k;
        if (h->kind == OSK_HIT_BASH) v = osk_cperk_bash_damage(b->attacker, b->target_ref, v);
        else v = osk_cperk_weapon_damage(b->attacker, b->weapon, b->target_ref, h->power, v);
        if (b->sneak_attack && h->kind != OSK_HIT_BASH)
            v *= osk_stealth_sneak_attack_mult_perks(b->attacker, b->weapon, b->target_ref, b->anim_type, arrow);
        v = osk_cperk_attack_damage(b, v);
        if (b->attack_damage_mult > 0.f) v *= b->attack_damage_mult;
        h->weapon_damage = k > 0.f ? at_least_0(v) / k : 0.f;
    }
    if (h->kind == OSK_HIT_MELEE || arrow) {
        h->crit_chance = osk_cperk_crit_chance(b, h->crit_chance * 100.f);
        h->crit_damage = osk_cperk_crit_damage(b, h->crit_damage);
        h->crit_mult = 1.f;
        h->crit_exact = 1;
        const f32 ignored = 1.f - osk_cperk_armor_fraction(b);
        if (ignored > h->armor_pen) h->armor_pen = ignored;
    }
    h->stagger = osk_cperk_stagger(b, h->stagger);
    if (d && d->blocking && b->target) {
        const f32 wall = d->shield_wall_mult > 0.f ? d->shield_wall_mult : 1.f;
        const f32 item = d->shield ? (d->shield_base_ar > 0.f ? d->shield_base_ar : 20.f) : d->weapon_base_dmg > 0.f ? d->weapon_base_dmg : 7.f;
        const f32 f = osk_combat_block_fraction_ex(d->block_skill, d->shield, item, d->shield_bonus, wall, h->power, g);
        if (f > 0.f) d->shield_wall_mult = wall * osk_cperk_block_fraction(b->target, f, g) / f;
    }
}
