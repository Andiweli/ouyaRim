/* The particle fill budget that follows the GPU's headroom (fx/ptc_budget.h). */
#include "fx/ptc_budget.h"
#include <math.h>
#include <stdio.h>

static int fails;
#define CHECK(x) do { if (!(x)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #x); fails++; } } while (0)

int main(void) {
    OskPtcBudget b;
    /* off when the cap is not above the floor (m1, m2) */
    osk_ptc_budget_init(&b, 11500.0f, 0.0f);
    for (int i = 0; i < 600; i++) CHECK(osk_ptc_budget_update(&b, 0) == 11500.0f);

    /* frames on time: the cap within ~2.5 s, smoothly */
    osk_ptc_budget_init(&b, 11500.0f, 120000.0f);
    f32 prev = b.px;
    int t_cap = -1;
    for (int i = 0; i < 600; i++) {
        f32 p = osk_ptc_budget_update(&b, 50);
        CHECK(p >= prev && p <= prev * OSK_PTC_UP * 1.0001f);
        if (t_cap < 0 && p >= 120000.0f) t_cap = i;
        prev = p;
    }
    CHECK(t_cap > 60 && t_cap < 150);
    /* no flip seen: nothing changes */
    CHECK(osk_ptc_budget_update(&b, -1) == 120000.0f);

    /* a late frame: down at once, then held, then settles below the level that was late */
    f32 p = osk_ptc_budget_update(&b, 5000);
    CHECK(fabsf(p - 120000.0f * OSK_PTC_DOWN) < 1.0f);
    for (u32 i = 0; i < OSK_PTC_HOLD; i++) CHECK(osk_ptc_budget_update(&b, 50) == p);
    for (int i = 0; i < 60; i++) p = osk_ptc_budget_update(&b, 50);
    CHECK(p > 120000.0f * OSK_PTC_DOWN && p < 120000.0f * OSK_PTC_CEIL * 1.2f);

    /* a scene that is late every frame stays at the floor */
    osk_ptc_budget_init(&b, 11500.0f, 120000.0f);
    for (int i = 0; i < 600; i++) CHECK(osk_ptc_budget_update(&b, i % 3 ? 300 : 9000) < 11500.0f * 1.1f);

    /* a scene whose particles make it late above ~50k px: it oscillates at most rarely and stays near the edge */
    osk_ptc_budget_init(&b, 11500.0f, 120000.0f);
    int lates = 0;
    f32 lo = 1e9f, hi = 0.0f;
    for (int i = 0; i < 3600; i++) {
        const int late = b.px > 50000.0f;
        lates += late;
        p = osk_ptc_budget_update(&b, late ? 3000 : 100);
        if (i >= 1800) { lo = p < lo ? p : lo; hi = p > hi ? p : hi; }
    }
    CHECK(lates <= 12); /* at most a late frame every 5 s */
    CHECK(lo > 30000.0f && hi <= 50000.0f * 1.03f);
    printf("ptc_budget: late frames %d in 60 s at a 50k px edge, settled %.0f..%.0f px\n", lates, (double)lo, (double)hi);
    if (!fails) printf("ptc_budget: ok\n");
    return fails != 0;
}
