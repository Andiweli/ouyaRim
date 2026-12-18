/* Standing Stones, Divine Shrines, Diseases, Vampirism, Lycanthropy & Sleep Bonuses (Skyrim LE).
 * Pure game logic: zero heap allocation, deterministic fixed-struct state, OSKV save chunk 'BLES'. */
#ifndef OSK_GAME_BLESSINGS_H
#define OSK_GAME_BLESSINGS_H

#include <osk/actor_values.h>
#include <osk/types.h>

#include "game/skills.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ---- Standing Stones (all 13 Skyrim LE stones, official Skyrim.esm FormIDs) ---- */
typedef enum OskStandingStone {
    OSK_STONE_NONE = 0,
    OSK_STONE_WARRIOR = 1,
    OSK_STONE_MAGE = 2,
    OSK_STONE_THIEF = 3,
    OSK_STONE_LOVER = 4,
    OSK_STONE_APPRENTICE = 5,
    OSK_STONE_ATRONACH = 6,
    OSK_STONE_LADY = 7,
    OSK_STONE_LORD = 8,
    OSK_STONE_RITUAL = 9,
    OSK_STONE_SERPENT = 10,
    OSK_STONE_SHADOW = 11,
    OSK_STONE_STEED = 12,
    OSK_STONE_TOWER = 13,
    OSK_STONE_COUNT = 14
} OskStandingStone;

/* Official Skyrim.esm Standing Stone Ability / Perk / Active Power FormIDs */
#define OSK_STONE_AB_WARRIOR    0x000E5F4Cu
#define OSK_STONE_PK_WARRIOR    0x000E5F47u
#define OSK_STONE_AB_MAGE       0x000E5F4Au
#define OSK_STONE_PK_MAGE       0x000E5F45u
#define OSK_STONE_AB_THIEF      0x000E5F4Du
#define OSK_STONE_PK_THIEF      0x000E5F46u
#define OSK_STONE_AB_LOVER      0x000E5F51u
#define OSK_STONE_PK_LOVER      0x000E5F48u
#define OSK_STONE_AB_APPRENTICE 0x000E5F4Eu
#define OSK_STONE_AB_ATRONACH   0x000E5F5Bu
#define OSK_STONE_AB_LADY       0x000E5F54u
#define OSK_STONE_AB_LORD       0x000E5F58u
#define OSK_STONE_PW_RITUAL     0x000E5F59u
#define OSK_STONE_PW_SERPENT    0x000E5F61u
#define OSK_STONE_PW_SHADOW     0x000E5F5Fu
#define OSK_STONE_AB_STEED      0x000E5F5Eu
#define OSK_STONE_PW_TOWER      0x000E5F60u

typedef struct OskStoneInfo {
    OskStandingStone id;
    const char *name;
    u32 ability_form; /* passive SPEL ability FormID (0 if power-only) */
    u32 perk_form;    /* passive PERK FormID (0 if none) */
    u32 power_form;   /* active once/day SPEL power FormID (0 if passive-only) */
} OskStoneInfo;

/* ---- 9 Divines Shrine Blessings (official Skyrim.esm SPEL FormIDs, 8 real-time hours) ---- */
typedef enum OskShrineDivine {
    OSK_SHRINE_NONE = 0,
    OSK_SHRINE_AKATOSH = 1,
    OSK_SHRINE_ARKAY = 2,
    OSK_SHRINE_DIBELLA = 3,
    OSK_SHRINE_JULIANOS = 4,
    OSK_SHRINE_KYNARETH = 5,
    OSK_SHRINE_MARA = 6,
    OSK_SHRINE_STENDARR = 7,
    OSK_SHRINE_TALOS = 8,
    OSK_SHRINE_ZENITHAR = 9,
    OSK_SHRINE_COUNT = 10
} OskShrineDivine;

#define OSK_SHRINE_SPEL_AKATOSH  0x000FB994u
#define OSK_SHRINE_SPEL_ARKAY    0x000FB995u
#define OSK_SHRINE_SPEL_DIBELLA  0x000FB996u
#define OSK_SHRINE_SPEL_JULIANOS 0x000FB997u
#define OSK_SHRINE_SPEL_KYNARETH 0x000FB998u
#define OSK_SHRINE_SPEL_MARA     0x000FB999u
#define OSK_SHRINE_SPEL_STENDARR 0x000FB99Au
#define OSK_SHRINE_SPEL_TALOS    0x000FB99Bu
#define OSK_SHRINE_SPEL_ZENITHAR 0x000FB99Cu

#define OSK_SHRINE_DURATION_S    (8.0f * 3600.0f) /* 8 real hours = 28800 s */
#define OSK_RESTED_DURATION_H    8.0f             /* 8 in-game hours */
#define OSK_VAMP_INCUBATION_H    72.0f            /* 72 in-game hours Sanguinare -> Stage 1 */
#define OSK_VAMP_STAGE_STEP_H    24.0f            /* +1 stage per 24 unfed in-game hours (max 4) */
#define OSK_BEAST_FORM_BASE_S    150.0f           /* 2.5 real minutes base Werewolf Beast Form */
#define OSK_BEAST_FORM_FEED_S    30.0f            /* +30 s per corpse fed on */

typedef struct OskShrineInfo {
    OskShrineDivine id;
    const char *name;
    u32 spell_form;
} OskShrineInfo;

/* ---- Diseases (official Skyrim.esm SPEL FormIDs) ---- */
typedef enum OskDisease {
    OSK_DISEASE_ROCKJOINT = 0,
    OSK_DISEASE_WITBANE = 1,
    OSK_DISEASE_ATAXIA = 2,
    OSK_DISEASE_BONE_BREAK_FEVER = 3,
    OSK_DISEASE_BRAIN_ROT = 4,
    OSK_DISEASE_RATTLES = 5,
    OSK_DISEASE_SANGUINARE_VAMPIRIS = 6,
    OSK_DISEASE_COUNT = 7
} OskDisease;

#define OSK_DISEASE_SPEL_ROCKJOINT          0x000B8783u
#define OSK_DISEASE_SPEL_WITBANE            0x000B8785u
#define OSK_DISEASE_SPEL_ATAXIA             0x000B877Cu
#define OSK_DISEASE_SPEL_BONE_BREAK_FEVER   0x000B877Eu
#define OSK_DISEASE_SPEL_BRAIN_ROT          0x000B877Fu
#define OSK_DISEASE_SPEL_RATTLES            0x000B8782u
#define OSK_DISEASE_SPEL_SANGUINARE         0x000B8780u

/* Official Skyrim.esm Vampire & Lycanthropy power FormIDs */
#define OSK_VAMP_POWER_SIGHT     0x000C4DE1u
#define OSK_VAMP_POWER_SERVANT_1 0x000ED0A8u
#define OSK_VAMP_POWER_SERVANT_2 0x000ED0A9u
#define OSK_VAMP_POWER_SERVANT_3 0x000ED0AAu
#define OSK_VAMP_POWER_SERVANT_4 0x000ED0ABu
#define OSK_VAMP_POWER_SEDUCTION 0x000ED0A5u
#define OSK_VAMP_POWER_EMBRACE   0x000ED0A7u
#define OSK_LYCAN_POWER_BEAST    0x00092C48u

typedef struct OskDiseaseInfo {
    OskDisease id;
    const char *name;
    u32 spell_form;
} OskDiseaseInfo;

/* ---- Aggregated passive & active bonuses returned by osk_blessings_compute() ---- */
typedef struct OskBlessingBonuses {
    f32 health_bonus;
    f32 magicka_bonus;
    f32 stamina_bonus;
    f32 carry_weight_bonus;
    f32 armor_rating_bonus;

    f32 health_regen_pct;    /* additive percent modifier (e.g. +25, -100) */
    f32 magicka_regen_pct;
    f32 stamina_regen_pct;

    f32 magic_resist_pct;    /* e.g. Lord +25, Apprentice -100 */
    f32 fire_resist_pct;     /* Vampire weakness: -25..-100 */
    f32 frost_resist_pct;    /* Vampire resist: +25..+100 */
    f32 shock_resist_pct;
    f32 disease_resist_pct;  /* 100 for Vampire or Werewolf */
    f32 poison_resist_pct;   /* 100 for Vampire */
    f32 spell_absorb_pct;    /* Atronach +50 */

    f32 melee_damage_pct;    /* Rockjoint -25 */
    f32 block_pct;           /* Stendarr +10 */
    f32 restoration_mag_pct; /* Mara +10 */
    f32 illusion_mag_pct;    /* Vampire Champion of the Night +25 */
    f32 sneak_bonus_pct;     /* Vampire Nightstalker's Footsteps +25 */
    f32 barter_bonus_pct;    /* Zenithar +10 */
    f32 lockpick_penalty_pct;/* Ataxia +25 */
    f32 pickpocket_penalty_pct; /* Ataxia +25 */
    f32 shout_cooldown_mult; /* 1.0 normal, 0.80 with Talos */

    f32 skill_bonus[OSK_SKILL_COUNT]; /* flat skill buffs (e.g. Dibella +10 Speech) */

    u32 skill_stone_mask;    /* OSK_SKILL_STONE_* for OskPlayerSkills */
    u32 active_power_form;   /* primary Standing Stone active power FormID (0 if none) */
    u32 crown_power_form;    /* Aetherial Crown Standing Stone active power FormID (0 if none) */
    u32 vampire_servant_form;/* Vampire's Servant power for current stage (0 if mortal) */

    u8 rested_tier;          /* effective OSK_SKILL_RESTED_* after Lover Stone & Werewolf rules */
    u8 weightless_equipped_armor; /* 1 when Steed Stone is active */
    u8 sunlight_no_regen;    /* 1 when Vampire is in daylight outdoors */
    u8 vampire_hated;        /* 1 at Stage 4 Vampirism */
    u8 beast_form_active;    /* 1 while transformed into Werewolf */
    u8 pad[3];
} OskBlessingBonuses;

/* ---- Persistent player blessing / affliction state (zero heap allocation) ---- */
typedef struct OskBlessings {
    u8 active_stone;              /* OskStandingStone (primary) */
    u8 crown_stone;               /* OskStandingStone stored in Aetherial Crown */
    u8 aetherial_crown_equipped;  /* 1 = crown_stone is active alongside active_stone */
    u8 active_shrine;             /* OskShrineDivine */
    f32 shrine_time_left_s;       /* real-time seconds remaining (max 28800) */

    u32 disease_mask;             /* bit (1u << OskDisease) for active diseases */
    f32 sanguinare_hours;         /* in-game hours elapsed with Sanguinare Vampiris (0..72) */

    u8 vampire_stage;             /* 0 = mortal, 1..4 = Vampire stage */
    u8 is_werewolf;               /* 1 = Beast Blood (Lycanthropy) */
    u8 beast_form_active;         /* 1 = currently in Werewolf Beast Form */
    u8 rested_tier;               /* OSK_SKILL_RESTED_* */
    f32 vampire_hours_unfed;      /* in-game hours since last feeding */
    f32 beast_form_time_left_s;   /* real-time seconds left in Beast Form */
    f32 rested_hours_left;        /* in-game hours remaining on sleep bonus (max 8) */

    u16 stones_discovered_mask;   /* bit (1u << stone) for stats tracking */
    u16 pad0;
    u32 vampire_feeds;
    u32 diseases_contracted;
    u32 beast_transformations;
    u32 rev;
} OskBlessings;

/* Metadata lookup helpers */
const OskStoneInfo *osk_blessings_stone_info(OskStandingStone stone);
OskStandingStone osk_blessings_stone_from_form(u32 form_id);
const OskShrineInfo *osk_blessings_shrine_info(OskShrineDivine shrine);
OskShrineDivine osk_blessings_shrine_from_form(u32 form_id);
const OskDiseaseInfo *osk_blessings_disease_info(OskDisease disease);

/* Lifecycle */
void osk_blessings_init(OskBlessings *b);

/* Standing Stones: returns 1 if newly discovered stone (first time), 0 if already discovered or invalid. */
int osk_blessings_activate_stone(OskBlessings *b, OskStandingStone stone);
/* Equips or unequips the Aetherial Crown (enabling/disabling crown_stone). */
void osk_blessings_set_aetherial_crown(OskBlessings *b, int equipped);
int osk_blessings_has_stone(const OskBlessings *b, OskStandingStone stone);

/* Shrines: cures all active diseases, replaces previous shrine blessing, sets 8 real-hour timer.
 * Returns number of diseases cured. */
int osk_blessings_activate_shrine(OskBlessings *b, OskShrineDivine shrine);

/* Diseases: respects disease_resist_pct and Vampire/Werewolf 100% immunity.
 * roll_01 is a uniform sample in [0, 1) (pass 0.0f to contract unless 100% immune). Returns 1 if contracted. */
int osk_blessings_contract_disease(OskBlessings *b, OskDisease disease, f32 disease_resist_pct, f32 roll_01);
int osk_blessings_has_disease(const OskBlessings *b, OskDisease disease);
/* Cures all active diseases (including incubating Sanguinare Vampiris, NOT full vampirism). Returns count cured. */
int osk_blessings_cure_diseases(OskBlessings *b);

/* Vampirism */
int osk_blessings_vampire_feed(OskBlessings *b);   /* resets Stage 2..4 back to Stage 1; returns 1 if vampire */
int osk_blessings_cure_vampirism(OskBlessings *b); /* returns 1 if cured */

/* Lycanthropy & Beast Form */
void osk_blessings_set_werewolf(OskBlessings *b, int enabled);
int osk_blessings_beast_form_start(OskBlessings *b); /* starts 150s Beast Form if werewolf; returns 1 on success */
int osk_blessings_beast_form_feed(OskBlessings *b);  /* extends Beast Form by +30s; returns 1 if active */
void osk_blessings_beast_form_end(OskBlessings *b);

/* Sleep bonuses: Rested (+5%), Well Rested (+10%), Lover's Comfort (+15%) for 8 in-game hours.
 * Blocked for Werewolves and while the Lover Stone is active. Returns the granted OSK_SKILL_RESTED_* tier. */
int osk_blessings_on_sleep(OskBlessings *b, int owned_bed, int spouse_present);

/* Time advancement:
 *   update_real_time: shrine timer (8 real hours) & Beast Form timer (150s + feeds).
 *   advance_game_hours: sleep rested timer (8h), Sanguinare Vampiris 72h progression -> Vampirism Stage 1,
 *                       and Vampire stage progression (+1 stage / 24h unfed, max Stage 4). */
void osk_blessings_update_real_time(OskBlessings *b, f32 dt_s);
void osk_blessings_advance_game_hours(OskBlessings *b, f32 game_hours);

/* Computes all active passive & active modifiers. Pass in_sunlight = 1 during outdoor daylight (5:00..19:00). */
void osk_blessings_compute(const OskBlessings *b, int in_sunlight, OskBlessingBonuses *out);
/* Synchronizes Standing Stone, Rested, and Werewolf XP flags directly into OskPlayerSkills. */
void osk_blessings_sync_skills(const OskBlessings *b, OskPlayerSkills *skills);

/* ---- OSKV Save Chunk 'BLES' ---- */
#define OSK_SAVE_CHUNK_BLESS OSK_FOURCC('B', 'L', 'E', 'S')
#define OSK_BLESSINGS_SAVE_VERSION 1u

typedef struct OskBlessingsSave {
    u32 version;
    u8 active_stone;
    u8 crown_stone;
    u8 aetherial_crown_equipped;
    u8 active_shrine;
    f32 shrine_time_left_s;
    u32 disease_mask;
    f32 sanguinare_hours;
    u8 vampire_stage;
    u8 is_werewolf;
    u8 beast_form_active;
    u8 rested_tier;
    f32 vampire_hours_unfed;
    f32 beast_form_time_left_s;
    f32 rested_hours_left;
    u16 stones_discovered_mask;
    u16 pad0;
    u32 vampire_feeds;
    u32 diseases_contracted;
    u32 beast_transformations;
} OskBlessingsSave;

void osk_blessings_save_fill(const OskBlessings *b, OskBlessingsSave *out);
/* Validates and applies save chunk. Returns 1 on success, 0 if invalid (state unchanged). */
int osk_blessings_save_apply(OskBlessings *b, const void *chunk, u32 size);

#ifdef __cplusplus
}
#endif

#endif
