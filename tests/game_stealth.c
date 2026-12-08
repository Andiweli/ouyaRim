#include "game_test.h"
#include "game/stealth.h"

#include <string.h>

/* Detection model: in view vs behind, distance, sprinting, night, combat, interior range. */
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
    in.in_combat = 1;
    CHECK(osk_stealth_detection(&in, &o, 1) == 1.f);
    CHECK(!strcmp(osk_stealth_label(0.1f), "[HIDDEN]") && !strcmp(osk_stealth_label(0.5f), "[CAUTION]") &&
          !strcmp(osk_stealth_label(1.f), "[DETECTED]"));
    printf("stealth: still %.2f walk %.2f sprint %.2f behind %.2f\n", still, walk, sprint, behind);
    TEST_REPORT();
}
