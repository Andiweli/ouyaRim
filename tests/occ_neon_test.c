/* T-NEON2 occ_neon.c (HOST): a wall occluder hides a box behind it, never one in front of / beside it; NEON == scalar. */
#include <stdio.h>
#include <string.h>

#include "world/occ_neon.h"

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #x); return 1; } } while (0)

/* Row-major view_proj (clip = M * p, M rows: x, y, z, w). Camera at the origin looking along +Y (Skyrim forward),
 * 90 deg fov, w = view depth (= y). */
static const f32 k_vp[16] = {
    1.0f, 0.0f, 0.0f, 0.0f,   /* clip x = x */
    0.0f, 0.0f, 1.0f, 0.0f,   /* clip y = z */
    0.0f, 1.0f, 0.0f, -1.0f,  /* clip z */
    0.0f, 1.0f, 0.0f, 0.0f,   /* clip w = y */
};

static void run(int out[4]) {
    const f32 cam[3] = {0, 0, 0};
    /* wall at y = 100 covering x,z in [-60, 60], facing the camera */
    const f32 v[12] = {-60, 100, -60, 60, 100, -60, 60, 100, 60, -60, 100, 60};
    static const u16 t_ccw[6] = {0, 1, 2, 0, 2, 3}, t_cw[6] = {0, 2, 1, 0, 3, 2};
    osk_occ_neon_begin(k_vp, cam, 1.0f);
    u32 n = osk_occ_neon_add_mesh(NULL, v, 4, t_ccw, 2);
    if (!n) n = osk_occ_neon_add_mesh(NULL, v, 4, t_cw, 2); /* whichever winding is front-facing */
    osk_occ_neon_finish();
    out[0] = (int)n;
    const f32 bmn[3] = {-10, 200, -10}, bmx[3] = {10, 220, 10}; /* behind the wall */
    const f32 fmn[3] = {-10, 50, -10}, fmx[3] = {10, 60, 10};   /* in front */
    const f32 smn[3] = {180, 200, -10}, smx[3] = {190, 220, 10}; /* beside (off to the right) */
    out[1] = osk_occ_neon_test_aabb(bmn, bmx);
    out[2] = osk_occ_neon_test_aabb(fmn, fmx);
    out[3] = osk_occ_neon_test_aabb(smn, smx);
}

int main(void) {
    int a[4], b[4];
    CHECK(osk_occ_neon_test_aabb((f32[3]){0, 1, 0}, (f32[3]){1, 2, 1}) == 0); /* not initialised: never hides */
    CHECK(osk_occ_neon_init());
    run(a);
    CHECK(a[0] == 2);       /* both triangles rasterised */
    CHECK(a[1] == 1);       /* box behind the wall: hidden */
    CHECK(a[2] == 0);       /* in front: visible */
    CHECK(a[3] == 0);       /* beside: visible */
    osk_occ_neon_set_scalar_force(1);
    run(b);
    CHECK(!memcmp(a, b, sizeof a)); /* scalar path agrees */
    osk_occ_neon_set_scalar_force(0);
    osk_occ_neon_shutdown();
    CHECK(osk_occ_neon_test_aabb((f32[3]){-10, 200, -10}, (f32[3]){10, 220, 10}) == 0);
    printf("occ_neon test ok (neon=%d)\n", osk_occ_neon_is_neon());
    return 0;
}
