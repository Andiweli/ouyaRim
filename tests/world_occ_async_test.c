/* T-CORE3 occluder choice (engine/world/occ_async.c, included to reach pick_top): the best MAX_PICKS candidates of ALL
 * submitted objects, best first — before, the first 256 qualifying objects in submission order were kept and sorted,
 * so strong occluders submitted late (far cells, LOD) were never used. */
#include "../engine/world/occ_async.c"

#include "core_check.h"

static OskOccAsync g_b;

int main(void) {
    u16 pick[MAX_PICKS];
    /* 1000 objects: 600 weak qualifiers first, then 150 strong ones, interleaved with non-occluders (score 0) */
    memset(&g_b, 0, sizeof g_b);
    g_b.count = 1000;
    for (u32 k = 0; k < 1000; k++) {
        f32 sc = 0.f;
        if (k < 600) sc = 0.01f + 0.0001f * (f32)(k % 7);
        else if (k % 2 == 0 && k < 900) sc = 0.5f + 0.001f * (f32)(k % 13);
        else if (k % 5 == 0) sc = 0.004f; /* below the 0.008 floor */
        g_b.obj[k].score = sc;
    }
    u32 n = pick_top(&g_b, pick);
    CHECK(n == MAX_PICKS);
    u32 strong = 0;
    for (u32 i = 0; i < n; i++) {
        strong += g_b.obj[pick[i]].score >= 0.5f;
        CHECK(g_b.obj[pick[i]].score >= 0.008f);
        if (i) { /* best first; ties in submission order */
            const f32 a = g_b.obj[pick[i - 1]].score, b = g_b.obj[pick[i]].score;
            CHECK(a > b || (a == b && pick[i - 1] < pick[i]));
        }
    }
    CHECK(strong == 150); /* every strong occluder, though submitted after 600 weak ones */
    /* the weakest kept beat (or tie, earlier) every left-out qualifier */
    {
        static u8 kept[OSK_OCC_ASYNC_MAX];
        memset(kept, 0, sizeof kept);
        for (u32 i = 0; i < n; i++) kept[pick[i]] = 1;
        const f32 worst = g_b.obj[pick[n - 1]].score;
        for (u32 k = 0; k < g_b.count; k++)
            if (!kept[k] && g_b.obj[k].score >= 0.008f) CHECK(g_b.obj[k].score <= worst);
    }
    /* fewer qualifiers than MAX_PICKS: all of them, sorted */
    memset(&g_b, 0, sizeof g_b);
    g_b.count = 40;
    for (u32 k = 0; k < 40; k++) g_b.obj[k].score = (k % 3) ? 0.01f * (f32)(k + 1) : 0.f;
    n = pick_top(&g_b, pick);
    CHECK(n == 26);
    for (u32 i = 1; i < n; i++) CHECK(g_b.obj[pick[i - 1]].score >= g_b.obj[pick[i]].score);
    { /* the triangles that hide things: fewer until the answer comes within the frame, all of them where it does anyway */
        for (u32 frame = 16667u; frame <= 33333u; frame += 16666u) {
            const f32 fixed = 2000.f, each = 1.8f; /* us, as on the Vita's 4th core; and three times that beside the game's threads */
            for (f32 slow = 1.f; slow <= 3.f; slow += 1.f) {
                u32 t = OSK_OCC_ASYNC_TRIS_MOST, us = 0;
                for (u32 k = 0; k < 400u; k++) us = (u32)(slow * (fixed + each * (f32)t)), t = osk_occ_async_fit(t, us, frame);
                CHECK(us <= frame * 3u / 4u || t == OSK_OCC_ASYNC_TRIS_LEAST);
                CHECK(t >= OSK_OCC_ASYNC_TRIS_LEAST && t <= OSK_OCC_ASYNC_TRIS_MOST);
                if (slow == 1.f && frame > 30000u) CHECK(t == OSK_OCC_ASYNC_TRIS_MOST);
            }
        }
    }
    printf("world_occ_async ok\n");
    return 0;
}
