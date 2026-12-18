#include "game_test.h"

#define QV OSK_TERRAIN_QUAD_VERTS

/* Build an OskTerrainHeader payload for cell (gx,gy). q_height gives the quantised s16 height at
 * cell vertex (i,j). flip(i,j) selects the SE-NW diagonal for a quadrant-local quad. */
static s16 q_height(u32 i, u32 j) { return (s16)((i * 37 + j * 91 + i * j * 13) % 400); }
static int flip(u32 i, u32 j) { return ((i ^ j) & 1) != 0; }

static void *make_terrain(s16 gx, s16 gy, size_t *size) {
    size_t vsize = (size_t)QV * QV * 16, isize = 1536 * 2;
    size_t total = sizeof(OskTerrainHeader) + 4 * vsize + isize;
    u8 *p = (u8 *)calloc(1, total);
    OskTerrainHeader h;
    memset(&h, 0, sizeof(h));
    h.magic = OSK_TERRAIN_MAGIC;
    h.version = OSK_WORLD_VERSION;
    h.vertex_format = OSK_VF_TERRAIN;
    h.grid_x = gx;
    h.grid_y = gy;
    h.pos_scale[0] = h.pos_scale[1] = 1.0f;
    h.pos_scale[2] = 0.5f;
    h.pos_bias[0] = gx * 4096.0f + 2048.0f;
    h.pos_bias[1] = gy * 4096.0f + 2048.0f;
    h.pos_bias[2] = -100.0f;
    size_t off = sizeof(h);
    for (u32 q = 0; q < 4; q++) {
        h.quad[q].vertex_offset = (u32)off;
        for (u32 j = 0; j < QV; j++)
            for (u32 i = 0; i < QV; i++) {
                u32 ci = i + ((q & 1) ? 16 : 0), cj = j + ((q & 2) ? 16 : 0);
                s16 v[4] = { (s16)((int)ci * 128 - 2048), (s16)((int)cj * 128 - 2048), q_height(ci, cj), 0 };
                memcpy(p + off + (j * QV + i) * 16, v, sizeof(v));
            }
        off += vsize;
    }
    h.index_offset = (u32)off;
    h.index_count = 1536;
    u16 *idx = (u16 *)(void *)(p + off);
    u32 k = 0;
    for (u32 j = 0; j < 16; j++)
        for (u32 i = 0; i < 16; i++) {
            u16 sw = (u16)(j * QV + i), se = (u16)(sw + 1), nw = (u16)(sw + QV), ne = (u16)(nw + 1);
            u16 a[6] = { sw, se, ne, sw, ne, nw };
            u16 b[6] = { sw, se, nw, se, ne, nw };
            memcpy(&idx[k], flip(i, j) ? b : a, 12);
            k += 6;
        }
    memcpy(p, &h, sizeof(h));
    *size = total;
    return p;
}

/* Barycentric height from the same triangle the index buffer describes. */
static f32 ref_height(s16 gx, s16 gy, f32 x, f32 y) {
    f32 lx = x - gx * 4096.0f, ly = y - gy * 4096.0f;
    u32 i = (u32)(lx / 128.0f), j = (u32)(ly / 128.0f);
    f32 fx = lx / 128.0f - (f32)i, fy = ly / 128.0f - (f32)j;
    f32 sw = q_height(i, j) * 0.5f - 100, se = q_height(i + 1, j) * 0.5f - 100;
    f32 nw = q_height(i, j + 1) * 0.5f - 100, ne = q_height(i + 1, j + 1) * 0.5f - 100;
    if (flip(i % 16, j % 16)) {
        if (fx + fy <= 1) return sw * (1 - fx - fy) + se * fx + nw * fy;
        return ne * (fx + fy - 1) + se * (1 - fy) + nw * (1 - fx);
    }
    if (fx >= fy) return sw * (1 - fx) + se * (fx - fy) + ne * fy;
    return sw * (1 - fy) + nw * (fy - fx) + ne * fx;
}

static void test_terrain(void) {
    OskCollisionWorld *w = test_world();
    size_t size;
    void *payload = make_terrain(2, -3, &size);
    CHECK(osk_collision_add_terrain(w, payload, size) == OSK_OK);
    CHECK(osk_collision_add_terrain(w, payload, 100) == OSK_ERR_FORMAT);

    double worst = 0;
    int ray_miss = 0;
    double worst_ray = 0;
    for (u32 n = 0; n < 4000; n++) {
        f32 x = 2 * 4096.0f + (f32)((n * 1237) % 40950) / 10.0f;
        f32 y = -3 * 4096.0f + (f32)((n * 7919) % 40950) / 10.0f;
        f32 z, nrm[3];
        CHECK(osk_collision_terrain_height(w, x, y, &z, nrm));
        worst = fmax(worst, fabs((double)z - ref_height(2, -3, x, y)));
        CHECK(nrm[2] > 0 && fabsf(nrm[0] * nrm[0] + nrm[1] * nrm[1] + nrm[2] * nrm[2] - 1) < 1e-4f);
        f32 o[3] = { x, y, 1000 }, down[3] = { 0, 0, -1 };
        OskRayHit hit;
        if (!osk_collision_raycast(w, o, down, 3000, &hit) || !hit.terrain) ray_miss++;
        else worst_ray = fmax(worst_ray, fabs((double)hit.point[2] - z));
    }
    CHECK(worst < 0.01);
    CHECK(ray_miss == 0);
    CHECK(worst_ray < 0.05);

    /* a long diagonal ray walks the grid and hits the first surface */
    f32 o[3] = { 2 * 4096.0f + 100, -3 * 4096.0f + 100, 600 }, d[3] = { 1, 1, -0.25f };
    OskRayHit hit;
    CHECK(osk_collision_raycast(w, o, d, 6000, &hit) && hit.terrain);
    CHECK_NEAR(hit.point[2], ref_height(2, -3, hit.point[0], hit.point[1]), 0.1);
    for (f32 t = 0; t < hit.distance - 1; t += 5) {
        f32 inv = 1.0f / sqrtf(2.0625f);
        f32 x = o[0] + d[0] * inv * t, y = o[1] + d[1] * inv * t, z = o[2] + d[2] * inv * t;
        CHECK(z > ref_height(2, -3, x, y) - 0.5f);
    }
    f32 outside;
    CHECK(!osk_collision_terrain_height(w, 0, 0, &outside, NULL));
    osk_collision_remove_cell(w, 2, -3);
    CHECK(!osk_collision_terrain_height(w, 2 * 4096.0f + 5, -3 * 4096.0f + 5, &outside, NULL));
}

static void test_shapes_and_instances(void) {
    OskCollisionWorld *w = test_world();
    /* a bumpy grid with many triangles exercises the BVH: raycasts must match the analytic height */
    enum { N = 40 };
    static f32 v[(N + 1) * (N + 1) * 3];
    static u16 idx[N * N * 6];
    for (int j = 0; j <= N; j++)
        for (int i = 0; i <= N; i++) {
            f32 *p = &v[(j * (N + 1) + i) * 3];
            p[0] = (f32)i * 10;
            p[1] = (f32)j * 10;
            p[2] = (f32)((i * 7 + j * 3) % 5);
        }
    u32 k = 0;
    for (int j = 0; j < N; j++)
        for (int i = 0; i < N; i++) {
            u16 a = (u16)(j * (N + 1) + i), b = (u16)(a + 1), c = (u16)(a + N + 2), d = (u16)(a + N + 1);
            u16 t[6] = { a, b, c, a, c, d };
            memcpy(&idx[k], t, 12);
            k += 6;
        }
    const OskColShape *s = test_shape(v, (N + 1) * (N + 1), idx, N * N * 2);
    CHECK(s != NULL);
    CHECK(s->node_count <= s->tri_count + 1);

    /* instance: rotate 90 degrees about Z, scale 2, translate */
    const f32 m[12] = { 0, -2, 0, 1000, 2, 0, 0, 500, 0, 0, 2, 50 };
    u32 id = osk_collision_add_instance(w, s, m, 5, 42);
    CHECK(id != 0);
    int misses = 0;
    for (int n = 0; n < 500; n++) {
        f32 lx = (f32)((n * 13) % 399) + 0.5f, ly = (f32)((n * 29) % 399) + 0.5f;
        f32 o[3] = { 1000 - 2 * ly, 500 + 2 * lx, 500 }, down[3] = { 0, 0, -1 };
        OskRayHit hit;
        if (!osk_collision_raycast(w, o, down, 1000, &hit) || hit.owner != 42 || hit.point[2] < 49 ||
            hit.point[2] > 59)
            misses++;
    }
    CHECK(misses == 0);

    f32 o[3] = { 600, 900, 500 }, down[3] = { 0, 0, -1 };
    OskRayHit hit;
    CHECK(osk_collision_raycast(w, o, down, 1000, &hit));
    CHECK(osk_collision_remove_group(w, 5) == 1);
    CHECK(!osk_collision_raycast(w, o, down, 1000, &hit));

    /* broadphase links are all returned on removal */
    for (int round = 0; round < 50; round++) {
        for (int i = 0; i < 100; i++) CHECK(osk_collision_add_instance(w, s, m, 9, 1) != 0);
        CHECK(osk_collision_remove_group(w, 9) == 100);
    }
}

static void test_sweep(void) {
    OskCollisionWorld *w = test_world();
    test_wall_y(w, 100, -500, 500, -500, 500);
    OskCapsule cap = { 24, 128 };
    f32 feet[3] = { 0, 0, 0 }, motion[3] = { 0, 100000, 0 };
    OskSweepHit h;
    CHECK(osk_collision_sweep_capsule(w, &cap, feet, motion, 0.5f, &h));
    CHECK_NEAR(h.t * motion[1], 100 - 24.5, 0.2);
    CHECK_NEAR(h.normal[1], -1, 1e-3);
    CHECK(h.owner == 200);

    /* moving away from or parallel to a touched wall is free */
    f32 touching[3] = { 0, 75.5f, 0 }, away[3] = { 0, -10, 0 }, along[3] = { 50, 0, 0 };
    CHECK(!osk_collision_sweep_capsule(w, &cap, touching, away, 0.5f, &h));
    CHECK(!osk_collision_sweep_capsule(w, &cap, touching, along, 0.5f, &h));

    /* overlap is pushed out on the side of the capsule axis */
    f32 inside[3] = { 0, 90, 0 };
    CHECK(osk_collision_depenetrate(w, &cap, inside, 0.5f) > 0);
    CHECK_NEAR(inside[1], 100 - 24.5, 0.1);

    /* far from the origin the same sweep keeps its accuracy */
    OskCollisionWorld *far = test_world();
    test_wall_y(far, 200100, -200500, -199500, -500, 500);
    f32 f2[3] = { -200000, 200000, 0 };
    CHECK(osk_collision_sweep_capsule(far, &cap, f2, motion, 0.5f, &h));
    CHECK_NEAR(h.t * motion[1], 100 - 24.5, 0.3);
}

static void test_edge_guards(void) {
    /* 1. osk_collision_terrain_texture edge/boundary clamping & non-finite safety */
    OskCollisionWorld *w = test_world();
    size_t size;
    void *payload = make_terrain(0, 0, &size);
    CHECK(osk_collision_add_terrain(w, payload, size) == OSK_OK);
    (void)osk_collision_terrain_texture(w, 0.f, 0.f);
    (void)osk_collision_terrain_texture(w, 4095.999f, 4095.999f);
    (void)osk_collision_terrain_texture(w, -0.0001f, 4096.0f);
    CHECK(osk_collision_terrain_texture(w, NAN, 0.f) == 0);
    CHECK(osk_collision_terrain_texture(w, INFINITY, 0.f) == 0);

    /* 2. Degenerate zero-area triangle must never produce NaN in closest_on_tri / depenetrate */
    OskCollisionWorld *dw = test_world();
    f32 v[9] = { 0, 0, 0,  0, 0, 0,  0, 0, 0 }; /* zero-area degenerate triangle */
    u16 idx[3] = { 0, 1, 2 };
    const OskColShape *sh = test_shape(v, 3, idx, 1);
    CHECK(sh != NULL);
    f32 xf[12] = { 1, 0, 0, 0,  0, 1, 0, 0,  0, 0, 1, 0 };
    CHECK(osk_collision_add_instance(dw, sh, xf, 1, 1) != 0);
    OskCapsule cap = { 24, 128 };
    f32 feet[3] = { 1, 1, 0 };
    (void)osk_collision_depenetrate(dw, &cap, feet, 0.5f);
    CHECK(isfinite(feet[0]) && isfinite(feet[1]) && isfinite(feet[2]));
}

/* osk_collision_move_slide with three contact planes: walking along a wall (A) on a floor (F) onto a ramp (S). The
 * floor / wall crease runs into the ramp and every single-plane slide into one of the others, but the wall / ramp
 * crease is free: the capsule goes on up the ramp along the wall (it used to stop dead on any third plane, e.g. at the
 * foot of a stair run against a wall). */
static void test_slide_three_planes(void) {
    /* floor and ramp both fall 0.215 per unit towards the wall (a road cambered into a retaining wall): z = 0.215 y on
     * the floor (x < 300), z = 0.215 y + 0.3226 (x - 300) on the ramp */
    OskCollisionWorld *w = test_world();
    {
        const f32 a[3] = { -2000, 0, 0 }, b[3] = { 300, 0, 0 }, c[3] = { 300, 1000, 215.f }, d[3] = { -2000, 1000, 215.f };
        test_quad(w, a, b, c, d, 100);
    }
    {
        const f32 a[3] = { 300, 0, 0 }, b[3] = { 1300, 0, 322.6f }, c[3] = { 1300, 1000, 537.6f }, d[3] = { 300, 1000, 215.f };
        test_quad(w, a, b, c, d, 300);
    }
    test_wall_y(w, 0, -2000, 2000, -10, 800); /* wall A: y = 0, the capsule on its +y side */
    const OskCapsule cap = { 20, 120 };
    f32 feet[3] = { 250, 21, 0.215f * 21 + 0.6f };
    const f32 motion[3] = { 300, -40, -3 };
    OskSlideResult r;
    osk_collision_move_slide(w, &cap, feet, motion, 0.5f, 0.7f, 0, &r);
    CHECK(r.hit_wall && r.hit_ground);
    CHECK(feet[0] > 330.f);          /* went on past the foot of the ramp */
    CHECK(feet[2] > 0.215f * feet[1] + 5.f); /* and up it */
    CHECK(feet[1] >= 20.f);          /* never into the wall */

    /* a true corner (two walls at right angles, into both) still stops: no crease is free */
    OskCollisionWorld *c2 = test_world();
    test_floor(c2, -2000, -2000, 2000, 2000, 0);
    test_wall_y(c2, 0, -2000, 2000, -10, 400);
    {
        const f32 a[3] = { 300, -2000, -10 }, b[3] = { 300, 2000, -10 }, c[3] = { 300, 2000, 400 }, d[3] = { 300, -2000, 400 };
        test_quad(c2, a, b, c, d, 300);
    }
    f32 f2[3] = { 200, 60, 0.6f };
    const f32 m2[3] = { 400, -400, -40 };
    osk_collision_move_slide(c2, &cap, f2, m2, 0.5f, 0.7f, 1, &r);
    CHECK(f2[0] <= 300.f - 19.f && f2[1] >= 19.f);
}

int main(void) {
    test_slide_three_planes();
    test_terrain();
    test_shapes_and_instances();
    test_sweep();
    test_edge_guards();
    TEST_REPORT();
}
