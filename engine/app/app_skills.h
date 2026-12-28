/* App glue for engine/game/skills (T-SKILLS), internal to engine/app: the one player skill set.
 *   init:     curves from records.osk ('AVIF' AVSK; built-in Skyrim.esm values without the table), GMSTs
 *             (fSkillUseCurve, fXPLevelUpBase, fXPLevelUpMult, fXPPerSkillRank, sSkillIncreased), the player race's
 *             RACE skill boosts (the race-menu look's race, else Nord).
 *   events:   app.c / app_magic.c report uses (app_skills_use); each increase queues the HUD skill notification
 *             through the callback app.c installs (it owns the HUD).
 *   readers:  combat (One-Handed, Block), magic (the five schools), stealth (Sneak), the Skills menu (OskUiContext.skills)
 *             and the quest module (OskQuestAvFns: GetActorValue / SetActorValue / AdvanceSkill / IncrementSkill /
 *             GetLevel and the matching conditions) read app_skills().
 *   save:     'SKIL' chunk; absent = new character values for the current race. */
#ifndef OSK_APP_SKILLS_H
#define OSK_APP_SKILLS_H

#include "game/skills.h"
#include "save/save.h"

struct OskQuestSys;

/* text = "<Skill> Increased to <N>" (GMST sSkillIncreased), e = the increase. */
typedef void (*AppSkillsNotifyFn)(const char *text, const OskSkillEvent *e);

void app_skills_init(u32 default_race, AppSkillsNotifyFn notify);
void app_skills_shutdown(void);
OskPlayerSkills *app_skills(void);
/* Value (base + modifier) of an actor value index that is a skill; 15 for other indices before init. */
f32 app_skill_value(int av);
/* A use of skill `av` worth `base_xp` (Skyrim's per-action base). */
void app_skills_use(int av, f32 base_xp);
/* Race menu: the player's race changed (0 = the default race). */
void app_skills_set_race(u32 race);
/* New game: new character values for the current race. */
void app_skills_new_game(void);
void app_skills_save(OskSaveWriter *w);
void app_skills_load(const OskSaveImage *img);
/* Health, Magicka and Stamina (actor values 24..26) as scripts read and change them: the numbers the fight uses (app.c).
 * 0: there are none for this actor now, and the quest module keeps its own. */
typedef struct AppLiveAvFns {
    int (*get)(u32 actor, int av, int base, f32 *out);
    int (*set)(u32 actor, int av, int op, f32 amount);
    f32 (*extra)(u32 actor, int av, int base); /* OskQuestAvFns.extra */
    void (*soul)(void); /* the player has a dragon soul more, wherever it came from */
} AppLiveAvFns;
void app_skills_live_av(AppLiveAvFns f);
/* The player's dragon souls, set or changed by `amount`. */
void app_skills_souls(int set, f32 amount);
/* Installs the actor value hooks on a (new) quest system. */
void app_skills_quest_hook(struct OskQuestSys *qs);
/* fSkillUsageSneakPerSecond (0.625): Sneak base XP per second sneaking unseen. */
f32 app_skills_sneak_rate(void);
/* T-QUEST6: a skill-use action (game/skills.h OskSkillAction) with the Skyrim.esm GMST base values from records. */
void app_skills_action(OskSkillAction a, f32 amount);
const OskSkillUsage *app_skills_usage(void);
/* A persuasion, threat or bribe that worked and that no dialogue script rewarded: Speech XP and the statistic. */
void app_skills_speech(OskSkillAction a);
const OskSpeechGmst *app_skills_speech_gmst(void);
/* A broken pick / an opened lock (level 1, 25, 50, 75, 100): Lockpicking XP and "Locks Picked". */
void app_skills_lockpick(int opened, u32 lock_level);
/* Beast Form and Vampire Lord trees: keeps "NumWerewolfPerks" / "NumVampirePerks" (the statistics the achievements
 * read) and logs an earned point (events: osk_blessings_take_events). */
struct OskBlessings;
void app_skills_form_perks(const struct OskBlessings *b, u32 events);
/* Display name of skill k (0..17): AVIF FULL from records, else English. */
const char *app_skills_name(int k);

#endif
