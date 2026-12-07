/* Minimal test helpers for the engine/game host tests. */
#ifndef OSK_GAME_TEST_H
#define OSK_GAME_TEST_H

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <osk/mesh.h>

#include "game/camera.h"
#include "game/collision.h"
#include "game/entity.h"
#include "game/player.h"

static int g_failures;

#define CHECK(c)                                                          \
    do {                                                                  \
        if (!(c)) {                                                       \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c);           \
            g_failures++;                                                 \
        }                                                                 \
    } while (0)

#define CHECK_NEAR(a, b, eps)                                             \
    do {                                                                  \
        double va_ = (a), vb_ = (b);                                      \
        if (!(fabs(va_ - vb_) <= (eps))) {                                \
            printf("FAIL %s:%d: %s = %f, expected %f +- %f\n", __FILE__,  \
                   __LINE__, #a, va_, vb_, (double)(eps));                \
            g_failures++;                                                 \
        }                                                                 \
    } while (0)

#define TEST_REPORT()                                                     \
    do {                                                                  \
        if (g_failures) printf("%d failure(s)\n", g_failures);            \
        else printf("ok\n");                                              \
        return g_failures != 0;                                           \
    } while (0)

static inline OskCollisionWorld *test_world(void) {
    OskCollisionConfig cfg = { 9, 512, 4096 };
    size_t n = osk_collision_world_size(&cfg);
    return osk_collision_world_init(malloc(n), n, &cfg);
}

static inline const OskColShape *test_shape(const f32 *verts, u32 nv, const u16 *idx, u32 nt) {
    size_t n = osk_colshape_size(nv, nt), sn = osk_colshape_scratch_size(nt);
    void *scratch = malloc(sn);
    const OskColShape *s = osk_colshape_build(malloc(n), n, verts, nv, idx, nt, scratch, sn);
    free(scratch);
    return s;
}

/* quad a-b-c-d (two triangles) as its own shape instance */
static inline u32 test_quad(OskCollisionWorld *w, const f32 a[3], const f32 b[3], const f32 c[3],
                            const f32 d[3], u32 owner) {
    f32 v[12];
    memcpy(v + 0, a, 12);
    memcpy(v + 3, b, 12);
    memcpy(v + 6, c, 12);
    memcpy(v + 9, d, 12);
    const u16 idx[6] = { 0, 1, 2, 0, 2, 3 };
    return osk_collision_add_instance(w, test_shape(v, 4, idx, 2), NULL, 1, owner);
}

/* horizontal floor rectangle at height z */
static inline u32 test_floor(OskCollisionWorld *w, f32 x0, f32 y0, f32 x1, f32 y1, f32 z) {
    f32 a[3] = { x0, y0, z }, b[3] = { x1, y0, z }, c[3] = { x1, y1, z }, d[3] = { x0, y1, z };
    return test_quad(w, a, b, c, d, 100);
}

/* wall in the plane y = const, from z0 to z1 */
static inline u32 test_wall_y(OskCollisionWorld *w, f32 y, f32 x0, f32 x1, f32 z0, f32 z1) {
    f32 a[3] = { x0, y, z0 }, b[3] = { x1, y, z0 }, c[3] = { x1, y, z1 }, d[3] = { x0, y, z1 };
    return test_quad(w, a, b, c, d, 200);
}

/* Forward (+Y at yaw 0) on the left stick, SceCtrl convention (negative = up). */
static inline OskInput test_forward(f32 mag) {
    OskInput in;
    memset(&in, 0, sizeof(in));
    in.ly = -mag;
    return in;
}

static inline void test_run(OskPlayer *p, const OskInput *in, int frames, f32 dt, const OskCollisionWorld *w) {
    for (int i = 0; i < frames; i++) osk_player_update(p, in, dt, w);
}

#endif
