/* Crime, Hold Bounties, Witnesses, Guard Arrest, Yield, Jail & Pickpocketing (Skyrim LE).
 * Pure game logic: zero heap allocation, fixed-capacity state, OSKV save chunk 'CRIM'. */
#ifndef OSK_GAME_CRIME_H
#define OSK_GAME_CRIME_H

#include <stddef.h>

#include <osk/types.h>

#include "game/perks.h"
#include "game/skills.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ---- All 9 Skyrim Holds & Official Skyrim.esm Crime Faction FormIDs ---- */
typedef enum OskHold {
    OSK_HOLD_WHITERUN = 0,
    OSK_HOLD_FALKREATH = 1,
    OSK_HOLD_HAAFINGAR = 2,
    OSK_HOLD_EASTMARCH = 3,
    OSK_HOLD_RIFT = 4,
    OSK_HOLD_REACH = 5,
    OSK_HOLD_HJAALMARCH = 6,
    OSK_HOLD_PALE = 7,
    OSK_HOLD_WINTERHOLD = 8,
    OSK_HOLD_COUNT = 9
} OskHold;

#define OSK_CRIME_FACTION_WHITERUN   0x000267EAu
#define OSK_CRIME_FACTION_FALKREATH  0x00028170u
#define OSK_CRIME_FACTION_HAAFINGAR  0x00029DB0u
#define OSK_CRIME_FACTION_EASTMARCH  0x000267E3u
#define OSK_CRIME_FACTION_RIFT       0x0002816Bu
#define OSK_CRIME_FACTION_REACH      0x0002816Cu
#define OSK_CRIME_FACTION_HJAALMARCH 0x0002816Du
#define OSK_CRIME_FACTION_PALE       0x0002816Eu
#define OSK_CRIME_FACTION_WINTERHOLD 0x0002816Fu

/* ---- Pickpocket Perk FormIDs (Skyrim.esm) ---- */
#define OSK_PERK_LIGHT_FINGERS_1 0x000BE124u
#define OSK_PERK_LIGHT_FINGERS_2 0x00018E6Au
#define OSK_PERK_LIGHT_FINGERS_3 0x00018E6Bu
#define OSK_PERK_LIGHT_FINGERS_4 0x00018E6Cu
#define OSK_PERK_LIGHT_FINGERS_5 0x00018E6Du
#define OSK_PERK_NIGHT_THIEF     0x00058202u
#define OSK_PERK_CUTPURSE        0x00058204u
#define OSK_PERK_KEYMASTER       0x000D79A0u
#define OSK_PERK_MISDIRECTION    0x00058201u
#define OSK_PERK_PERFECT_TOUCH   0x00058205u
#define OSK_PERK_POISONED        0x00105F28u

/* ---- Crime Kinds & Skyrim LE Bounty Defaults ---- */
typedef enum OskCrimeKind {
    OSK_CRIME_THEFT = 0,              /* max(1, item_value / 2), non-violent */
    OSK_CRIME_PICKPOCKET = 1,         /* 25 gold, non-violent */
    OSK_CRIME_TRESPASS = 2,           /* 5 gold, non-violent */
    OSK_CRIME_ASSAULT = 3,            /* 40 gold, violent */
    OSK_CRIME_HORSE_THEFT = 4,        /* 100 gold, non-violent */
    OSK_CRIME_MURDER = 5,             /* 1000 gold, violent */
    OSK_CRIME_JAILBREAK = 6,          /* 100 gold, non-violent */
    OSK_CRIME_WEREWOLF_TRANSFORM = 7, /* 1000 gold, violent */
    OSK_CRIME_KIND_COUNT = 8
} OskCrimeKind;

#define OSK_BOUNTY_PICKPOCKET         25u
#define OSK_BOUNTY_TRESPASS           5u
#define OSK_BOUNTY_ASSAULT            40u
#define OSK_BOUNTY_HORSE_THEFT        100u
#define OSK_BOUNTY_MURDER             1000u
#define OSK_BOUNTY_JAILBREAK          100u
#define OSK_BOUNTY_WEREWOLF_TRANSFORM 1000u

/* Guard reaction thresholds (Skyrim LE) */
typedef enum OskGuardReaction {
    OSK_GUARD_IGNORE = 0, /* bounty == 0 */
    OSK_GUARD_WARN = 1,   /* small non-violent bounty (1..39): "Wait... I know you." */
    OSK_GUARD_ARREST = 2, /* bounty >= 40 or violent (< 1000): force-greet arrest dialog */
    OSK_GUARD_ATTACK = 3  /* bounty >= 1000, active murder, or resisted arrest: hostile on sight */
} OskGuardReaction;

typedef struct OskHoldCrime {
    u32 bounty;          /* total active bounty (non-violent + violent) */
    u32 violent_bounty;  /* violent portion of active bounty */
    u32 lifetime_bounty; /* cumulative bounty ever accrued in this Hold */
    u32 stolen_count;
    u32 murders;
    u32 assaults;
    u32 trespasses;
    u32 horse_thefts;
    u8 resisted_arrest;  /* 1 = player chose to resist arrest; guards attack until yield/jail/fine */
    u8 has_active_murder;/* 1 = active murder in current bounty (guards refuse yield) */
    u8 pad[2];
} OskHoldCrime;

#define OSK_CRIME_MAX_INCIDENTS 32u
#define OSK_CRIME_MAX_WITNESSES 8u

typedef struct OskCrimeIncident {
    u8 active;
    u8 hold;
    u8 kind;
    u8 witness_count;
    u32 bounty_added;
    u32 violent_added;
    u32 witnesses[OSK_CRIME_MAX_WITNESSES];
} OskCrimeIncident;

typedef struct OskCrimeSys {
    OskHoldCrime holds[OSK_HOLD_COUNT];
    OskCrimeIncident incidents[OSK_CRIME_MAX_INCIDENTS];
    u32 times_jailed;
    u32 days_jailed;
    u32 fines_paid;
    u32 largest_bounty;
    char last_message[96]; /* e.g. "Last witness killed. 1000 bounty removed from Whiterun." */
    u32 rev;
} OskCrimeSys;

/* ---- Hold metadata helpers ---- */
const char *osk_crime_hold_name(OskHold hold);
u32 osk_crime_hold_faction(OskHold hold);
/* Maps a Skyrim.esm Crime Faction FormID to OskHold (0..8), or -1 if unknown. */
int osk_crime_hold_from_faction(u32 faction_form);
/* Default Skyrim LE bounty for `kind` (for OSK_CRIME_THEFT, uses max(1, item_value / 2)). */
u32 osk_crime_default_bounty(OskCrimeKind kind, u32 item_value);
int osk_crime_kind_is_violent(OskCrimeKind kind);

/* ---- Lifecycle & Reporting ---- */
void osk_crime_init(OskCrimeSys *c);

/* Reports a crime in `hold`:
 *   - For OSK_CRIME_THEFT: `amount` is the stolen item's gold value -> bounty = max(1, amount / 2).
 *   - For all other kinds: `amount == 0` uses the Skyrim LE default (25/5/40/100/1000), or `amount > 0` overrides it.
 *   - If `witness_ref == 0`: crime is unwitnessed (updates local stats like stolen_count, adds NO bounty, returns -1).
 *   - If `witness_ref != 0`: adds bounty and records a witness incident, returning incident index [0..31] (or -1 if invalid). */
int osk_crime_report(OskCrimeSys *c, OskHold hold, OskCrimeKind kind, u32 amount, u32 witness_ref);
/* Attaches an additional witness RefID to an existing incident returned by osk_crime_report(). Returns 1 if added. */
int osk_crime_add_witness(OskCrimeSys *c, int incident_id, u32 witness_ref);
/* Marks `witness_ref` as killed. Any active incident whose last witness dies has its bounty removed and formats
 * "Last witness killed. <N> bounty removed from <Hold>." into `out_msg` (optional) and `c->last_message`.
 * Returns total bounty gold removed. */
u32 osk_crime_witness_killed(OskCrimeSys *c, u32 witness_ref, char *out_msg, size_t out_msg_cap);

/* ---- Guard Arrest, Yield, Fine & Jail ---- */
OskGuardReaction osk_crime_guard_check(const OskCrimeSys *c, OskHold hold);
void osk_crime_resist_arrest(OskCrimeSys *c, OskHold hold);
/* Player sheathes weapon while guards attack: accepted (returns 1, offers arrest dialog) when bounty > 0 and no
 * active murder bounty; refused (returns 0, guards fight to the death) on active murder bounty or 0 bounty. */
int osk_crime_yield(OskCrimeSys *c, OskHold hold);
/* Pays active Hold bounty if `player_gold >= bounty`. Clears Hold bounty, sets *out_gold_paid and
 * *out_confiscate_stolen = 1 (Skyrim LE confiscates stolen items to Evidence Chest). Returns 1 on success. */
int osk_crime_pay_fine(OskCrimeSys *c, OskHold hold, u32 player_gold, u32 *out_gold_paid, int *out_confiscate_stolen);
/* Serves jail time in `hold`. Clears bounty, outputs days served (1..7, 1 day per 100 gold) and skill XP loss
 * fraction (0..1 of current level progress). Returns 1 if jailed, 0 if bounty == 0. */
int osk_crime_go_to_jail(OskCrimeSys *c, OskHold hold, u32 *out_days_served, f32 *out_skill_xp_lost);
/* Applies Skyrim LE jail XP loss (reduces progress toward next skill level without lowering base skill levels). */
void osk_crime_apply_jail_xp_loss(OskPlayerSkills *skills, u32 days_served);

/* ---- Pickpocketing (exact Skyrim LE mechanics) ---- */
typedef struct OskPickpocketParams {
    f32 player_skill;        /* effective Pickpocket skill (0..100+) */
    f32 target_skill;        /* target's Pickpocket skill (default ~15) */
    f32 item_value;          /* gold value of item (or stack) */
    f32 item_weight;         /* weight of item (or stack) */
    f32 disease_penalty_pct; /* e.g. 25.0 when afflicted by Ataxia */
    u8 target_detected;      /* 1 = target has detected the player */
    u8 target_sleeping;      /* 1 = target is asleep (Night Thief +25%) */
    u8 is_gold;              /* 1 = stealing gold (Cutpurse +50%) */
    u8 is_key;               /* 1 = stealing a key (Keymaster -> 100%) */
    u8 is_equipped_weapon;   /* 1 = equipped weapon (requires Misdirection) */
    u8 is_equipped_armor;    /* 1 = equipped armor/clothing (requires Perfect Touch) */
    u8 is_poison_plant;      /* 1 = reverse-pickpocketing a poison (requires Poisoned) */
    u8 light_fingers_rank;   /* 0..5 (+20%..+100%) */
    u8 perk_night_thief;     /* 1 = Night Thief (+25% on sleeping target) */
    u8 perk_cutpurse;        /* 1 = Cutpurse (+50% on gold) */
    u8 perk_keymaster;       /* 1 = Keymaster (keys always 100%) */
    u8 perk_misdirection;    /* 1 = can steal equipped weapons */
    u8 perk_perfect_touch;   /* 1 = can steal equipped armor */
    u8 perk_poisoned;        /* 1 = can reverse-pickpocket poisons */
    u8 pad[2];
} OskPickpocketParams;

/* Populates perk fields in `p` from a perk predicate (e.g. osk_skills_has_perk). */
void osk_crime_pickpocket_fill_perks(OskPickpocketParams *p, OskPerkHasFn has_perk, void *user);
/* Returns pickpocket success chance in [0.0, 90.0], or 100.0 for a key with Keymaster. */
f32 osk_crime_pickpocket_chance(const OskPickpocketParams *p);

/* ---- OSKV Save Chunk 'CRIM' ---- */
#define OSK_SAVE_CHUNK_CRIME OSK_FOURCC('C', 'R', 'I', 'M')
#define OSK_CRIME_SAVE_VERSION 1u

typedef struct OskCrimeSave {
    u32 version;
    OskHoldCrime holds[OSK_HOLD_COUNT];
    OskCrimeIncident incidents[OSK_CRIME_MAX_INCIDENTS];
    u32 times_jailed;
    u32 days_jailed;
    u32 fines_paid;
    u32 largest_bounty;
} OskCrimeSave;

void osk_crime_save_fill(const OskCrimeSys *c, OskCrimeSave *out);
int osk_crime_save_apply(OskCrimeSys *c, const void *chunk, u32 size);

#ifdef __cplusplus
}
#endif

#endif
