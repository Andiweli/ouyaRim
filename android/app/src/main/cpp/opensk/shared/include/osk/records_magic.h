/* Magic record tables in records.osk (Agent M1, records contract v1.5, 2026-12-08; additive: new tables only).
 * Same OSKR table layout as records.h (key = load-order form id, sorted key column, rows, u32 lists):
 *   'SPEL' spells, powers, abilities, shout spells        OskRecSpel
 *   'MGEF' magic effects                                    OskRecMgef
 *   'ENCH' enchantments                                     OskRecEnch
 *   'SHOU' shouts                                           OskRecShou
 *   'WOOP' words of power                                   OskRecWoop
 *   'PROJ' projectiles                                      OskRecProj
 *   'LIGH' lights (radius / colour for casting and Light effects, projectile lights)   OskRecLigh
 *   'ARTO' art objects (casting / hit / enchant art models) OskRecArto
 *   'EXPL' explosions                                       OskRecExpl
 *   'IPDS' impact data sets: the impact model a spell or explosion leaves (optional table, 2026-12-17)  OskRecIpds
 * Strings are 'STRP' offsets. Effect lists use the ALCH/INGR entry layout (4 u32: MGEF form id, f32 magnitude bits,
 * u32 area, u32 duration seconds; EFID + EFIT, conditions not stored).
 * Field offsets name the source subrecord (UESP "Skyrim Mod:Mod File Format/<TYPE>", checked against Skyrim.esm by
 * the M1 converter report: spell costs recomputed from these fields match the stored SPIT costs, docs/magic/README.md). */
#ifndef OSK_RECORDS_MAGIC_H
#define OSK_RECORDS_MAGIC_H

#include <osk/records.h>
#include <osk/le_begin.h>

/* MGEF DATA flags */
enum {
    OSK_MGEF_F_HOSTILE = 0x1,
    OSK_MGEF_F_RECOVER = 0x2,          /* the change is undone when the effect ends (fortify / light) */
    OSK_MGEF_F_DETRIMENTAL = 0x4,      /* value modifiers subtract */
    OSK_MGEF_F_NO_HIT_EVENT = 0x10,
    OSK_MGEF_F_ONE_OF_KIND = 0x100,    /* other spells' effects with a keyword of it end when it comes (one cloak, one shrine's blessing) */
    OSK_MGEF_F_NO_DURATION = 0x200,
    OSK_MGEF_F_NO_MAGNITUDE = 0x400,
    OSK_MGEF_F_NO_AREA = 0x800,
    OSK_MGEF_F_FX_PERSIST = 0x1000,
    OSK_MGEF_F_GORY = 0x4000,
    OSK_MGEF_F_HIDE_IN_UI = 0x8000,
    OSK_MGEF_F_NO_RECAST = 0x20000,
    OSK_MGEF_F_POWER_MAGNITUDE = 0x200000,
    OSK_MGEF_F_POWER_DURATION = 0x400000,
    OSK_MGEF_F_PAINLESS = 0x4000000,
    OSK_MGEF_F_NO_HIT_EFFECT = 0x8000000,
    OSK_MGEF_F_NO_DEATH_DISPEL = 0x10000000
};

/* MGEF archetypes (DATA @64), Skyrim numbering */
enum {
    OSK_MGEF_ARCH_VALUE_MOD = 0, OSK_MGEF_ARCH_SCRIPT = 1, OSK_MGEF_ARCH_DISPEL = 2, OSK_MGEF_ARCH_CURE_DISEASE = 3,
    OSK_MGEF_ARCH_ABSORB = 4, OSK_MGEF_ARCH_DUAL_VALUE_MOD = 5, OSK_MGEF_ARCH_CALM = 6, OSK_MGEF_ARCH_DEMORALIZE = 7,
    OSK_MGEF_ARCH_FRENZY = 8, OSK_MGEF_ARCH_DISARM = 9, OSK_MGEF_ARCH_COMMAND_SUMMONED = 10, OSK_MGEF_ARCH_INVISIBILITY = 11,
    OSK_MGEF_ARCH_LIGHT = 12, OSK_MGEF_ARCH_LOCK = 15, OSK_MGEF_ARCH_OPEN = 16, OSK_MGEF_ARCH_BOUND_WEAPON = 17,
    OSK_MGEF_ARCH_SUMMON = 18, OSK_MGEF_ARCH_DETECT_LIFE = 19, OSK_MGEF_ARCH_TELEKINESIS = 20, OSK_MGEF_ARCH_PARALYSIS = 21,
    OSK_MGEF_ARCH_REANIMATE = 22, OSK_MGEF_ARCH_SOUL_TRAP = 23, OSK_MGEF_ARCH_TURN_UNDEAD = 24, OSK_MGEF_ARCH_GUIDE = 25,
    OSK_MGEF_ARCH_CURE_PARALYSIS = 27, OSK_MGEF_ARCH_CURE_ADDICTION = 28, OSK_MGEF_ARCH_CURE_POISON = 29,
    OSK_MGEF_ARCH_CONCUSSION = 30, OSK_MGEF_ARCH_VALUE_AND_PARTS = 31, OSK_MGEF_ARCH_ACCUMULATE_MAGNITUDE = 32,
    OSK_MGEF_ARCH_STAGGER = 33, OSK_MGEF_ARCH_PEAK_VALUE_MOD = 34, OSK_MGEF_ARCH_CLOAK = 35, OSK_MGEF_ARCH_SLOW_TIME = 37,
    OSK_MGEF_ARCH_RALLY = 38, OSK_MGEF_ARCH_ENHANCE_WEAPON = 39, OSK_MGEF_ARCH_SPAWN_HAZARD = 40,
    OSK_MGEF_ARCH_ETHEREALIZE = 41, OSK_MGEF_ARCH_BANISH = 42, OSK_MGEF_ARCH_DISGUISE = 44, OSK_MGEF_ARCH_GRAB_ACTOR = 45
};

/* What an effect on an actor value is worth: "no magnitude" counts as 1 (the original: Waterwalking and Waterbreathing 1, Dragonhide 1
 * of armour), though their items and spells say 0. */
static inline float osk_mgef_worth(unsigned flags, unsigned archetype, float magnitude) {
    return flags & OSK_MGEF_F_NO_MAGNITUDE && (archetype == OSK_MGEF_ARCH_VALUE_MOD || archetype == OSK_MGEF_ARCH_PEAK_VALUE_MOD) ? 1.f : magnitude;
}

/* cast types / deliveries (MGEF DATA @80/@84, SPIT @16/@20, ENIT @8/@16) */
enum { OSK_CAST_CONSTANT = 0, OSK_CAST_FIRE_AND_FORGET = 1, OSK_CAST_CONCENTRATION = 2 };
enum { OSK_DELIVERY_SELF = 0, OSK_DELIVERY_CONTACT = 1, OSK_DELIVERY_AIMED = 2, OSK_DELIVERY_TARGET_ACTOR = 3,
       OSK_DELIVERY_TARGET_LOCATION = 4 };

/* MGEF SNDD sound slots */
enum { OSK_MGEF_SND_DRAW = 0, OSK_MGEF_SND_CHARGE = 1, OSK_MGEF_SND_READY = 2, OSK_MGEF_SND_RELEASE = 3,
       OSK_MGEF_SND_CAST_LOOP = 4, OSK_MGEF_SND_HIT = 5, OSK_MGEF_SND_COUNT = 6 };

typedef struct OskRecMgef {
    OskRecStr name;        /* FULL */
    u32 flags;             /* DATA @0, OSK_MGEF_F_* */
    f32 base_cost;         /* DATA @4 */
    u32 assoc_item;        /* DATA @8 (Light: LIGH, Summon: NPC_, Bound weapon: WEAP, ...) */
    s32 skill;             /* DATA @12 magic skill actor value (18 alteration .. 22 restoration, -1 none) */
    s32 resist_av;         /* DATA @16 resistance actor value (-1 none) */
    u32 casting_light;     /* DATA @24 LIGH */
    f32 taper_weight;      /* DATA @28 */
    u32 hit_shader;        /* DATA @32 EFSH */
    u32 enchant_shader;    /* DATA @36 EFSH */
    u32 min_skill;         /* DATA @40 */
    u32 area;              /* DATA @44 spellmaking area */
    f32 cast_time;         /* DATA @48 spellmaking casting time */
    f32 taper_curve;       /* DATA @52 */
    f32 taper_duration;    /* DATA @56 */
    f32 second_av_weight;  /* DATA @60 */
    u32 archetype;         /* DATA @64, OSK_MGEF_ARCH_* */
    s32 actor_value;       /* DATA @68 (-1 none) */
    u32 projectile;        /* DATA @72 PROJ */
    u32 explosion;         /* DATA @76 EXPL */
    u8 cast_type;          /* DATA @80 */
    u8 delivery;           /* DATA @84 */
    u8 sound_level;        /* DATA @140: 0 loud, 1 normal, 2 silent, 3 very loud */
    u8 conditions;         /* CTDA count on the MGEF itself (255 = more); perk-gated effects (Intense Flames, Impact,
                              Disintegrate, Respite...) are conditioned here, not in the spell */
    s32 second_av;         /* DATA @88 (-1 none) */
    u32 casting_art;       /* DATA @92 ARTO */
    u32 hit_art;           /* DATA @96 ARTO */
    u32 impact_data;       /* DATA @100 IPDS */
    f32 skill_usage_mult;  /* DATA @104 */
    u32 dual_cast;         /* DATA @108 DUAL */
    f32 dual_cast_scale;   /* DATA @112 */
    u32 enchant_art;       /* DATA @116 ARTO */
    u32 equip_ability;     /* DATA @128 SPEL */
    u32 image_space;       /* DATA @132 IMAD */
    u32 perk;              /* DATA @136 PERK */
    u32 sounds[OSK_MGEF_SND_COUNT]; /* SNDD {u32 type, u32 SNDR} pairs by slot, 0 = none */
    OskRecList keywords;   /* entry = 1 u32 (KWDA) */
    u32 menu_object;       /* MDOB: what the magic menu shows of it (appended) */
} OskRecMgef;              /* 164 B */

/* SPIT types */
enum { OSK_SPEL_SPELL = 0, OSK_SPEL_DISEASE = 1, OSK_SPEL_POWER = 2, OSK_SPEL_LESSER_POWER = 3, OSK_SPEL_ABILITY = 4,
       OSK_SPEL_POISON = 5, OSK_SPEL_ADDICTION = 10, OSK_SPEL_VOICE = 11, OSK_SPEL_SCROLL = 13 };
/* SPIT flags (which spells have them tells: 0x80000 the storms and the howl that calls the wild, 0x100000 bleeding and the
 * scripted paralyses, 0x200000 perks' spells, 0x800000 the ritual spells and Transmute) */
enum { OSK_SPEL_F_MANUAL_COST = 0x1, OSK_SPEL_F_PC_START = 0x20000, OSK_SPEL_F_AREA_IGNORES_LOS = 0x80000,
       OSK_SPEL_F_IGNORE_RESIST = 0x100000, OSK_SPEL_F_NO_ABSORB = 0x200000, OSK_SPEL_F_NO_DUAL_MOD = 0x800000 };
/* ETYP equip slots (EQUP form ids in Skyrim.esm) */
#define OSK_EQUP_RIGHT_HAND 0x00013F42u
#define OSK_EQUP_LEFT_HAND 0x00013F43u
#define OSK_EQUP_EITHER_HAND 0x00013F44u
#define OSK_EQUP_BOTH_HANDS 0x00013F45u
#define OSK_EQUP_VOICE 0x00025BEEu

typedef struct OskRecSpel {
    OskRecStr name;        /* FULL */
    u32 base_cost;         /* SPIT @0 (stored by the Creation Kit for auto-calculated spells too) */
    u32 flags;             /* SPIT @4, OSK_SPEL_F_* */
    u8 type;               /* SPIT @8, OSK_SPEL_* */
    u8 cast_type;          /* SPIT @16 */
    u8 delivery;           /* SPIT @20 */
    u8 pad0;
    f32 charge_time;       /* SPIT @12 */
    f32 cast_duration;     /* SPIT @24 */
    f32 range;             /* SPIT @28 */
    u32 half_cost_perk;    /* SPIT @32 PERK */
    u32 equip_type;        /* ETYP (OSK_EQUP_*) */
    u32 menu_object;       /* MDOB */
    OskRecStr desc;        /* DESC (localized) */
    OskRecList effects;    /* entry = 4 u32 */
    OskRecList keywords;   /* entry = 1 u32 */
    u32 cond_mask;         /* bit i: effect i carries CTDA conditions (perk-gated extras such as Impact / Intense Flames);
                              the runtime skips them until conditions are evaluated for magic (docs/magic/README.md) */
} OskRecSpel;              /* 64 B */

typedef struct OskRecEnch {
    OskRecStr name;        /* FULL */
    s32 cost;              /* ENIT @0 */
    u32 flags;             /* ENIT @4 */
    u8 cast_type;          /* ENIT @8 */
    u8 delivery;           /* ENIT @16 */
    u8 type;               /* ENIT @20: 6 enchantment, 12 staff enchantment */
    u8 pad0;
    s32 charge;            /* ENIT @12 enchantment amount */
    f32 charge_time;       /* ENIT @24 */
    u32 base_enchantment;  /* ENIT @28 ENCH */
    u32 worn_restrictions; /* ENIT @32 FLST */
    OskRecList effects;    /* entry = 4 u32 */
    u32 cond_mask;         /* bit i: effect i carries CTDA conditions */
} OskRecEnch;              /* 44 B */

typedef struct OskRecShou {
    OskRecStr name;        /* FULL */
    u32 menu_object;       /* MDOB */
    OskRecStr desc;        /* DESC (localized) */
    u32 pad0;
    u32 words[3];          /* SNAM @0 WOOP, per word */
    u32 spells[3];         /* SNAM @4 SPEL */
    f32 recovery[3];       /* SNAM @8 recovery seconds */
} OskRecShou;              /* 52 B */

typedef struct OskRecWoop {
    OskRecStr name;        /* FULL (dragon word, e.g. "Fus") */
    OskRecStr translation; /* TNAM (localized, e.g. "Force") */
} OskRecWoop;              /* 8 B */

/* PROJ DATA type */
enum { OSK_PROJ_MISSILE = 0x1, OSK_PROJ_LOBBER = 0x2, OSK_PROJ_BEAM = 0x4, OSK_PROJ_FLAME = 0x8, OSK_PROJ_CONE = 0x10,
       OSK_PROJ_BARRIER = 0x20, OSK_PROJ_ARROW = 0x40 };

typedef struct OskRecProj {
    u64 model_key;         /* osk_path_key(model) or 0 */
    OskRecStr model;       /* MODL, normalised "meshes/..." */
    OskRecStr name;        /* FULL */
    u16 flags;             /* DATA @0 (0x1 hitscan, 0x2 explosion, 0x4 alt trigger, 0x8 muzzle flash, ...) */
    u16 type;              /* DATA @2, OSK_PROJ_* */
    f32 gravity;           /* DATA @4 */
    f32 speed;             /* DATA @8 units/s */
    f32 range;             /* DATA @12 units */
    u32 light;             /* DATA @16 LIGH */
    u32 muzzle_light;      /* DATA @20 LIGH */
    u32 explosion;         /* DATA @36 EXPL */
    u32 sound;             /* DATA @40 SNDR (in-flight loop) */
    f32 fade_duration;     /* DATA @48 */
    f32 impact_force;      /* DATA @52 */
    f32 cone_spread;       /* DATA @68 (when present) */
    f32 collision_radius;  /* DATA @72 (when present) */
    f32 lifetime;          /* DATA @76 (when present) */
    f32 relaunch_interval; /* DATA @80 (when present) */
    f32 proximity;         /* DATA @28 (records format 15; the row of an older file is shorter): how near something must come to
                            * one that lies in wait (flags 0x4: a rune) */
    u32 pad0;
} OskRecProj;              /* 72 B */

typedef struct OskRecLigh {
    u64 model_key;
    OskRecStr model;       /* MODL */
    OskRecStr name;        /* FULL */
    s32 time;              /* DATA @0 (-1 infinite) */
    u32 radius;            /* DATA @4 */
    u8 color[4];           /* DATA @8 r g b unused */
    u32 flags;             /* DATA @12 */
    f32 falloff;           /* DATA @16 */
    f32 fov;               /* DATA @20 */
    f32 near_clip;         /* DATA @24 */
    f32 flicker_period;    /* DATA @28 */
    f32 flicker_intensity; /* DATA @32 */
    f32 flicker_movement;  /* DATA @36 */
    f32 fade;              /* FNAM */
    u32 sound;             /* SNAM */
} OskRecLigh;              /* 64 B */

typedef struct OskRecArto {
    u64 model_key;
    OskRecStr model;       /* MODL */
    u32 art_type;          /* DNAM: 0 magic casting, 1 magic hit effect, 2 enchantment effect */
} OskRecArto;              /* 16 B */

#define OSK_EXPL_NO_LOS 0x10u /* walls do not shelter from it */
typedef struct OskRecExpl {
    u64 model_key;
    OskRecStr model;       /* MODL */
    OskRecStr name;        /* FULL */
    u32 enchantment;       /* EITM (the explosion's effect) */
    u32 light;             /* DATA @0 LIGH */
    u32 sound1, sound2;    /* DATA @4, @8 SNDR */
    u32 impact_data;       /* DATA @12 IPDS */
    u32 placed_object;     /* DATA @16 */
    u32 spawn_projectile;  /* DATA @20 PROJ */
    f32 force;             /* DATA @24 */
    f32 damage;            /* DATA @28 */
    f32 radius;            /* DATA @32 */
    f32 is_radius;         /* DATA @36 */
    u32 flags;             /* DATA @44 (when present): OSK_EXPL_*, @2..3 whom it knocks down */
    u32 imod;              /* from records format 17: MNAM IMAD, seen within is_radius */
    f32 vertical;          /* from records format 19: DATA @40, how far up the caster it goes off (of his height) */
} OskRecExpl;              /* 80 B */

/* IPDS (optional table, records.osk from 2026-12-17, issue #4): the impact (IPCT) model a set leaves on most materials
 * (its PNAM pairs material -> IPCT; for magic sets they are nearly all one model). Drawn by the app where a spell lands. */
typedef struct OskRecIpds {
    u64 model_key;         /* osk_path_key(model), 0 none */
    OskRecStr model;       /* the IPCT's MODL */
    u32 materials;         /* PNAM pairs whose IPCT has this model */
    /* from records format 15: the mark most of its impacts leave on what is hit (IPCT DNAM: a TXST; its size the IPCT's
     * own DODT, or the TXST's where the IPCT says it has none). A row of an older file is shorter: zeros. */
    u64 mark_key;          /* osk_path_key(TXST TX00), 0 none */
    OskRecStr mark;
    f32 mark_w[2], mark_h[2]; /* least and greatest width and height */
    u8 mark_color[3];
    u8 mark_flags;         /* DODT flags: 2 alpha blended, 8 one picture (else one of the texture's four) */
} OskRecIpds;              /* 48 B */

/* ---------------- IMAD: imagespace modifiers (optional table, records.osk from 2026-12-13) ----------------
 * Key frames at normalized time 0..1 of `duration`. Only the tracks that change something are kept (a multiplier that
 * stays 1, an add that stays 0, a colour whose alpha stays 0 are dropped). Animatable (flags bit 0): the modifier plays
 * once over `duration` and ends; otherwise it holds its time-0 values until removed. */
enum {
    OSK_IMAD_FADE = 0,        /* NAM3 fade colour (rgba): c = lerp(c, rgb, a) after the grade */
    OSK_IMAD_TINT,            /* TNAM tint (rgba) */
    OSK_IMAD_BLUR,            /* BNAM blur radius (v0) */
    OSK_IMAD_DOUBLE,          /* VNAM double vision strength */
    OSK_IMAD_RADIAL,          /* RNAM radial blur strength */
    OSK_IMAD_DOF,             /* WNAM depth of field strength */
    OSK_IMAD_MOTION,          /* NAM4 motion blur strength */
    /* HDR / cinematic multiply (v0) and add (v1) pairs: the imagespace value becomes value * mult + add */
    OSK_IMAD_EYE_ADAPT, OSK_IMAD_BLOOM_RADIUS, OSK_IMAD_BLOOM_THRESHOLD, OSK_IMAD_BLOOM_SCALE, OSK_IMAD_LUM_MIN,
    OSK_IMAD_LUM_MAX, OSK_IMAD_SUNLIGHT, OSK_IMAD_SKY, OSK_IMAD_SATURATION, OSK_IMAD_BRIGHTNESS, OSK_IMAD_CONTRAST,
    /* from records format 17, only beside OSK_IMAD_RADIAL */
    OSK_IMAD_RADIAL_UP,       /* SNAM ramp up */
    OSK_IMAD_RADIAL_START,    /* UNAM: from how far off the centre (v0) */
    OSK_IMAD_RADIAL_DOWN,     /* NAM1 ramp down */
    OSK_IMAD_RADIAL_DOWN_START, /* NAM2 */
    OSK_IMAD_RADIAL_CENTER,   /* DNAM @204 (v0, v1), where it is not the middle of the screen */
    OSK_IMAD_TRACKS
};
typedef struct OskRecImadKey {
    u32 track;             /* OSK_IMAD_* */
    f32 time;              /* 0..1 of the duration */
    f32 v[4];              /* rgba, or v0 = value; mult/add tracks: v0 = mult, v1 = add (both keyed at this time) */
} OskRecImadKey;           /* 6 u32 */
#define OSK_IMAD_F_TARGET 0x80000000u /* DNAM @200: the radial blur is about what caused it, not about a fixed point */
typedef struct OskRecImad {
    f32 duration;          /* DNAM @4 seconds */
    u32 flags;             /* DNAM @0 bit 0 animatable; OSK_IMAD_F_TARGET */
    OskRecList keys;       /* OskRecImadKey (6 u32), sorted by track then time */
} OskRecImad;              /* 16 B */

#if defined(__cplusplus)
static_assert(sizeof(OskRecImad) == 16, "OskRecImad");
static_assert(sizeof(OskRecImadKey) == 24, "OskRecImadKey");
static_assert(sizeof(OskRecMgef) == 164, "OskRecMgef");
static_assert(sizeof(OskRecSpel) == 64, "OskRecSpel");
static_assert(sizeof(OskRecEnch) == 44, "OskRecEnch");
static_assert(sizeof(OskRecShou) == 52, "OskRecShou");
static_assert(sizeof(OskRecWoop) == 8, "OskRecWoop");
static_assert(sizeof(OskRecProj) == 80, "OskRecProj");
static_assert(sizeof(OskRecLigh) == 64, "OskRecLigh");
static_assert(sizeof(OskRecArto) == 16, "OskRecArto");
static_assert(sizeof(OskRecExpl) == 72, "OskRecExpl");
static_assert(sizeof(OskRecIpds) == 48, "OskRecIpds");
#endif

#include <osk/le_end.h>

#endif
