/* Camera-facing billboards (osk/mesh.h [v1.10], issue #4): the draw matrix of a submesh under a NiBillboardNode.
 * Header-only: world refs (world.c), actors and FX producers share it. Cost: ~60 flops per billboard submesh drawn. */
#ifndef OSK_WORLD_BILLBOARD_H
#define OSK_WORLD_BILLBOARD_H

#include <math.h>

#include <osk/mesh.h>

/* out = world * T(pivot) * R * T(-pivot): the rest frame of `b` turned to the camera (osk/mesh.h rules). world may be
 * NULL (identity). cam_up = the view's up row. */
static inline void osk_billboard_world(f32 out[12], const f32 *world, const OskMeshBillboard *b, const f32 cam[3],
                                       const f32 cam_up[3]) {
    static const f32 I[12] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
    const f32 *W = world ? world : I;
    f32 P[3], F[3], U[3];
    for (int r = 0; r < 3; r++) {
        P[r] = W[r * 4] * b->pivot[0] + W[r * 4 + 1] * b->pivot[1] + W[r * 4 + 2] * b->pivot[2] + W[r * 4 + 3];
        F[r] = W[r * 4] * b->facing[0] + W[r * 4 + 1] * b->facing[1] + W[r * 4 + 2] * b->facing[2];
        U[r] = W[r * 4] * b->up[0] + W[r * 4 + 1] * b->up[1] + W[r * 4 + 2] * b->up[2];
    }
    f32 d[3] = {cam[0] - P[0], cam[1] - P[1], cam[2] - P[2]};
    f32 R[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};
    if (b->mode == OSK_BILLBOARD_UP) {
        f32 lf = sqrtf(F[0] * F[0] + F[1] * F[1]), ld = sqrtf(d[0] * d[0] + d[1] * d[1]);
        if (lf > 1e-5f && ld > 1e-3f) {
            f32 c = (F[0] * d[0] + F[1] * d[1]) / (lf * ld), s = (F[0] * d[1] - F[1] * d[0]) / (lf * ld);
            R[0] = c, R[1] = -s, R[3] = s, R[4] = c;
        }
    } else {
        f32 ld = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]), lf = sqrtf(F[0] * F[0] + F[1] * F[1] + F[2] * F[2]);
        if (ld > 1e-3f && lf > 1e-6f) {
            f32 ft[3] = {d[0] / ld, d[1] / ld, d[2] / ld}, fs[3] = {F[0] / lf, F[1] / lf, F[2] / lf};
            f32 ut[3], us[3], st[3], ss[3];
            /* target up: the camera's up without its part along the facing (looking straight down: the old up) */
            f32 k = cam_up[0] * ft[0] + cam_up[1] * ft[1] + cam_up[2] * ft[2];
            for (int i = 0; i < 3; i++) ut[i] = cam_up[i] - ft[i] * k;
            f32 lu = sqrtf(ut[0] * ut[0] + ut[1] * ut[1] + ut[2] * ut[2]);
            k = U[0] * fs[0] + U[1] * fs[1] + U[2] * fs[2];
            for (int i = 0; i < 3; i++) us[i] = U[i] - fs[i] * k;
            f32 ls = sqrtf(us[0] * us[0] + us[1] * us[1] + us[2] * us[2]);
            if (ls > 1e-6f) {
                for (int i = 0; i < 3; i++) us[i] /= ls;
                if (lu > 1e-4f) for (int i = 0; i < 3; i++) ut[i] /= lu;
                else {
                    k = us[0] * ft[0] + us[1] * ft[1] + us[2] * ft[2];
                    for (int i = 0; i < 3; i++) ut[i] = us[i] - ft[i] * k;
                    lu = sqrtf(ut[0] * ut[0] + ut[1] * ut[1] + ut[2] * ut[2]);
                    if (lu > 1e-6f) for (int i = 0; i < 3; i++) ut[i] /= lu;
                }
                st[0] = ft[1] * ut[2] - ft[2] * ut[1], st[1] = ft[2] * ut[0] - ft[0] * ut[2], st[2] = ft[0] * ut[1] - ft[1] * ut[0];
                ss[0] = fs[1] * us[2] - fs[2] * us[1], ss[1] = fs[2] * us[0] - fs[0] * us[2], ss[2] = fs[0] * us[1] - fs[1] * us[0];
                for (int r = 0; r < 3; r++) /* R = target basis * source basis^T */
                    for (int c = 0; c < 3; c++) R[r * 3 + c] = ft[r] * fs[c] + ut[r] * us[c] + st[r] * ss[c];
            }
        }
    }
    for (int r = 0; r < 3; r++) {
        for (int c = 0; c < 3; c++) out[r * 4 + c] = R[r * 3] * W[c] + R[r * 3 + 1] * W[4 + c] + R[r * 3 + 2] * W[8 + c];
        f32 t[3] = {W[3] - P[0], W[7] - P[1], W[11] - P[2]};
        out[r * 4 + 3] = R[r * 3] * t[0] + R[r * 3 + 1] * t[1] + R[r * 3 + 2] * t[2] + P[r];
    }
}

#endif
