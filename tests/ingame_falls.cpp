// Scenario 45: down from Valtheim Towers' bridge (issue #223), beside what the original was measured to do there.
#include "ingame_harness.h"

#include <cmath>

namespace {
constexpr IgV3 BRIDGE{74048.f, -960.f, -3780.f};
bool on_bridge() {
    if (!ig_travel(IG_TAMRIEL, 0, BRIDGE, 1.5708f)) return false;
    ig_console("killall"), ig_idle(60);
    ig_stand(BRIDGE, 1.5708f), ig_idle(60);
    return std::fabs(ig_player().z + 3786.f) < 12.f;
}
// Seconds and units forward from the bridge's height to 397 and 947 units under it, the stick forward all the way.
struct Fall { f32 t[2], x[2]; };
Fall fall(bool jump) {
    Fall f{};
    f32 t = 0.f;
    int k = 0;
    IgV3 from{};
    bool off = false;
    for (int i = 0; i < 400 && k < 2; i++) {
        OskInput in{};
        in.ly = 1.f;
        if (jump && i == 6) in.pressed = in.buttons = OSK_BTN_TRIANGLE;
        ig_step(in);
        const IgV3 p = ig_player();
        if (!off && p.z < -3792.f) off = true, from = p, t = 0.f;
        if (!off) continue;
        t += ig_frame()->dt;
        const f32 deep[2] = {-4183.f, -4733.f};
        if (p.z <= deep[k]) f.t[k] = t, f.x[k] = p.x - from.x, k++;
    }
    return f;
}
}

void ig_falls(const std::string &data) {
    if (!ig_boot(data, IG_TAMRIEL, BRIDGE, 1.5708f, 13.f)) { IG_CHECK(false, "the game starts"); return; }
    ig_until(900, ig_arrived), ig_idle(60);
    ig_console("tgm");
    for (int jump = 0; jump < 2; jump++) {
        IG_CHECK(on_bridge(), "on the bridge (%.0f)", (double)ig_player().z);
        const Fall f = fall(jump != 0);
        const char *how = jump ? "with a jump" : "by walking off";
        // the original was measured walking off; from the top of a jump, 76 up, it is the same 927 u/s2
        const f32 want[2][2] = {{0.73f, 1.23f}, {0.60f, 1.07f}};
        for (int k = 0; k < 2; k++) IG_CHECK(std::fabs(f.t[k] - want[jump][k]) < 0.08f, "%s: %d units down after %.2f s (the original: %.2f)", how, k ? 941 : 391, (double)f.t[k], (double)want[jump][k]);
        IG_CHECK(f.x[0] / f.t[0] > 300.f, "%s: %.0f units forward by then, as fast as one runs", how, (double)f.x[0]);
    }
    ig_shutdown();
}
