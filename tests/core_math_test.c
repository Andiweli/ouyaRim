/* Math and culling: NEON paths (arm64 hosts compile them) must agree with the scalar reference. */
#include "core_check.h"
#include "core/math.h"

#include <math.h>
#include <string.h>

static int close_f(f32 a, f32 b, f32 tol) { return fabsf(a - b) <= tol; }
static int close_v(OskVec3 a, OskVec3 b, f32 tol)
{
    return close_f(a.x, b.x, tol) && close_f(a.y, b.y, tol) && close_f(a.z, b.z, tol);
}

static OskMat4 random_affine(void)
{
    OskQuat q = osk_quat_from_axis_angle(
        osk_v3(rnd_range(-1, 1), rnd_range(-1, 1), rnd_range(-1, 1) + 0.01f), rnd_range(-3, 3));
    return osk_mat4_from_quat(q, osk_v3(rnd_range(-100, 100), rnd_range(-100, 100), rnd_range(-100, 100)));
}

static void test_matrices(void)
{
    for (int i = 0; i < 200; i++) {
        OskMat4 a = random_affine(), b = random_affine(), n, s, inv, id;
        osk_mat4_mul(&n, &a, &b);
        osk_mat4_mul_scalar(&s, &a, &b);
        for (int k = 0; k < 16; k++)
            CHECK(close_f((&n.m[0][0])[k], (&s.m[0][0])[k], 1e-3f));
        /* aliasing */
        OskMat4 al = a;
        osk_mat4_mul(&al, &al, &b);
        CHECK(memcmp(&al, &n, sizeof n) == 0);
        /* (a*b)p == a(bp) */
        OskVec3 p = osk_v3(rnd_range(-10, 10), rnd_range(-10, 10), rnd_range(-10, 10));
        CHECK(close_v(osk_mat4_transform_point(&n, p),
                      osk_mat4_transform_point(&a, osk_mat4_transform_point(&b, p)), 1e-2f));
        CHECK(osk_mat4_inverse_affine(&inv, &a));
        osk_mat4_mul(&id, &inv, &a);
        for (int r = 0; r < 4; r++)
            for (int c = 0; c < 4; c++)
                CHECK(close_f(id.m[r][c], r == c ? 1.0f : 0.0f, 1e-3f));
    }
    /* +90 degrees about Z takes +X to +Y (right handed) */
    OskQuat q = osk_quat_from_axis_angle(osk_v3(0, 0, 1), OSK_PI * 0.5f);
    CHECK(close_v(osk_quat_rotate(q, osk_v3(1, 0, 0)), osk_v3(0, 1, 0), 1e-5f));
    OskMat4 m = osk_mat4_from_quat(q, osk_v3(5, 0, 0));
    CHECK(close_v(osk_mat4_transform_point(&m, osk_v3(1, 0, 0)), osk_v3(5, 1, 0), 1e-5f));
    OskQuat qq = osk_quat_mul(q, q);
    CHECK(close_v(osk_quat_rotate(qq, osk_v3(1, 0, 0)), osk_v3(-1, 0, 0), 1e-5f));
}

static void test_transform_points(void)
{
    static OskVec3 src[103], a[104], b[104];
    OskMat4 m = random_affine();
    for (u32 i = 0; i < 103; i++)
        src[i] = osk_v3(rnd_range(-4096, 4096), rnd_range(-4096, 4096), rnd_range(-4096, 4096));
    for (u32 n = 0; n <= 103; n++) {
        a[n] = b[n] = osk_v3(-7, -7, -7);
        osk_transform_points(a, &m, src, n);
        osk_transform_points_3x4_scalar(b, &m.m[0][0], src, n);
        for (u32 i = 0; i < n; i++)
            CHECK(close_v(a[i], b[i], 0.01f));
        CHECK(a[n].x == -7); /* no overrun */
    }
    /* in place */
    memcpy(a, src, sizeof src);
    osk_transform_points(a, &m, a, 103);
    for (u32 i = 0; i < 103; i++)
        CHECK(close_v(a[i], osk_mat4_transform_point(&m, src[i]), 0.01f));
}

static void test_frustum(void)
{
    OskMat4 view = osk_mat4_look_at(osk_v3(0, 0, 0), osk_v3(0, 1, 0), osk_v3(0, 0, 1));
    OskMat4 proj = osk_mat4_perspective(OSK_PI / 2, 1.0f, 1.0f, 1000.0f);
    OskMat4 vp;
    osk_mat4_mul(&vp, &proj, &view);
    OskFrustum f;
    osk_frustum_from_view_proj(&f, &vp);

    const struct { OskSphere s; int visible; } cases[] = {
        { { 0, 10, 0, 1 }, 1 },     { { 0, -10, 0, 1 }, 0 },   { { 0, 0.5f, 0, 0.1f }, 0 },
        { { 0, 2000, 0, 10 }, 0 },  { { 0, 1005, 0, 10 }, 1 }, { { 20, 10, 0, 1 }, 0 },
        { { -20, 10, 0, 1 }, 0 },   { { 0, 10, 20, 1 }, 0 },   { { 0, 10, -20, 1 }, 0 },
        { { 11, 10, 0, 2 }, 1 },    { { 0, -1, 0, 5 }, 1 },    { { 5, 10, 5, 0 }, 1 },
    };
    for (u32 i = 0; i < OSK_ARRAY_COUNT(cases); i++) {
        CHECK(osk_frustum_test_sphere(&f, &cases[i].s) == cases[i].visible);
        OskSphere four[4] = { cases[i].s, cases[i].s, cases[i].s, cases[i].s };
        CHECK(osk_sphere_vs_frustum_x4(&f, four) == (cases[i].visible ? 0xFu : 0u));
    }
    /* clip-space oracle for points */
    for (int i = 0; i < 5000; i++) {
        OskVec3 p = osk_v3(rnd_range(-1500, 1500), rnd_range(-200, 1500), rnd_range(-1500, 1500));
        OskVec4 c = osk_mat4_mul_v4(&vp, osk_v4(p.x, p.y, p.z, 1));
        int inside = fabsf(c.x) <= c.w && fabsf(c.y) <= c.w && fabsf(c.z) <= c.w;
        OskSphere s = { p.x, p.y, p.z, 0 };
        f32 margin = 1e30f;
        for (int k = 0; k < 6; k++)
            margin = fminf(margin, fabsf(osk_plane_distance(&f.p[k], p)));
        if (margin > 0.05f)
            CHECK(osk_frustum_test_sphere(&f, &s) == inside);
    }

    OskAabb box = { { -1, 9, -1 }, { 1, 11, 1 } };
    CHECK(osk_frustum_test_aabb(&f, &box));
    OskAabb behind = { { -1, -11, -1 }, { 1, -9, 1 } };
    CHECK(!osk_frustum_test_aabb(&f, &behind));
    OskMat4 flip = osk_mat4_from_quat(osk_quat_from_axis_angle(osk_v3(0, 0, 1), OSK_PI), osk_v3(0, 0, 0));
    OskAabb moved = osk_aabb_transform(&behind, &flip.m[0][0]);
    CHECK(close_v(moved.min, box.min, 1e-4f) && close_v(moved.max, box.max, 1e-4f));
    OskSphere bs = osk_sphere_from_aabb(&box);
    CHECK(close_f(bs.y, 10, 1e-5f) && close_f(bs.r, sqrtf(3.0f), 1e-5f));

    /* x4 and batch against scalar on random spheres (skip knife-edge cases) */
    static OskSphere spheres[4099];
    static u8 vis[4100];
    OskMat4 world = random_affine(), vp2;
    osk_mat4_mul(&vp2, &vp, &world);
    osk_frustum_from_view_proj(&f, &vp2);
    for (u32 i = 0; i < 4099; i++) {
        for (;;) {
            OskSphere s = { rnd_range(-1200, 1200), rnd_range(-1200, 1200), rnd_range(-1200, 1200),
                            rnd_range(0, 100) };
            f32 margin = 1e30f;
            for (int k = 0; k < 6; k++)
                margin = fminf(margin, fabsf(osk_plane_distance(&f.p[k], osk_v3(s.x, s.y, s.z)) + s.r));
            if (margin > 0.05f) {
                spheres[i] = s;
                break;
            }
        }
    }
    u32 visible = 0;
    for (u32 i = 0; i + 4 <= 4099; i += 4)
        CHECK(osk_sphere_vs_frustum_x4(&f, &spheres[i]) == osk_sphere_vs_frustum_x4_scalar(&f, &spheres[i]));
    vis[4099] = 0xEE;
    u32 count = osk_frustum_cull_spheres(&f, spheres, 4099, vis);
    for (u32 i = 0; i < 4099; i++) {
        CHECK(vis[i] == osk_frustum_test_sphere(&f, &spheres[i]));
        visible += vis[i];
    }
    CHECK(count == visible && vis[4099] == 0xEE && count > 0 && count < 4099);
}

int main(void)
{
    test_matrices();
    test_transform_points();
    test_frustum();
#if defined(__ARM_NEON)
    puts("core_math: OK (NEON paths)");
#else
    puts("core_math: OK (scalar paths)");
#endif
    return 0;
}
