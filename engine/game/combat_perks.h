/* The perk entry points of a blow (perk_engine.h), for actors with an OskPerkOwner. engine/combat knows no perks: these
 * put their results into the OskHit and OskDefense that osk_combat_resolve() gets. Every owner may be NULL: its values
 * then come back unchanged. Use them in place of the has-perk helpers of perks.h (osk_perk_weapon_damage_mult,
 * osk_pcombat_strike_perks, ...), not on top of them.
 *
 * Forms: weapon = the WEAP (0 unarmed), attacker / target = references (the player is 0x14). */
#ifndef OSK_GAME_COMBAT_PERKS_H
#define OSK_GAME_COMBAT_PERKS_H

#include "combat/combat.h"
#include "game/perk_engine.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct OskBlow {
    const OskPerkOwner *attacker, *target; /* either may be NULL */
    u32 attacker_ref, target_ref;
    u32 weapon;
    u32 anim_type;           /* WEAP animation type (sneak attacks) */
    f32 attack_damage_mult;  /* actor value AttackDamageMult of the attacker, 0 = not asked (1) */
    f32 crit_chance_mult;    /* WEAP CRDT: multiplies the chance the perks give */
    u8 sneak_attack;         /* the target has not seen it coming */
    u8 pad[3];
} OskBlow;

/* Weapon damage: "Mod Power Attack Damage" (28) on a power attack, then "Calculate Weapon Damage" (0). */
f32 osk_cperk_weapon_damage(const OskPerkOwner *attacker, u32 weapon, u32 target_ref, int power, f32 damage);
/* "Mod Attack Damage" (35) of the attacker, then "Mod Incoming Damage" (36) of the target. */
f32 osk_cperk_attack_damage(const OskBlow *b, f32 damage);
/* Chance (0..1) of a critical hit: "Calculate My Critical Hit Chance" (1) x the weapon's CRDT multiplier, then "Modify
 * Enemy Critical Hit Chance" (17) of the target. `base` in percent: what it starts from, 0 in Skyrim. */
f32 osk_cperk_crit_chance(const OskBlow *b, f32 base);
/* Damage a critical hit adds: the weapon's CRDT damage through "Calculate My Critical Hit Damage" (2). */
f32 osk_cperk_crit_damage(const OskBlow *b, f32 crdt_damage);
/* "Mod Bashing Damage" (26). */
f32 osk_cperk_bash_damage(const OskPerkOwner *attacker, u32 target_ref, f32 damage);
/* osk_combat_power_attack_cost() through "Mod Power Attack Stamina" (27), times the attack data's stamina multiplier. */
f32 osk_cperk_power_attack_cost(const OskPerkOwner *attacker, u32 weapon, f32 weapon_weight, f32 attack_stamina_mult,
                                const OskCombatGmst *g);
/* "Mod Target Stagger" (34) of the attacker, then "Mod Incoming Stagger" (33) of the target. */
f32 osk_cperk_stagger(const OskBlow *b, f32 magnitude);
/* Fraction of the target's armour that counts: "Mod Target Damage Resistance" (37). */
f32 osk_cperk_armor_fraction(const OskBlow *b);
/* Blocked fraction through "Mod Percent Blocked" (39) of the one who blocks, at most fPlayerMaxResistance. */
f32 osk_cperk_block_fraction(const OskPerkOwner *blocker, f32 fraction, const OskCombatGmst *g);
/* "Modify Falling Damage" (58). */
f32 osk_cperk_fall_damage(const OskPerkOwner *owner, f32 damage);
/* Rating of one worn piece through "Modify Armor Rating" (85). */
f32 osk_cperk_armor_rating(const OskPerkOwner *owner, u32 armor, f32 rating);

/* All of them at once, before osk_combat_resolve(): damage (a bash: 26 instead of 28 and 0), sneak attack (18),
 * critical hit, stagger and armour of `h`, and the block of `d` (may be NULL). h holds the plain values of the weapon;
 * its crit_damage is the CRDT damage. */
void osk_cperk_prepare_hit(const OskBlow *b, OskHit *h, OskDefense *d, const OskCombatGmst *g);

#ifdef __cplusplus
}
#endif

#endif
