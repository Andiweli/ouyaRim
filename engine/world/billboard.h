/* Camera-facing billboards (osk/mesh.h [v1.10], issue #4): the draw matrix of a submesh under a NiBillboardNode.
 * Header-only: world refs (world.c), actors and FX producers share it. Cost: ~60 flops per billboard submesh drawn. */
#ifndef OSK_WORLD_BILLBOARD_H
#define OSK_WORLD_BILLBOARD_H

#include <math.h>
#include <string.h>

#include <osk/mesh.h>

/* v[0], v[1] made unit and square to each other (v[keep] keeps its direction), v[2] = v[0] x v[1]. 0 = they are parallel. */
static inline int osk_billboard_frame(f32 v[3][3], int keep) {
    f32 *a = v[keep], *b = v[!keep], n = sqrtf(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]);
    if (n < 1e-6f) return 0;
    for (int i = 0; i < 3; i++) a[i] /= n;
    const f32 l = sqrtf(b[0] * b[0] + b[1] * b[1] + b[2] * b[2]), k = a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
    for (int i = 0; i < 3; i++) b[i] -= a[i] * k;
    n = sqrtf(b[0] * b[0] + b[1] * b[1] + b[2] * b[2]);
    if (n <= 1e-3f * l || n < 1e-9f) return 0;
    for (int i = 0; i < 3; i++) b[i] /= n;
    for (int i = 0; i < 3; i++) v[2][i] = v[0][(i + 1) % 3] * v[1][(i + 2) % 3] - v[0][(i + 2) % 3] * v[1][(i + 1) % 3];
    return 1;
}

/* out = world * T(pivot) * R * T(-pivot): the rest frame of `b` turned to the camera, as the game's NiBillboardNode does by
 * the NIF's mode (read in its program). `facing` goes to
 *   0, 2  the way the camera looks from: the card stays parallel to the screen wherever it stands (beside or under the
 *         camera it is not to be seen: the light around somebody who heals, in first person)
 *   3, 4  the camera's place
 *   1, 9  the same, but turning about the node's own `up` only
 *   5     the camera's place, upright in the world whatever the model's turn
 * and `up` to the camera's up (2, 4), or stays as near as it can to where it was (0, 3). world may be NULL (identity).
 * view = the view matrix (rows: right, up). */
static inline void osk_billboard_world(f32 out[12], const f32 *world, const OskMeshBillboard *b, const f32 cam[3], const f32 view[16]) {
    static const f32 I[12] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
    const f32 *W = world ? world : I;
    if (b->mode == OSK_BILLBOARD_BALL) { memcpy(out, W, 12 * sizeof(f32)); return; }
    f32 P[3], s[3][3], t[3][3], R[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1}; /* s, t: facing, up, side at rest and turned */
    for (int r = 0; r < 3; r++) {
        P[r] = W[r * 4] * b->pivot[0] + W[r * 4 + 1] * b->pivot[1] + W[r * 4 + 2] * b->pivot[2] + W[r * 4 + 3];
        s[0][r] = W[r * 4] * b->facing[0] + W[r * 4 + 1] * b->facing[1] + W[r * 4 + 2] * b->facing[2];
        s[1][r] = W[r * 4] * b->up[0] + W[r * 4 + 1] * b->up[1] + W[r * 4 + 2] * b->up[2];
    }
    const int m = b->nif_mode, stays = b->mode == OSK_BILLBOARD_UP; /* what stays exactly: `up`, or `facing` */
    const f32 *right = view, *up = view + 4;
    for (int i = 0; i < 3; i++) {
        t[0][i] = m == 0 || m == 2 ? right[(i + 1) % 3] * up[(i + 2) % 3] - right[(i + 2) % 3] * up[(i + 1) % 3] : cam[i] - P[i];
        t[1][i] = stays ? (m == 5 ? (f32)(i == 2) : s[1][i]) : m == 0 || m == 3 ? s[1][i] : up[i];
    }
    if (osk_billboard_frame(s, 0) && (osk_billboard_frame(t, stays) || (!stays && (memcpy(t[1], up, sizeof t[1]), osk_billboard_frame(t, 0)))))
        for (int r = 0; r < 3; r++)
            for (int c = 0; c < 3; c++) R[r * 3 + c] = t[0][r] * s[0][c] + t[1][r] * s[1][c] + t[2][r] * s[2][c];
    for (int r = 0; r < 3; r++) {
        for (int c = 0; c < 3; c++) out[r * 4 + c] = R[r * 3] * W[c] + R[r * 3 + 1] * W[4 + c] + R[r * 3 + 2] * W[8 + c];
        const f32 d[3] = {W[3] - P[0], W[7] - P[1], W[11] - P[2]};
        out[r * 4 + 3] = R[r * 3] * d[0] + R[r * 3 + 1] * d[1] + R[r * 3 + 2] * d[2] + P[r];
    }
}

#endif
