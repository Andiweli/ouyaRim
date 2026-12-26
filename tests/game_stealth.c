/* Who notices whom (engine/game/stealth.h). The numbers by hand from the formula at TESV.exe 0x598970; the wide table of
 * cases is in value_reference.inc (value_tables_test). */
#include "game_test.h"
#include "game/stealth.h"

#include <string.h>

static OskStealthGmst G;
typedef struct Case { OskStealthHider h; OskStealthWatcher w; f32 dist; int line, view; } Case;
static Case base_case(void) { /* the player, Sneak 40, crouched and walking in a lit room, 500 units before somebody of skill 30 */
    Case c;
    memset(&c, 0, sizeof c);
    c.h.skill = 40.f, c.h.light = 100.f, c.h.ambient = 30.f, c.h.noise = 1.f, c.h.size = 1, c.h.player = c.h.sneaking = c.h.moving = 1;
    c.w.ref = 0x900, c.w.skill = 30.f, c.dist = 500.f, c.line = c.view = 1;
    return c;
}
static f32 total(const OskStealthGmst *g, const Case *c, f32 p[3]) {
    f32 q[3];
    if (!p) p = q;
    osk_stealth_score(g, &c->h, &c->w, c->dist, c->line, c->view, p);
    return p[0] + p[1] + p[2];
}
static void score(void) {
    Case c = base_case();
    f32 p[3];
    /* near (1 - 500/2500)^2 = 0.64; steps 12 x 0.64; light (100 - 25) x 0.33 + 15 = 39.75, x 1.01 on the move, x 0.64;
     * skill (30 x 0.64 - (0.4 x 40 + 10)) x 0.5 */
    total(&G, &c, p);
    CHECK_NEAR(p[0], 7.68f, 1e-3);
    CHECK_NEAR(p[1], 25.6944f, 1e-3);
    CHECK_NEAR(p[2], -3.4f, 1e-3);
    CHECK_NEAR(osk_stealth_score(&G, &c.h, &c.w, 500.f, 1, 1, NULL), 14.f, 0); /* 14.97 - whole numbers */
    /* not crouched: nothing to set against the watcher's skill */
    c.h.sneaking = 0, total(&G, &c, p);
    CHECK_NEAR(p[2], 9.6f, 1e-3);
    /* out of doors 5250 units, half of the light, no 25 off it */
    c = base_case(), c.h.exterior = 1, total(&G, &c, p);
    const f32 near = powf(1.f - 500.f / 5250.f, 2.f);
    CHECK_NEAR(p[1], (100.f * 0.5f + 15.f) * 1.01f * near, 1e-3);
    CHECK_NEAR(osk_stealth_range(&G, &c.h, &c.w), 5250.f, 1e-2);
    c.w.flying = 1;
    CHECK_NEAR(osk_stealth_range(&G, &c.h, &c.w), 15750.f, 1e-1);
    /* a blow is heard whether one moves or not; three tenths of it through a wall */
    c = base_case(), c.h.moving = 0, c.h.action = 50.f, total(&G, &c, p);
    CHECK_NEAR(p[0], 64.f, 1e-3);
    c.line = c.view = 0, total(&G, &c, p);
    CHECK_NEAR(p[0], 19.2f, 1e-3);
    CHECK_NEAR(p[1], 0.f, 0);
    /* fighting somebody else: less than half as watchful */
    c = base_case(), c.h.sneaking = 0, c.w.other_fight = 1, total(&G, &c, p);
    CHECK_NEAR(p[2], 9.6f * 0.6f, 1e-3);
    /* never seen: invisible, asleep, blind, behind */
    for (int i = 0; i < 4; i++) {
        c = base_case();
        if (i == 0) c.h.invisible = 1; else if (i == 1) c.w.sleeping = 1; else if (i == 2) c.w.blindness = 100.f; else c.view = 0;
        total(&G, &c, p);
        CHECK_NEAR(p[1], 0.f, 0);
        CHECK_NEAR(p[0], 7.68f, 1e-3);
    }
    /* out of range; a hair over nothing counts as 1 */
    c = base_case();
    CHECK_NEAR(osk_stealth_score(&G, &c.h, &c.w, 2500.f, 1, 1, NULL), OSK_STEALTH_FAR, 0);
    c.h.action = 0.f;
    OskStealthGmst g = G;
    g.base_value = -(total(&G, &c, NULL)) + 0.4f;
    CHECK_NEAR(osk_stealth_score(&g, &c.h, &c.w, 500.f, 1, 1, NULL), 1.f, 0);
}
/* Each setting of the score changes it, the way its name says. */
static void settings(void) {
    static const struct { const char *name; f32 v; int up; } k[] = {
        {"fSneakBaseValue", -10.f, 1}, {"fSneakSkillMult", 1.f, -1}, {"fSneakMaxDistance", 2000.f, -1}, {"fSneakExteriorDistanceMult", 1.f, -1},
        {"fSneakDistanceAttenuationExponent", 3.f, -1}, {"fPlayerDetectionSneakBase", 20.f, -1}, {"fPlayerDetectionSneakMult", 0.8f, -1},
        {"fSneakPerceptionSkillMin", 20.f, 1}, {"fSneakPerceptionSkillMax", 200.f, 1}, {"fSneakSoundsMult", 2.f, 1}, {"fSneakActionMult", 4.f, 1},
        {"fSneakRunningMult", 4.f, 1}, {"fSneakEquippedWeightBase", 24.f, 1}, {"fSneakEquippedWeightMult", 1.f, 1}, {"fSneakLightExteriorMult", 1.f, 1},
        {"fDetectionSneakLightMod", 30.f, 1}, {"fSneakLightMoveMult", 0.5f, 1}, {"fSneakLightRunMult", 0.9f, 1}, {"iLightLevelMax", 50.f, -1},
        {"iLightLevelExteriorMod", 20.f, -1}, {"fSneakDetectionSizeNormal", 2.f, 1}, {"fDetectionLargeActorSizeMult", 2.f, 1}};
    Case c = base_case();
    c.h.exterior = c.h.running = 1, c.h.weight = 40.f, c.h.action = 50.f;
    const f32 was = G.base_value + total(&G, &c, NULL);
    for (u32 i = 0; i < sizeof k / sizeof k[0]; i++) {
        OskStealthGmst g = G;
        CHECK(osk_stealth_gmst_set(&g, k[i].name, k[i].v));
        const f32 now = g.base_value + total(&g, &c, NULL);
        CHECK(k[i].up > 0 ? now > was + 0.05f : now < was - 0.05f);
    }
    OskStealthGmst g = G;
    CHECK(!osk_stealth_gmst_set(&g, "fSneakNoSuchThing", 1.f) && !memcmp(&g, &G, sizeof g));
}
static int s_rays, s_clear;
static int ray(void *u, const f32 a[3], const f32 b[3]) { (void)u, (void)a, (void)b; s_rays++; return s_clear; }
static void line(void) {
    Case c = base_case();
    int view = 9;
    c.h.pos[1] = 500.f; /* the watcher at the origin looks along +Y */
    s_clear = 1;
    CHECK(osk_stealth_line(&G, &c.h, &c.w, ray, NULL, &view) && view);
    s_clear = 0;
    CHECK(!osk_stealth_line(&G, &c.h, &c.w, ray, NULL, &view) && !view);
    s_clear = 1;
    c.w.heading = 3.14159f; /* behind: a clear line, not in view */
    CHECK(osk_stealth_line(&G, &c.h, &c.w, ray, NULL, &view) && !view);
    c.w.heading = 94.f * 3.14159f / 180.f;
    CHECK(osk_stealth_line(&G, &c.h, &c.w, ray, NULL, &view) && view);
    c.w.heading = 96.f * 3.14159f / 180.f;
    CHECK(osk_stealth_line(&G, &c.h, &c.w, ray, NULL, &view) && !view);
    /* right behind, a line reaches three quarters of the range indoors, half outside; no ray is spent past it */
    c.w.heading = 3.14159f;
    for (int ext = 0; ext < 2; ext++) {
        const f32 r = ext ? 5250.f * 0.5f : 2500.f * 0.75f;
        c.h.exterior = (u8)ext;
        c.h.pos[1] = r - 5.f; CHECK(osk_stealth_line(&G, &c.h, &c.w, ray, NULL, &view));
        s_rays = 0, c.h.pos[1] = r + 5.f; CHECK(!osk_stealth_line(&G, &c.h, &c.w, ray, NULL, &view) && !s_rays);
    }
}
static void light(void) {
    static const f32 at[3] = {0, 0, 0}, amb[3] = {0.1f, 0.2f, 0.3f}, sun[3] = {0.6f, 0.6f, 0.3f};
    static const f32 lamps[2][9] = {{100, 0, 0, 200, 1, 0.5f, 0, 1, 0}, {900, 0, 0, 300, 1, 1, 1, 1, 0}};
    CHECK_NEAR(osk_stealth_light(at, amb, NULL, NULL, 0, 0), 20.f, 1e-3);
    CHECK_NEAR(osk_stealth_light(at, amb, sun, NULL, 0, 0), 70.f, 1e-3);
    CHECK_NEAR(osk_stealth_light(at, NULL, NULL, lamps[0], 9, 2), 50.f * 0.75f, 1e-3); /* half way: 1 - 1/4; the other is too far */
}
/* What a watcher makes of it over time. */
static void knowing(void) {
    static OskDetection t;
    osk_detection_init(&t);
    const u32 A = 0x901, B = 0x902;
    osk_detection_begin(&t);
    OskDetected *a = osk_detection_step(&t, A, 0, 1, 0.1f), *b = osk_detection_step(&t, B, 1, 1, 0.1f);
    CHECK(a && b && a->next_s == 0.f && b->next_s == 0.f); /* a newcomer looks at once */
    CHECK(osk_detection_eye(&t) == 0.f);
    /* one with no quarrel knows at any score; an enemy uses up the points first: 99 / (10 x 3 a second) */
    osk_detection_set(&t, a, 10.f, 1), osk_detection_set(&t, b, 10.f, 1);
    CHECK(a->next_s >= 1.f && a->next_s <= 2.f);
    CHECK(osk_detected_knows(a) && !osk_detected_knows(b));
    CHECK(!osk_detected_foe_knows(a)); /* no enemy (yet): that is not enough to attack him */
    CHECK_NEAR(osk_detection_eye(&t), 1.f, 0);
    osk_detection_set(&t, a, -5.f, 1);
    f32 s = 0.f, last = 0.f;
    for (; s < 10.f && !osk_detected_knows(b); s += 0.05f) {
        osk_detection_begin(&t), osk_detection_step(&t, A, 0, 1, 0.05f), osk_detection_step(&t, B, 1, 1, 0.05f), osk_detection_end(&t);
        const f32 eye = osk_detection_eye(&t);
        CHECK(eye >= last);
        last = eye;
    }
    CHECK_NEAR(s, 3.3f, 0.06f);
    CHECK_NEAR(last, 1.f, 0);
    /* lost: ten seconds nothing comes back, then 5 a second */
    osk_detection_set(&t, b, -10.f, 1);
    CHECK(!osk_detected_knows(b));
    for (s = 0.f; s < 9.9f; s += 0.05f) osk_detection_begin(&t), osk_detection_step(&t, B, 1, 1, 0.05f), osk_detection_end(&t);
    CHECK(b->points == 0.f && !osk_detection_of(&t, A)); /* (and who is no longer about is forgotten) */
    for (s = 0.f; s < 10.1f; s += 0.05f) osk_detection_begin(&t), osk_detection_step(&t, B, 1, 1, 0.05f), osk_detection_end(&t);
    CHECK_NEAR(b->points, 50.f, 1.f);
    /* at once past 70 crouched, past 25 upright */
    osk_detection_set(&t, b, 70.f, 1); CHECK(!osk_detected_knows(b));
    osk_detection_set(&t, b, 26.f, 0); CHECK(osk_detected_knows(b) && osk_detected_foe_knows(b));
    b->points = 50.f, osk_detection_set(&t, b, 71.f, 1); CHECK(osk_detected_knows(b));
    /* full: no entry, nothing breaks */
    osk_detection_init(&t), osk_detection_begin(&t);
    for (u32 i = 0; i < OSK_DETECT_MAX; i++) CHECK(osk_detection_step(&t, 0x1000 + i, 0, 1, 0.1f));
    CHECK(!osk_detection_step(&t, 0x2000, 0, 1, 0.1f) && !osk_detection_step(&t, 0, 0, 1, 0.1f));
}
/* An arrow strikes somewhere: heard by its loudness and the distance, seen by who looks that way; and a blow from hiding. */
static void test_noises(void) {
    Case c = base_case();
    OskDetection t;
    /* normal (50) at 500 of 2500 indoors: fall 0.64; heard 2 x 50 x 0.64 = 64, seen (225 x 0.33 + 15) x 0.64 */
    c.h.exterior = 0;
    CHECK_NEAR(osk_stealth_event_score(&G, &c.h, &c.w, 50.f, 500.f, 1, 0), 64.f - 15.f, 1e-3);
    CHECK_NEAR(osk_stealth_event_score(&G, &c.h, &c.w, 50.f, 500.f, 1, 1), 64.f - 15.f + 89.25f * 0.64f, 1e-3);
    CHECK_NEAR(osk_stealth_event_score(&G, &c.h, &c.w, 50.f, 500.f, 0, 0), 64.f * 0.3f - 15.f, 1e-3); /* through a wall */
    CHECK(osk_stealth_event_score(&G, &c.h, &c.w, 50.f, 1600.f, 1, 0) < 0.f && osk_stealth_event_score(&G, &c.h, &c.w, 50.f, 2600.f, 1, 1) == OSK_STEALTH_FAR);
    CHECK(osk_stealth_event_score(&G, &c.h, &c.w, 200.f, 2600.f, 1, 1) > OSK_STEALTH_FAR); /* very loud carries to 3072 */
    osk_detection_init(&t);
    osk_detection_begin(&t);
    OskDetected *a = osk_detection_step(&t, 0x51u, 1, 1, 0.1f);
    osk_detection_set(&t, a, -5.f, 1);
    osk_detection_heard(&t, a);
    CHECK(a->points == 75.f && !osk_detected_knows(a));
    osk_detection_struck(&t, 0x51u);
    CHECK(a->points == 50.f && a->wait_s == 15.f && !osk_detected_knows(a));
    for (int i = 0; i < 140; i++) osk_detection_begin(&t), osk_detection_step(&t, 0x51u, 1, 1, 0.1f), osk_detection_end(&t);
    CHECK(a->points == 50.f); /* on its guard for 15 s */
    for (int i = 0; i < 60; i++) osk_detection_begin(&t), osk_detection_step(&t, 0x51u, 1, 1, 0.1f), osk_detection_end(&t);
    CHECK(a->points > 60.f);
}

int main(void) {
    osk_stealth_gmst_defaults(&G);
    score(), settings(), line(), light(), knowing(), test_noises();
    /* Skyrim.esm fCombatSneak<weapon>Mult: hand 2, one-handed 3, two-handed 2; bow, staff, crossbow 2, 1, 2 (exe) */
    static const f32 sneak[10] = {2.f, 3.f, 3.f, 3.f, 3.f, 2.f, 2.f, 2.f, 1.f, 2.f};
    for (u32 i = 0; i < 10; i++) CHECK(osk_stealth_sneak_attack_mult(i, 0) == sneak[i]);
    CHECK(osk_stealth_sneak_attack_mult(7, 1) == 2.f && osk_stealth_sneak_attack_mult(9, 1) == 2.f);
    CHECK(!strcmp(osk_stealth_label(0.f, "[DETECTED]"), "[HIDDEN]") && !strcmp(osk_stealth_label(1.f, "[HIDDEN]"), "[DETECTED]"));
    CHECK(!strcmp(osk_stealth_label(0.5f, "[HIDDEN]"), "[HIDDEN]") && !strcmp(osk_stealth_label(0.5f, NULL), ""));
    TEST_REPORT();
}
