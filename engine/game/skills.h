/* Player skills, skill XP and character level (T-SKILLS). Pure game logic: no IO, no allocation, no per-frame work
 * (everything is driven by use events). The app (engine/app/app_skills.c) owns the one player instance, loads the
 * curves from records.osk ('AVIF' AVSK + GMSTs), routes the use events, the HUD notification, the save chunk and the
 * quest hooks (Papyrus / condition actor values) to it.
 *
 * Skyrim rules (UESP Skyrim:Leveling, Skyrim:Adept; values from Skyrim.esm via osk-records):
 *   start          every skill 15 + the race's RACE DATA skill boosts (Nord: One-Handed/Two-Handed/Block/Speech...);
 *                  character level 1, character XP 0.
 *   skill use      a use worth `base` XP gives base * use_mult + use_offset skill XP (AVSK use mult / offset).
 *   skill level    the next level needs improve_mult * level ^ fSkillUseCurve + improve_offset skill XP (level =
 *                  the current base level; surplus XP carries over). Skills stop at 100.
 *   character XP   a skill rising to level L gives L * fXPPerSkillRank character XP (1: not in Skyrim.esm); the next
 *                  character level needs fXPLevelUpBase + level * fXPLevelUpMult (75 + 25 L), surplus carries over.
 *   training       IncrementSkill raises the base level by one (skill XP reset) and counts for character XP.
 *   scripts        SetActorValue sets the base (no character XP), Mod/Damage/RestoreActorValue change a modifier on
 *                  top of it; GetActorValue = base + modifier, GetBaseActorValue = base. */
#ifndef OSK_GAME_SKILLS_H
#define OSK_GAME_SKILLS_H

#include <osk/actor_values.h>
#include <osk/types.h>

#ifdef __cplusplus
extern "C" {
#endif

#define OSK_SKILL_COUNT OSK_AV_SKILL_COUNT /* skill k = actor value OSK_AV_FIRST_SKILL + k */
#define OSK_SKILL_START 15.f
#define OSK_SKILL_MAX 100.f

typedef struct OskSkillCurve {
    f32 use_mult, use_offset;         /* AVSK @0, @4 */
    f32 improve_mult, improve_offset; /* AVSK @8, @12 */
} OskSkillCurve;

typedef struct OskSkillGmst {
    f32 use_curve;     /* fSkillUseCurve 1.95 */
    f32 level_up_base; /* fXPLevelUpBase 75 */
    f32 level_up_mult; /* fXPLevelUpMult 25 */
    f32 xp_per_rank;   /* fXPPerSkillRank (absent from Skyrim.esm: engine default 1) */
} OskSkillGmst;

typedef struct OskSkillEvent {
    int skill;          /* 0..OSK_SKILL_COUNT-1 */
    u32 skill_level;    /* the new skill level */
    u32 char_level;     /* character level before this increase */
    f32 meter_start;    /* character level meter before / after (0..1); leveled: end = 1 */
    f32 meter_end;
    u8 leveled;         /* this increase completed a character level */
    u8 trained;         /* IncrementSkill (training, books, scripts) rather than use */
    u8 pad[2];
} OskSkillEvent;
typedef void (*OskSkillEventFn)(void *user, const OskSkillEvent *e);

typedef struct OskPlayerSkills {
    f32 base[OSK_SKILL_COUNT];   /* base level (whole numbers unless a script set a fraction) */
    f32 mod[OSK_SKILL_COUNT];    /* script modifiers (Mod/Damage/RestoreActorValue) */
    f32 xp[OSK_SKILL_COUNT];     /* skill XP towards the next level */
    u8 boost[OSK_SKILL_COUNT];   /* race boosts included in base[] */
    u32 race;                    /* RACE form the boosts came from (0 = none) */
    u32 level;                   /* character level, >= 1 */
    f32 level_xp;                /* character XP towards the next level */
    OskSkillCurve curve[OSK_SKILL_COUNT];
    OskSkillGmst g;
    OskSkillEventFn on_event;    /* skill increases (HUD notification); optional */
    void *user;
    u32 uses, skill_ups, level_ups; /* counters (logs, tests) */
    u32 rev;                     /* bumped on every change */
} OskPlayerSkills;

/* Skyrim.esm curves and GMSTs (the values osk-records reports for 'AVIF' / GMST; used without the table). */
void osk_skills_defaults(OskSkillCurve curve[OSK_SKILL_COUNT], OskSkillGmst *g);
/* Defaults, every skill at 15, level 1, no race. Keeps nothing. */
void osk_skills_init(OskPlayerSkills *s);
/* RACE DATA skill boosts (7 x (actor value, amount)) -> per-skill boosts. */
void osk_skills_race_boosts(const u8 race_skill_boosts[14], u8 out[OSK_SKILL_COUNT]);
/* New character: skills 15 + boost, no skill XP, modifiers cleared, level 1, character XP 0 (curves / GMSTs and the
 * event hook are kept). boost may be NULL (no race data). */
void osk_skills_new_character(OskPlayerSkills *s, u32 race, const u8 boost[OSK_SKILL_COUNT]);
/* Race change (race menu): base += new boost - old boost (progress kept, clamped 0..100). */
void osk_skills_set_race(OskPlayerSkills *s, u32 race, const u8 boost[OSK_SKILL_COUNT]);

/* improve_mult * level ^ curve + improve_offset (pure; level < 1 counts as 1). */
f32 osk_skill_xp_for_level(const OskSkillCurve *c, f32 level, f32 use_curve);
/* fXPLevelUpBase + level * fXPLevelUpMult (pure). */
f32 osk_skills_char_xp_for_level(const OskSkillGmst *g, u32 level);
f32 osk_skills_xp_needed(const OskPlayerSkills *s, int skill); /* at the current base level */
f32 osk_skills_level_xp_needed(const OskPlayerSkills *s);

/* A use worth `base_xp` (Skyrim's per-action base: weapon damage, magicka cost, damage blocked...). Returns the skill
 * XP gained (0 at 100 or for a bad skill). Fires on_event per increase. */
f32 osk_skills_use(OskPlayerSkills *s, int skill, f32 base_xp);
/* Raw skill XP (already scaled; no use mult / offset). */
void osk_skills_add_xp(OskPlayerSkills *s, int skill, f32 xp);
/* Training: `levels` whole levels (each counts for character XP, skill XP reset). */
void osk_skills_increment(OskPlayerSkills *s, int skill, int levels);
/* SetActorValue: base = v (clamped 0..100), skill XP reset, no character XP. */
void osk_skills_set_base(OskPlayerSkills *s, int skill, f32 v);
/* Mod/Damage/RestoreActorValue: modifier += delta. */
void osk_skills_mod(OskPlayerSkills *s, int skill, f32 delta);

f32 osk_skills_value(const OskPlayerSkills *s, int skill); /* base + modifier, >= 0 */
f32 osk_skills_base(const OskPlayerSkills *s, int skill);
f32 osk_skills_progress(const OskPlayerSkills *s, int skill); /* skill XP / needed, 0..1 (0 at 100) */
f32 osk_skills_level_progress(const OskPlayerSkills *s);      /* character XP / needed, 0..1 */

/* ---- save chunk 'SKIL' (OSKV container, engine/save). Absent (saves before T-SKILLS) = new character values for the
 * current race. Fields are appended in later versions; readers take the v1 prefix of a newer chunk. */
#define OSK_SKILLS_SAVE_CHUNK OSK_FOURCC('S', 'K', 'I', 'L')
#define OSK_SKILLS_SAVE_VERSION 1u
typedef struct OskSkillsSave {
    u32 version;                 /* OSK_SKILLS_SAVE_VERSION */
    u32 race;
    u32 level;
    f32 level_xp;
    f32 base[OSK_SKILL_COUNT];
    f32 mod[OSK_SKILL_COUNT];
    f32 xp[OSK_SKILL_COUNT];
    u8 boost[OSK_SKILL_COUNT];
    u16 pad;
    u32 uses, skill_ups, level_ups;
} OskSkillsSave;                 /* 264 B */
void osk_skills_save_fill(const OskPlayerSkills *s, OskSkillsSave *out);
/* Validates (version >= 1, size >= v1, finite values, level >= 1) and applies. Returns 1, 0 = rejected (unchanged). */
int osk_skills_save_apply(OskPlayerSkills *s, const void *chunk, u32 size);

#ifdef __cplusplus
}
#endif

#endif
