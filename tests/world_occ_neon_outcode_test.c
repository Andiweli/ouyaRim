/* T-NEON2 occ_neon.c (included to reach its scratch): the NEON vertex loop's clip outcodes (computed in NEON now, not
 * read back per vertex) equal the scalar loop's for vertices on every side of the frustum, behind the near plane and
 * exactly on the planes. */
#include "../engine/world/occ_neon.c"

#include "core_check.h"

int main(void) {
    CHECK(osk_occ_neon_init());
    f32 vp[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}; /* clip = world: x, y; w = 1 (+ m[15]) */
    vp[12] = 0.f, vp[13] = 0.f, vp[14] = 1.f, vp[15] = 0.f;      /* w = z */
    const f32 cam[3] = {0, 0, 0};
    enum { NV = 64 };
    f32 verts[NV * 3];
    u32 seed = 99u;
    for (u32 k = 0; k < NV; k++) {
        f32 *v = &verts[k * 3];
        seed = seed * 1664525u + 1013904223u;
        v[2] = (f32)((s32)(seed >> 20) % 40 - 8) * 0.5f;       /* w in [-4, 16): some behind the near plane */
        seed = seed * 1664525u + 1013904223u;
        v[0] = (f32)((s32)(seed >> 20) % 60 - 30) * 0.5f;
        seed = seed * 1664525u + 1013904223u;
        v[1] = (f32)((s32)(seed >> 20) % 60 - 30) * 0.5f;
        if (k % 9 == 0) v[0] = v[2];                            /* exactly on x = w */
        if (k % 11 == 0) v[1] = -v[2];                          /* exactly on y = -w */
    }
    verts[5 * 3 + 2] = 0.5f;                                    /* w == near_w */
    const u16 tris[3] = {0, 1, 2};
    u8 neon_oc[NV], scalar_oc[NV];
    osk_occ_neon_begin(vp, cam, 0.5f);
    osk_occ_neon_set_scalar_force(0);
    osk_occ_neon_add_mesh(NULL, verts, NV, tris, 1);
    memcpy(neon_oc, N.oc, NV);
    osk_occ_neon_set_scalar_force(1);
    osk_occ_neon_add_mesh(NULL, verts, NV, tris, 1);
    memcpy(scalar_oc, N.oc, NV);
    osk_occ_neon_set_scalar_force(0);
    u32 kinds = 0;
    for (u32 k = 0; k < NV; k++) {
        CHECK(neon_oc[k] == scalar_oc[k]);
        kinds |= 1u << (neon_oc[k] & 1u ? 0 : 1 + (neon_oc[k] != 0));
    }
    CHECK(kinds == 7u); /* behind, inside and outside codes all exercised */
    printf("world_occ_neon_outcode ok (neon=%d)\n", OCCN_HAVE_NEON);
    return 0;
}
