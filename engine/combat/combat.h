/* engine/combat (Agent G1): actor values (health/magicka/stamina + regen), Skyrim melee damage maths, hit detection
 * primitives and a small combatant registry. Pure C11, no allocation, no dependency on actor/game/gfx, so engine/actor
 * (NPC combat AI) and engine/game (player) can both call it.
 *
 * Formulas (docs/combat/README.md has the derivations and sources). GMST values come from records.osk ('GMST' table)
 * through osk_combat_gmst_set(); the defaults below are the values found in Skyrim LE's Skyrim.esm (read 2026-12-08)
 * unless marked [ENGINE] (setting not stored in the esm: engine default from UESP) or [ASSUMED].
 *   weapon damage   = base * lerp(fDamagePCSkillMin, fDamagePCSkillMax, skill/100) * (1 + power * fPowerAttackDefaultBonus)
 *   armour          = min(fMaxArmorRating, AR * fArmorScalingFactor + pieces * fArmorBaseFactor * 100) %
 *   fall damage     = 0 if water submersion >= 0.7; else ((h - fJumpFallHeightMin * height_scale) * mult) ^ exp
 *                     (PC: min=600, mult=0.1, exp=1.45; NPC: min=450, mult=0.1, exp=1.65; Cushioned halves in Heavy Armor)
 *   regen           = rate% of base per second; in combat Health uses AV CombatHealthRegenMult (default 0.7 -> 0.49%/s),
 *                     Magicka uses fCombatMagickaRegenRateMult (0.33), Stamina uses fCombatStaminaRegenRateMult (0.35);
 *                     paused fDamaged<AV>RegenDelay after damage, fStaminaRegenDelayMax (5 s) after stamina is emptied
 *   sprint drain    = fSprintStaminaDrainMult * (fSprintStaminaWeightBase + fSprintStaminaWeightMult * equip weight) /s
 *   power attack    = fStaminaAttackWeaponBase + weight * fStaminaAttackWeaponMult stamina
 *   block           = skillFactor = fArmorRatingBase (1.0) + (fArmorRatingMax (2.5) - 1.0) * (skill / 100);
 *                     shield: fShieldBaseFactor (0.45) + fShieldScalingFactor (0.20) * (skillFactor + shieldBonus) * shieldBaseAR * 0.01;
 *                     weapon: fBlockWeaponBase (0.30) + fBlockWeaponScaling (0.20) * skillFactor * weaponBaseDmg * 0.01;
 *                     multiplied by Shield Wall perk, then * fBlockPowerAttackMult (0.66) on power hits BEFORE clamping to
 *                     fPlayerMaxResistance (85%).
 *                     Stamina: fStaminaBlockBase (0) + fStaminaBlockStaggerMult (5.0) * hitStagger +
 *                              fStaminaBlockDmgMult (0.25) * blockedDmg * blockFactor.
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
    f32 combat_regen_mult[3];                 /* Health uses AV CombatHealthRegenMult (0.7); Magicka 0.33, Stamina 0.35 */
    f32 damaged_regen_delay[3];               /* fDamagedHealthRegenDelay 0.5, Magicka 0.5, Stamina 0.5 */
    f32 stamina_regen_delay_max;              /* fStaminaRegenDelayMax [ENGINE 5] */
    f32 sprint_drain, sprint_weight_base, sprint_weight_mult; /* fSprintStaminaDrainMult 7, ...WeightBase 1, ...WeightMult 0.02 */
    f32 stamina_attack_base, stamina_attack_mult; /* fStaminaAttackWeaponBase 20, fStaminaAttackWeaponMult 1 */
    f32 block_max, block_weapon_base, block_weapon_scaling, block_weapon_mult; /* legacy fBlockMax 0.7; fBlockWeaponBase 0.3,
                                                fBlockWeaponScaling 0.2, legacy fBlockAmountWeaponMult 1 */
    f32 block_power_mult;                     /* fBlockPowerAttackMult 0.66 */
    f32 stamina_block_base, stamina_block_mult; /* fStaminaBlockBase 0, fStaminaBlockDmgMult 0.25 */
    f32 combat_distance;                      /* fCombatDistance 141 (melee reach = weapon reach * this) */
    u32 loaded;                               /* GMSTs applied from data */
    /* Skyrim LE verified block / resistance / stagger GMSTs */
    f32 armor_rating_base, armor_rating_max;  /* fArmorRatingBase 1.0, fArmorRatingMax 2.5 */
    f32 shield_base_factor, shield_scaling_factor; /* fShieldBaseFactor 0.45, fShieldScalingFactor 0.20 */
    f32 player_max_resistance;                /* fPlayerMaxResistance 85.0 (%) */
    f32 stamina_block_stagger_mult;           /* fStaminaBlockStaggerMult 5.0 */
    f32 dead_combat_health_regen;             /* unused Skyrim.esm fCombatHealthRegenRateMult sink */
    f32 power_attack_stamina_penalty;         /* fPowerAttackStaminaPenalty 1.0 */
    f32 bow_zoom_stamina_regen_delay;         /* fBowZoomStaminaRegenDelay 3.0 */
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
    f32 combat_health_regen_mult; /* AV CombatHealthRegenMult (default 0.7 => 0.49%/s in combat) */
    u8 combat_health_regen_set;   /* 1 when explicitly initialized (0 falls back to 0.7) */
    u8 av_pad[3];
} OskActorValues;

/* Player defaults: 100/100/100, rates 0.7/3/5 %/s, combat_health_regen_mult 0.7. */
void osk_av_init(OskActorValues *v, f32 health, f32 magicka, f32 stamina);
void osk_av_set_combat_health_regen(OskActorValues *v, f32 mult);
void osk_av_regen(OskActorValues *v, int in_combat, f32 dt, const OskCombatGmst *g);
/* Subtracts `amount` (clamped at 0) and starts the regen delay. Returns 1 when the value reached 0. */
int osk_av_damage(OskActorValues *v, int av, f32 amount, const OskCombatGmst *g);
static inline f32 osk_av_fraction(const OskActorValues *v, int av) {
    return v->base[av] > 0.f ? v->cur[av] / v->base[av] : 0.f;
}

/* ------------------------------------------------------------------ formulas */
f32 osk_combat_weapon_damage(f32 base_damage, f32 skill, int power, const OskCombatGmst *g);
/* Unarmed damage: racial base + Fists of Steel (heavy gauntlet base AR) + Fortify Unarmed. Decoupled from 1H skill. */
f32 osk_combat_unarmed_damage(f32 race_unarmed_base, f32 heavy_gauntlet_base_ar, int fists_of_steel, f32 fortify_unarmed);
/* Default Skyrim LE racial unarmed base damage (Khajiit 22, Argonian 10, others 4). */
f32 osk_combat_race_unarmed_base(u32 race_form_id);
/* Fraction of damage removed by armour (0..fMaxArmorRating/100). */
f32 osk_combat_armor_reduction(f32 armor_rating, u32 pieces, const OskCombatGmst *g);
f32 osk_combat_fall_damage(f32 height, int npc, const OskCombatGmst *g);
/* Full Skyrim LE fall damage: deep water (>= 0.7 submersion) -> 0, height_scale scales min height, Cushioned halves. */
f32 osk_combat_fall_damage_ex(f32 height, int npc, f32 height_scale, f32 water_submersion, int cushioned_heavy_armor,
                              const OskCombatGmst *g);
f32 osk_combat_sprint_drain(f32 equip_weight, const OskCombatGmst *g);       /* stamina per second */
f32 osk_combat_power_attack_cost(f32 weapon_weight, const OskCombatGmst *g); /* stamina per power attack */
/* Full Skyrim LE power attack stamina cost: fPowerAttackStaminaPenalty * (base + weight * mult) * stance * attack_mult. */
f32 osk_combat_power_attack_cost_ex(f32 weapon_weight, f32 attack_stamina_mult, int stance_perk, const OskCombatGmst *g);
/* Backward-compatible block fraction (uses Iron Shield AR 20 / Iron Sword dmg 7 defaults). */
f32 osk_combat_block_fraction(f32 block_skill, int shield, int power_hit, const OskCombatGmst *g);
/* Exact Skyrim LE block formula:
 *   skillFactor = fArmorRatingBase + (fArmorRatingMax - fArmorRatingBase) * (block_skill * 0.01)
 *   Shield: fShieldBaseFactor + fShieldScalingFactor * (skillFactor + shield_bonus) * shield_base_ar * 0.01
 *   Weapon: fBlockWeaponBase + fBlockWeaponScaling * skillFactor * weapon_base_dmg * 0.01
 * Multiplies by shield_wall_mult, then * fBlockPowerAttackMult on power_hit BEFORE clamping to fPlayerMaxResistance (85%). */
f32 osk_combat_block_fraction_ex(f32 block_skill, int shield, f32 base_ar_or_dmg, f32 shield_bonus, f32 shield_wall_mult,
                                 int power_hit, const OskCombatGmst *g);
/* Bash damage & stamina cost (shield / weapon / bow bash, Power Bash, Deadly Bash). */
f32 osk_combat_bash_damage(int shield, int bow, f32 shield_base_ar, int power_bash, int deadly_bash);
f32 osk_combat_bash_cost(int power_bash);

/* ------------------------------------------------------------------ per-piece armor scaling */
typedef struct OskArmorPiece {
    f32 base_ar;      /* ARMO base armor rating (+ tempering) */
    u8 is_heavy;      /* 1 = Heavy Armor, 0 = Light Armor */
    u8 is_shield;     /* 1 = Shield (adds AR, does not count toward 4-piece body armor set perks) */
    u8 is_gauntlet;   /* 1 = Hands slot (supplies base AR for Fists of Steel when heavy) */
    u8 set_tag;       /* non-zero armor material/set tag for Matching Set check */
} OskArmorPiece;

typedef struct OskArmorCalcIn {
    f32 heavy_skill, light_skill;
    f32 juggernaut_mult;  /* 1.0..2.0 (0 => 1.0) */
    f32 agile_def_mult;   /* 1.0..2.0 (0 => 1.0) */
    u8 well_fitted;       /* +25% heavy AR if 4+ heavy non-shield pieces */
    u8 custom_fit;        /* +25% light AR if 4+ light non-shield pieces */
    u8 match_heavy;       /* +25% heavy AR if 4+ heavy non-shield pieces share set_tag */
    u8 match_light;       /* +25% light AR if 4+ light non-shield pieces share set_tag */
    u8 tower_of_strength; /* 50% stagger resist if 4+ heavy pieces */
    u8 reflect_blows;     /* 10% melee damage reflect if 4+ heavy pieces */
    u8 deft_movement;     /* 10% melee dodge chance if 4+ light pieces */
    u8 pad;
} OskArmorCalcIn;

typedef struct OskArmorCalcOut {
    f32 total_ar;
    u32 total_pieces;
    u32 heavy_pieces, light_pieces; /* non-shield pieces */
    f32 heavy_gauntlet_base_ar;     /* highest heavy gauntlet base AR for Fists of Steel */
    f32 stagger_resist;             /* Tower of Strength */
    f32 reflect_chance;             /* Reflect Blows */
    f32 dodge_chance;               /* Deft Movement */
    u8 full_heavy, full_light;
    u8 matching_heavy, matching_light;
} OskArmorCalcOut;

void osk_combat_calc_armor(const OskArmorPiece *pieces, u32 count, const OskArmorCalcIn *in, OskArmorCalcOut *out);

/* ------------------------------------------------------------------ hit resolution */
typedef enum OskHitKind {
    OSK_HIT_MELEE = 0,  /* physical melee (weapon or unarmed) */
    OSK_HIT_ARROW = 1,  /* arrow/bolt: weapons CANNOT block arrows; shields block (0 dmg with Deflect Arrows) */
    OSK_HIT_FIRE = 2,   /* fire elemental (e.g. dragon breath): Magic/Fire resist + Ward + Elemental Protection */
    OSK_HIT_FROST = 3,  /* frost elemental */
    OSK_HIT_SHOCK = 4,  /* shock elemental */
    OSK_HIT_MAGIC = 5,  /* raw magic damage: Magic resist + Ward */
    OSK_HIT_BASH = 6,   /* shield / weapon / bow bash */
} OskHitKind;

typedef enum OskPowerAttackDir {
    OSK_PATK_NONE = 0,
    OSK_PATK_STANDING = 1,
    OSK_PATK_FORWARD = 2,
    OSK_PATK_SIDEWAYS = 3,
    OSK_PATK_BACKWARD = 4,
    OSK_PATK_SPRINT = 5,
} OskPowerAttackDir;

typedef struct OskHit {
    f32 weapon_damage;   /* WEAP DATA damage (unarmed: RACE unarmed damage + Fists of Steel + Fortify Unarmed) */
    f32 skill;           /* attacker weapon skill 0..100 */
    u8 power;            /* power attack */
    u8 npc_attacker;     /* reserved for NPC difficulty multipliers (Adept: 1.0 both ways) */
    u8 pad[2];
    /* Extended Skyrim LE hit attributes (zero-initialized = standard melee hit): */
    u8 kind;             /* OskHitKind */
    u8 power_dir;        /* OskPowerAttackDir */
    u8 unarmed;          /* 1 = unarmed (does NOT scale with One-Handed skill) */
    u8 disarm;           /* 1 = Disarming Bash proc */
    f32 stagger;         /* WEAP DNAM stagger value (0 => 0 for light, 1.0 for power) */
    f32 crit_damage;     /* WEAP CRDT critical bonus damage */
    f32 crit_chance;     /* 0..1 critical chance (Bladesman / Deep Wounds / Critical Shot / Critical Charge) */
    f32 crit_mult;       /* critical damage multiplier (0 => 1.0) */
    f32 armor_pen;       /* 0..0.75 armor ignore fraction (Bone Breaker / Skullcrusher) */
    f32 bleed_dps;       /* bleed damage per second (Hack and Slash / Limbsplitter) */
    f32 rng_roll;        /* optional deterministic (0,1] roll; 0 uses internal PRNG */
} OskHit;

typedef struct OskDefense {
    f32 armor_rating;    /* sum of worn ARMO armour ratings (shield included) */
    u32 armor_pieces;    /* worn armour pieces (fArmorBaseFactor per piece) */
    f32 block_skill;
    u8 blocking, shield; /* blocking: facing the attacker with block held */
    u8 deflect_arrows;   /* Deflect Arrows perk: arrows hitting raised shield deal 0 damage */
    u8 elem_protection;  /* Elemental Protection perk: raised shield cuts Fire/Frost/Shock damage by 50% */
    /* Extended Skyrim LE defense parameters (zero-initialized = safe defaults): */
    f32 shield_base_ar;  /* equipped shield base AR (0 => 20.0 fallback when shield != 0) */
    f32 weapon_base_dmg; /* equipped blocking weapon base dmg (0 => 7.0 fallback when !shield) */
    f32 shield_bonus;    /* bonus factor added to skillFactor for shield blocking */
    f32 shield_wall_mult;/* Shield Wall perk multiplier (0 => 1.0; ranks 1..5 = 1.20..1.40) */
    f32 magic_resist;    /* 0..85 (%) */
    f32 fire_resist;     /* 0..85 (%) */
    f32 frost_resist;    /* 0..85 (%) */
    f32 shock_resist;    /* 0..85 (%) */
    f32 ward_power;      /* active ward strength absorbing elemental/magic damage */
    f32 stagger_resist;  /* 0..1 (Tower of Strength = 0.5) */
    f32 reflect_chance;  /* 0..1 (Reflect Blows = 0.1) */
    f32 dodge_chance;    /* 0..1 (Deft Movement = 0.1) */
} OskDefense;

typedef struct OskHitResult {
    f32 raw;             /* weapon/hit damage before defence (includes crit bonus) */
    f32 damage;          /* health removed */
    f32 blocked;         /* damage stopped by block / ward / elemental protection */
    f32 stamina;         /* stamina spent blocking */
    u8 killed, stagger, block_hit, guard_break; /* guard_break: blocking emptied stamina -> stagger */
    u8 critical;         /* 1 = critical hit triggered */
    u8 reflected;        /* 1 = Reflect Blows triggered */
    u8 dodged;           /* 1 = Deft Movement dodged hit */
    u8 disarmed;         /* 1 = Disarming Bash disarmed target */
    f32 stagger_mag;     /* stagger duration/magnitude in seconds */
    f32 reflect_damage;  /* damage reflected back to attacker */
} OskHitResult;

/* Applies the hit to `target`: block, then armour (or elemental/magic resist + ward + Elemental Protection). */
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
/* 3D pitch-aware swing arc (1st-person / aimed melee): respects vertical aim `pitch` (radians, > 0 looks up) and
 * 3D distance to capsule axis. Sets hit[i]; returns the number of newly hit capsules. */
u32 osk_combat_arc_hits_3d(const f32 origin[3], f32 heading, f32 pitch, f32 reach, f32 yaw_half_angle,
                           f32 pitch_half_angle, const OskCombatCapsule *caps, u32 n, u8 *hit);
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
    f32 stagger_t;           /* seconds of stagger lockout left */
    f32 last_hit_t;          /* seconds since last hit taken (combat timeout) */
    u32 hits_taken;
    u32 foe, watch;          /* someone else this one fights; a dragon overhead it has its weapon out for (refs, 0 none) */
    u8 ranged, sees, target, pad; /* a bow; what it shoots at is in view; whom it goes for now: 0 nobody 1 the player 2 foe 3 watch */
    f32 hello_at, chat_at, shout_at; /* when it may next greet, chat or taunt, shout (the app's clock) */
    f32 fight_at;            /* when it last fought */
    u8 fought, pad2[3];
    u32 seen;                /* osk_combatants_update tick of the last osk_combatant_add / _touch (eviction order) */
    f32 bleed_dps;           /* active bleed damage/s (Hack and Slash / Limbsplitter) */
    f32 bleed_t;             /* seconds of bleed remaining */
    f32 paralyze_t;          /* seconds of paralysis remaining */
} OskCombatant;

static inline int osk_combatant_staggered(const OskCombatant *c) { return c && (c->stagger_t > 0.f || c->paralyze_t > 0.f); }
static inline int osk_combatant_paralyzed(const OskCombatant *c) { return c && c->paralyze_t > 0.f; }
/* Applies stagger duration from an OskHitResult onto combatant c (respects existing longer stagger). */
void osk_combatant_apply_hit_stagger(OskCombatant *c, const OskHitResult *r);
/* Applies/refreshes a bleed DoT on combatant c (Hack and Slash / Limbsplitter). */
void osk_combatant_apply_bleed(OskCombatant *c, f32 dps, f32 duration);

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
