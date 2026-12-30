/* App glue for the player skills (T-SKILLS). See app_skills.h. */
#include "app/app_skills.h"

#include <stdio.h>
#include <string.h>

#include "app/app.h"
#include "core/log.h"
#include "game/blessings.h"
#include "game/rec_lookup.h"
#include "game/stats.h"
#include "quest/quest.h"
#include "core/say.h"

#define PLAYER_REF 0x14u

static struct {
    int ok;
    OskPlayerSkills s;
    u32 default_race;
    AppSkillsNotifyFn notify;
    char names[OSK_SKILL_COUNT][64];
    f32 sneak_rate;
    OskSkillUsage usage;     /* T-QUEST6: skill-use action GMSTs */
    OskSpeechGmst speech;
    OskRecLookup race;   /* RACE rows (resident; kept open so a race change never opens a table mid-game) */
    char fmt_pre[64], fmt_mid[64], fmt_post[64]; /* sSkillIncreased split at %s / %i */
} SK;

static void race_boosts(u32 race, u8 out[OSK_SKILL_COUNT]) {
    memset(out, 0, OSK_SKILL_COUNT);
    OskRecRace r;
    if (!race || !SK.race.ok) return;
    if (osk_rec_lookup_row(&SK.race, race, &r, sizeof r)) osk_skills_race_boosts(r.skill_boosts, out);
    else OSK_LOGW("skills: race %08x not in records (no skill boosts)", (unsigned)race);
}

/* "%s Increased to %i" -> prefix / middle / suffix (the data string is never used as a format). */
static void split_fmt(const char *f) {
    const char *a = f ? strstr(f, "%s") : NULL, *b = a ? strstr(a + 2, "%i") : NULL;
    if (!b && a) b = strstr(a + 2, "%d");
    if (!a || !b || strchr(b + 2, '%') || memchr(f, '%', (size_t)(a - f)) || memchr(a + 2, '%', (size_t)(b - a - 2))) {
        f = osk_say("%s Increased to %i");
        a = f;
        b = strstr(f, "%i");
    }
    snprintf(SK.fmt_pre, sizeof SK.fmt_pre, "%.*s", (int)(a - f), f);
    snprintf(SK.fmt_mid, sizeof SK.fmt_mid, "%.*s", (int)(b - a - 2), a + 2);
    snprintf(SK.fmt_post, sizeof SK.fmt_post, "%s", b + 2);
}

static void on_event(void *user, const OskSkillEvent *e) {
    (void)user;
    char text[192];
    snprintf(text, sizeof text, "%s%s%s%u%s", SK.fmt_pre, app_skills_name(e->skill), SK.fmt_mid, (unsigned)e->skill_level,
             SK.fmt_post);
    OSK_LOGI("skills: %s (level %u%s, meter %.2f -> %.2f)", text, (unsigned)(e->char_level + (e->leveled ? 1u : 0u)),
             e->leveled ? " LEVEL UP" : "", (double)e->meter_start, (double)e->meter_end);
    if (SK.notify) SK.notify(text, e);
}

void app_skills_init(u32 default_race, AppSkillsNotifyFn notify) {
    memset(&SK, 0, sizeof SK);
    osk_skills_init(&SK.s);
    SK.default_race = default_race;
    SK.notify = notify;
    osk_rec_lookup_open(&SK.race, OSK_FOURCC('R', 'A', 'C', 'E'));
    for (int k = 0; k < OSK_SKILL_COUNT; k++) snprintf(SK.names[k], sizeof SK.names[k], "%s", osk_av_skill_display[k]);
    const char *fmt = NULL;
    char gstr[64];
    OskRecLookup strp;
    int have_strp = osk_rec_lookup_open(&strp, OSK_FOURCC('S', 'T', 'R', 'P'));
    u32 curves = 0;
    OskRecLookup t;
    if (osk_rec_lookup_open(&t, OSK_FOURCC('A', 'V', 'I', 'F'))) {
        for (int k = 0; k < OSK_SKILL_COUNT; k++) {
            OskRecAvif a;
            if (!osk_rec_lookup_row(&t, (u32)(OSK_AV_FIRST_SKILL + k), &a, sizeof a)) continue;
            SK.s.curve[k].use_mult = a.use_mult;
            SK.s.curve[k].use_offset = a.use_offset;
            SK.s.curve[k].improve_mult = a.improve_mult;
            SK.s.curve[k].improve_offset = a.improve_offset;
            curves++;
            char nm[24];
            if (have_strp && a.name && osk_rec_lookup_str(&strp, a.name, nm, sizeof nm) && nm[0])
                snprintf(SK.names[k], sizeof SK.names[k], "%s", nm);
        }
        osk_rec_lookup_close(&t);
    }
    u32 gmsts = 0;
    osk_skill_usage_defaults(&SK.usage);
    osk_speech_defaults(&SK.speech);
    if (osk_rec_lookup_open(&t, OSK_FOURCC('G', 'L', 'O', 'B'))) {
        OskRecGlob gl;
        if (osk_rec_lookup_row(&t, 0x0010E725u /* SpeechSkillMult */, &gl, sizeof gl) && gl.value > 0.f) SK.usage.speech_mult = gl.value;
        osk_rec_lookup_close(&t);
    }
    if (osk_rec_lookup_open(&t, OSK_FOURCC('G', 'M', 'S', 'T'))) {
        static const char *const fn[4] = {"fSkillUseCurve", "fXPLevelUpBase", "fXPLevelUpMult", "fXPPerSkillRank"};
        f32 *dst[4] = {&SK.s.g.use_curve, &SK.s.g.level_up_base, &SK.s.g.level_up_mult, &SK.s.g.xp_per_rank};
        for (int i = 0; i < 4; i++) {
            OskRecGmst g;
            if (osk_rec_lookup_row(&t, osk_rec_edid_hash(fn[i]), &g, sizeof g) && g.type == 'f' && g.v.f > 0.f) {
                *dst[i] = g.v.f;
                gmsts++;
            }
        }
        OskRecGmst g;
        { /* T-QUEST6: skill-use action base values */
            static const char *const un[16] = {"fSkillUsageLockPickVeryEasy", "fSkillUsageLockPickEasy", "fSkillUsageLockPickAverage",
                                               "fSkillUsageLockPickHard", "fSkillUsageLockPickVeryHard", "fSkillUsageLockPickBroken",
                                               "fSneakAttackSkillUsageMelee", "fSneakAttackSkillUsageRanged", "fSkillUsageSneakPerSecond",
                                               "fTemperingSkillUseMult", "fDisenchantSkillUse", "fSkillUsageRechargeMult", "fSkillUsageSneakHidden",
                                               "fShieldBashSkillUseBase", "fWeaponBashSkillUseBase", "fPickpocketSkillUsesCurve"};
            f32 *ud[16] = {&SK.usage.lockpick[0], &SK.usage.lockpick[1], &SK.usage.lockpick[2], &SK.usage.lockpick[3],
                           &SK.usage.lockpick[4], &SK.usage.lockpick_broken, &SK.usage.sneak_attack, &SK.usage.sneak_attack_ranged,
                           &SK.usage.sneak_per_second, &SK.usage.tempering_mult, &SK.usage.disenchant, &SK.usage.recharge_mult,
                           &SK.usage.sneak_hidden, &SK.usage.bash_shield, &SK.usage.bash_weapon, &SK.usage.pickpocket_curve};
            for (int i = 0; i < 16; i++)
                if (osk_rec_lookup_row(&t, osk_rec_edid_hash(un[i]), &g, sizeof g) && g.type == 'f' && g.v.f > 0.f) {
                    *ud[i] = g.v.f;
                    gmsts++;
                }
        }
        {
            static const char *const sn[10] = {"fIntimidateConfidenceMultCowardly", "fIntimidateConfidenceMultCautious",
                                               "fIntimidateConfidenceMultAverage", "fIntimidateConfidenceMultBrave",
                                               "fIntimidateConfidenceMultFoolhardy", "fIntimidateSpeechcraftCurve",
                                               "fBribeScale", "fBribeNPCLevelMult", "fBribeSpeechcraftMult", "fBribeCostCurve"};
            f32 *sd[10] = {&SK.speech.intimidate_conf[0], &SK.speech.intimidate_conf[1], &SK.speech.intimidate_conf[2],
                           &SK.speech.intimidate_conf[3], &SK.speech.intimidate_conf[4], &SK.speech.intimidate_curve,
                           &SK.speech.bribe_scale, &SK.speech.bribe_npc_level, &SK.speech.bribe_speech, &SK.speech.bribe_curve};
            for (int i = 0; i < 10; i++)
                if (osk_rec_lookup_row(&t, osk_rec_edid_hash(sn[i]), &g, sizeof g) && g.type == 'f' && g.v.f >= 0.f) {
                    *sd[i] = g.v.f;
                    gmsts++;
                }
        }
        SK.sneak_rate = 0.625f;
        if (osk_rec_lookup_row(&t, osk_rec_edid_hash("fSkillUsageSneakPerSecond"), &g, sizeof g) && g.type == 'f' && g.v.f > 0.f)
            SK.sneak_rate = g.v.f;
        if (have_strp && osk_rec_lookup_row(&t, osk_rec_edid_hash("sSkillIncreased"), &g, sizeof g) && g.type == 's' &&
            osk_rec_lookup_str(&strp, g.v.s, gstr, sizeof gstr))
            fmt = gstr;
        osk_rec_lookup_close(&t);
    }
    if (have_strp) osk_rec_lookup_close(&strp);
    split_fmt(fmt);
    SK.s.on_event = on_event;
    SK.ok = 1;
    app_skills_new_game();
    OSK_LOGI("skills: %u/%d AVIF curves from records (%s), %u GMSTs (curve %.2f, level xp %.0f + %.0f L), race %08x: "
             "one-handed %.0f block %.0f sneak %.0f destruction %.0f restoration %.0f",
             curves, OSK_SKILL_COUNT, curves ? "AVSK" : "built-in Skyrim.esm values", gmsts, (double)SK.s.g.use_curve,
             (double)SK.s.g.level_up_base, (double)SK.s.g.level_up_mult, (unsigned)SK.s.race, (double)SK.s.base[0],
             (double)SK.s.base[3], (double)SK.s.base[9], (double)SK.s.base[14], (double)SK.s.base[16]);
}

void app_skills_shutdown(void) {
    if (SK.race.ok) osk_rec_lookup_close(&SK.race);
    SK.ok = 0;
}

OskPlayerSkills *app_skills(void) { return SK.ok ? &SK.s : NULL; }
const OskPlayerSkills *osk_app_player_skills(void) { return app_skills(); }

f32 app_skills_sneak_rate(void) { return SK.sneak_rate > 0.f ? SK.sneak_rate : 0.625f; }

const OskSkillUsage *app_skills_usage(void) { return &SK.usage; }

void app_skills_action(OskSkillAction a, f32 amount) {
    if (!SK.ok) return;
    f32 xp = osk_skills_action(&SK.s, &SK.usage, a, amount);
    if (xp > 0.f && a != OSK_SKA_SNEAK_UNSEEN)
        OSK_LOGI("skills: action %d (%.2f) -> %.1f skill XP", (int)a, (double)amount, (double)xp);
}

const OskSpeechGmst *app_skills_speech_gmst(void) { return &SK.speech; }

void app_skills_speech(OskSkillAction a) {
    if (a != OSK_SKA_PERSUADE && a != OSK_SKA_INTIMIDATE && a != OSK_SKA_BRIBE) return;
    app_skills_action(a, app_skill_value(OSK_AV_SPEECHCRAFT));
    osk_stat_record_speech((OskStatSpeech)(a - OSK_SKA_PERSUADE));
}

void app_skills_lockpick(int opened, u32 lock_level) {
    app_skills_action(opened ? OSK_SKA_LOCK_PICKED : OSK_SKA_LOCKPICK_BROKEN, (f32)(lock_level ? lock_level : 1u));
    if (opened) osk_stat_add("Locks Picked", 1);
}

void app_skills_form_perks(const OskBlessings *b, u32 events) {
    if (!b) return;
    u32 wolf = 0, lord = 0;
    for (u32 m = b->wolf_perks; m; m &= m - 1u) wolf++;
    for (u32 m = b->lord_perks; m; m &= m - 1u) lord++;
    osk_stat_max("NumWerewolfPerks", (s32)wolf);
    osk_stat_max("NumVampirePerks", (s32)lord);
    if (events & (OSK_BEV_WOLF_PERK | OSK_BEV_LORD_PERK))
        OSK_LOGI("skills: form perk point (werewolf %u free, %u of %u owned; vampire lord %u free, %u of %u owned)",
                 (unsigned)b->wolf_points, (unsigned)wolf, (unsigned)OSK_WP_COUNT, (unsigned)b->lord_points, (unsigned)lord,
                 (unsigned)OSK_LP_COUNT);
}

const char *app_skills_name(int k) { return k >= 0 && k < OSK_SKILL_COUNT ? SK.names[k] : ""; }

f32 app_skill_value(int av) {
    if (!SK.ok || !osk_av_is_skill(av)) return OSK_SKILL_START;
    return osk_skills_value(&SK.s, av - OSK_AV_FIRST_SKILL);
}

void app_skills_use(int av, f32 base_xp) {
    if (SK.ok && osk_av_is_skill(av)) osk_skills_use(&SK.s, av - OSK_AV_FIRST_SKILL, base_xp);
}

void app_skills_set_race(u32 race) {
    if (!SK.ok) return;
    if (!race) race = SK.default_race;
    if (race == SK.s.race) return;
    u8 b[OSK_SKILL_COUNT];
    race_boosts(race, b);
    osk_skills_set_race(&SK.s, race, b);
    OSK_LOGI("skills: race %08x boosts applied (one-handed %.0f block %.0f destruction %.0f)", (unsigned)race,
             (double)SK.s.base[0], (double)SK.s.base[3], (double)SK.s.base[14]);
}

void app_skills_new_game(void) {
    if (!SK.ok) return;
    u32 race = SK.s.race ? SK.s.race : SK.default_race;
    u8 b[OSK_SKILL_COUNT];
    race_boosts(race, b);
    osk_skills_new_character(&SK.s, race, b);
}

void app_skills_save(OskSaveWriter *w) {
    if (!SK.ok) return;
    OskSkillsSave v;
    osk_skills_save_fill(&SK.s, &v);
    osk_save_put(w, OSK_SKILLS_SAVE_CHUNK, OSK_SKILLS_SAVE_VERSION, &v, (u32)sizeof v);
    u32 pbuf[1u + OSK_SKILLS_MAX_PERKS + OSK_SKILL_COUNT];
    const u32 pb = osk_skills_perks_save_fill(&SK.s, pbuf, (u32)OSK_ARRAY_COUNT(pbuf));
    if (pb) osk_save_put(w, OSK_SKILLS_PERK_CHUNK, OSK_SKILLS_PERK_VERSION, pbuf, pb);
}

void app_skills_load(const OskSaveImage *img) {
    if (!SK.ok) return;
    u32 sz = 0;
    const void *p = osk_save_find(img, OSK_SKILLS_SAVE_CHUNK, &sz, NULL);
    if (p && osk_skills_save_apply(&SK.s, p, sz)) {
        SK.s.perk_count = 0;
        memset(SK.s.legendary, 0, sizeof SK.s.legendary);
        u32 psz = 0;
        const void *pp = osk_save_find(img, OSK_SKILLS_PERK_CHUNK, &psz, NULL);
        if (pp) osk_skills_perks_save_apply(&SK.s, pp, psz);
        OSK_LOGI("skills: loaded SKIL (level %u, %.0f/%.0f xp, race %08x, %u perks)", (unsigned)SK.s.level,
                 (double)SK.s.level_xp, (double)osk_skills_level_xp_needed(&SK.s), (unsigned)SK.s.race,
                 (unsigned)SK.s.perk_count);
        return;
    }
    if (p) OSK_LOGW("skills: SKIL chunk invalid (ignored): starting skills");
    app_skills_new_game(); /* saves before T-SKILLS: new character values for the loaded look's race */
}

/* ---- quest hooks (OskQuestAvFns) */
static AppLiveAvFns s_live;
void app_skills_live_av(AppLiveAvFns f) { s_live = f; }
void app_skills_souls(int set, f32 amount) {
    if (!SK.ok) return;
    const u32 was = SK.s.dragon_souls;
    const f32 n = set ? amount : (f32)was + amount;
    SK.s.dragon_souls = n > 0.f ? (u32)(n + 0.5f) : 0u;
    if (SK.s.dragon_souls == was) return;
    OSK_LOGI("skills: dragon souls %u -> %u", (unsigned)was, (unsigned)SK.s.dragon_souls);
    if (SK.s.dragon_souls > was) osk_stat_add("Dragon Souls Collected", (s32)(SK.s.dragon_souls - was));
    if (SK.s.dragon_souls > was && s_live.soul) s_live.soul();
}
static int q_get(void *user, u32 actor, int av, int base, f32 *out) {
    (void)user;
    if (av >= OSK_AV_IDX_HEALTH && av <= OSK_AV_IDX_STAMINA) return s_live.get && s_live.get(actor, av, base, out);
    if (actor != PLAYER_REF || !SK.ok) return 0;
    if (av == OSK_AV_DRAGON_SOULS) { *out = (f32)SK.s.dragon_souls; return 1; }
    if (!osk_av_is_skill(av)) return 0;
    int k = av - OSK_AV_FIRST_SKILL;
    *out = base ? osk_skills_base(&SK.s, k) : osk_skills_value(&SK.s, k);
    return 1;
}
static int q_set(void *user, u32 actor, int av, int op, f32 amount) {
    (void)user;
    if (av >= OSK_AV_IDX_HEALTH && av <= OSK_AV_IDX_STAMINA) return s_live.set && s_live.set(actor, av, op, amount);
    if (actor != PLAYER_REF || !SK.ok) return 0;
    if (av == OSK_AV_DRAGON_SOULS) { app_skills_souls(op == OSK_QAV_SET, amount); return 1; }
    if (!osk_av_is_skill(av)) return 0;
    int k = av - OSK_AV_FIRST_SKILL;
    if (op == OSK_QAV_SET) osk_skills_set_base(&SK.s, k, amount);
    else osk_skills_mod(&SK.s, k, amount);
    OSK_LOGI("skills: script %s %s %.1f -> %.1f", op == OSK_QAV_SET ? "set" : "mod", osk_av_names[av], (double)amount,
             (double)osk_skills_value(&SK.s, k));
    return 1;
}
static int q_skill(void *user, int av, int op, f32 amount) {
    (void)user;
    if (!SK.ok || !osk_av_is_skill(av)) return 0;
    int k = av - OSK_AV_FIRST_SKILL;
    if (op == OSK_QAV_INCREMENT) osk_skills_increment(&SK.s, k, (int)amount);
    else osk_skills_use(&SK.s, k, amount);
    OSK_LOGI("skills: script %s %s %.1f -> %.0f", op == OSK_QAV_INCREMENT ? "IncrementSkill" : "AdvanceSkill",
             osk_av_names[av], (double)amount, (double)osk_skills_base(&SK.s, k));
    return 1;
}
static s32 q_level(void *user, u32 actor) {
    (void)user;
    return actor == PLAYER_REF && SK.ok ? (s32)SK.s.level : -1;
}
static f32 q_extra(void *user, u32 actor, int av, int base) {
    (void)user;
    return s_live.extra ? s_live.extra(actor, av, base) : 0.f;
}

void app_skills_quest_hook(struct OskQuestSys *qs) {
    if (!qs) return;
    OskQuestAvFns f = {q_get, q_set, q_skill, q_level, NULL, q_extra};
    osk_quest_sys_set_av_fns(qs, &f);
}
