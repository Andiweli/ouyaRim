/* T-CORE3 occluder choice (engine/world/occ_async.c, included to reach pick_top): the best MAX_PICKS candidates of ALL
 * submitted objects, best first — before, the first 256 qualifying objects in submission order were kept and sorted,
 * so strong occluders submitted late (far cells, LOD) were never used. */
#include "../engine/world/occ_async.c"

#include "core_check.h"

static OskOccAsync g_b;

int main(void) {
    static Pick pick[MAX_PICKS];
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
    u32 n = pick_top(g_b.obj, g_b.count, pick);
    CHECK(n == MAX_PICKS);
    u32 strong = 0;
    for (u32 i = 0; i < n; i++) {
        strong += g_b.obj[pick[i].obj].score >= 0.5f;
        CHECK(g_b.obj[pick[i].obj].score >= 0.008f);
        if (i) { /* best first; ties in submission order */
            const f32 a = g_b.obj[pick[i - 1].obj].score, b = g_b.obj[pick[i].obj].score;
            CHECK(a > b || (a == b && pick[i - 1].obj < pick[i].obj));
        }
    }
    CHECK(strong == 150); /* every strong occluder, though submitted after 600 weak ones */
    /* the weakest kept beat (or tie, earlier) every left-out qualifier */
    {
        static u8 kept[OSK_OCC_ASYNC_MAX];
        memset(kept, 0, sizeof kept);
        for (u32 i = 0; i < n; i++) kept[pick[i].obj] = 1;
        const f32 worst = g_b.obj[pick[n - 1].obj].score;
        for (u32 k = 0; k < g_b.count; k++)
            if (!kept[k] && g_b.obj[k].score >= 0.008f) CHECK(g_b.obj[k].score <= worst);
    }
    /* fewer qualifiers than MAX_PICKS: all of them, sorted */
    memset(&g_b, 0, sizeof g_b);
    g_b.count = 40;
    for (u32 k = 0; k < 40; k++) g_b.obj[k].score = (k % 3) ? 0.01f * (f32)(k + 1) : 0.f;
    n = pick_top(g_b.obj, g_b.count, pick);
    CHECK(n == 26);
    for (u32 i = 1; i < n; i++) CHECK(g_b.obj[pick[i - 1].obj].score >= g_b.obj[pick[i].obj].score);
    { /* the triangles that hide things: fewer until the answer comes within the frame, all of them where it does anyway */
        for (u32 frame = 16667u; frame <= 33333u; frame += 16666u) {
            const f32 fixed = 2000.f, each = 1.2f; /* us, about as on the Vita's 4th core; and three times that beside the game's threads */
            for (f32 slow = 1.f; slow <= 3.f; slow += 1.f) {
                u32 t = OSK_OCC_ASYNC_TRIS_MOST, us = 0;
                for (u32 k = 0; k < 400u; k++) us = (u32)(slow * (fixed + each * (f32)t)), t = osk_occ_async_fit(t, us, frame);
                CHECK(us <= frame * 3u / 4u || t == OSK_OCC_ASYNC_TRIS_LEAST);
                CHECK(t >= OSK_OCC_ASYNC_TRIS_LEAST && t <= OSK_OCC_ASYNC_TRIS_MOST);
                if (slow == 1.f && frame > 30000u) CHECK(t == OSK_OCC_ASYNC_TRIS_MOST);
            }
        }
    }
    { /* of a wall all around, in parts, only those in the picture are drawn, the largest there first, and only as many as there is time for */
        enum { SIDES = 32 };
        static f32 v[SIDES * 12u];
        static u16 t[SIDES * 6u];
        static OskMeshOccluderPart part[SIDES];
        static const f32 one[12] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0}, cam[3] = {0, 0, 0};
        static const f32 vp[16] = {1, 0, 0, 0, 0, 0, 1, 0, 0, 1, 0, -1, 0, 1, 0, 0}; /* looks along +Y, 90 degrees */
        for (u32 k = 0; k < SIDES; k++) {
            const f32 a = 6.2831853f * (f32)k / SIDES, b = 6.2831853f * (f32)(k + 1u) / SIDES, r = 1000.f;
            const f32 q[12] = {cosf(a) * r, sinf(a) * r, -400, cosf(b) * r, sinf(b) * r, -400, cosf(b) * r, sinf(b) * r, 400, cosf(a) * r, sinf(a) * r, 400};
            const u16 i0 = (u16)(k * 4u), tr[6] = {i0, (u16)(i0 + 2u), (u16)(i0 + 1u), i0, (u16)(i0 + 3u), (u16)(i0 + 2u)}; /* seen from within */
            memcpy(v + k * 12u, q, sizeof q), memcpy(t + k * 6u, tr, sizeof tr);
            const f32 m = 0.5f * (a + b), len = 2.f * r * sinf(0.5f * (b - a));
            part[k] = (OskMeshOccluderPart){.mid = {cosf(m) * r, sinf(m) * r, 0}, .radius = 0.5f * sqrtf(len * len + 800.f * 800.f),
                                            .facing = {-cosf(m) * len * 800.f, -sinf(m) * len * 800.f, 0}, .area = len * 800.f,
                                            .vert_first = i0, .vert_count = 4, .tri_first = (u16)(k * 2u), .tri_count = 2};
        }
        memset(&g_b, 0, sizeof g_b);
        OskOccAsyncObj *o = &g_b.obj[0];
        memcpy(o->world, one, sizeof one);
        o->score = 1.f, o->verts = v, o->tris = t, o->parts = part, o->vert_count = SIDES * 4u, o->tri_count = SIDES * 2u, o->part_count = SIDES;
        u32 tris = 0;
        osk_occ_neon_begin(vp, cam, 16.f);
        u32 drawn = osk_occ_draw_best(g_b.obj, 1, cam, 16.f, 1000, &tris);
        osk_occ_neon_finish();
        CHECK(drawn >= SIDES / 4u && drawn <= SIDES / 2u && tris == drawn * 2u);
        CHECK(osk_occ_neon_test_aabb((f32[3]){-300, 1500, -100}, (f32[3]){300, 1600, 100}));
        CHECK(!osk_occ_neon_test_aabb((f32[3]){-300, 500, -100}, (f32[3]){300, 600, 100}));
        /* from outside */
        const f32 back[3] = {0, -3000, 0};
        f32 vp2[16];
        memcpy(vp2, vp, sizeof vp2);
        vp2[11] += 3000.f, vp2[15] += 3000.f;
        osk_occ_neon_begin(vp2, back, 16.f);
        drawn = osk_occ_draw_best(g_b.obj, 1, back, 16.f, 1000, &tris);
        CHECK(drawn >= SIDES / 2u && drawn <= SIDES * 2u / 3u); /* but the inside of its far part, over the near one: 219 degrees of it from there */
        osk_occ_neon_begin(vp, cam, 16.f);
        CHECK(osk_occ_draw_best(g_b.obj, 1, cam, 16.f, 12, &tris) == 6 && tris == 12); /* no more than there is time for */
        osk_occ_neon_shutdown();
    }
    { /* triangles four at a time or one by one: the same picture */
        enum { NV = 200, NT = 399 };
        static f32 v[NV * 3];
        static u16 t[NT * 3];
        static f32 one[OSK_OCCN_W * OSK_OCCN_H];
        static const f32 vp[16] = {1, 0, 0, 0, 0, 0, 1, 0, 0, 1, 0, -1, 0, 1, 0, 0}, cam[3] = {0, 0, 0};
        u32 seed = 7u;
        for (u32 round = 0; round < 40u; round++) {
            const f32 size = round % 2u ? 40.f : 600.f;
            for (u32 k = 0; k < NV * 3u; k++) seed = seed * 1664525u + 1013904223u, v[k] = ((f32)(seed >> 16) / 65536.f - 0.5f) * size + (k % 3u == 1u ? size * 0.4f : 0.f);
            for (u32 k = 0; k < NT * 3u; k++) seed = seed * 1664525u + 1013904223u, t[k] = (u16)(20u + (seed >> 16) % (NV - 20u));
            u32 n[2];
            for (int scalar = 0; scalar < 2; scalar++) {
                osk_occ_neon_begin(vp, cam, 8.f);
                osk_occ_neon_set_scalar_force(scalar);
                n[scalar] = osk_occ_neon_add_part(NULL, v, 20u, NV - 20u, t, NT);
                osk_occ_neon_finish();
                const f32 *z = osk_occ_neon_buffer(NULL, NULL);
                if (!scalar) memcpy(one, z, sizeof one);
                else for (u32 k = 0; k < OSK_OCCN_W * OSK_OCCN_H; k++) CHECK(fabsf(z[k] - one[k]) <= 1e-3f * (z[k] + one[k]) + 1e-7f);
            }
            osk_occ_neon_set_scalar_force(0);
            CHECK(n[0] > 5u && n[0] + 2u >= n[1] && n[1] + 2u >= n[0]);
        }
        osk_occ_neon_shutdown();
    }
    printf("world_occ_async ok\n");
    return 0;
}
