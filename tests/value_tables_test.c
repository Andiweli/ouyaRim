/* What the player gets for what he does, case by case, against tests/value_reference.inc: worked out from the original's
 * records by scripts/value_reference.py, which knows nothing of the engine. The cases that need the converted records
 * (spells, races, ingredients) run where $OSK_REAL_DATA, $OSK_DATA or ~/OpenSK-Vita-data has a records.osk, and are
 * left out elsewhere. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "asset/pak.h"
#include "game/combat_perks.h"
#include "game/crime.h"
#include "game/play_perks.h"
#include "game/skills.h"
#include "game/stealth.h"
#include "inventory/inventory.h"
#include "magic/magic_data.h"
#include "quest/quest.h"
#include "quest/quest_internal.h"
#include "game/player_combat.h"
#include "ui/ui_swf_int.h"
#include "game_test.h"

typedef struct Ref { const char *what, *name; double in[8], want; } Ref;
static const Ref kRef[] = {
#include "value_reference.inc"
};

static OskMagicData s_magic;
static OskRecLookup s_race, s_weap, s_armo;
static f32 s_lock_level;
static int s_data;
static f32 s_learnt;
static void learnt(int av, f32 xp) { s_learnt = av == OSK_AV_ALCHEMY ? xp : -1.f; }

/* The perk entries of somebody with the perks and actor values a case names ("babe4 79343 96=40"), asked with the engine's own
 * conditions (the quest module on the converted records) as the game does (engine/app/app_perks.inc.h). */
enum { PLAYER = 0x14, SOMEBODY = 0x1A66C, INNATE1 = 0xCF788, INNATE2 = 0xA725C, SPRINT_KIND = 0x914E6 };
static OskPerkOwner s_owner;
static OskPerkActive s_act[256];
static u32 s_ids[64], s_kind, s_dual;
static f32 s_av[OSK_AV_TOTAL];
static int cond(void *u, const OskRecCond *c, u32 subject) {
    (void)u;
    if (c->func == 286) return c->value.f == 1.f; /* IsSneaking */
    /* what the fight and the lock answer in the game: IsSprinting, IsBlocking, GetEquippedItemType, GetLockLevel */
    const f32 v = c->func == 568 ? (f32)(s_kind == SPRINT_KIND) : c->func == 569 ? 1.f : c->func == 597 ? (f32)s_dual : s_lock_level, x = c->value.f;
    if (c->func == 568 || c->func == 569 || c->func == 597 || c->func == 65)
        return c->op == OSK_COND_EQ ? v == x : c->op == OSK_COND_NE ? v != x : c->op == OSK_COND_GT ? v > x : c->op == OSK_COND_GE ? v >= x : c->op == OSK_COND_LT ? v < x : v <= x;
    OskCondEntry e;
    memset(&e, 0, sizeof e);
    e.skill = -1, e.attack_type = s_kind;
    OskCondCtx ctx = {0, subject ? subject : PLAYER, 0, NULL, 0, 0, 0, &e};
    return osk_quest_cond_eval_list(osk_quest_app_sys(), c, 1, &ctx);
}
static f32 actor_value(void *u, u32 who, int av) { (void)u, (void)who; return av >= 0 && av < OSK_AV_TOTAL ? s_av[av] : 0.f; }
static const OskPerkFns kFns = {cond, actor_value, NULL, NULL, NULL, NULL, NULL};
static u32 s_given[16], s_ngiven;
static int with_perks(const char *text, int npc) {
    OskQuestSys *qs = osk_quest_app_sys();
    const u32 innate[2] = {INNATE1, INNATE2};
    if (!qs || !osk_perk_table()) return 0;
    for (u32 i = 0; i < s_ngiven; i++) osk_quest_player_perk_gone(qs, s_given[i]);
    s_ngiven = 0;
    memset(s_av, 0, sizeof s_av);
    osk_perks_init(&s_owner, PLAYER, osk_perk_table(), &kFns, s_act, OSK_ARRAY_COUNT(s_act), s_ids, OSK_ARRAY_COUNT(s_ids));
    for (u32 i = 0; !npc && i < 2; i++) osk_perks_add(&s_owner, innate[i], 1);
    for (char *end; *text; text = end) {
        while (*text == ' ') text++;
        const char *eq = strchr(text, '='), *sp = strchr(text, ' ');
        if (eq && (!sp || eq < sp)) {
            const int av = atoi(text);
            s_av[av] = strtof(eq + 1, &end);
        } else {
            const u32 perk = (u32)strtoul(text, &end, 16);
            if (end == text) break;
            osk_quest_player_perk(qs, perk, 1); /* (HasPerk: a stronger rank takes the weaker one's place) */
            osk_perks_add(&s_owner, perk, 1);
            if (s_ngiven < OSK_ARRAY_COUNT(s_given)) s_given[s_ngiven++] = perk;
        }
    }
    return 1;
}
static f32 blow_value(const Ref *r) {
    static const u32 kinds[6] = {0, 0x914E5, 0x914E6, 0x914E7, 0x914E8, 0x914E5};
    const double *in = r->in;
    OskCombatGmst g;
    OskRecWeap w;
    OskBlow b;
    OskHit h;
    OskDefense d;
    OskActorValues v;
    osk_combat_gmst_defaults(&g);
    if (!osk_rec_lookup_row(&s_weap, (u32)in[0], &w, sizeof w)) return -1.f;
    s_kind = kinds[(int)in[3]], s_dual = in[3] == 5.;
    memset(&b, 0, sizeof b), memset(&h, 0, sizeof h), memset(&d, 0, sizeof d);
    b.attacker = &s_owner, b.attacker_ref = PLAYER, b.target_ref = SOMEBODY, b.weapon = (u32)in[0], b.anim_type = w.anim_type, b.crit_chance_mult = w.crit_mult, b.sneak_attack = in[4] != 0.;
    h.kind = w.anim_type == 7 ? OSK_HIT_ARROW : OSK_HIT_MELEE;
    h.weapon_damage = (f32)w.damage, h.skill = (f32)in[1], h.npc_attacker = in[2] != 0., h.crit_damage = (f32)w.crit_damage, h.crit_exact = 1;
    h.power = s_kind != 0, h.power_mult = osk_pcombat_power_damage_mult(s_dual ? OSK_PATK_DUAL : OSK_PATK_STANDING);
    d.armor_rating = (f32)in[5], d.armor_pieces = (u8)in[6];
    osk_cperk_prepare_hit(&b, &h, &d, &g);
    if (!strcmp(r->what, "crit_chance")) return h.crit_chance;
    if (!strcmp(r->what, "crit_damage")) return h.crit_damage;
    h.crit_chance = 0.f;
    osk_av_init(&v, 1e6f, 1e6f, 1e6f);
    return osk_combat_resolve(&h, &d, &v, &g).damage;
}

/* 1 = *got is the engine's answer; 0 = needs the records; -1 = nobody answers this kind */
static int engine_value(const Ref *r, double *got) {
    const double *in = r->in;
    const int k = (int)in[0];
    OskPlayerSkills s;
    osk_skills_init(&s);
    OskSkillUsage u;
    osk_skill_usage_defaults(&u);
    f32 xp = 0.f;
#define IS(name) (!strcmp(r->what, name))
    if (IS("curve")) {
        const OskSkillCurve *c = &s.curve[k];
        const f32 v[4] = {c->use_mult, c->use_offset, c->improve_mult, c->improve_offset};
        *got = (double)v[(int)in[1]];
    } else if (IS("need")) {
        osk_skills_set_base(&s, k, (f32)in[1]);
        *got = (double)osk_skills_xp_needed(&s, k);
    } else if (IS("uses")) {
        int n = 0;
        for (; n < 1000000 && osk_skills_base(&s, k) < (f32)in[2]; n++) osk_skills_use(&s, k, (f32)in[1]);
        *got = n;
    } else if (IS("level")) {
        double sum = 0.;
        for (u32 l = 1; l <= (u32)k; l++) sum += (double)osk_skills_char_xp_for_level(&s.g, l);
        *got = sum;
    } else if (IS("leveled")) {
        for (int i = 0; i < k; i++)
            while (osk_skills_base(&s, i) < (f32)in[1]) osk_skills_add_xp(&s, i, osk_skills_xp_needed(&s, i));
        while (osk_skills_level_waiting(&s) && osk_skills_level_up(&s, 0)) {}
        *got = s.level;
    } else if (IS("training")) {
        *got = ui_train_cost((f32)in[0]);
    } else if (IS("lock_xp")) {
        osk_skill_action_base(&u, OSK_SKA_LOCK_PICKED, (f32)in[0], &xp), *got = (double)xp;
    } else if (IS("pickpocket_xp")) {
        osk_skill_action_base(&u, OSK_SKA_PICKPOCKET, (f32)in[0], &xp), *got = (double)xp;
    } else if (IS("make_xp")) {
        *got = (double)ui_smith_make_xp((s32)in[0], (u32)in[1]);
    } else if (IS("temper_xp")) {
        *got = (double)ui_smith_improve_xp((s32)in[0], (f32)in[1], (f32)in[2]);
    } else if (IS("struck")) {
        *got = osk_skills_hit_taken_av(0, (u32)in[0], (u32)in[1], (u32)in[2]);
    } else if (IS("race")) {
        OskRecRace row;
        u8 b[OSK_SKILL_COUNT];
        if (!s_data) return 0;
        if (!osk_rec_lookup_row(&s_race, (u32)in[0], &row, sizeof row)) return -1;
        osk_skills_race_boosts(row.skill_boosts, b);
        osk_skills_set_race(&s, (u32)in[0], b);
        *got = (double)osk_skills_base(&s, (int)in[1]);
    } else if (IS("spell_cost") || IS("spell_time") || IS("spell_xp")) {
        OskMagicSpell sp;
        if (!s_data) return 0;
        if (!osk_magic_load_spell(&s_magic, (u32)in[0], &sp)) return -1;
        *got = 0.;
        for (u32 i = 0; i < sp.effect_count; i++) *got += (double)sp.effects[i].xp;
        if (IS("spell_cost")) *got = (double)sp.base_cost;
        if (IS("spell_time")) *got = (double)sp.charge_time;
    } else if (IS("eaten_xp")) {
        if (!s_data) return 0;
        s_learnt = -1.f;
        osk_inv_add(osk_inv_player(), (u32)in[0], 1, 0);
        if (osk_inv_use((u32)in[0]) != OSK_OK) return -1;
        *got = (double)s_learnt;
    } else if (IS("blow") || IS("crit_chance") || IS("crit_damage")) {
        if (!s_data || !with_perks(r->name, in[2] != 0.)) return 0;
        *got = (double)blow_value(r);
    } else if (IS("blocked")) {
        if (!s_data || !with_perks(r->name, 0)) return 0;
        OskCombatGmst g;
        osk_combat_gmst_defaults(&g);
        *got = (double)osk_cperk_block_fraction(&s_owner, osk_combat_block_fraction_ex((f32)in[2], (int)in[0], (f32)in[1], 0.f, 1.f, (int)in[3], &g), &g);
    } else if (IS("lock_width")) {
        OskLockPerks p;
        if (!s_data || !with_perks(r->name, 0)) return 0;
        s_lock_level = (f32)in[2];
        osk_pperk_lock(&s_owner, SOMEBODY, &p);
        *got = (double)ui_lock_tuning((int)in[0], (f32)in[1], p.sweet_spot_mult, 0).sweet;
    } else if (IS("pickpocket")) {
        OskPickpocketParams p;
        if (!s_data || !with_perks(r->name, 0)) return 0;
        memset(&p, 0, sizeof p);
        p.player_skill = (f32)in[0], p.target_skill = (f32)in[1], p.item_value = (f32)in[2], p.item_weight = (f32)in[3];
        *got = (double)osk_crime_pickpocket_chance_ex(&p, NULL, &s_owner, SOMEBODY, 0x12EB7u);
    } else if (IS("buy") || IS("sell")) {
        f32 buy, sell;
        if (!s_data || !with_perks(r->name, 0)) return 0;
        osk_merchant_prices((f32)in[0], &s_owner, SOMEBODY, &buy, &sell);
        *got = IS("buy") ? (double)buy : (double)sell;
    } else if (IS("temper")) {
        if (!s_data || !with_perks(r->name, 0)) return 0;
        *got = osk_pperk_temper(&s_owner, (u32)in[0], (f32)in[1], (u32)in[2]);
    } else if (IS("enchant")) {
        if (!s_data || !with_perks(r->name, 0)) return 0;
        *got = (double)osk_pperk_enchant_power(&s_owner, 0, 0, (f32)in[0], 1.f);
    } else if (IS("brew")) {
        if (!s_data || !with_perks(r->name, 0)) return 0;
        *got = (double)osk_pperk_alchemy_power(&s_owner, (f32)in[0]);
    } else if (IS("worn")) {
        OskCombatGmst g;
        OskRecArmo a;
        if (!s_data || !with_perks(r->name, 0)) return 0;
        if (!osk_rec_lookup_row(&s_armo, (u32)in[0], &a, sizeof a)) return -1;
        osk_combat_gmst_defaults(&g);
        *got = (double)(osk_cperk_armor_rating(&s_owner, (u32)in[0], a.armor_rating) * osk_combat_armor_skill_factor((f32)in[1], 0, &g));
    } else if (IS("person")) { /* level, health, magicka, stamina, and all skills in one sum */
        OskQuestSys *qs = osk_quest_app_sys();
        const OskRecNpc *n = qs ? (const OskRecNpc *)osk_rec_find(qs->t.npc, (u32)in[0]) : NULL;
        OskQuestActorStats st;
        memset(&st, 0, sizeof st);
        if (!n || !osk_q_npc_stats(qs, n, NULL, (s32)in[1], &st)) return 0;
        const f32 v[4] = {(f32)st.level, st.health, st.magicka, st.stamina};
        if (in[2] < 4.) { *got = (double)v[(int)in[2]]; return 1; }
        *got = 0.;
        for (int i = 0; i < 18; i++) *got += (double)st.skill[i] * (i + 1);
    } else if (IS("move")) { /* on the way, once up to speed */
        static OskCollisionWorld *w;
        static OskGameSettings g;
        const int b = (int)in[0], way = (int)in[1];
        if (!w) w = test_world(), test_floor(w, -3000, -3000, 3000, 3000, 0), osk_game_settings_defaults(&g);
        OskPlayer p;
        osk_player_init(&p, &g, (const f32[3]){0, 0, 0}, 0.f);
        if (b & 1) return 0; /* (tests/game_player.c swims) */
        p.blocking = (b & 2) != 0, p.perk_block_runner = (b & 4) != 0, p.bow_drawn = (b & 8) != 0, p.perk_ranger = (b & 16) != 0;
        p.attacking = (u8)(b & 64 ? b & 128 ? 2 : 1 : 0), p.holds = b & 256 ? OSK_MOVE_1H : b & 512 ? OSK_MOVE_MAGIC : 0;
        p.weapon_drawn = (b & 1024) != 0, p.equip_weight = (f32)in[2];
        OskInput go = {0};
        (way < 4 ? (go.lx = way < 2 ? -1.f : 1.f) : (go.ly = way < 6 ? -1.f : 1.f));
        g.btn_walk = 1u << 30, go.buttons = way & 1 ? 0u : g.btn_walk;
        if (b & 32) p.sneaking = 1;
        for (int i = 0; i < 60; i++) osk_player_update(&p, &go, 1.f / 60, w);
        *got = hypot((double)p.vel[0], (double)p.vel[1]);
    } else if (IS("weapon_noise")) {
        OskRecWeap w;
        if (!s_data || !osk_rec_lookup_row(&s_weap, (u32)in[0], &w, sizeof w) || !w.sound_level) return 0; /* (tables from before records v12) */
        *got = w.sound_level - 1;
    } else if (IS("muffle")) {
        if (!s_data) return 0;
        OskInvEnchBonuses b;
        osk_inv_clear(osk_inv_player());
        osk_inv_add(osk_inv_player(), (u32)in[0], 1, 0);
        osk_inv_equip((u32)in[0], 1);
        osk_inv_total_bonuses(&b);
        *got = (double)b.muffle;
        osk_inv_clear(osk_inv_player());
    } else if (IS("detect")) {
        enum { SNEAKS = 1, MOVES = 2, RUNS = 4, OUTSIDE = 8, LINE = 16, VIEW = 32, ASLEEP = 64, ELSEWHERE = 128, NIGHT_EYE = 256, FLIES = 512, UNSEEN = 1024, HERO = 2048, HALF_BLIND = 4096, BIG = 8192 };
        const u32 f = (u32)in[7];
        if (f & HERO && !with_perks(r->name, 0)) return 0;
        OskStealthGmst g;
        OskStealthHider h;
        OskStealthWatcher w;
        osk_stealth_gmst_defaults(&g);
        memset(&h, 0, sizeof h), memset(&w, 0, sizeof w);
        h.light = (f32)in[1], h.ambient = 40.f, h.skill = (f32)in[2], h.weight = (f32)in[3], h.action = (f32)in[4], h.noise = (f32)in[6];
        h.sneaking = (f & SNEAKS) != 0, h.moving = (f & MOVES) != 0, h.running = (f & RUNS) != 0, h.exterior = (f & OUTSIDE) != 0;
        h.invisible = (f & UNSEEN) != 0, h.player = (f & HERO) != 0, h.size = f & BIG ? 2 : 1, h.perks = f & HERO ? &s_owner : NULL;
        w.ref = SOMEBODY, w.skill = (f32)in[5], w.sleeping = (f & ASLEEP) != 0, w.other_fight = (f & ELSEWHERE) != 0;
        w.night_eye = (f & NIGHT_EYE) != 0, w.flying = (f & FLIES) != 0, w.blindness = f & HALF_BLIND ? 50.f : 0.f;
        *got = (double)osk_stealth_score(&g, &h, &w, (f32)in[0], (f & LINE) != 0, (f & VIEW) != 0, NULL);
    } else return -1;
    return 1;
}

int main(void) {
    char path[512];
    const char *e = getenv("OSK_REAL_DATA");
    if (!e || !*e) e = getenv("OSK_DATA");  /* what the rest of the suite is told, so one variable is enough */
    const char *home = getenv("HOME");
    if (e && *e) snprintf(path, sizeof path, "%s/records.osk", e);
    else snprintf(path, sizeof path, "%s/OpenSK-Vita-data/records.osk", home ? home : ".");
    OskPak *pak = osk_pak_mount(path);
    s_data = pak && osk_magic_data_open(&s_magic) && osk_rec_lookup_open(&s_race, OSK_FOURCC('R', 'A', 'C', 'E')) && osk_items_init() == OSK_OK;
    osk_inv_set_learnt_fn(learnt);
    if (s_data) { /* the conditions of perk entries */
        OskQuestAppConfig qc;
        osk_quest_app_default_config(&qc);
        path[strlen(path) - strlen("records.osk")] = 0;
        qc.data_root = path, qc.start_game_quests = 0;
        osk_rec_lookup_open(&s_weap, OSK_FOURCC('W', 'E', 'A', 'P')), osk_rec_lookup_open(&s_armo, OSK_FOURCC('A', 'R', 'M', 'O'));
        if (osk_quest_init(&qc) != OSK_OK) printf("value_tables_test: no quest data\n");
    }
    u32 bad = 0, ran = 0, left = 0;
    for (size_t i = 0; i < OSK_ARRAY_COUNT(kRef); i++) {
        const Ref *r = &kRef[i];
        double got = -1e9;
        const int has = engine_value(r, &got);
        if (!has) { left++; continue; }
        ran++;
        /* counts of blows: one more or less in a thousand is rounding; the rest to a float's five digits */
        const double slack = !strcmp(r->what, "uses") ? 1. + r->want * 0.001 : 1e-4 + fabs(r->want) * 2e-5;
        /* Dragonborn's own MGEF for Flames costs 2.5 instead of 1.5 (the reference is the game without it) */
        if (has > 0 && !strncmp(r->what, "spell_", 6) && !strcmp(r->name, "Flames") && fabs(got - 24.622888) < 1e-3) continue;
        if (has < 0 || !(fabs(got - r->want) <= slack)) {
            if (bad++ < 60) printf("%s %s (%g, %g, %g): %s %g, Skyrim %g\n", r->what, r->name, r->in[0], r->in[1], r->in[2], has < 0 ? "no answer" : "engine", got, r->want);
        }
    }
    if (s_data) osk_quest_shutdown();
    printf("value_tables_test: %u cases, %u wrong, %u left out%s\n", (unsigned)ran, (unsigned)bad, (unsigned)left, left ? " (no records.osk, or an older one)" : "");
    if (pak) osk_pak_unmount(pak);
    return bad != 0;
}
