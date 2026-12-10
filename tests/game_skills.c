/* T-SKILLS: engine/game/skills (pure logic). Starting values per race, the skill XP curve and the character level-up
 * against the UESP formulas, skill caps, script set/mod, and the 'SKIL' save chunk through the real OSKV container
 * (round trip, saves without the chunk, corrupt / short / newer chunks). No Bethesda data: the race boosts are the
 * published RACE DATA boosts (UESP Skyrim:Races) written as raw bytes. */
#include "game_test.h"
#include "game/skills.h"
#include "save/save.h"

/* RACE DATA @0: 7 x (actor value, boost), 255 = unused */
static const u8 kNord[14] = {7, 10, 6, 5, 9, 5, 10, 5, 17, 5, 12, 5, 255, 0};
static const u8 kBreton[14] = {19, 10, 21, 5, 22, 5, 17, 5, 16, 5, 18, 5, 255, 0};
static const u8 kHighElf[14] = {21, 10, 18, 5, 19, 5, 20, 5, 22, 5, 23, 5, 255, 0};

enum { ONE = 0, TWO = 1, ARCH = 2, BLOCK = 3, SMITH = 4, HEAVY = 5, LIGHT = 6, LOCK = 8, SNEAK = 9, ALCH = 10, SPEECH = 11,
       ALT = 12, CONJ = 13, DEST = 14, ILL = 15, RESTO = 16, ENCH = 17 };

static OskSkillEvent g_ev[64];
static int g_nev;
static void on_ev(void *user, const OskSkillEvent *e) {
    (void)user;
    if (g_nev < 64) g_ev[g_nev] = *e;
    g_nev++;
}

static void make(OskPlayerSkills *s, u32 race, const u8 *data) {
    u8 b[OSK_SKILL_COUNT];
    osk_skills_init(s);
    osk_skills_race_boosts(data, b);
    osk_skills_new_character(s, race, b);
    s->on_event = on_ev;
    g_nev = 0;
}

static void test_start_values(void) {
    OskPlayerSkills s;
    make(&s, 0x13746, kNord);
    for (int k = 0; k < OSK_SKILL_COUNT; k++) {
        f32 want = k == TWO ? 25.f : (k == ONE || k == BLOCK || k == LIGHT || k == SPEECH || k == SMITH) ? 20.f : 15.f;
        CHECK_NEAR(osk_skills_base(&s, k), want, 0);
        CHECK_NEAR(osk_skills_value(&s, k), want, 0);
        CHECK_NEAR(osk_skills_progress(&s, k), 0, 0);
    }
    CHECK(s.level == 1 && s.level_xp == 0.f && s.race == 0x13746);
    make(&s, 0x13741, kBreton);
    CHECK_NEAR(osk_skills_base(&s, CONJ), 25, 0);
    CHECK_NEAR(osk_skills_base(&s, ILL), 20, 0);
    CHECK_NEAR(osk_skills_base(&s, RESTO), 20, 0);
    CHECK_NEAR(osk_skills_base(&s, ALCH), 20, 0);
    CHECK_NEAR(osk_skills_base(&s, TWO), 15, 0);
    make(&s, 0x13743, kHighElf);
    CHECK_NEAR(osk_skills_base(&s, ILL), 25, 0);
    CHECK_NEAR(osk_skills_base(&s, ENCH), 20, 0);
    CHECK_NEAR(osk_skills_base(&s, ONE), 15, 0);
    /* no race data: all 15 */
    osk_skills_init(&s);
    for (int k = 0; k < OSK_SKILL_COUNT; k++) CHECK_NEAR(osk_skills_base(&s, k), 15, 0);
    /* race change (race menu): boosts swapped, progress kept */
    make(&s, 0x13746, kNord);
    osk_skills_increment(&s, DEST, 3); /* 15 -> 18 */
    u8 b[OSK_SKILL_COUNT];
    osk_skills_race_boosts(kHighElf, b);
    osk_skills_set_race(&s, 0x13743, b);
    CHECK_NEAR(osk_skills_base(&s, DEST), 23, 0);  /* 18 + 5 */
    CHECK_NEAR(osk_skills_base(&s, TWO), 15, 0);   /* 25 - 10 */
    CHECK_NEAR(osk_skills_base(&s, ILL), 25, 0);
    CHECK(s.race == 0x13743 && s.level == 1);
}

static void test_curve(void) {
    OskSkillCurve c[OSK_SKILL_COUNT];
    OskSkillGmst g;
    osk_skills_defaults(c, &g);
    CHECK_NEAR(g.use_curve, 1.95, 1e-6);
    CHECK_NEAR(osk_skills_char_xp_for_level(&g, 1), 100, 0);   /* fXPLevelUpBase 75 + 1 x fXPLevelUpMult 25 */
    CHECK_NEAR(osk_skills_char_xp_for_level(&g, 10), 325, 0);
    for (int k = 0; k < OSK_SKILL_COUNT; k++)
        for (int lv = 15; lv <= 99; lv += 7)
            CHECK_NEAR(osk_skill_xp_for_level(&c[k], (f32)lv, 1.95f),
                       c[k].improve_mult * pow(lv, 1.95) + c[k].improve_offset, 1e-3 * pow(lv, 1.95) + 1e-3);
    /* AVSK values of Skyrim.esm (osk-records AVIF report) */
    CHECK_NEAR(c[ONE].use_mult, 6.3, 1e-6);
    CHECK_NEAR(c[ENCH].improve_offset, 170, 0);
    CHECK_NEAR(c[DEST].use_mult, 1.35, 1e-6);

    /* one-handed hits with the iron sword (WEAP damage 7): 7 x 6.3 = 44.1 skill XP per hit */
    OskPlayerSkills s;
    make(&s, 0x13746, kNord);
    f32 need = 2.f * powf(20.f, 1.95f);
    int hits_expected = (int)ceilf(need / (7.f * 6.3f));
    int hits = 0;
    while (g_nev == 0 && hits < 1000) {
        CHECK_NEAR(osk_skills_use(&s, ONE, 7.f), 44.1, 1e-4);
        hits++;
    }
    CHECK(hits == hits_expected);
    CHECK(g_nev == 1 && g_ev[0].skill == ONE && g_ev[0].skill_level == 21 && !g_ev[0].leveled && !g_ev[0].trained);
    CHECK_NEAR(s.xp[ONE], hits * 44.1f - need, 1e-2);
    CHECK_NEAR(s.level_xp, 21, 0); /* a skill rising to L gives L character XP */
    CHECK_NEAR(g_ev[0].meter_start, 0, 0);
    CHECK_NEAR(g_ev[0].meter_end, 0.21, 1e-6);
    /* use offset (Lockpicking: 45 x base + 10) */
    CHECK_NEAR(osk_skills_use(&s, LOCK, 1.f), 1.f * c[LOCK].use_mult + c[LOCK].use_offset, 1e-4);
    CHECK_NEAR(c[LOCK].use_offset, 10, 0);

    /* character level: 16, 17, 18, 19, 20 = 90 XP; 21 -> 111 >= 100: level 2 with 11 left (needs 125 next) */
    make(&s, 0, NULL);
    for (int i = 0; i < 5; i++) osk_skills_increment(&s, ARCH, 1);
    CHECK(s.level == 1 && g_nev == 5 && !g_ev[4].leveled);
    CHECK_NEAR(s.level_xp, 90, 0);
    CHECK_NEAR(osk_skills_level_progress(&s), 0.9, 1e-6);
    osk_skills_increment(&s, ARCH, 1);
    CHECK(s.level == 1 && g_nev == 6 && osk_skills_level_waiting(&s));
    CHECK(g_ev[5].leveled && g_ev[5].trained && g_ev[5].char_level == 1 && g_ev[5].skill_level == 21);
    CHECK_NEAR(g_ev[5].meter_start, 0.9, 1e-6);
    CHECK_NEAR(g_ev[5].meter_end, 1, 0);
    osk_skills_increment(&s, SNEAK, 1);
    CHECK(!g_ev[6].leveled && g_ev[6].meter_start == 1.f); /* already waiting */
    CHECK_NEAR(s.level_xp, 127, 0);
    CHECK(!osk_skills_level_up(&s, 3) && osk_skills_level_up(&s, 2) && s.level == 2 && s.level_ups == 1 && s.perk_points == 1 && s.attribute_ups[2] == 1);
    CHECK(!osk_skills_level_waiting(&s) && !osk_skills_level_up(&s, 0));
    s.level_xp -= 16;
    CHECK_NEAR(s.level_xp, 11, 0);
    CHECK_NEAR(osk_skills_level_xp_needed(&s), 125, 0);
    CHECK(s.xp[ARCH] == 0.f);
    /* a big AdvanceSkill-style use crosses several levels, one event each */
    make(&s, 0, NULL);
    f32 total = 0.f;
    for (int lv = 15; lv < 18; lv++) total += 2.f * powf((f32)lv, 1.95f);
    osk_skills_add_xp(&s, ALT, total + 1.f);
    CHECK(g_nev == 3 && s.base[ALT] == 18.f);
    CHECK_NEAR(s.xp[ALT], 1, 1e-2);
    /* cap at 100 */
    osk_skills_set_base(&s, ALT, 99.f);
    osk_skills_add_xp(&s, ALT, 1e7f);
    CHECK(s.base[ALT] == 100.f && s.xp[ALT] == 0.f && osk_skills_progress(&s, ALT) == 0.f);
    CHECK(osk_skills_use(&s, ALT, 10.f) == 0.f);
    osk_skills_increment(&s, ALT, 1);
    CHECK(s.base[ALT] == 100.f);
    /* scripts: SetActorValue sets the base (no character XP), Mod/Damage change the modifier */
    make(&s, 0, NULL);
    osk_skills_set_base(&s, SNEAK, 40.f);
    CHECK(s.level_xp == 0.f && g_nev == 0);
    osk_skills_mod(&s, SNEAK, 10.f);
    osk_skills_mod(&s, SNEAK, -3.f);
    CHECK_NEAR(osk_skills_value(&s, SNEAK), 47, 0);
    CHECK_NEAR(osk_skills_base(&s, SNEAK), 40, 0);
    osk_skills_mod(&s, SNEAK, -100.f);
    CHECK_NEAR(osk_skills_value(&s, SNEAK), 0, 0);
    CHECK(osk_skills_use(&s, -1, 5.f) == 0.f && osk_skills_use(&s, OSK_SKILL_COUNT, 5.f) == 0.f);
}

static u32 write_save(u8 *buf, u32 cap, const OskPlayerSkills *s, int with_skills) {
    OskSaveWriter w;
    osk_save_writer_init(&w, buf, cap);
    u32 player[4] = {1, 2, 3, 4};
    osk_save_put(&w, OSK_SAVE_CHUNK_PLAYER, 1, player, sizeof player);
    if (with_skills) {
        OskSkillsSave v;
        osk_skills_save_fill(s, &v);
        osk_save_put(&w, OSK_SKILLS_SAVE_CHUNK, OSK_SKILLS_SAVE_VERSION, &v, sizeof v);
    }
    OskSaveMeta m;
    memset(&m, 0, sizeof m);
    m.label = "skills test";
    return osk_save_finish(&w, &m);
}

static void test_save(void) {
    static u8 buf[8192];
    OskPlayerSkills a, b;
    make(&a, 0x13746, kNord);
    osk_skills_increment(&a, ONE, 6);
    CHECK(osk_skills_level_up(&a, 1));
    osk_skills_use(&a, DEST, 37.f);
    osk_skills_mod(&a, SNEAK, 2.5f);
    u32 n = write_save(buf, sizeof buf, &a, 1);
    CHECK(n > 0);
    OskSaveImage img;
    CHECK(osk_save_parse(buf, n, &img) == OSK_OK);
    u32 sz = 0, ver = 0;
    const void *p = osk_save_find(&img, OSK_SKILLS_SAVE_CHUNK, &sz, &ver);
    CHECK(p && sz == sizeof(OskSkillsSave) && ver == OSK_SKILLS_SAVE_VERSION);
    osk_skills_init(&b);
    CHECK(osk_skills_save_apply(&b, p, sz) == 1);
    CHECK(memcmp(a.base, b.base, sizeof a.base) == 0 && memcmp(a.xp, b.xp, sizeof a.xp) == 0);
    CHECK(memcmp(a.mod, b.mod, sizeof a.mod) == 0 && memcmp(a.boost, b.boost, sizeof a.boost) == 0);
    CHECK(a.level == b.level && a.level_xp == b.level_xp && a.race == b.race && b.level == 2);
    CHECK(b.perk_points == 1 && b.attribute_ups[1] == 1);
    CHECK(osk_skills_progress(&a, DEST) == osk_skills_progress(&b, DEST) && osk_skills_progress(&b, DEST) > 0.f);
    /* a save from before T-SKILLS: no SKIL chunk (the app then starts the current race's new character) */
    n = write_save(buf, sizeof buf, &a, 0);
    CHECK(osk_save_parse(buf, n, &img) == OSK_OK);
    CHECK(osk_save_find(&img, OSK_SKILLS_SAVE_CHUNK, &sz, &ver) == NULL);
    CHECK(osk_skills_save_apply(&b, NULL, 0) == 0);
    /* corrupt / short chunks are rejected and leave the state alone; a newer, longer chunk reads its v1 prefix */
    OskSkillsSave v;
    osk_skills_save_fill(&a, &v);
    OskPlayerSkills c;
    osk_skills_init(&c);
    CHECK(osk_skills_save_apply(&c, &v, OSK_SKILLS_SAVE_V1 - 4) == 0);
    v.version = 1;
    CHECK(osk_skills_save_apply(&c, &v, OSK_SKILLS_SAVE_V1) == 1 && c.perk_points == 1);
    osk_skills_init(&c);
    v.version = 2;
    v.base[3] = NAN;
    CHECK(osk_skills_save_apply(&c, &v, sizeof v) == 0);
    osk_skills_save_fill(&a, &v);
    v.level = 0;
    CHECK(osk_skills_save_apply(&c, &v, sizeof v) == 0);
    v.base[0] = 150.f;
    v.level = 2;
    CHECK(osk_skills_save_apply(&c, &v, sizeof v) == 0);
    CHECK(c.level == 1 && c.base[0] == 15.f);
    u8 big[sizeof(OskSkillsSave) + 32];
    memset(big, 0x5A, sizeof big);
    osk_skills_save_fill(&a, &v);
    v.version = 2;
    memcpy(big, &v, sizeof v);
    CHECK(osk_skills_save_apply(&c, big, sizeof big) == 1 && c.level == a.level && c.base[ONE] == a.base[ONE]);
}

/* T-QUEST6: skill-use actions -> the right skill, Skyrim.esm GMST base XP, then the AVSK use mult / offset; a skill
 * rises through actions alone (lockpicking from Novice locks, sneak attacks, archery hits, alchemy, barter) */
static void test_actions(void) {
    OskSkillUsage u;
    osk_skill_usage_defaults(&u);
    OskPlayerSkills s;
    make(&s, 0, NULL);
    const OskSkillCurve *c = s.curve;
    f32 b = -1.f;
    CHECK(osk_skill_action_base(&u, OSK_SKA_LOCK_PICKED, 1.f, &b) == LOCK && b == 2.f);
    CHECK(osk_skill_action_base(&u, OSK_SKA_LOCK_PICKED, 25.f, &b) == LOCK && b == 3.f);
    CHECK(osk_skill_action_base(&u, OSK_SKA_LOCK_PICKED, 50.f, &b) == LOCK && b == 5.f);
    CHECK(osk_skill_action_base(&u, OSK_SKA_LOCK_PICKED, 75.f, &b) == LOCK && b == 8.f);
    CHECK(osk_skill_action_base(&u, OSK_SKA_LOCK_PICKED, 100.f, &b) == LOCK && b == 13.f);
    CHECK(osk_skill_action_base(&u, OSK_SKA_LOCK_PICKED, 255.f, &b) == LOCK && b == 0.f); /* key only */
    CHECK(osk_skill_action_base(&u, OSK_SKA_LOCKPICK_BROKEN, 0.f, &b) == LOCK && b == 0.25f);
    CHECK(osk_skill_action_base(&u, OSK_SKA_SNEAK_ATTACK, 0.f, &b) == SNEAK && b == 30.f);
    CHECK(osk_skill_action_base(&u, OSK_SKA_SNEAK_UNSEEN, 4.f, &b) == SNEAK && b == 2.5f);
    CHECK(osk_skill_action_base(&u, OSK_SKA_ARCHERY_HIT, 12.f, &b) == ARCH && b == 12.f);
    CHECK(osk_skill_action_base(&u, OSK_SKA_SMITH_TEMPER, 10.f, &b) == SMITH && b == 10.f);
    CHECK(osk_skill_action_base(&u, OSK_SKA_ALCHEMY_CREATE, 40.f, &b) == ALCH && b == 40.f);
    CHECK(osk_skill_action_base(&u, OSK_SKA_DISENCHANT, 400.f, &b) == ENCH && b == 1.f);
    CHECK(osk_skill_action_base(&u, OSK_SKA_BARTER, 100.f, &b) == SPEECH && b == 100.f);
    CHECK(osk_skill_action_base(&u, OSK_SKA_COUNT, 1.f, &b) == -1);
    /* Novice lock: 2 * 45 + 10 = 100 skill XP (Lockpicking AVSK 45 / 10) */
    CHECK_NEAR(osk_skills_action(&s, &u, OSK_SKA_LOCK_PICKED, 1.f), 2.f * c[LOCK].use_mult + c[LOCK].use_offset, 1e-4);
    /* Lockpicking 15 -> 16 needs 0.25 * 15^1.95 + 300 = 349 XP: four Novice locks */
    for (int i = 0; i < 3; i++) osk_skills_action(&s, &u, OSK_SKA_LOCK_PICKED, 1.f);
    CHECK(s.base[LOCK] == 16.f && g_nev == 1 && g_ev[0].skill == LOCK);
    /* sneak attacks: 30 * 11.25 = 337.5 each; Sneak 15 needs 0.5 * 15^1.95 + 120 = 218 */
    CHECK_NEAR(osk_skills_action(&s, &u, OSK_SKA_SNEAK_ATTACK, 0.f), 30.f * c[SNEAK].use_mult, 1e-3);
    CHECK(s.base[SNEAK] == 16.f);
    /* archery hits train Archery like a weapon's damage */
    f32 before = s.xp[ARCH];
    osk_skills_action(&s, &u, OSK_SKA_ARCHERY_HIT, 10.f);
    CHECK_NEAR(s.xp[ARCH] - before, 10.f * c[ARCH].use_mult, 1e-3);
    /* alchemy: a 40-gold potion = 40 * 0.75 = 30 XP; barter of 100 gold = 36 Speech XP */
    CHECK_NEAR(osk_skills_action(&s, &u, OSK_SKA_ALCHEMY_CREATE, 40.f), 30.f, 1e-3);
    CHECK_NEAR(osk_skills_action(&s, &u, OSK_SKA_BARTER, 100.f), 36.f, 1e-3);
    /* Smithing AVSK use mult: Skyrim.esm says 160, Update.esm overrides it to 1 (the converted value) */
    CHECK_NEAR(c[SMITH].use_mult, 1.f, 1e-6);
}

int main(void) {
    test_start_values();
    test_curve();
    test_save();
    test_actions();
    TEST_REPORT();
}
