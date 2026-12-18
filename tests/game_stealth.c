#include "game_test.h"
#include "game/stealth.h"

#include <string.h>

static int los_occluded(void *user, const f32 from[3], const f32 to[3]) {
    (void)from; (void)to;
    return *(const int *)user;
}

/* Detection model: in view vs behind, distance, sprinting, night, combat, interior range,
 * LOS raycast occlusion, Muffled Movement / Silence / Invisibility, armor weight, sound events,
 * real light level, and Skyrim LE 2.0x 1H sneak multiplier / [HIDDEN] eligibility. */
int main(void) {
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

    /* Skyrim LE 1H base sneak multiplier is 2.0x (not 3.0x); [HIDDEN] qualifies even if target in combat */
    CHECK(osk_stealth_sneak_attack_mult(1, 0, 0, 0, 0) == 2.0f);
    CHECK(osk_stealth_sneak_attack_mult(1, 0, 1, 0, 0) == 6.0f);
    CHECK(osk_stealth_sneak_attack_mult(2, 0, 0, 0, 0) == 2.0f);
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
