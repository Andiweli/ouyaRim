/* engine/game/physics: bodies fall, land flat, come to rest and sleep; tip over an edge; roll down a slope; stack;
 * are shoved by a walker; balls touch edges as edges (a block's side, a table's edge, a crate's floor and wall at once);
 * and cost little. */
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

/* an open crate (40 x 40 x 30, walls and floor 2 thick): a hollow body of five box pieces, its corners the outer box's */
static u8 g_crate[8192];
static u32 make_crate(void) {
    OskPhysHeader *h = (OskPhysHeader *)(void *)g_crate;
    memset(g_crate, 0, sizeof g_crate);
    const f32 box[5][6] = {{-20, -20, 0, 20, 20, 2}, {-20, -20, 0, -18, 20, 30}, {18, -20, 0, 20, 20, 30},
                           {-18, -20, 0, 18, -18, 30}, {-18, 18, 0, 18, 20, 30}};
    h->magic = OSK_PHYSICS_MAGIC, h->version = OSK_PHYSICS_VERSION, h->body_count = 1, h->vert_count = 8, h->plane_count = 35;
    OskPhysBody *d = (OskPhysBody *)(h + 1);
    d->mesh_key = 2000, d->mass = 20.f, d->friction = 0.5f, d->restitution = 0.4f, d->ang_damp = 0.05f;
    d->com[2] = 8.f;
    d->inertia[0] = d->inertia[1] = 20.f * (40 * 40 + 30 * 30) / 12.f, d->inertia[2] = 20.f * (40 * 40 + 40 * 40) / 12.f;
    d->rot[0] = d->rot[4] = d->rot[8] = 1.f;
    d->radius = sqrtf(20 * 20 * 2 + 22 * 22);
    d->vert_count = 8, d->plane_count = 35, d->pieces = 5;
    f32 *v = (f32 *)(void *)(d + 1), *p = v + 24;
    for (int c = 0; c < 8; c++) v[c * 3] = c & 1 ? 20.f : -20.f, v[c * 3 + 1] = c & 2 ? 20.f : -20.f, v[c * 3 + 2] = c & 4 ? 30.f : 0.f;
    for (int b = 0; b < 5; b++) {
        const f32 *x = box[b], pl[7][4] = {{0, 0, 0, 6}, {1, 0, 0, x[3]}, {-1, 0, 0, -x[0]}, {0, 1, 0, x[4]}, {0, -1, 0, -x[1]},
                                         {0, 0, 1, x[5]}, {0, 0, -1, -x[2]}};
        memcpy(p + b * 28, pl, sizeof pl);
    }
    return (u32)(sizeof *h + sizeof *d + 24 * 4 + 35 * 16);
}

int main(void) {
    OskCollisionWorld *w = test_world();
    test_floor(w, -2000, -2000, 2000, 2000, 0.f);
    { /* a 20 degree ramp along +x, x 2000..3000 */
        const f32 t = tanf(20.f * 3.14159f / 180.f);
        const f32 a[3] = {2000, -500, 0}, b[3] = {3000, -500, 1000 * t}, c[3] = {3000, 500, 1000 * t}, d[3] = {2000, 500, 0};
        test_quad(w, a, b, c, d, 101);
    }
    { /* a 35 degree ramp along +x, x 2000..3000, y 1000..2000 (steeper than the boxes' friction holds) */
        const f32 t = tanf(35.f * 3.14159f / 180.f);
        const f32 a[3] = {2000, 1000, 0}, b[3] = {3000, 1000, 1000 * t}, c[3] = {3000, 2000, 1000 * t}, d[3] = {2000, 2000, 0};
        test_quad(w, a, b, c, d, 102);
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
        if (!(fabsf(m[3]) < 2.f && fabsf(m[7]) < 2.f)) printf("drift %.2f %.2f\n", (double)m[3], (double)m[7]);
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
    /* ---- against havok's rules (what Skyrim's clutter does): free fall, restitution, friction cone, damping ---- */
    { /* 8: free fall: z0 - g t^2 / 2 (g = 9.8 m/s^2 at 70 units a metre = 686), untouched by damping 0 */
        f32 m[12];
        ident(m, -1500, 1500, 1000);
        const u32 h = osk_phys_add(osk_phys_def(1000), m, 8, 1);
        run(w, 0.5f, NULL, 0);
        CHECK_NEAR(lowest(h, he[0]), 1000.f - 0.5f * 686.f * 0.25f, 3.f);
        osk_phys_remove(h);
    }
    { /* 9: bounce: dropped flat from 200 units it comes back up to about e^2 * 200 (e = havok's mix of its 0.4 and the
       * world's 0.4), then settles; never higher than it fell */
        f32 m[12];
        ident(m, -1500, 1000, 200);
        const u32 h = osk_phys_add(osk_phys_def(1003), m, 9, 1);
        f32 top = 0.f;
        int landed = 0;
        for (int i = 0; i < 180; i++) {
            osk_phys_step(w, 1.f / 60.f, NULL, 0);
            const f32 z = lowest(h, he[3]);
            if (z < 3.f) landed = 1;
            else if (landed && z > top) top = z;
            if (landed && top > 3.f && z < 3.f) break; /* (down again) */
        }
        printf("physics: bounce from 200 rose to %.1f (havok: about %.1f)\n", (double)top, 0.4 * 0.4 * 200.0);
        CHECK(top > 0.16f * 200.f * 0.5f && top < 0.16f * 200.f * 1.6f);
        run(w, 4.f, NULL, 0);
        CHECK(!osk_phys_awake(h));
        osk_phys_remove(h);
    }
    { /* 10: friction cone: mu = sqrt(0.5 * 0.5) holds it on 20 degrees (tan 0.36), not on 35 (tan 0.70): there it
       * slides, g (sin - mu cos) = 112 units/s^2, about 224 units in 2 s */
        for (int ramp = 0; ramp < 2; ramp++) {
            const f32 th = (ramp ? 35.f : 20.f) * 3.14159f / 180.f, c = cosf(th), s = sinf(th);
            const f32 y = ramp ? 1500.f : 0.f, x = 2600.f, z = (x - 2000.f) * tanf(th);
            /* box 1002 (15 x 15 x 5) lying on the slope: its up turned to the slope's normal (-sin, 0, cos) */
            f32 m[12] = {c, 0, -s, x - s * 0.3f, 0, 1, 0, y, s, 0, c, z + c * 0.3f};
            const u32 h = osk_phys_add(osk_phys_def(1002), m, 10 + ramp, 1);
            for (int fr = 0; fr < 120; fr++) {
                osk_phys_step(w, 1.f / 60.f, NULL, 0);
            }
            f32 e[12];
            osk_phys_matrix(h, e);
            const f32 moved = sqrtf((e[3] - m[3]) * (e[3] - m[3]) + (e[11] - m[11]) * (e[11] - m[11]));
            printf("physics: on %.0f degrees it moved %.1f in 2 s (havok: %s)\n", ramp ? 35.0 : 20.0, (double)moved,
                   ramp ? "about 224" : "0");
            if (ramp) CHECK(moved > 224.f * 0.6f && moved < 224.f * 1.3f && e[3] < m[3]);
            else CHECK(moved < 4.f);
            CHECK(e[10] > 0.95f * c); /* it slid, it did not tumble */
            osk_phys_remove(h);
        }
    }
    { /* a blast's push by the game's rule: 150 x the layer's factor x the force, less for what weighs under 5 kg */
        CHECK_NEAR(osk_phys_gameplay_impulse(10.f, 4, 20.f, 0), 1500.f, 1e-2f);
        CHECK_NEAR(osk_phys_gameplay_impulse(10.f, 4, 1.f, 0), 300.f, 1e-2f);
        CHECK_NEAR(osk_phys_gameplay_impulse(10.f, 4, 1.f, 1), 1500.f, 1e-2f);
        CHECK_NEAR(osk_phys_gameplay_impulse(10.f, OSK_PHYS_LAYER_PROPS, 20.f, 0), 150.f, 1e-2f);
        CHECK_NEAR(osk_phys_gameplay_impulse(10.f, OSK_PHYS_LAYER_TRAP, 20.f, 0), 225.f, 1e-2f);
        CHECK_NEAR(osk_phys_gameplay_impulse(10.f, 8, 20.f, 0), 60.f, 1e-2f);
        f32 m[12], e[12];
        ident(m, -1000, -1500, 5000);
        const u32 h = osk_phys_add(osk_phys_def(1001), m, 11, 1);
        const f32 J[3] = {100.f * osk_phys_mass(h), 0.f, 0.f};
        osk_phys_impulse(h, NULL, J, NULL);
        run(w, 0.1f, NULL, 0);
        osk_phys_matrix(h, e);
        CHECK(e[3] - m[3] > 8.f && e[3] - m[3] < 10.1f); /* 100 units/s */
        osk_phys_remove(h);
    }
    { /* 11: linear damping: havok's v *= 1 - d dt a step; d = 1/s: thrown at 300 units/s it goes 300 (1 - e^-1) = 190
       * across in the first second of flight */
        OskPhysBody *d = (OskPhysBody *)(uintptr_t)osk_phys_def(1001);
        const f32 keep = d->lin_damp;
        d->lin_damp = 1.f;
        f32 m[12];
        ident(m, -1000, -1500, 5000);
        const u32 h = osk_phys_add(d, m, 11, 1);
        const f32 v[3] = {300.f, 0.f, 0.f};
        osk_phys_push(h, NULL, v);
        run(w, 1.f, NULL, 0);
        f32 e[12];
        osk_phys_matrix(h, e);
        CHECK_NEAR(e[3] - m[3], 300.f * (1.f - expf(-1.f)), 8.f);
        osk_phys_remove(h);
        d->lin_damp = keep;
    }
    { /* 12: a ball rolls without slipping: its spin keeps up with its speed (w r = v) down the 20 degree ramp */
        f32 m[12];
        ident(m, 2900, -200, 1000 * tanf(0.349f) * 0.9f + 9.f);
        const u32 h = osk_phys_add_sphere(8.f, 2.f, m, 12);
        f32 c0[3], c1[3], r;
        run(w, 0.5f, NULL, 0);
        osk_phys_sphere(h, c0, &r);
        run(w, 0.25f, NULL, 0);
        osk_phys_sphere(h, c1, &r);
        /* rolling: a = g sin / (1 + 2/5) = 5/7 g sin = 168 units/s^2 (sliding without friction would be 235) */
        const f32 dist = sqrtf((c1[0] - c0[0]) * (c1[0] - c0[0]) + (c1[2] - c0[2]) * (c1[2] - c0[2]));
        const f32 roll = 0.5f * 168.f * (0.75f * 0.75f - 0.5f * 0.5f), slide = 0.5f * 235.f * (0.75f * 0.75f - 0.5f * 0.5f);
        printf("physics: ball rolled %.1f in the quarter second (rolling %.1f, sliding %.1f)\n", (double)dist, (double)roll, (double)slide);
        CHECK(dist > roll * 0.8f && dist < (roll + slide) * 0.5f + 2.f);
        osk_phys_remove(h);
    }
    { /* 13: momentum: a light box hit by a heavy one at 300 units/s goes off faster than the heavy one comes on */
        f32 m[12];
        ident(m, -500, -1000, 0.5f);
        const u32 light = osk_phys_add(osk_phys_def(1003), m, 13, 1);
        ident(m, -560, -1000, 0.5f);
        const u32 heavy = osk_phys_add(osk_phys_def(1002), m, 14, 1);
        const f32 v[3] = {300.f, 0.f, 0.f};
        osk_phys_push(heavy, NULL, v);
        for (int fr = 0; fr < 30; fr++) {
            osk_phys_step(w, 1.f / 60.f, NULL, 0);
        }
        f32 a[12], b[12];
        osk_phys_matrix(light, a), osk_phys_matrix(heavy, b);
        printf("physics: hit, the light box went %.1f, the heavy one %.1f\n", (double)(a[3] + 500.f), (double)(b[3] + 560.f));
        CHECK(a[3] > -500.f + 30.f);            /* it was driven along */
        CHECK(a[3] - 6.f > b[3] + 15.f - 1.5f); /* ahead of the heavy one, not run over (no overlap) */
        osk_phys_remove(light), osk_phys_remove(heavy);
    }
    { /* 7: cost: 24 boxes tumbling onto each other for 2 s */
        osk_phys_clear();
        f32 m[12];
        for (u32 i = 0; i < OSK_PHYS_AWAKE; i++) {
            ident(m, (f32)(i % 6) * 25.f - 1000.f, (f32)(i / 6) * 25.f, 40.f + (f32)i * 3.f);
            osk_phys_add(osk_phys_def(1000 + (i & 3)), m, 100 + i, 1);
        }
        const u64 t0 = osk_time_us();
        u32 aw = 0, ct = 0;
        for (int fr = 0; fr < 120; fr++) {
            osk_phys_step(w, 1.f / 60.f, NULL, 0);
            aw += osk_phys_stats()->awake, ct += osk_phys_stats()->contacts;
        }
        const double us = (double)(osk_time_us() - t0) / 120.0;
        printf("physics: awake %.1f contacts %.1f a frame on average\n", aw / 120.0, ct / 120.0);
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
    { /* 14: a hollow body (an open crate of five pieces, as havok's list shape): a ball dropped over it falls in and lies
       * on its floor, not on a lid it does not have (Helgen's head into the crate) */
        osk_phys_clear();
        CHECK(osk_phys_set_table(g_crate, make_crate()));
        f32 m[12];
        ident(m, 1500, -1500, 0.5f);
        const u32 crate = osk_phys_add(osk_phys_def(2000), m, 20, 0);
        ident(m, 1503, -1498, 90.f);
        const u32 ball = osk_phys_add_sphere(8.f, 4.5f, m, 21);
        run(w, 3.f, NULL, 0);
        f32 c[3], r;
        osk_phys_sphere(ball, c, &r);
        printf("physics: the ball came to rest at z %.1f in the crate (its floor + radius: %.1f)\n", (double)c[2], 0.5 + 2.0 + 8.0);
        CHECK_NEAR(c[2], 10.5f, 2.f);
        CHECK(fabsf(c[0] - 1500.f) < 12.f && fabsf(c[1] + 1500.f) < 12.f);
        osk_phys_matrix(crate, m);
        CHECK(m[10] > 0.95f); /* the crate stays upright */
        /* 17: rolled across its floor into a wall it stays in: floor and wall hold it at once (one piece at a time, the
         * wall it was pressed into let it in, then threw it out) */
        osk_phys_remove(ball);
        ident(m, 1500, -1500, 10.6f);
        const u32 roll = osk_phys_add_sphere(8.f, 4.5f, m, 22);
        osk_phys_push(roll, NULL, (const f32[3]){100.f, 0.f, 0.f});
        f32 top = 0.f;
        for (int fr = 0; fr < 120; fr++) {
            osk_phys_step(w, 1.f / 60.f, NULL, 0);
            osk_phys_sphere(roll, c, &r);
            if (c[2] > top) top = c[2];
        }
        osk_phys_matrix(crate, m);
        printf("physics: rolled into the crate's wall: at x %.1f (wall at %.1f), highest z %.1f\n", (double)(c[0] - m[3]),
               18.0 - 8.0, (double)top);
        CHECK(c[0] - m[3] < 18.f - 8.f + 1.f && top < 14.f);
        CHECK(m[10] > 0.95f);
        osk_phys_clear();
    }
    { /* 15: a ball rolled against a block's side stops there: it is beside the top face, not under it (Helgen's head went
       * 12 units up through the block's top in a substep and flew) */
        const f32 x0 = -1500, x1 = -1460, y0 = 1200, y1 = 1240, z1 = 30;
        test_quad(w, (const f32[3]){x0, y0, z1}, (const f32[3]){x1, y0, z1}, (const f32[3]){x1, y1, z1}, (const f32[3]){x0, y1, z1}, 103);
        test_quad(w, (const f32[3]){x0, y0, 0}, (const f32[3]){x0, y1, 0}, (const f32[3]){x0, y1, z1}, (const f32[3]){x0, y0, z1}, 103);
        test_quad(w, (const f32[3]){x1, y0, 0}, (const f32[3]){x1, y1, 0}, (const f32[3]){x1, y1, z1}, (const f32[3]){x1, y0, z1}, 103);
        test_quad(w, (const f32[3]){x0, y0, 0}, (const f32[3]){x1, y0, 0}, (const f32[3]){x1, y0, z1}, (const f32[3]){x0, y0, z1}, 103);
        test_quad(w, (const f32[3]){x0, y1, 0}, (const f32[3]){x1, y1, 0}, (const f32[3]){x1, y1, z1}, (const f32[3]){x0, y1, z1}, 103);
        f32 m[12], c[3], r, top = 0.f;
        ident(m, -1560, 1220, 8.f);
        const u32 h = osk_phys_add_sphere(8.f, 4.5f, m, 15);
        osk_phys_push(h, NULL, (const f32[3]){150.f, 0.f, 0.f});
        for (int fr = 0; fr < 90; fr++) {
            osk_phys_step(w, 1.f / 60.f, NULL, 0);
            osk_phys_sphere(h, c, &r);
            if (c[2] > top) top = c[2];
        }
        printf("physics: a ball rolled into a block's side: highest z %.1f (on the ground: 8), x %.1f (side at %.1f)\n",
               (double)top, (double)c[0], (double)(x0 - 8.f));
        CHECK(top < 11.f && c[0] < x0 - 7.f);
        osk_phys_remove(h);
    }
    { /* 16: a ball on a table top with its middle just past the edge rolls off; just inside, it stays */
        test_quad(w, (const f32[3]){-1800, 1500, 40}, (const f32[3]){-1700, 1500, 40}, (const f32[3]){-1700, 1600, 40},
                  (const f32[3]){-1800, 1600, 40}, 104);
        f32 m[12], c[3], r;
        ident(m, -1700 + 3.f, 1550, 48.05f);
        const u32 off = osk_phys_add_sphere(8.f, 2.f, m, 16);
        ident(m, -1700 - 3.f, 1520, 48.05f);
        const u32 on = osk_phys_add_sphere(8.f, 2.f, m, 17);
        run(w, 1.f, NULL, 0);
        osk_phys_sphere(off, c, &r);
        const f32 zoff = c[2];
        osk_phys_sphere(on, c, &r);
        printf("physics: on a table's edge: middle 3 past it, at z %.1f (fell: 8); 3 inside, at z %.1f (stays: 48)\n",
               (double)zoff, (double)c[2]);
        CHECK(zoff < 20.f);
        CHECK_NEAR(c[2], 48.f, 1.f);
        osk_phys_remove(off), osk_phys_remove(on);
    }
    { /* 18: Helgen execution basket (CrateOpen01.nif at scale 0.66, 20 kg) + severed head (r=8.5, 4.5 kg):
       * the head dropping into the basket (even grazing the wall/rim, and even when the basket starts 2 units sunk
       * into cobblestones) must NEVER make the basket jump up! */
        osk_phys_clear();
        CHECK(osk_phys_set_table(g_crate, make_crate()));
        for (int sunk = 0; sunk < 3; sunk++) {
            const f32 sc = 0.66f, z0 = sunk ? -2.0f : 0.0f;
            const int start_awake = sunk == 2; /* also test waking a crate sunk -2.0 into cobblestones! */
            f32 m[12] = {sc, 0, 0, 1500.f, 0, sc, 0, -1500.f, 0, 0, sc, z0};
            const u32 crate = osk_phys_add(osk_phys_def(2000), m, 30 + (u32)sunk, start_awake);
            ident(m, 1495.f, -1500.f, 45.f);
            const u32 head = osk_phys_add_sphere(8.5f, 4.5f, m, 40 + (u32)sunk);
            osk_phys_set_damping(head, 0.6f, 5.f);
            osk_phys_push(head, NULL, (const f32[3]){75.f, 0.f, -30.f});
            f32 max_cz = -1e9f;
            for (int fr = 0; fr < 180; fr++) {
                osk_phys_step(w, 1.f / 60.f, NULL, 0);
                osk_phys_matrix(crate, m);
                if (m[11] > max_cz) max_cz = m[11];
            }
            printf("physics: Helgen basket (%s) max z %.2f (must stay planted near 0, never jump)\n",
                   sunk == 2 ? "sunk -2.0 awake" : sunk ? "sunk -2.0 asleep" : "flush 0.0", (double)max_cz);
            CHECK(max_cz < 1.2f);
            CHECK(m[10] > 0.60f); /* stays upright (scale 0.66) */
            osk_phys_remove(crate), osk_phys_remove(head);
        }
    }
    { /* 19: Native Skyrim player-object interaction (TESV.exe 0x00d1a160 / 0x00d63540 / 0x00d313e0):
       * - Light clutter is kicked cleanly aside and does NOT stick to the player capsule.
       * - Walking AWAY from an object never drags or wakes it.
       * - Objects >= fMoveLimitMass (95 kg) or on L_DEBRIS_SMALL (19) / L_PROJECTILE (6) are never moved by walking. */
        osk_phys_clear();
        const f32 he2[4][3] = {{8, 8, 6}, {15, 15, 10}, {6, 6, 4}, {6, 6, 4}};
        const f32 m2[4] = {5.f, 100.f, 3.f, 3.f};
        CHECK(osk_phys_set_table(g_table, make_table(he2, m2, 4)));
        /* Set layers on defs 1000..1003 */
        OskPhysBody *d0 = (OskPhysBody *)(uintptr_t)osk_phys_def(1000);
        OskPhysBody *d1 = (OskPhysBody *)(uintptr_t)osk_phys_def(1001);
        OskPhysBody *d2 = (OskPhysBody *)(uintptr_t)osk_phys_def(1002);
        OskPhysBody *d3 = (OskPhysBody *)(uintptr_t)osk_phys_def(1003);
        d0->layer = OSK_PHYS_LAYER_CLUTTER;
        d1->layer = OSK_PHYS_LAYER_CLUTTER;      /* 100 kg >= 95 kg fMoveLimitMass */
        d2->layer = OSK_PHYS_LAYER_DEBRIS_SMALL; /* layer 19: no collision with CHARCONTROLLER */
        d3->layer = OSK_PHYS_LAYER_PROJECTILE;   /* layer 6: mult = 0 */
        CHECK(osk_phys_char_can_push(d0) == 1);
        CHECK(osk_phys_char_can_push(d1) == 0);
        CHECK(osk_phys_char_can_push(d2) == 0);
        CHECK(osk_phys_char_can_push(d3) == 0);

        /* 19a: Walk straight through a 5 kg clutter box for 2 s: it clears out of the path (no sticking!). */
        f32 m[12];
        ident(m, 0, 0, 0.2f);
        const u32 light = osk_phys_add(d0, m, 50, 0);
        OskPhysChar ch = {{-60, 0, 0}, 22.f, 128.f, {250.f, 0.f, 0.f}};
        for (int fr = 0; fr < 120; fr++) {
            ch.feet[0] += 250.f / 60.f;
            osk_phys_step(w, 1.f / 60.f, &ch, 1);
        }
        osk_phys_matrix(light, m);
        const f32 sep = sqrtf((m[3] - ch.feet[0]) * (m[3] - ch.feet[0]) + (m[7] - ch.feet[1]) * (m[7] - ch.feet[1]));
        printf("physics: after player walked 500u past 5kg clutter: obj at (%.1f, %.1f), player at (%.1f, %.1f), sep %.1f\n",
               (double)m[3], (double)m[7], (double)ch.feet[0], (double)ch.feet[1], (double)sep);
        CHECK(fabsf(m[3]) > 5.f || fabsf(m[7]) > 5.f); /* was pushed */
        CHECK(sep > 80.f);                              /* did NOT stick to the player! */
        osk_phys_remove(light);

        /* 19b: Walking AWAY from a nearby object never drags or wakes it. */
        ident(m, 200, 0, 0.2f);
        const u32 behind = osk_phys_add(d0, m, 51, 0);
        OskPhysChar away = {{215, 0, 0}, 22.f, 128.f, {250.f, 0.f, 0.f}};
        for (int fr = 0; fr < 30; fr++) {
            away.feet[0] += 250.f / 60.f;
            osk_phys_step(w, 1.f / 60.f, &away, 1);
        }
        osk_phys_matrix(behind, m);
        CHECK(!osk_phys_awake(behind) && fabsf(m[3] - 200.f) < 0.01f);
        osk_phys_remove(behind);

        /* 19c: Heavy (>= 95 kg), L_DEBRIS_SMALL (19), and L_PROJECTILE (6) never move when walked into. */
        ident(m, 400, 0, 0.2f);
        const u32 hvy = osk_phys_add(d1, m, 52, 0);
        ident(m, 440, 0, 0.2f);
        const u32 deb = osk_phys_add(d2, m, 53, 0);
        ident(m, 480, 0, 0.2f);
        const u32 prj = osk_phys_add(d3, m, 54, 0);
        OskPhysChar walk = {{360, 0, 0}, 22.f, 128.f, {250.f, 0.f, 0.f}};
        for (int fr = 0; fr < 45; fr++) {
            walk.feet[0] += 250.f / 60.f;
            osk_phys_step(w, 1.f / 60.f, &walk, 1);
        }
        CHECK(!osk_phys_awake(hvy) && !osk_phys_awake(deb) && !osk_phys_awake(prj));
        osk_phys_clear();
    }
    { /* 20: v3 physics.osk fixed_bases (STAT/SCOL) and fixed_refs (DisableHavokOnLoad) binary search tables. */
        const f32 he3[1][3] = {{8, 8, 6}};
        const f32 m3[1] = {5.f};
        u32 sz = make_table(he3, m3, 1);
        OskPhysHeader *h = (OskPhysHeader *)(void *)g_table;
        h->version = OSK_PHYSICS_VERSION;
        h->fixed_base_count = 3;
        h->fixed_ref_count = 2;
        u32 *fb = (u32 *)(void *)(g_table + sz);
        fb[0] = 0x0003fa65u, fb[1] = 0x0009151cu, fb[2] = 0x000b1b70u; /* antlers, lantern, ruinspot01 static */
        fb[3] = 0x00012345u, fb[4] = 0x000d56d1u;                      /* DisableHavokOnLoad refs */
        CHECK(osk_phys_set_table(g_table, sz + 5u * 4u));
        CHECK(osk_phys_is_fixed_base(0x0009151cu) == 1);
        CHECK(osk_phys_is_fixed_base(0x0003fa65u) == 1);
        CHECK(osk_phys_is_fixed_base(0x0004138du) == 0); /* MSTT CrateOpen: NOT fixed */
        CHECK(osk_phys_is_fixed_ref(0x000d56d1u) == 1);
        CHECK(osk_phys_is_fixed_ref(0x0010fb27u) == 0);  /* Helgen basket: NOT fixed */
    }
    { /* 21: Degenerate sphere radius=0 and negative/tiny dt carry guards (no Div0 / NaN / negative-to-u32 UB). */
        f32 m[12];
        ident(m, 0, 0, 50);
        const u32 sh = osk_phys_add_sphere(0.f, 0.f, m, 999);
        CHECK(sh != OSK_PHYS_NONE);
        osk_phys_step(w, -0.05f, NULL, 0);
        osk_phys_step(w, 0.f, NULL, 0);
        run(w, 1.f, NULL, 0);
        osk_phys_matrix(sh, m);
        CHECK(isfinite(m[3]) && isfinite(m[7]) && isfinite(m[11]));
        osk_phys_remove(sh);
    }
    { /* 22: < 30 FPS (20 FPS) free-fall matches 60 FPS (1.0x gravity, no slow-motion) */
        osk_phys_clear();
        const f32 he4[2][3] = {{8, 8, 6}, {8, 8, 6}};
        const f32 m4[2] = {5.f, 5.f};
        CHECK(osk_phys_set_table(g_table, make_table(he4, m4, 2)));
        f32 m[12];
        ident(m, -1200, 1200, 1000.f);
        const u32 h60 = osk_phys_add(osk_phys_def(1000), m, 220, 1);
        for (int i = 0; i < 30; i++) osk_phys_step(w, 1.f / 60.f, NULL, 0);
        const f32 z60 = lowest(h60, he4[0]);
        osk_phys_remove(h60);

        ident(m, -1200, 1200, 1000.f);
        const u32 h20 = osk_phys_add(osk_phys_def(1000), m, 221, 1);
        for (int i = 0; i < 10; i++) osk_phys_step(w, 1.f / 20.f, NULL, 0);
        const f32 z20 = lowest(h20, he4[0]);
        CHECK_NEAR(z20, z60, 2.5f);
        CHECK_NEAR(z20, 1000.f - 0.5f * 686.7f * 0.25f, 3.f);
        osk_phys_remove(h20);
    }
    { /* 23: Body-body collision layer filter: DEBRIS_SMALL and NONCOLLIDABLE do not collide with clutter */
        osk_phys_clear();
        const f32 he5[3][3] = {{8, 8, 6}, {8, 8, 6}, {8, 8, 6}};
        const f32 m5[3] = {5.f, 5.f, 5.f};
        CHECK(osk_phys_set_table(g_table, make_table(he5, m5, 3)));
        OskPhysBody *dc = (OskPhysBody *)(uintptr_t)osk_phys_def(1000);
        OskPhysBody *ds = (OskPhysBody *)(uintptr_t)osk_phys_def(1001);
        OskPhysBody *dn = (OskPhysBody *)(uintptr_t)osk_phys_def(1002);
        dc->layer = OSK_PHYS_LAYER_CLUTTER;
        ds->layer = OSK_PHYS_LAYER_DEBRIS_SMALL;
        dn->layer = OSK_PHYS_LAYER_NONCOLLIDABLE;
        f32 m[12];
        ident(m, 0, 0, 0.2f);
        const u32 clutter = osk_phys_add(dc, m, 230, 0); /* asleep */
        ident(m, -25, 0, 0.2f);
        const u32 small_deb = osk_phys_add(ds, m, 231, 1);
        osk_phys_push(small_deb, NULL, (const f32[3]){200.f, 0.f, 0.f});
        ident(m, 0, -25, 0.2f);
        const u32 noncol = osk_phys_add(dn, m, 232, 1);
        osk_phys_push(noncol, NULL, (const f32[3]){0.f, 200.f, 0.f});
        run(w, 0.5f, NULL, 0);
        CHECK(!osk_phys_awake(clutter));
        osk_phys_matrix(clutter, m);
        CHECK_NEAR(m[3], 0.f, 0.05f);
        CHECK_NEAR(m[7], 0.f, 0.05f);
        osk_phys_clear();
    }
    { /* 24: Large lin_damp clamps >= 0 (never flips velocity); ang_damp allows 0.01 (fWheelAngDamp);
       * shove() never overshoots player speed and handles falling vel[2] onto clutter;
       * osk_phys_set_motion_type() toggles keyframed vs dynamic cleanly. */
        const f32 he6[2][3] = {{8, 8, 6}, {8, 8, 6}};
        const f32 m6[2] = {2.f, 5.f};
        CHECK(osk_phys_set_table(g_table, make_table(he6, m6, 2)));
        OskPhysBody *d0 = (OskPhysBody *)(uintptr_t)osk_phys_def(1000);
        d0->layer = OSK_PHYS_LAYER_PROPS;
        d0->ang_damp = 0.01f;
        f32 m[12];
        ident(m, -1000, -1000, 1000.f);
        const u32 hd = osk_phys_add(d0, m, 240, 1);
        osk_phys_set_damping(hd, 500.f, 0.01f);
        osk_phys_push(hd, NULL, (const f32[3]){300.f, 0.f, 0.f});
        osk_phys_step(w, 1.f / 60.f, NULL, 0);
        osk_phys_matrix(hd, m);
        CHECK(m[3] >= -1000.f && isfinite(m[3])); /* never reversed velocity */
        osk_phys_remove(hd);

        /* shove() with PROPS layer (1.5x lmult) must not overshoot player speed */
        ident(m, 0, 0, 0.2f);
        const u32 hp = osk_phys_add(d0, m, 241, 0);
        OskPhysChar ch = {{-20, 0, 0}, 24.f, 128.f, {120.f, 0.f, 0.f}};
        osk_phys_step(w, 1.f / 60.f, &ch, 1);
        osk_phys_matrix(hp, m);
        const f32 dx_step = sqrtf(m[3] * m[3] + m[7] * m[7]);
        CHECK(dx_step <= 120.f / 60.f + 1.0f); /* speed never overshoots player's 120 u/s */
        osk_phys_remove(hp);

        /* falling vertically onto clutter (vel[2] < 0) wakes and pushes it */
        ident(m, 500, 0, 0.2f);
        const u32 hf = osk_phys_add(d0, m, 242, 0);
        OskPhysChar faller = {{502, 0, 6.f}, 24.f, 128.f, {0.f, 0.f, -300.f}};
        osk_phys_step(w, 1.f / 60.f, &faller, 1);
        CHECK(osk_phys_awake(hf));
        osk_phys_remove(hf);

        /* osk_phys_set_motion_type(ref, 1) freezes dynamic body; (ref, 0) restores dynamic simulation */
        ident(m, 800, 0, 100.f);
        const u32 hk = osk_phys_add(d0, m, 0x000AA123u, 1);
        CHECK(osk_phys_set_motion_type(0x000AA123u, 1) == 1);
        CHECK(osk_phys_is_keyframed(hk) == 1 && !osk_phys_awake(hk));
        osk_phys_push(hk, NULL, (const f32[3]){300.f, 0.f, 0.f});
        run(w, 0.5f, NULL, 0);
        osk_phys_matrix(hk, m);
        CHECK_NEAR(m[11], 100.f, 0.01f); /* stayed suspended while keyframed */
        CHECK(osk_phys_set_motion_type(0x000AA123u, 0) == 1);
        CHECK(osk_phys_is_keyframed(hk) == 0 && osk_phys_awake(hk));
        run(w, 0.5f, NULL, 0);
        osk_phys_matrix(hk, m);
        CHECK(m[11] < 50.f); /* fell once switched back to dynamic */
        osk_phys_clear();
    }
    { /* awake cap: sleeping boxes woken by falling ones during a step never leave more than OSK_PHYS_AWAKE awake */
        u32 hs[OSK_PHYS_AWAKE + 8];
        f32 m[12];
        for (int i = 0; i < 8; i++) { /* asleep on the floor */
            ident(m, -1500.f + (f32)i * 100.f, -1500.f, 4.f);
            hs[OSK_PHYS_AWAKE + i] = osk_phys_add(osk_phys_def(1000), m, 100u + (u32)i, 0);
        }
        for (int i = 0; i < OSK_PHYS_AWAKE; i++) { /* falling: the first 8 land on the sleepers */
            ident(m, -1500.f + (f32)i * 100.f, -1500.f, 30.f + (f32)i);
            hs[i] = osk_phys_add(osk_phys_def(1000), m, 200u + (u32)i, 1);
        }
        int max_awake = 0;
        for (int f = 0; f < 120; f++) {
            osk_phys_step(w, 1.f / 60.f, NULL, 0);
            int n = 0;
            for (int i = 0; i < OSK_PHYS_AWAKE + 8; i++) n += hs[i] != OSK_PHYS_NONE && osk_phys_awake(hs[i]);
            if (n > max_awake) max_awake = n;
        }
        CHECK(max_awake <= OSK_PHYS_AWAKE);
        osk_phys_clear();
    }
    { /* an open crate put over somebody's head stays there, one cannot look through it, and it falls when he is gone */
        CHECK(osk_phys_set_table(g_crate, make_crate()));
        const f32 m[12] = {1, 0, 0, 700, 0, -1, 0, 0, 0, 0, -1, 145.f}; /* bottom up */
        const OskPhysBall he_is[4] = {{{700, 0, 120}, 9.f, 77u, 0}, {{681, 0, 100}, 7.f, 77u, 1}, {{719, 0, 100}, 7.f, 77u, 2}, {{700, 4, 98}, 9.f, 77u, 3}};
        const OskPhysChar walker = {{700, 0, 0}, 22.f, 128.f, {200.f, 0, 0}, 77u}, other = {{700, 0, 0}, 22.f, 128.f, {200.f, 0, 0}, 78u};
        const f32 eye[3] = {700, 0, 115}, out[3] = {0, 1, 0}, down[3] = {0, 0, -1}, low[3] = {600, -100, 40}, along[3] = {1, 0, 0}, mid[3] = {700, 0, 90}, far[3] = {900, 0, 90};
        CHECK(!osk_phys_near_people(mid, 60.f));
        const u32 h = osk_phys_add(osk_phys_def(2000), m, 5, 1);
        f32 w1[12];
        for (int i = 0; i < 300; i++) osk_phys_people(he_is, 4), osk_phys_step(w, 1.f / 60.f, NULL, 0);
        osk_phys_matrix(h, w1);
        CHECK(osk_phys_on(h) && w1[11] > 125.f && w1[11] < 140.f && w1[10] < -0.85f);
        CHECK(osk_phys_near_people(mid, 60.f) && !osk_phys_near_people(far, 60.f));
        CHECK(osk_phys_ray(eye, out, 200.f));   /* through a side */
        CHECK(!osk_phys_ray(eye, out, 10.f));   /* (not as far as that: the room in it is empty) */
        CHECK(!osk_phys_ray(eye, down, 100.f)); /* it is open there */
        CHECK(!osk_phys_ray(low, along, 200.f));
        /* he walks: what lies on himself he does not push off; somebody else would */
        osk_phys_people(he_is, 4), osk_phys_step(w, 1.f / 60.f, &walker, 1);
        f32 v[3];
        CHECK(osk_phys_velocity(h, v, NULL) && fabsf(v[0]) < 30.f);
        /* asleep on him it wakes and falls as he is gone */
        for (int i = 0; i < 900 && osk_phys_awake(h); i++) osk_phys_people(he_is, 4), osk_phys_step(w, 1.f / 60.f, NULL, 0);
        CHECK(!osk_phys_awake(h) && osk_phys_on(h));
        run(w, 3.f, NULL, 0);
        osk_phys_matrix(h, w1);
        CHECK(!osk_phys_on(h) && w1[11] < 45.f);
        /* what the player holds he does not push; let go, he does */
        const f32 at[3] = {760, 0, 60};
        OskPhysChar me = other;
        me.who = OSK_PHYS_PLAYER;
        f32 up[12];
        ident(up, 740, 0, 50);
        osk_phys_remove(h);
        const u32 g = osk_phys_add(osk_phys_def(2000), up, 6, 1);
        CHECK(osk_phys_hold(g, NULL, at));
        for (int i = 0; i < 120; i++) osk_phys_hold(g, NULL, at), osk_phys_step(w, 1.f / 60.f, NULL, 0);
        f32 now[3];
        CHECK(osk_phys_held(now) && fabsf(now[0] - at[0]) < 3.f && fabsf(now[2] - at[2]) < 3.f && osk_phys_awake(g));
        osk_phys_velocity(g, v, NULL);
        const f32 was = v[0];
        me.feet[0] = 730;
        osk_phys_hold(g, NULL, at), osk_phys_step(w, 1.f / 60.f, &me, 1);
        osk_phys_velocity(g, v, NULL);
        CHECK(fabsf(v[0] - was) < 10.f);
        osk_phys_hold(OSK_PHYS_NONE, NULL, NULL);
        CHECK(!osk_phys_held(now));
        osk_phys_step(w, 1.f / 60.f, &me, 1);
        osk_phys_velocity(g, v, NULL);
        CHECK(v[0] > 50.f);
        osk_phys_clear();
    }
    TEST_REPORT();
    return g_failures != 0;
}
