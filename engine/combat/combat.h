/* engine/combat (Agent G1): actor values (health/magicka/stamina + regen), Skyrim melee damage maths, hit detection
 * primitives and a small combatant registry. Pure C11, no allocation, no dependency on actor/game/gfx, so engine/actor
 * (NPC combat AI) and engine/game (player) can both call it.
 *
 * Formulas (docs/combat/README.md has the derivations and sources). GMST values come from records.osk ('GMST' table)
 * through osk_combat_gmst_set(); the defaults below are the values found in Skyrim LE's Skyrim.esm (read 2026-12-08)
 * unless marked [ENGINE] (setting not stored in the esm: engine default from UESP) or [ASSUMED].
 *   weapon damage   = base * lerp(fDamagePCSkillMin, fDamagePCSkillMax, skill/100) * (1 + power * fPowerAttackDefaultBonus)
 *                     (UESP Skyrim:Weapons "(1 + skill/200)"; power attack bonus 1 => x2)
 *   armour          = min(fMaxArmorRating, AR * fArmorScalingFactor + pieces * fArmorBaseFactor * 100) % (UESP Skyrim:Armor)
 *   fall damage     = ((h - fJumpFallHeightMin) * fJumpFallHeightMult) ^ fJumpFallHeightExponent  (UESP Skyrim:Damage)
 *   regen           = rate% of base per second; in combat * fCombat<AV>RegenRateMult; paused fDamaged<AV>RegenDelay after
 *                     damage, fStaminaRegenDelayMax [ENGINE 5 s] after stamina is emptied (UESP Skyrim:Stamina)
 *   sprint drain    = fSprintStaminaDrainMult * (fSprintStaminaWeightBase + fSprintStaminaWeightMult * equip weight) /s
 *   power attack    = fStaminaAttackWeaponBase + weight * fStaminaAttackWeaponMult stamina
 *   block           = [ASSUMED formula over real GMSTs] shield: min(fBlockMax, 0.3 + 0.4 * skill/100);
 *                     weapon: min(fBlockMax, fBlockWeaponBase + fBlockWeaponScaling * skill/100) * fBlockAmountWeaponMult;
 *                     power attacks: blocked fraction * fBlockPowerAttackMult. Stamina: fStaminaBlockBase + blocked * fStaminaBlockDmgMult.
 */
#ifndef OSK_COMBAT_H
#define OSK_COMBAT_H

#include <osk/types.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ------------------------------------------------------------------ game settings */
typedef struct OskCombatGmst {
    f32 damage_skill_min, damage_skill_max;   /* fDamagePCSkillMin [ENGINE 1.0], fDamagePCSkillMax 1.5 */
    f32 power_attack_bonus;                   /* fPowerAttackDefaultBonus 1 */
    f32 armor_scaling, armor_max, armor_base; /* fArmorScalingFactor 0.12, fMaxArmorRating 80, fArmorBaseFactor 0.03 */
    f32 fall_min, fall_mult, fall_exp;        /* fJumpFallHeightMin 600, Mult 0.1, Exponent 1.45 */
    f32 fall_min_npc, fall_mult_npc, fall_exp_npc; /* ...NPC 450, 0.1, 1.65 */
    f32 combat_regen_mult[3];                 /* fCombatHealthRegenRateMult 0, Magicka 0.33, Stamina 0.35 */
    f32 damaged_regen_delay[3];               /* fDamagedHealthRegenDelay 0.5, Magicka 0.5, Stamina 0.5 */
    f32 stamina_regen_delay_max;              /* fStaminaRegenDelayMax [ENGINE 5] */
    f32 sprint_drain, sprint_weight_base, sprint_weight_mult; /* fSprintStaminaDrainMult 7, ...WeightBase 1, ...WeightMult 0.02 */
    f32 stamina_attack_base, stamina_attack_mult; /* fStaminaAttackWeaponBase 20, fStaminaAttackWeaponMult 1 */
    f32 block_max, block_weapon_base, block_weapon_scaling, block_weapon_mult; /* fBlockMax 0.7, fBlockWeaponBase 0.3,
                                                fBlockWeaponScaling 0.2, fBlockAmountWeaponMult 1 */
    f32 block_power_mult;                     /* fBlockPowerAttackMult 0.66 */
    f32 stamina_block_base, stamina_block_mult; /* fStaminaBlockBase 0, fStaminaBlockDmgMult 0.25 */
    f32 combat_distance;                      /* fCombatDistance 141 (melee reach = weapon reach * this) */
    u32 loaded;                               /* GMSTs applied from data */
} OskCombatGmst;

void osk_combat_gmst_defaults(OskCombatGmst *g);
/* Applies one float GMST by editor id (case-sensitive Skyrim name). Returns 1 if the name is used here. */
int osk_combat_gmst_set(OskCombatGmst *g, const char *name, f32 value);
/* Names of the GMSTs used (for loaders that look rows up by name hash). */
u32 osk_combat_gmst_count(void);
const char *osk_combat_gmst_name(u32 i);

/* ------------------------------------------------------------------ actor values */
enum { OSK_AV_HEALTH = 0, OSK_AV_MAGICKA = 1, OSK_AV_STAMINA = 2, OSK_AV_COUNT = 3 };

typedef struct OskActorValues {
    f32 cur[OSK_AV_COUNT];
    f32 base[OSK_AV_COUNT];
    f32 rate[OSK_AV_COUNT];   /* regen, percent of base per second (HealRate 0.7, MagickaRate 3, StaminaRate 5) */
    f32 delay[OSK_AV_COUNT];  /* seconds until regen resumes */
} OskActorValues;

/* Player defaults: 100/100/100, rates 0.7/3/5 %/s (UESP Skyrim:Attributes; race DATA regen values override). */
void osk_av_init(OskActorValues *v, f32 health, f32 magicka, f32 stamina);
void osk_av_regen(OskActorValues *v, int in_combat, f32 dt, const OskCombatGmst *g);
/* Subtracts `amount` (clamped at 0) and starts the regen delay. Returns 1 when the value reached 0. */
int osk_av_damage(OskActorValues *v, int av, f32 amount, const OskCombatGmst *g);
static inline f32 osk_av_fraction(const OskActorValues *v, int av) {
    return v->base[av] > 0.f ? v->cur[av] / v->base[av] : 0.f;
}

/* ------------------------------------------------------------------ formulas */
f32 osk_combat_weapon_damage(f32 base_damage, f32 skill, int power, const OskCombatGmst *g);
/* Fraction of damage removed by armour (0..fMaxArmorRating/100). */
f32 osk_combat_armor_reduction(f32 armor_rating, u32 pieces, const OskCombatGmst *g);
f32 osk_combat_fall_damage(f32 height, int npc, const OskCombatGmst *g);
f32 osk_combat_sprint_drain(f32 equip_weight, const OskCombatGmst *g);       /* stamina per second */
f32 osk_combat_power_attack_cost(f32 weapon_weight, const OskCombatGmst *g); /* stamina per power attack */
f32 osk_combat_block_fraction(f32 block_skill, int shield, int power_hit, const OskCombatGmst *g);

/* ------------------------------------------------------------------ hit resolution */
typedef struct OskHit {
    f32 weapon_damage;   /* WEAP DATA damage (unarmed: RACE unarmed damage) */
    f32 skill;           /* attacker weapon skill 0..100 */
    u8 power;            /* power attack */
    u8 npc_attacker;     /* reserved for NPC difficulty multipliers (Adept: 1.0 both ways) */
    u8 pad[2];
} OskHit;

typedef struct OskDefense {
    f32 armor_rating;    /* sum of worn ARMO armour ratings (shield included) */
    u32 armor_pieces;    /* worn armour pieces (fArmorBaseFactor per piece) */
    f32 block_skill;
    u8 blocking, shield; /* blocking: facing the attacker with block held */
    u8 pad[2];
} OskDefense;

typedef struct OskHitResult {
    f32 raw;             /* weapon damage before defence */
    f32 damage;          /* health removed */
    f32 blocked;         /* damage stopped by the block */
    f32 stamina;         /* stamina spent blocking */
    u8 killed, stagger, block_hit, pad;
} OskHitResult;

/* Applies the hit to `target`: block, then armour; health and stamina are reduced. Stagger: power attacks that are
 * not blocked, or any hit removing >= 25% of base health [ASSUMED]. */
extern f32 osk_difficulty_dealt, osk_difficulty_taken; /* the difficulty setting: damage the player deals / takes */
OskHitResult osk_combat_resolve(const OskHit *hit, const OskDefense *def, OskActorValues *target, const OskCombatGmst *g);

/* ------------------------------------------------------------------ hit detection */
/* Vertical capsule: feet position, radius, height (>= 2 * radius). */
typedef struct OskCombatCapsule {
    f32 feet[3];
    f32 radius, height;
    u32 id;
} OskCombatCapsule;

/* Squared distance between segments p0-p1 and q0-q1; s/t = parameters of the closest points (may be NULL). */
f32 osk_combat_seg_seg_dist2(const f32 p0[3], const f32 p1[3], const f32 q0[3], const f32 q1[3], f32 *s, f32 *t);
/* Segment a-b with radius r vs capsule. Returns 1 on overlap. */
int osk_combat_seg_capsule(const f32 a[3], const f32 b[3], f32 r, const OskCombatCapsule *c);
/* Swept blade: hilt/tip at the previous and current pose, interpolated over `steps` (>= 1) sub-steps. hit[i] set to 1
 * for capsules touched (left untouched otherwise). Returns the number of newly hit capsules. */
u32 osk_combat_sweep_blade(const f32 hilt0[3], const f32 tip0[3], const f32 hilt1[3], const f32 tip1[3], f32 blade_radius,
                           const OskCombatCapsule *caps, u32 n, u32 steps, u8 *hit);
/* Swing arc: capsules whose axis comes within `reach` of `origin` (horizontal), inside +-half_angle of `heading`
 * (radians, 0 = +Y, clockwise like Skyrim rz) and overlapping origin z +- 96. Sets hit[i]; returns the count. */
u32 osk_combat_arc_hits(const f32 origin[3], f32 heading, f32 reach, f32 half_angle, const OskCombatCapsule *caps, u32 n,
                        u8 *hit);
/* 1 when `target` is within +-half_angle of the direction `heading` seen from `from` (blocking needs to face the hit). */
int osk_combat_facing(const f32 from[3], f32 heading, const f32 target[3], f32 half_angle);

/* ------------------------------------------------------------------ combatant registry (NPCs, keyed by ref id) */
#define OSK_COMBATANTS_MAX 64

enum { OSK_CBT_F_HOSTILE = 1u << 0, OSK_CBT_F_DEAD = 1u << 1, OSK_CBT_F_IN_COMBAT = 1u << 2, OSK_CBT_F_ESSENTIAL = 1u << 3 };

typedef struct OskCombatant {
    u32 ref_id;              /* 0 = free slot */
    u32 flags;               /* OSK_CBT_F_* */
    OskActorValues av;
    OskDefense def;
    OskHit attack;           /* this combatant's own attack (weapon damage, skill) */
    f32 reach;               /* melee reach in units */
    f32 stagger_t;           /* seconds of stagger left */
    f32 last_hit_t;          /* seconds since last hit taken (combat timeout) */
    u32 hits_taken;
    u32 foe, watch;          /* someone else this one fights; a dragon overhead it has its weapon out for (refs, 0 none) */
    u8 ranged, sees, target, pad; /* a bow; what it shoots at is in view; whom it goes for now: 0 nobody 1 the player 2 foe 3 watch */
    f32 hello_at, chat_at, shout_at; /* when it may next greet, chat or taunt, shout (the app's clock) */
    f32 fight_at;            /* when it last fought */
    u8 fought, pad2[3];
    u32 seen;                /* osk_combatants_update tick of the last osk_combatant_add / _touch (eviction order) */
} OskCombatant;

void osk_combatants_reset(void);
OskCombatant *osk_combatant_get(u32 ref_id);             /* NULL when not registered */
OskCombatant *osk_combatant_add(u32 ref_id);             /* existing or new (evicts the one not seen for longest, non-hostile first) */
void osk_combatant_touch(OskCombatant *c);               /* still around this tick: not a candidate for eviction */
/* Advances regen / timers of every combatant. */
void osk_combatants_update(f32 dt, const OskCombatGmst *g);
u32 osk_combatants_count(void);
OskCombatant *osk_combatant_at(u32 i);                   /* i < OSK_COMBATANTS_MAX, NULL when free */

#ifdef __cplusplus
}
#endif

#endif
