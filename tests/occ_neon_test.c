/* T-NEON2 occ_neon.c (HOST): a wall occluder hides a box behind it, never one in front of / beside it; NEON == scalar. */
#include <stdio.h>
#include <string.h>

#include "platform/thread.h"
#include "world/occ_async.h"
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

/* T-CORE3: the same scene as a job on another thread */
static int async_test(void) {
    static const f32 wall[12] = {-600, 1000, -600, 600, 1000, -600, 600, 1000, 600, -600, 1000, 600};
    static const u16 tris[12] = {0, 1, 2, 0, 2, 3, 0, 2, 1, 0, 3, 2}; /* both faces */
    static const f32 cam[3] = {0, 0, 0}, one[12] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
    static const f32 box[5][6] = {
        {-600, 1000, -600, 600, 1000, 600},  /* the wall */
        {-100, 2000, -100, 100, 2200, 100},  /* behind it */
        {-100, 500, -100, 100, 600, 100},    /* in front */
        {1100, 2000, -100, 1180, 2200, 100}, /* behind, under two pixels inside the wall's outline */
        {-100, 400, -100, 100, 3000, 100},   /* through it */
    };
    CHECK(osk_core3_probe(NULL, 0) == 0);
    CHECK(osk_thread_create("x", NULL, NULL, 0, OSK_CORE_3, 0) == NULL);
    OskOccAsync *b = osk_occ_async_start(OSK_CORE_ANY);
    CHECK(b);
    for (int round = 0; round < 50; round++) {
        CHECK(osk_occ_async_poll() >= 0);
        osk_occ_async_reset(b, k_vp, cam, 256.0f, 2.0f);
        for (u32 k = 0; k < 5; k++) {
            OskOccAsyncObj *o = &b->obj[b->count++];
            memset(o, 0, sizeof *o);
            memcpy(o->world, one, sizeof one);
            memcpy(o->mn, box[k], 12);
            memcpy(o->mx, box[k] + 3, 12);
            o->lod = (u8)(k & 1u); /* world-space box: same numbers */
            o->hidden = 7;
            if (!k) o->score = 1, o->verts = wall, o->tris = tris, o->vert_count = 4, o->tri_count = 4;
        }
        for (u32 k = 0; k < b->count; k++) b->obj[k].hidden = 0;
        osk_occ_async_submit();
        int st = -1;
        for (int spin = 0; spin < 2000 && (st = osk_occ_async_poll()) < 0; spin++) osk_thread_sleep_us(1000);
        CHECK(st == 1);
        CHECK(b->meshes == 1 && b->last_tested == 5);
        CHECK(!b->obj[0].hidden && b->obj[1].hidden == 1 && !b->obj[2].hidden && !b->obj[3].hidden && !b->obj[4].hidden);
        CHECK(osk_occ_async_poll() == 0); /* reported once */
    }
    osk_occ_neon_begin(k_vp, cam, 1.0f); /* class 2: what is on screen is hidden, the rest was not looked at */
    static const f32 big[12] = {-3000, 1000, -600, 3000, 1000, -600, 3000, 1000, 600, -3000, 1000, 600};
    CHECK(osk_occ_neon_add_mesh(NULL, big, 4, tris, 4) > 0);
    osk_occ_neon_finish();
    const f32 emn[3] = {1500, 2000, -100}, emx[3] = {2500, 2200, 100};
    CHECK(osk_occ_neon_test_obb_pad(NULL, emn, emx, 0.0f) == 2);
    CHECK(osk_occ_async_stop());
    CHECK(osk_occ_async_poll() == -1);
    return 0;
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
    if (async_test()) return 1;
    osk_occ_neon_shutdown();
    CHECK(osk_occ_neon_test_aabb((f32[3]){-10, 200, -10}, (f32[3]){10, 220, 10}) == 0);
    printf("occ_neon test ok (neon=%d)\n", osk_occ_neon_is_neon());
    return 0;
}
