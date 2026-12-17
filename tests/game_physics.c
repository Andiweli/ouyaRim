/* engine/game/physics: bodies fall, land flat, come to rest and sleep; tip over an edge; roll down a slope; stack;
 * are shoved by a walker; and cost little. */
#include "game_test.h"

#include "core/profile.h"
#include "game/physics.h"

/* a table of n boxes (half extents he[i]), mass m, in object space centred on (0,0,he.z): sits on z = 0 */
static u8 g_table[65536];
static u32 make_table(const f32 (*he)[3], const f32 *mass, u32 n) {
    OskPhysHeader *h = (OskPhysHeader *)(void *)g_table;
    memset(g_table, 0, sizeof g_table);
    h->magic = OSK_PHYSICS_MAGIC, h->version = OSK_PHYSICS_VERSION, h->body_count = n, h->vert_count = 8 * n, h->plane_count = 6 * n;
    OskPhysBody *b = (OskPhysBody *)(h + 1);
    f32 *v = (f32 *)(void *)(b + n), *p = v + 24 * n;
    for (u32 i = 0; i < n; i++) {
        OskPhysBody *d = &b[i];
        d->mesh_key = 1000 + i;
        d->mass = mass[i], d->friction = 0.5f, d->restitution = 0.4f, d->lin_damp = 0.f, d->ang_damp = 0.05f;
        d->com[0] = d->com[1] = 0.f, d->com[2] = he[i][2];
        const f32 x = he[i][0] * 2, y = he[i][1] * 2, z = he[i][2] * 2;
        d->inertia[0] = mass[i] * (y * y + z * z) / 12.f, d->inertia[1] = mass[i] * (x * x + z * z) / 12.f, d->inertia[2] = mass[i] * (x * x + y * y) / 12.f;
        d->rot[0] = d->rot[4] = d->rot[8] = 1.f;
        d->radius = sqrtf(he[i][0] * he[i][0] + he[i][1] * he[i][1] + he[i][2] * he[i][2]);
        d->vert_first = 8 * i, d->vert_count = 8, d->plane_first = 6 * i, d->plane_count = 6;
        for (int c = 0; c < 8; c++) {
            f32 *o = v + (8 * i + c) * 3;
            o[0] = c & 1 ? he[i][0] : -he[i][0], o[1] = c & 2 ? he[i][1] : -he[i][1], o[2] = c & 4 ? 2 * he[i][2] : 0.f;
        }
        f32 *q = p + 6 * i * 4;
        const f32 pl[6][4] = {{1, 0, 0, he[i][0]}, {-1, 0, 0, he[i][0]}, {0, 1, 0, he[i][1]}, {0, -1, 0, he[i][1]}, {0, 0, 1, 2 * he[i][2]}, {0, 0, -1, 0}};
        memcpy(q, pl, sizeof pl);
    }
    return (u32)(sizeof *h + n * sizeof *b + 24 * n * 4 + 24 * n * 4);
}
static void ident(f32 m[12], f32 x, f32 y, f32 z) {
    const f32 I[12] = {1, 0, 0, x, 0, 1, 0, y, 0, 0, 1, z};
    memcpy(m, I, sizeof I);
}
static void run(OskCollisionWorld *w, f32 s, const OskPhysChar *c, u32 nc) {
    for (int i = 0; i < (int)(s * 60.f); i++) osk_phys_step(w, 1.f / 60.f, c, nc);
}
static f32 lowest(u32 h, const f32 he[3]) { /* lowest corner of a box body */
    f32 m[12], z = 1e30f;
    osk_phys_matrix(h, m);
    for (int c = 0; c < 8; c++) {
        const f32 o[3] = {c & 1 ? he[0] : -he[0], c & 2 ? he[1] : -he[1], c & 4 ? 2 * he[2] : 0.f};
        const f32 wz = m[8] * o[0] + m[9] * o[1] + m[10] * o[2] + m[11];
        if (wz < z) z = wz;
    }
    return z;
}

int main(void) {
    OskCollisionWorld *w = test_world();
    test_floor(w, -2000, -2000, 2000, 2000, 0.f);
    { /* a 20 degree ramp along +x, x 2000..3000 */
        const f32 t = tanf(20.f * 3.14159f / 180.f);
        const f32 a[3] = {2000, -500, 0}, b[3] = {3000, -500, 1000 * t}, c[3] = {3000, 500, 1000 * t}, d[3] = {2000, 500, 0};
        test_quad(w, a, b, c, d, 101);
    }
    const f32 he[4][3] = {{10, 6, 4}, {3, 3, 20}, {15, 15, 5}, {6, 6, 6}};
    const f32 mass[4] = {5, 5, 20, 3};
    CHECK(osk_phys_set_table(g_table, make_table(he, mass, 4)));
    CHECK(osk_phys_def(1002) != NULL && osk_phys_def(999) == NULL);

    { /* 1: a box dropped from 50 units lands flat, does not wander, sleeps */
        f32 m[12];
        ident(m, 0, 0, 50);
        const u32 h = osk_phys_add(osk_phys_def(1000), m, 1, 1);
        CHECK(h != OSK_PHYS_NONE);
        run(w, 4.f, NULL, 0);
        CHECK_NEAR(lowest(h, he[0]), 0.f, 1.0f);
        osk_phys_matrix(h, m);
        CHECK_NEAR(m[10], 1.f, 0.01f); /* still upright */
        CHECK(fabsf(m[3]) < 2.f && fabsf(m[7]) < 2.f);
        CHECK(!osk_phys_awake(h));
        osk_phys_remove(h);
    }
    { /* 2: a box dropped tilted 30 degrees lands on a face */
        f32 m[12];
        const f32 c = cosf(0.5236f), s = sinf(0.5236f);
        const f32 r[12] = {1, 0, 0, 300, 0, c, -s, 0, 0, s, c, 60};
        memcpy(m, r, sizeof r);
        const u32 h = osk_phys_add(osk_phys_def(1000), m, 2, 1);
        run(w, 5.f, NULL, 0);
        osk_phys_matrix(h, m);
        const f32 up = fmaxf(fabsf(m[8]), fmaxf(fabsf(m[9]), fabsf(m[10])));
        CHECK_NEAR(up, 1.f, 0.02f); /* some box axis points straight up */
        CHECK(lowest(h, he[0]) > -1.5f && lowest(h, he[0]) < 1.f);
        CHECK(!osk_phys_awake(h));
        osk_phys_remove(h);
    }
    { /* 3: a tall thin post placed leaning 15 degrees falls over */
        f32 m[12];
        const f32 c = cosf(0.26f), s = sinf(0.26f);
        const f32 r[12] = {1, 0, 0, 600, 0, c, -s, 0, 0, s, c, 0.5f};
        memcpy(m, r, sizeof r);
        const u32 h = osk_phys_add(osk_phys_def(1001), m, 3, 1);
        run(w, 4.f, NULL, 0);
        osk_phys_matrix(h, m);
        CHECK(fabsf(m[10]) < 0.1f); /* lying down */
        CHECK(lowest(h, he[1]) > -1.5f);
        osk_phys_remove(h);
    }
    { /* 4: a stack: a light box on a heavy one stays on it */
        f32 m[12];
        ident(m, -600, 0, 0.5f);
        const u32 lo = osk_phys_add(osk_phys_def(1002), m, 4, 1);
        ident(m, -600, 0, 12.f);
        const u32 hi = osk_phys_add(osk_phys_def(1003), m, 5, 1);
        run(w, 4.f, NULL, 0);
        CHECK_NEAR(lowest(hi, he[3]), 10.f, 1.5f);
        CHECK_NEAR(lowest(lo, he[2]), 0.f, 1.0f);
        osk_phys_matrix(hi, m);
        CHECK(fabsf(m[3] + 600) < 6.f && fabsf(m[7]) < 6.f);
        /* 5: a walker going through shoves them */
        OskPhysChar ch = {{-680, 0, 0}, 20.f, 120.f, {300, 0, 0}};
        for (int i = 0; i < 60; i++) {
            ch.feet[0] += 5.f;
            osk_phys_step(w, 1.f / 60.f, &ch, 1);
        }
        osk_phys_matrix(lo, m);
        CHECK(fabsf(m[7]) > 8.f || fabsf(m[3] + 600) > 8.f);
        osk_phys_remove(lo), osk_phys_remove(hi);
    }
    { /* 6: a sphere on the ramp rolls down it */
        f32 m[12];
        ident(m, 2800, 0, 1000 * tanf(0.349f) * 0.8f + 12.f);
        const u32 h = osk_phys_add_sphere(8.f, 2.f, m, 6);
        run(w, 2.f, NULL, 0);
        f32 c[3], r;
        osk_phys_sphere(h, c, &r);
        CHECK(c[0] < 2700.f);
        osk_phys_remove(h);
    }
    { /* 7: cost: 24 boxes tumbling onto each other for 2 s */
        osk_phys_clear();
        f32 m[12];
        for (u32 i = 0; i < OSK_PHYS_AWAKE; i++) {
            ident(m, (f32)(i % 6) * 25.f - 1000.f, (f32)(i / 6) * 25.f, 40.f + (f32)i * 3.f);
            osk_phys_add(osk_phys_def(1000 + (i & 3)), m, 100 + i, 1);
        }
        const u64 t0 = osk_time_us();
        run(w, 2.f, NULL, 0);
        const double us = (double)(osk_time_us() - t0) / 120.0;
        printf("physics: %u bodies, %.1f us per 60 Hz step on this host (last %u awake, %u contacts)\n", OSK_PHYS_AWAKE, us,
               osk_phys_stats()->awake, osk_phys_stats()->contacts);
        CHECK(us < 1500.0);
        run(w, 6.f, NULL, 0);
        CHECK(osk_phys_stats()->awake == 0);
        for (u32 i = 0; i < OSK_PHYS_AWAKE; i++) {
            const u32 h = osk_phys_find(100 + i);
            CHECK(lowest(h, he[i & 3]) > -2.f);
        }
    }
    TEST_REPORT();
    return g_failures != 0;
}
