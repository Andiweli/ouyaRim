#include "game_test.h"
#include "game/stealth.h"

#include <string.h>

static int los_occluded(void *user, const f32 from[3], const f32 to[3]) {
    (void)from; (void)to;
    return *(const int *)user;
}

static f32 gs(const OskStealthGmst *g, f32 y, f32 speed, int sprint, int ext, f32 armor, f32 loud) {
    static const OskStealthObserver o = {{0.f, 0.f, 0.f}, 0.f};
    const OskStealthSoundEvent ev = {{0.f, y, 0.f}, loud, 4000.f, 0, 0, {0, 0}};
    OskStealthIn in;
    memset(&in, 0, sizeof in);
    in.player[1] = y, in.speed = speed, in.sprinting = (u8)sprint, in.exterior = (u8)ext, in.armor_weight = armor;
    in.has_light_level = 1, in.light_level = 0.5f, in.sneak_skill = 40.f;
    if (loud > 0.f) in.sounds = &ev, in.sound_count = 1;
    return (g ? osk_stealth_detection_gmst(g, &in, &o, 1) : osk_stealth_detection(&in, &o, 1)) * 100.f;
}

/* Every setting: the default is what the formula gives worked out by hand, and changing it changes the score. */
static void test_settings(void) {
    /* 500 units ahead indoors: (1 - 500/2500)^2 = 0.64 near, skill 1 - 40 x 0.5 % = 0.8, light 0.5, moving at 100:
     * weight 1 + 12 x 0.005 = 1.06, movement 0.7 + 0.3 x 1.06 + 0.01 x 100 x 0.1 = 1.118 */
    CHECK_NEAR(gs(NULL, 500.f, 100.f, 0, 0, 0.f, 0.f), 64.f * 0.5f * 1.118f * 0.8f - 15.f, 1e-3);
    /* outdoors 1 - 500/5250 */
    CHECK_NEAR(gs(NULL, 500.f, 100.f, 0, 1, 0.f, 0.f), 100.f * powf(1.f - 500.f / 5250.f, 2.f) * 0.5f * 1.118f * 0.8f - 15.f, 1e-3);
    /* behind the observer: heard, x 0.3; sprinting in 50 pounds of armor: 2 x (1.06 + 50 x 0.5 x 0.02) */
    CHECK_NEAR(gs(NULL, -250.f, 300.f, 1, 0, 50.f, 0.f), 81.f * 0.3f * 2.f * 1.56f * 0.8f - 15.f, 1e-3);
    /* a blow of loudness 30 heard 500 units away: 30 x (1 - 500/4000) x 0.8 on top */
    CHECK_NEAR(gs(NULL, 500.f, 100.f, 0, 0, 0.f, 30.f) - gs(NULL, 500.f, 100.f, 0, 0, 0.f, 0.f), 21.f, 1e-3);

    static const struct { const char *name; f32 def, v, y, speed; int sprint, ext; f32 armor, loud; int up; } k[] = {
        {"fSneakMaxDistance", 2500.f, 2000.f, 500.f, 100.f, 0, 0, 0.f, 0.f, -1},
        {"fSneakExteriorDistanceMult", 2.1f, 1.f, 500.f, 100.f, 0, 1, 0.f, 0.f, -1},
        {"fSneakLightMult", 0.33f, 0.66f, 500.f, 100.f, 0, 0, 0.f, 0.f, 1},
        {"fSneakLightMoveMult", 0.01f, 0.02f, 500.f, 100.f, 0, 0, 0.f, 0.f, 1},
        {"fSneakLightRunMult", 0.2f, 0.4f, 500.f, 100.f, 1, 0, 0.f, 0.f, 1},
        {"fSneakSoundLosMult", 0.3f, 0.6f, -250.f, 300.f, 1, 0, 0.f, 0.f, 1},
        {"fSneakDistanceAttenuationExponent", 2.f, 3.f, 500.f, 100.f, 0, 0, 0.f, 0.f, -1},
        {"fSneakSkillMult", 0.5f, 1.f, 500.f, 100.f, 0, 0, 0.f, 0.f, -1},
        {"fSneakEquippedWeightBase", 12.f, 24.f, 500.f, 100.f, 0, 0, 0.f, 0.f, 1},
        {"fSneakEquippedWeightMult", 0.5f, 1.f, 500.f, 100.f, 0, 0, 50.f, 0.f, 1},
        {"fSneakRunningMult", 2.f, 1.5f, 500.f, 100.f, 1, 0, 0.f, 0.f, -1},
        {"fSneakBaseValue", -15.f, -10.f, 500.f, 100.f, 0, 0, 0.f, 0.f, 1},
        {"fSneakActionMult", 2.f, 4.f, 500.f, 100.f, 0, 0, 0.f, 30.f, 1},
        {"fSneakSoundsMult", 1.f, 2.f, 500.f, 100.f, 0, 0, 0.f, 30.f, 1},
        {"fDetectionViewCone", 190.f, 400.f, -250.f, 300.f, 1, 0, 0.f, 0.f, 1},
    };
    for (u32 i = 0; i < sizeof k / sizeof k[0]; i++) {
        OskStealthGmst g, same;
        osk_stealth_gmst_defaults(&g);
        osk_stealth_gmst_defaults(&same);
        const f32 a = gs(&g, k[i].y, k[i].speed, k[i].sprint, k[i].ext, k[i].armor, k[i].loud);
        CHECK_NEAR(a, gs(NULL, k[i].y, k[i].speed, k[i].sprint, k[i].ext, k[i].armor, k[i].loud), 0);
        CHECK(osk_stealth_gmst_set(&same, k[i].name, k[i].def)); /* the default is this very number */
        same.loaded = g.loaded;
        CHECK(!memcmp(&g, &same, sizeof g));
        CHECK(osk_stealth_gmst_set(&g, k[i].name, k[i].v));
        const f32 b = gs(&g, k[i].y, k[i].speed, k[i].sprint, k[i].ext, k[i].armor, k[i].loud);
        CHECK(k[i].up > 0 ? b > a + 0.2f : b < a - 0.2f);
    }
    /* fSneakLightExteriorMult: without a light level, night outdoors is this share of daylight */
    OskStealthGmst g;
    osk_stealth_gmst_defaults(&g);
    CHECK_NEAR(g.light_exterior_mult, 0.5f, 0);
    const OskStealthObserver o = {{0.f, 0.f, 0.f}, 0.f};
    OskStealthIn in;
    memset(&in, 0, sizeof in);
    in.player[1] = 300.f, in.speed = 100.f, in.exterior = 1;
    const f32 half = osk_stealth_detection_gmst(&g, &in, &o, 1) * 100.f + 15.f;
    g.light_exterior_mult = 1.f;
    CHECK_NEAR(osk_stealth_detection_gmst(&g, &in, &o, 1) * 100.f + 15.f, half * 2.f, 1e-3);

    /* the stateful meter: fSneakAlertMod, fSneakSleepMod, fDetectionActionTimer (2.5 of them before it falls) */
    OskStealthObserverEx ob;
    memset(&ob, 0, sizeof ob);
    ob.ref_id = 5;
    in.speed = 300.f, in.sprinting = 1, in.player[1] = -300.f;
    f32 lvl[6];
    for (int i = 0; i < 6; i++) {
        OskDetectionTable t;
        osk_stealth_state_init(&t);
        CHECK_NEAR(t.gmst.alert_mod, 0.2f, 0);
        CHECK_NEAR(t.gmst.sleep_mod, -0.2f, 0);
        CHECK_NEAR(t.gmst.action_timer, 1.2f, 0);
        if (i == 2) osk_stealth_gmst_set(&t.gmst, "fSneakAlertMod", 0.4f);
        if (i == 4) osk_stealth_gmst_set(&t.gmst, "fSneakSleepMod", -0.5f);
        if (i == 5) osk_stealth_gmst_set(&t.gmst, "fDetectionActionTimer", 2.4f);
        ob.alert = i == 1 || i == 2, ob.sleeping = i == 3 || i == 4;
        lvl[i] = osk_stealth_state_update(&t, &in, &ob, 1, 10.f);
        CHECK_NEAR(t.entries[0].decay_timer, i == 5 ? 6.f : 3.f, 1e-5);
    }
    CHECK_NEAR(lvl[1], lvl[0] * 1.2f, 1e-5);
    CHECK_NEAR(lvl[2], lvl[0] * 1.4f, 1e-5);
    CHECK_NEAR(lvl[3], lvl[0] * 0.8f, 1e-5);
    CHECK_NEAR(lvl[4], lvl[0] * 0.5f, 1e-5);
}

/* Detection model: in view vs behind, distance, sprinting, night, combat, interior range,
 * LOS raycast occlusion, Muffled Movement / Silence / Invisibility, armor weight, sound events,
 * real light level, and Skyrim LE 2.0x 1H sneak multiplier / [HIDDEN] eligibility. */
int main(void) {
    test_settings();
    OskStealthIn in;
    memset(&in, 0, sizeof in);
    in.exterior = 1;
    in.daylight = 1.f;
    in.sneak_skill = 15.f;
    OskStealthObserver o = {{0.f, 0.f, 0.f}, 0.f}; /* at the origin, facing +Y */
    in.player[1] = 500.f;                          /* in front, 500 units */
    f32 still = osk_stealth_detection(&in, &o, 1);
    in.speed = 80.f;
    f32 walk = osk_stealth_detection(&in, &o, 1);
    in.sprinting = 1;
    f32 sprint = osk_stealth_detection(&in, &o, 1);
    in.sprinting = 0;
    CHECK(still > 0.f && walk > still && sprint > walk && sprint <= 1.f);
    in.player[1] = -500.f;                         /* behind: heard only */
    f32 behind = osk_stealth_detection(&in, &o, 1);
    CHECK(behind < walk * 0.5f);
    in.player[1] = 500.f;
    in.daylight = 0.f;
    CHECK(osk_stealth_detection(&in, &o, 1) < walk);
    in.daylight = 1.f;
    in.player[1] = 6000.f;                         /* beyond 2500 x 2.1 */
    CHECK(osk_stealth_detection(&in, &o, 1) == 0.f);
    in.exterior = 0;
    in.player[1] = 3000.f;                         /* beyond 2500 indoors */
    CHECK(osk_stealth_detection(&in, &o, 1) == 0.f);
    in.player[1] = 500.f;
    CHECK(osk_stealth_detection(&in, NULL, 0) == 0.f);

    /* Blindness takes from what it sees, not from what it hears */
    {
        static OskDetectionTable tb;
        static const f32 b[5] = {0.f, 50.f, 100.f, 100.f, 0.f};
        f32 got[5];
        for (int i = 0; i < 5; i++) {
            osk_stealth_state_init(&tb);
            OskStealthObserverEx ox;
            OskStealthTarget tg;
            memset(&ox, 0, sizeof ox), memset(&tg, 0, sizeof tg);
            ox.ref_id = 1, ox.blindness = b[i], tg.ref_id = 2, tg.pos[1] = 1200.f, tg.speed = 80.f, tg.sneak_skill = 15.f, tg.light_level = 1.f;
            if (i >= 3) tg.pos[1] = 300.f, ox.heading = i == 4 ? 3.14159f : 0.f;
            for (int k = 0; k < 100; k++) got[i] = osk_stealth_npc_detect(&tb, &ox, &tg, NULL, NULL, 0.1f);
        }
        CHECK(got[0] > got[1] && got[1] > got[2]);
        CHECK(got[3] > 0.f && fabsf(got[3] - got[4]) < 1e-3f); /* blind: as if it looked the other way */
    }

    /* Muffled Movement perk reduces detection at normal sneak speed (222 u/s) */
    in.exterior = 1; in.daylight = 1.f; in.speed = 222.f; in.player[1] = -300.f;
    f32 loud_sneak = osk_stealth_detection(&in, &o, 1);
    in.muffle = 0.5f;
    f32 muffled_sneak = osk_stealth_detection(&in, &o, 1);
    CHECK(muffled_sneak < loud_sneak);
    in.muffle = 0.f;
    /* Heavy armor weight increases movement noise */
    in.armor_weight = 50.f;
    f32 heavy_sneak = osk_stealth_detection(&in, &o, 1);
    CHECK(heavy_sneak > loud_sneak);
    in.armor_weight = 0.f;

    /* LOS raycast occlusion: observer looking straight at player behind a wall cannot see them */
    in.player[1] = 400.f; in.speed = 0.f;
    int clear = 1;
    in.los_fn = los_occluded; in.los_user = &clear;
    f32 seen = osk_stealth_detection(&in, &o, 1);
    clear = 0;
    f32 behind_wall = osk_stealth_detection(&in, &o, 1);
    CHECK(behind_wall < seen * 0.5f);
    in.los_fn = NULL;

    /* Invisibility zeros visual detection; real light_level overrides hardcoded interior 0.6 */
    in.invisible = 1;
    f32 invis = osk_stealth_detection(&in, &o, 1);
    CHECK(invis < seen * 0.5f);
    in.invisible = 0;
    in.exterior = 0; in.has_light_level = 1; in.light_level = 0.1f;
    f32 dark_room = osk_stealth_detection(&in, &o, 1);
    in.light_level = 1.0f;
    f32 bright_room = osk_stealth_detection(&in, &o, 1);
    CHECK(bright_room > dark_room);

    /* Sound event impulse + Quiet Casting perk */
    OskStealthSoundEvent spell_ev = {{0.f, 400.f, 0.f}, 60.f, 1500.f, 0, 1, {0, 0}};
    in.sounds = &spell_ev; in.sound_count = 1;
    in.light_level = 0.1f;
    f32 cast_loud = osk_stealth_detection(&in, &o, 1);
    in.quiet_casting = 1;
    f32 cast_quiet = osk_stealth_detection(&in, &o, 1);
    CHECK(cast_loud > cast_quiet && cast_quiet == dark_room);
    in.sounds = NULL; in.sound_count = 0; in.quiet_casting = 0;

    /* Skyrim.esm fCombatSneak<weapon>Mult: hand 2, one-handed 3, two-handed 2; bow, staff, crossbow 2, 1, 2 (exe) */
    static const f32 sneak[10] = {2.f, 3.f, 3.f, 3.f, 3.f, 2.f, 2.f, 2.f, 1.f, 2.f};
    for (u32 i = 0; i < 10; i++) CHECK(osk_stealth_sneak_attack_mult(i, 0, 0, 0, 0) == sneak[i]);
    CHECK(osk_stealth_sneak_attack_mult(1, 0, 1, 0, 0) == 6.0f);
    CHECK(osk_stealth_sneak_attack_mult(2, 0, 0, 0, 0) == 3.0f);
    CHECK(osk_stealth_sneak_attack_mult(2, 0, 1, 0, 1) == 15.0f);
    CHECK(osk_stealth_sneak_attack_mult(7, 1, 0, 0, 0) == 2.0f);
    CHECK(osk_stealth_sneak_attack_mult(7, 1, 0, 1, 0) == 3.0f);
    CHECK(osk_stealth_can_sneak_attack(1, 0.35f) == 1);
    CHECK(osk_stealth_can_sneak_attack(1, 0.45f) == 0);
    CHECK(osk_stealth_can_sneak_attack(0, 0.0f) == 0);

    in.in_combat = 1;
    CHECK(osk_stealth_detection(&in, &o, 1) == 1.f);
    CHECK(!strcmp(osk_stealth_label(0.1f), "[HIDDEN]") && !strcmp(osk_stealth_label(0.5f), "[CAUTION]") &&
          !strcmp(osk_stealth_label(1.f), "[DETECTED]"));
    printf("stealth: still %.2f walk %.2f sprint %.2f behind %.2f\n", still, walk, sprint, behind);
    TEST_REPORT();
}
