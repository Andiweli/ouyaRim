/* engine/magic (Agent M1): data-driven spells and shouts for the player. Pure C11 over engine/combat, no allocation,
 * no dependency on actor/gfx/audio: the app connects targets, world raycasts and sounds through OskMagicHooks, and
 * draws the visuals that engine/magic/magic_fx.h builds from this state.
 *
 * Model (docs/magic/README.md has sources and measurements):
 *  - OskMagicSpell / OskMagicShout are resolved from records.osk (SPEL, MGEF, PROJ, LIGH, SHOU, WOOP) by magic_data.c.
 *  - A spell sits in one hand (left or right; shouts in the voice slot). Holding the hand's button casts it:
 *      fire and forget: charge for SPIT charge time, release when charged -> cast (cost paid on release);
 *      concentration:   casts while held, cost drained per second, stops when magicka runs out.
 *  - Delivery: self (caster), aimed (by the MGEF's projectile: missile = travelling projectile, flame = short stream,
 *    beam = hitscan, cone = expanding wave), contact (treated as a short stream).
 *  - Effects (MGEF archetypes): value modifiers on health/magicka/stamina (detrimental = damage, reduced by the
 *    target's resistance; restore otherwise), dual value modifiers (second AV * weight), taper (lingering damage =
 *    magnitude * taper weight over taper duration: Skyrim's "burn"), Light (point light on the caster for the
 *    duration), Stagger (hit event with magnitude + push for the app). Others are skipped and counted. Effects whose
 *    MGEF carries conditions, or that the spell conditions (SPEL cond_mask), are skipped: in vanilla these are the
 *    perk-gated extras (Impact, Intense Flames, Disintegrate, Respite) and the slice has no perks.
 *  - Cost: SPIT base cost (CK-computed; the auto-calc formula osk_magic_effect_cost reproduces 216/300 stored costs) *
 *    (1 - (skill * fMagicCasterPCSkillCostBase) ^ fMagicPCSkillCostScale), GMSTs 0.0025 / 0.65 from Skyrim.esm.
 *  - Resistance: damage * (1 - min(resist, max)/100) * (1 - min(magic resist, max)/100), max = fPlayerMaxResistance
 *    [ENGINE 85, not in Skyrim.esm].
 *  - Shouts: voice slot, word level by hold time, SHOU recovery seconds per level as cooldown.
 * Budgets: fixed pools (OSK_MAGIC_MAX_*); one update is O(hands * targets + projectiles * targets + active effects). */
#ifndef OSK_MAGIC_H
#define OSK_MAGIC_H

#include "combat/combat.h"
#include <osk/records_magic.h>

#ifdef __cplusplus
extern "C" {
#endif

#define OSK_MAGIC_MAX_EFFECTS 4
#define OSK_MAGIC_MAX_ACTIVE 48
#define OSK_MAGIC_MAX_PROJ 16
#define OSK_MAGIC_MAX_TARGETS 64
#define OSK_MAGIC_WAVE_HITS 16

enum { OSK_MAGIC_HAND_LEFT = 0, OSK_MAGIC_HAND_RIGHT = 1, OSK_MAGIC_HANDS = 2 };
/* visual families (magic_fx palettes) */
enum { OSK_MAGIC_FX_NONE = 0, OSK_MAGIC_FX_FIRE, OSK_MAGIC_FX_FROST, OSK_MAGIC_FX_SHOCK, OSK_MAGIC_FX_HEAL,
       OSK_MAGIC_FX_LIGHT, OSK_MAGIC_FX_FORCE, OSK_MAGIC_FX_WARD, OSK_MAGIC_FX_ALTERATION, OSK_MAGIC_FX_CONJURE,
       OSK_MAGIC_FX_ILLUSION, OSK_MAGIC_FX_GENERIC, OSK_MAGIC_FX_COUNT };
/* resistances (Skyrim actor values 41 fire, 42 shock, 43 frost, 44 magic: the MGEF resist_av of the starter set) */
enum { OSK_MAGIC_RES_FIRE = 0, OSK_MAGIC_RES_SHOCK = 1, OSK_MAGIC_RES_FROST = 2, OSK_MAGIC_RES_MAGIC = 3, OSK_MAGIC_RES_COUNT = 4 };
#define OSK_AVI_HEALTH 24
#define OSK_AVI_MAGICKA 25
#define OSK_AVI_STAMINA 26
#define OSK_AVI_RESIST_FIRE 41
#define OSK_AVI_RESIST_MAGIC 44
#define OSK_AVI_ALTERATION 18
#define OSK_AVI_RESTORATION 22

typedef struct OskMagicGmst {
    f32 skill_cost_base;     /* fMagicCasterPCSkillCostBase 0.0025 */
    f32 skill_cost_scale;    /* fMagicPCSkillCostScale 0.65 */
    f32 max_resist;          /* fPlayerMaxResistance [ENGINE 85] */
    f32 knockback_time;      /* fKnockbackTime 0.3 */
    f32 light_forward, light_side, light_height; /* fMagicLightForwardOffset 13, SideOffset -28, HeightOffset -60 */
    f32 magicka_regen_delay; /* fDamagedMagickaRegenDelay 0.5 (regen pause while casting) */
    f32 dual_cost_mult;      /* fMagicDualCastingCostMult 2.8 */
    f32 dual_effect_mult;    /* fMagicDualCastingEffectivenessMult 2.2 */
    f32 dual_time_mult;      /* fMagicDualCastingTimeMult 2.2 */
    f32 ward_angle;          /* fWardAngleForExplosions 120 deg (60 deg half-angle) */
    f32 npc_cost_mult;       /* fMagicCasterSkillCostMult 0.5 */
    f32 npc_cost_base;       /* fMagicCasterSkillCostBase 0.005 */
    f32 npc_cost_scale;      /* fMagicSkillCostScale 0.5 */
    u32 loaded;
} OskMagicGmst;
void osk_magic_gmst_defaults(OskMagicGmst *g);
int osk_magic_gmst_set(OskMagicGmst *g, const char *name, f32 value); /* 1 if used */
u32 osk_magic_gmst_count(void);
const char *osk_magic_gmst_name(u32 i);

typedef struct OskMagicLightDef {
    u32 form;
    f32 radius;
    f32 rgb[3];              /* linear 0..1 * fade */
} OskMagicLightDef;

typedef struct OskMagicProjDef {
    u32 form;
    u16 flags, type;         /* OSK_PROJ_* */
    f32 speed, range, gravity, radius, cone_spread, impact_force;
    u32 sound;               /* in-flight SNDR */
    OskMagicLightDef light;
} OskMagicProjDef;

typedef struct OskMagicEffect {
    u32 mgef, flags;         /* OSK_MGEF_F_* */
    u8 archetype, cast_type, delivery, skipped; /* skipped: conditioned (perk-gated) */
    s16 av, second_av, resist_av, skill;
    f32 magnitude, duration;
    u32 area;
    f32 base_cost, second_av_weight, taper_weight, taper_duration;
    u32 assoc, projectile, casting_light;
    u32 sounds[OSK_MGEF_SND_COUNT];
} OskMagicEffect;

typedef struct OskMagicSpell {
    u32 form_id;
    char name[32];
    u8 type, cast_type, delivery, fx;
    u32 equip;               /* ETYP form (OSK_EQUP_*) */
    u32 flags;
    f32 charge_time;
    f32 base_cost;           /* SPIT cost (concentration: per second); formula when SPIT is 0 */
    s16 skill;               /* governing skill actor value of the first applied effect (-1 none) */
    u16 effect_count;
    u32 min_skill;           /* MGEF minimum skill tier (0 Novice, 25 Apprentice, 50 Adept, 75 Expert, 100 Master) */
    OskMagicEffect effects[OSK_MAGIC_MAX_EFFECTS];
    OskMagicProjDef proj;    /* first applied effect's projectile (form 0: none) */
    OskMagicLightDef hand_light;   /* casting light of the first applied effect */
    OskMagicLightDef effect_light; /* Light archetype: the LIGH placed on the caster */
    u32 sounds[OSK_MGEF_SND_COUNT];
    /* issue #4: the game's own art for the first applied effect, osk_path_key of the models (0 none): casting art in the
     * hand, hit art (self/ward/aura), the projectile's model, the impact set's model, the explosion's model. `art` (set
     * by the app when it can draw them) turns magic_fx's stand-in glow off for this spell. */
    u64 art_hand, art_hit, art_proj, art_impact, art_expl;
    f32 dual_scale;          /* MGEF dual_cast_scale (default 1.0) */
    u8 art;                  /* OSK_MAGIC_ART_* */
    u8 is_ward;              /* 1 = Accumulate Magnitude ward spell */
} OskMagicSpell;
enum { OSK_MAGIC_ART_ON = 0x1, OSK_MAGIC_ART_CHECKED = 0x80 };

typedef struct OskMagicShout {
    u32 form_id;
    char name[32];
    char words[3][16];
    f32 recovery[3];
    OskMagicSpell spells[3];
    u32 word_count;          /* levels with a spell */
} OskMagicShout;

/* ---- formulas ---- */
/* MGEF base cost * max(mag,1)^1.1 * max(dur/10,1)^1.1 (concentration: per second, duration ignored) */
f32 osk_magic_effect_cost(f32 base_cost, f32 magnitude, f32 duration, int concentration);
/* Effective PC cost at a skill level (0..100): base * (1 - (skill * cost_base) ^ cost_scale), never negative. */
f32 osk_magic_skill_cost(f32 base_cost, f32 skill, const OskMagicGmst *g);
/* Effective NPC cost at a skill level: base * 0.5 * (1 - pow(skill * 0.005, 0.5)), never negative. */
f32 osk_magic_npc_skill_cost(f32 base_cost, f32 skill, const OskMagicGmst *g);
f32 osk_magic_resist_mult(const f32 resist[OSK_MAGIC_RES_COUNT], s32 resist_av, const OskMagicGmst *g);
int osk_magic_resist_index(s32 actor_value); /* AV 41..44 -> OSK_MAGIC_RES_*, else -1 */

/* ---- hooks ---- */
enum {
    OSK_MTGT_UNDEAD = 1u << 0,
    OSK_MTGT_SUMMONED = 1u << 1,
    OSK_MTGT_UNARMORED = 1u << 2, /* 0 worn armor pieces -> Mage Armor perk applies */
    OSK_MTGT_TYPED = 1u << 3      /* caller populated UNDEAD/SUMMONED bits accurately */
};

typedef struct OskMagicTargetInfo {
    OskActorValues *av;      /* live values (modified in place) */
    f32 resist[OSK_MAGIC_RES_COUNT]; /* percent */
    u8 dead, essential, type_flags, pad_t;
    f32 absorb_chance;       /* Spell Absorption % (0..100; AV AbsorbChance) */
    f32 level;               /* actor level for Illusion/Turn Undead/Banish caps (0 = level 1) */
} OskMagicTargetInfo;

typedef struct OskMagicHitEvent {
    u32 spell, mgef;
    u8 archetype, killed, hostile, first; /* first: first contact of this cast / projectile with the target */
    u8 absorbed, resisted, ward_broke, pad_h;
    f32 damage;              /* health removed this event (after resistance) */
    f32 restored;            /* health/magicka/stamina added (restore/absorb effects) */
    f32 magnitude;           /* stagger: MGEF magnitude */
    f32 push[3];             /* stagger: knockback velocity (units/s, horizontal) for knockback_time */
    f32 pos[3];              /* impact point */
} OskMagicHitEvent;

typedef enum OskMagicSpecialKind {
    OSK_MSPEC_NONE = 0,
    OSK_MSPEC_SUMMON,
    OSK_MSPEC_REANIMATE,
    OSK_MSPEC_BOUND_WEAPON,
    OSK_MSPEC_PARALYZE,
    OSK_MSPEC_INVISIBILITY,
    OSK_MSPEC_ETHEREALIZE,
    OSK_MSPEC_SOUL_TRAP,
    OSK_MSPEC_ILLUSION,      /* archetype = CALM / DEMORALIZE / FRENZY / RALLY */
    OSK_MSPEC_TURN_UNDEAD,
    OSK_MSPEC_BANISH,
    OSK_MSPEC_DETECT_LIFE,
    OSK_MSPEC_SLOW_TIME,
    OSK_MSPEC_DISPEL,
    OSK_MSPEC_CURE,          /* archetype = CURE_DISEASE / CURE_POISON / CURE_PARALYSIS */
    OSK_MSPEC_HAZARD,        /* TargetLocation / Rune / SpawnHazard */
    OSK_MSPEC_CLOAK_TICK,
    OSK_MSPEC_SCRIPT
} OskMagicSpecialKind;

typedef struct OskMagicSpecialEvent {
    OskMagicSpecialKind kind;
    u32 spell, mgef, assoc;  /* assoc: NPC_ (summon), WEAP (bound), HAZD/SPEL (hazard/cloak) */
    u8 archetype, active, dual, pad; /* active: 1 = effect started, 0 = effect ended */
    f32 magnitude, duration, area;
    f32 pos[3];
} OskMagicSpecialEvent;

typedef struct OskMagicHooks {
    void *user;
    /* id 0 = the caster (player), else an actor ref. Returns 0 when the target is unknown. */
    int (*target)(void *user, u32 id, OskMagicTargetInfo *out);
    /* after effects were applied to `id` (hostility, stagger, death, push, log are the app's job) */
    void (*hit)(void *user, u32 id, const OskMagicHitEvent *e);
    /* static world: 1 when the segment from + dir * [0, len] hits; *t = distance */
    int (*raycast)(void *user, const f32 from[3], const f32 dir[3], f32 len, f32 *t);
    /* SNDR playback: returns a voice handle (0 none). loop: keep until stop. */
    u32 (*sound)(void *user, u32 sndr, const f32 pos[3], int loop);
    void (*sound_stop)(void *user, u32 voice);
    /* T-SKILLS (optional, appended): the player used a spell of skill `skill_av` (actor value 18..22) worth `base_xp`. */
    void (*skill_use)(void *user, s16 skill_av, f32 base_xp);
    /* T-QUEST5 (optional, appended): Papyrus OnSpellCast */
    void (*cast)(void *user, u32 spell);
    /* T-QUEST5 (optional, appended): Papyrus OnMagicEffectApply */
    void (*effect)(void *user, u32 id, u32 spell, u32 mgef);
    /* Optional perk predicate (Skyrim PERK FormID -> 1 if caster owns it). */
    int (*has_perk)(void *user, u32 perk);
    /* Optional non-vital / Recover AV modifier callback: +delta on apply, -delta on expiry/dispel. */
    void (*av_mod)(void *user, u32 id, s32 skyrim_av, f32 delta);
    /* Optional world/actor side-effect callback (Summon, Reanimate, Bound, Illusion, Paralyze, Invis, Hazard, etc.). */
    void (*special)(void *user, u32 id, const OskMagicSpecialEvent *e);
} OskMagicHooks;

/* ---- runtime state ---- */
enum { OSK_MAGIC_ST_IDLE = 0, OSK_MAGIC_ST_CHARGING, OSK_MAGIC_ST_READY, OSK_MAGIC_ST_CASTING, OSK_MAGIC_ST_RELEASE };

typedef struct OskMagicCaster {
    const OskMagicSpell *spell;
    u8 state, held, fizzled, want_cast; /* want_cast: latched press while hands raise or recover */
    u8 dual, beam_flash_dual, pad_c[2]; /* dual: hand is part of an active synchronized dual cast */
    f32 t;                   /* time in state */
    f32 cast_t;              /* concentration: seconds cast this hold */
    u32 loop_voice;
    u32 last_target;         /* stream/beam: target of the previous frame (first-contact detection) */
    f32 stream_len;          /* stream/beam visible length this frame */
    f32 origin[3], dir[3];   /* this frame's cast origin / aim */
    f32 beam_flash_t;        /* FF beam (Lightning Bolt) post-release visual bolt timer */
    f32 beam_flash_len;
    f32 beam_flash_origin[3], beam_flash_dir[3];
    u32 casts;
} OskMagicCaster;

enum {
    OSK_MAGIC_ACT_VALUE = 0,
    OSK_MAGIC_ACT_TAPER = 1,
    OSK_MAGIC_ACT_LIGHT = 2,
    OSK_MAGIC_ACT_RECOVER = 3, /* temporary AV modifier (Flesh, Fortify, Drain, Weakness) undone on expiry */
    OSK_MAGIC_ACT_STATUS = 4,  /* Paralyze, Invisibility, Etherealize, SoulTrap, Illusion, DetectLife, SlowTime, Summon */
    OSK_MAGIC_ACT_CLOAK = 5    /* Cloak aura ticking nearby targets */
};

typedef struct OskMagicActive {
    u32 target;              /* 0 = player */
    u32 spell, mgef, assoc;
    u8 kind, av, second_av, hostile; /* av: OSK_AV_* index (255 none) */
    u8 archetype, pad_a[3];
    s16 skyrim_av, resist_av; /* full Skyrim AV index for RECOVER / CLOAK */
    f32 rate;                /* VALUE: per second (signed); TAPER: amount left; RECOVER: applied delta; STATUS: mag/range */
    f32 second_w;
    f32 remaining;           /* seconds */
    f32 area;                /* CLOAK radius */
    OskMagicLightDef light;  /* LIGHT */
} OskMagicActive;

typedef struct OskMagicProjectile {
    const OskMagicSpell *spell;
    u8 live, kind, fx, struck; /* kind: 0 missile, 1 cone wave; struck: ended on an actor or the world (pos = there) */
    u8 dual, pad_p[3];       /* dual: fired from a synchronized dual cast (2.2x effect, scaled art) */
    f32 pos[3], vel[3], dir[3], origin[3];
    f32 travelled, range, age;
    u32 hit_ids[OSK_MAGIC_WAVE_HITS];
    u32 hit_n;
} OskMagicProjectile;

typedef struct OskMagicStats {
    u32 casts, fizzles, projectiles_fired, projectile_hits, wave_hits, effects_applied, effects_skipped;
    u32 unsupported;         /* effects of an archetype this runtime does not implement */
    u32 active, live_projectiles;
    u32 absorbed, ward_blocks, ward_breaks;
    f32 damage_dealt, healed;
    u32 update_us;
} OskMagicStats;

typedef struct OskMagicFrameIn {
    f32 dt;
    u8 held[OSK_MAGIC_HANDS]; /* cast buttons held */
    u8 shout_held;           /* shout input held (level grows with hold time) */
    u8 ready;                /* hands raised (weapon / magic drawn); casting while not ready only charges */
    f32 hand[OSK_MAGIC_HANDS][3]; /* cast origins (world) */
    f32 aim_origin[3], aim_dir[3]; /* camera aim (dir normalised) */
    f32 caster_pos[3];       /* feet */
    f32 caster_heading;      /* radians, 0 = +Y, clockwise */
    f32 caster_height;       /* eye height above the feet (Candlelight orb placement) */
    f32 skill[5];            /* alteration, conjuration, destruction, illusion, restoration (AV 18..22) */
    OskActorValues *caster_av;
    f32 shout_cooldown_mult; /* <= 0 counts as 1.0 (e.g. 0.80 with Blessing of Talos) */
    f32 restoration_mag_pct; /* additive % magnitude for Restoration (e.g. +10 Blessing of Mara) */
    f32 illusion_mag_pct;    /* additive % magnitude for Illusion (e.g. +25 Vampire Champion of the Night) */
    u8 in_combat;            /* 1 = player is in combat (allows Alteration/Conjuration XP on self/summon casts) */
    u8 pad_in[3];
} OskMagicFrameIn;

/* A held shout has its second word after this long held, its third after OSK_MAGIC_SHOUT_WORD3_S (the player's "Fus..."
 * is said as the hold passes the second word, issue #4). */
#define OSK_MAGIC_SHOUT_WORD2_S 0.45f
#define OSK_MAGIC_SHOUT_WORD3_S 0.9f

typedef struct OskMagic {
    OskMagicGmst gmst;
    OskMagicHooks hooks;
    OskMagicCaster hand[OSK_MAGIC_HANDS];
    const OskMagicShout *shout;
    u32 words_known;         /* 0..3 (T-QUEST5: 0 = no word unlocked yet) */
    f32 shout_cooldown;      /* seconds left */
    f32 shout_hold;          /* seconds the shout input has been held */
    u8 shout_level_last, ready, dual_cast, pad;
    f32 dual_origin[3], dual_dir[3]; /* converged palm midpoint & aim while dual_cast is active */
    f32 dual_sync_t;                 /* elapsed since one hand started casting same-spell (0.25 s sync window) */
    s8 dual_sync_hand;               /* -1 none, 0 left, 1 right */
    u32 shouts;
    OskMagicActive active[OSK_MAGIC_MAX_ACTIVE];
    OskMagicProjectile proj[OSK_MAGIC_MAX_PROJ];
    /* targets for this frame (actor capsules) */
    OskCombatCapsule caps[OSK_MAGIC_MAX_TARGETS];
    u32 cap_ids[OSK_MAGIC_MAX_TARGETS], cap_n;
    f32 light_pos[3];        /* Candlelight orb position (valid while a LIGHT effect is active on the player) */
    /* Functional Ward state (Accumulate Magnitude) */
    f32 ward_power;          /* current accumulated ward pool (absorbs incoming spell dmg + grants ward armor) */
    f32 ward_max;            /* max pool of active ward */
    u8 ward_active, ward_broken, in_combat, pad_w;
    f32 caster_heading;      /* last frame's player heading (radians) for ward facing cone */
    f32 caster_pos[3];       /* last frame's player feet position */
    f32 school_cost_pct[5];  /* Fortify <School> enchantment cost reduction % (Alteration..Restoration) */
    f32 restoration_mag_pct; /* Blessing of Mara etc. */
    f32 illusion_mag_pct;    /* Vampire Champion of the Night etc. */
    u32 rng;                 /* deterministic PRNG for Spell Absorption rolls */
    OskMagicStats st;
    u8 flash[OSK_MAGIC_FX_COUNT]; /* impacts this frame per fx family (magic_fx bursts) */
    f32 flash_pos[OSK_MAGIC_FX_COUNT][3];
} OskMagic;

void osk_magic_init(OskMagic *m, const OskMagicHooks *hooks, const OskMagicGmst *g);
/* Effective spell cost including skill reduction AND matching Novice..Master cost-halving perk (0.5x). */
f32 osk_magic_spell_cost(const OskMagic *m, const OskMagicSpell *s, f32 skill);
/* 1 when both hands hold the same dual-castable spell AND the caster owns that school's Dual Casting perk. */
int osk_magic_can_dual_cast(const OskMagic *m);
/* hand: OSK_MAGIC_HAND_*; spell NULL unequips. Returns 0 when the spell cannot go in that hand (ETYP). */
int osk_magic_equip(OskMagic *m, int hand, const OskMagicSpell *spell);
void osk_magic_set_shout(OskMagic *m, const OskMagicShout *shout, u32 words_known);
void osk_magic_set_targets(OskMagic *m, const OskCombatCapsule *caps, const u32 *ids, u32 n);
void osk_magic_update(OskMagic *m, const OskMagicFrameIn *in);
/* Stops loops and casting (menus, death, unequip). */
void osk_magic_cancel(OskMagic *m);
/* Applies a spell to target `id` directly (tests, scripts): scale = 1 for fire and forget, dt for a concentration
 * frame. Returns the number of effects applied. */
u32 osk_magic_apply_spell(OskMagic *m, const OskMagicSpell *s, u32 id, f32 scale, const f32 pos[3], const f32 dir[3],
                          int first);
/* Point lights from magic (Candlelight, projectiles, hands while casting), most important first: x y z radius r g b 0.
 * Returns the count (<= cap). */
u32 osk_magic_lights(const OskMagic *m, f32 (*out)[8], u32 cap);
/* Seconds of a Light effect left on the player (0 none). */
f32 osk_magic_light_remaining(const OskMagic *m, u32 *spell);
/* Restores a Light effect (save/load). */
void osk_magic_restore_light(OskMagic *m, const OskMagicSpell *s, f32 remaining);
/* Ward absorption: absorbs incoming hostile spell damage into active ward pool. Returns residual damage (>0 if ward
 * broke or inactive), sets *ward_broke if ward shattered, and *magicka_restored if Ward Absorb perk triggered. */
f32 osk_magic_ward_absorb(OskMagic *m, f32 incoming_damage, int *ward_broke, f32 *magicka_restored);
/* Same as osk_magic_ward_absorb, enforcing fWardAngleForExplosions facing cone against travel_dir (NULL skips angle test). */
f32 osk_magic_ward_absorb_dir(OskMagic *m, f32 incoming_damage, const f32 travel_dir[3], int *ward_broke, f32 *magicka_restored);
/* Sets Fortify <School> enchantment cost reduction percentages (Alteration..Restoration) without mutating spell base_cost. */
void osk_magic_set_school_cost(OskMagic *m, const f32 pct[5]);
/* Applies a spell's effects with explicit caster_id (0 = player, non-zero = NPC/enemy so player perks do not leak). */
u32 osk_magic_apply_spell_from(OskMagic *m, const OskMagicSpell *s, u32 caster_id, u32 target_id, f32 scale,
                               const f32 pos[3], const f32 dir[3], int first);
/* Sum of active OSK_MAGIC_ACT_RECOVER modifiers for `target` and `skyrim_av` (e.g., DamageResist from Oakflesh). */
f32 osk_magic_av_bonus(const OskMagic *m, u32 target, s32 skyrim_av);
/* 1 when `target` has an active status effect of `archetype` (Paralyze, Invisibility, Etherealize, SoulTrap, etc.). */
int osk_magic_has_status(const OskMagic *m, u32 target, u8 archetype);
/* Active Slow Time scale (1.0 normally, < 1.0 while Slow Time is active). */
f32 osk_magic_time_scale(const OskMagic *m);
/* Breaks active Invisibility on `target` (attack / activate / cast). */
void osk_magic_break_invisibility(OskMagic *m, u32 target);
/* Dispels active magic effects on `target` (reversing RECOVER AV mods and emitting end events). Returns count dispelled. */
u32 osk_magic_dispel(OskMagic *m, u32 target, f32 max_mag);
static inline int osk_magic_hand_busy(const OskMagic *m, int hand) {
    return m->hand[hand].state != OSK_MAGIC_ST_IDLE;
}
static inline f32 osk_magic_shout_progress(const OskMagic *m) {
    return m->shout && m->shout_cooldown > 0.f && m->shout_level_last
               ? m->shout_cooldown / m->shout->recovery[m->shout_level_last - 1] : 0.f;
}

/* ---- save blob (chunk 'MAGC', docs/save/SAVE_FORMAT.md) ---- */
#define OSK_MAGIC_SAVE_KNOWN_V1 16
#define OSK_MAGIC_SAVE_KNOWN 128
#define OSK_MAGIC_SAVE_ACTIVE 24
#define OSK_MAGIC_SAVE_VERSION_V1 1
#define OSK_MAGIC_SAVE_VERSION 2

typedef struct OskMagicSavedEffect {
    u32 target, spell, mgef, assoc;
    u8 kind, av, second_av, hostile;
    u8 archetype, pad[3];
    s16 skyrim_av, resist_av;
    f32 rate, second_w, remaining, area;
} OskMagicSavedEffect; /* 44 B */

typedef struct OskMagicSave {
    u32 version;             /* OSK_MAGIC_SAVE_VERSION (v1 loaded compatibly) */
    u32 equipped[OSK_MAGIC_HANDS]; /* SPEL forms (0 empty) */
    u32 shout;               /* SHOU form */
    u32 words_known;
    f32 shout_cooldown;
    u32 shout_level_last;
    u32 light_spell;         /* SPEL of an active Light effect on the player */
    f32 light_remaining;
    u32 known_count;
    u32 known[OSK_MAGIC_SAVE_KNOWN]; /* SPEL forms known */
    u32 active_count;
    OskMagicSavedEffect active[OSK_MAGIC_SAVE_ACTIVE]; /* active timed effects (non-Light) */
} OskMagicSave;
/* Snapshot of the runtime part (hands, shout, cooldown, Light, active effects) + the caller's known-spell list. */
void osk_magic_save_fill(const OskMagic *m, const u32 *known, u32 known_n, OskMagicSave *out);
/* Validates a chunk payload (accepts both v1 16-known saves and v2 128-known + active effects). Returns 1 and fills `out`. */
int osk_magic_save_parse(const void *data, u32 size, OskMagicSave *out);
/* Restores cooldown / last level (clamped to the shout's recovery), active effects, and the Light effect. */
void osk_magic_save_apply(OskMagic *m, const OskMagicSave *s, const OskMagicSpell *light_spell);

#ifdef __cplusplus
}
#endif

#endif
