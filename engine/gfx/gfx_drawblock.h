/* T-V3 per-draw vertex block (engine/shaders/shader_abi.h "PER-DRAW BLOCK", uDraw[OSK_D_COUNT(_EYE)]).
 * Header-only and platform-independent: the Vita renderer (gfx_submit.c abi_draw) writes it into the vertex default
 * uniform buffer, the host test (tests/gfx_test_drawblock.c) checks it against the world-space uModel path.
 *
 * Everything the static vertex programs used to recompute per vertex but that is constant per draw is folded here:
 *   clip rows   = viewProj(CRW) * [R*diag(S) | T - cam + R*B]   (dequantisation + world + camera offset)
 *   sun         = R^T * sun / |R|                               (object space; unit for a uniformly scaled R)
 *   ambient row = (R^T * row.xyz / |R|, row.w)                  (object space)
 *   eye         = R^T * (cam - T) / |R|^2 - B                   (object space minus the dequantisation bias)
 * R = 3x3 of the 3x4 world matrix (NULL = identity), T its translation, S/B the mesh pos_scale/pos_bias (terrain: its
 * model_bias). |R| = length of R's first column (refs are uniformly scaled).
 *
 * Cost: ~100 multiply-adds per draw. ARM NEON (Vita Cortex-A9 and arm64 hosts) does the clip product and the four
 * object-space vectors with 4-lane multiply-accumulates; the scalar path is the reference. */
#ifndef OSK_GFX_DRAWBLOCK_H
#define OSK_GFX_DRAWBLOCK_H

#include <math.h>
#include <string.h>
#include <osk/types.h>

#if defined(__ARM_NEON) || defined(__ARM_NEON__)
#include <arm_neon.h>
#define OSK_DRAWBLOCK_NEON 1
#endif

/* Per-frame inputs (built once per frame from the frame block). */
typedef struct OskDrawBlockFrame {
    f32 vp_col[4][4];   /* columns of the camera-relative view_proj (frame OSK_F_VIEWPROJ rows, transposed) */
    f32 sun[4];         /* world sun direction (unit), w 0 */
    f32 amb[3][4];      /* frame directional ambient rows (OSK_F_AMBIENT) */
    f32 cam[4];         /* absolute camera position, w 0 */
} OskDrawBlockFrame;

/* vp_rows = the 4 OSK_F_VIEWPROJ rows, amb_rows = the 3 OSK_F_AMBIENT rows (frame block float4 slots). */
static inline void osk_drawblock_frame(OskDrawBlockFrame *f, const f32 (*vp_rows)[4], const f32 sun[3],
                                       const f32 (*amb_rows)[4], const f32 cam[3]) {
    for (int r = 0; r < 4; r++)
        for (int c = 0; c < 4; c++) f->vp_col[c][r] = vp_rows[r][c];
    for (int i = 0; i < 3; i++) {
        f->sun[i] = sun[i];
        f->cam[i] = cam[i];
        for (int c = 0; c < 4; c++) f->amb[i][c] = amb_rows[i][c];
    }
    f->sun[3] = f->cam[3] = 0.0f;
}

/* Scalar reference. out = nvec float4 (OSK_D_COUNT = 8, or OSK_D_COUNT_EYE = 9 with the eye). */
static inline void osk_drawblock_build_ref(f32 *out, u32 nvec, const OskDrawBlockFrame *f, const f32 *W, const f32 S[3],
                                           const f32 B[3]) {
    static const f32 I[12] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
    if (!W) W = I;
    f32 wp[3][4];
    for (int r = 0; r < 3; r++) {
        const f32 *row = W + r * 4;
        for (int c = 0; c < 3; c++) wp[r][c] = row[c] * S[c];
        wp[r][3] = row[3] - f->cam[r] + row[0] * B[0] + row[1] * B[1] + row[2] * B[2];
    }
    for (int r = 0; r < 4; r++) {
        for (int c = 0; c < 4; c++) {
            f32 v = f->vp_col[0][r] * wp[0][c] + f->vp_col[1][r] * wp[1][c] + f->vp_col[2][r] * wp[2][c];
            if (c == 3) v += f->vp_col[3][r];
            out[r * 4 + c] = v;
        }
    }
    f32 s2 = W[0] * W[0] + W[4] * W[4] + W[8] * W[8];
    f32 is = s2 > 1e-20f ? 1.0f / sqrtf(s2) : 1.0f;
    const f32 *vin[4] = {f->sun, f->amb[0], f->amb[1], f->amb[2]};
    for (int j = 0; j < 4; j++) {
        const f32 *v = vin[j];
        f32 *o = out + 16 + j * 4;
        for (int c = 0; c < 3; c++) o[c] = (W[c] * v[0] + W[4 + c] * v[1] + W[8 + c] * v[2]) * is;
        o[3] = j ? v[3] : 0.0f;
    }
    if (nvec > 8) {
        f32 d[3] = {f->cam[0] - W[3], f->cam[1] - W[7], f->cam[2] - W[11]}, is2 = is * is;
        f32 *o = out + 32;
        for (int c = 0; c < 3; c++) o[c] = (W[c] * d[0] + W[4 + c] * d[1] + W[8 + c] * d[2]) * is2 - B[c];
        o[3] = 0.0f;
    }
}

/* Fast path (NEON when available, else the reference). `out` may be write-combined GPU memory: written once,
 * sequentially, never read. */
static inline void osk_drawblock_build(f32 *out, u32 nvec, const OskDrawBlockFrame *f, const f32 *W, const f32 S[3],
                                       const f32 B[3]) {
#ifdef OSK_DRAWBLOCK_NEON
    static const f32 I[12] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
    if (!W) W = I;
    /* Everything stays in NEON registers (core <-> NEON moves stall the Cortex-A9): rows of W (lane 3 = translation),
     * columns of the camera-relative view_proj, by-lane multiply-accumulates. */
    const float32x4_t r0 = vld1q_f32(W), r1 = vld1q_f32(W + 4), r2 = vld1q_f32(W + 8);
    const float32x2_t r0l = vget_low_f32(r0), r0h = vget_high_f32(r0), r1l = vget_low_f32(r1), r1h = vget_high_f32(r1),
                      r2l = vget_low_f32(r2), r2h = vget_high_f32(r2);
    const float32x4_t v0 = vld1q_f32(f->vp_col[0]), v1 = vld1q_f32(f->vp_col[1]), v2 = vld1q_f32(f->vp_col[2]),
                      v3 = vld1q_f32(f->vp_col[3]);
    /* VP * R column c (R[k][c] = lane c of row k) */
    float32x4_t c0 = vmulq_lane_f32(v0, r0l, 0), c1 = vmulq_lane_f32(v0, r0l, 1), c2 = vmulq_lane_f32(v0, r0h, 0);
    c0 = vmlaq_lane_f32(c0, v1, r1l, 0); c1 = vmlaq_lane_f32(c1, v1, r1l, 1); c2 = vmlaq_lane_f32(c2, v1, r1h, 0);
    c0 = vmlaq_lane_f32(c0, v2, r2l, 0); c1 = vmlaq_lane_f32(c1, v2, r2l, 1); c2 = vmlaq_lane_f32(c2, v2, r2h, 0);
    /* translation column: VP * (T - cam) (small, camera-relative, subtracted before the product) + VP*R * B + vp col 3 */
    const f32 cam4[4] = {f->cam[0], f->cam[1], f->cam[2], 0.0f};
    const float32x4_t tcol = vsubq_f32(vsetq_lane_f32(W[3], vsetq_lane_f32(W[7], vsetq_lane_f32(W[11], vdupq_n_f32(0.0f), 2), 1), 0),
                                       vld1q_f32(cam4));
    const float32x2_t tl = vget_low_f32(tcol), th = vget_high_f32(tcol);
    float32x4x4_t clip;
    float32x4_t c3 = vmlaq_lane_f32(v3, v0, tl, 0);
    c3 = vmlaq_lane_f32(c3, v1, tl, 1);
    c3 = vmlaq_lane_f32(c3, v2, th, 0);
    c3 = vmlaq_n_f32(c3, c0, B[0]);
    c3 = vmlaq_n_f32(c3, c1, B[1]);
    clip.val[3] = vmlaq_n_f32(c3, c2, B[2]);
    clip.val[0] = vmulq_n_f32(c0, S[0]);
    clip.val[1] = vmulq_n_f32(c1, S[1]);
    clip.val[2] = vmulq_n_f32(c2, S[2]);
    vst4q_f32(out, clip); /* interleaved store = the 4 clip rows */
    /* 1/|R| from column 0 (lane 0 of r0*r0 + r1*r1 + r2*r2), NEON reciprocal square root + 2 Newton steps */
    float32x4_t sq = vmulq_f32(r0, r0);
    sq = vmlaq_f32(sq, r1, r1);
    sq = vmlaq_f32(sq, r2, r2);
    float32x2_t s2 = vmax_f32(vdup_lane_f32(vget_low_f32(sq), 0), vdup_n_f32(1e-20f));
    float32x2_t is = vrsqrte_f32(s2);
    is = vmul_f32(is, vrsqrts_f32(vmul_f32(s2, is), is));
    is = vmul_f32(is, vrsqrts_f32(vmul_f32(s2, is), is));
    /* object-space v = R^T v / |R| = (r0 * v.x + r1 * v.y + r2 * v.z) / |R| */
    const float32x4_t q0 = vmulq_lane_f32(r0, is, 0), q1 = vmulq_lane_f32(r1, is, 0), q2 = vmulq_lane_f32(r2, is, 0);
    const f32 *vin[4] = {f->sun, f->amb[0], f->amb[1], f->amb[2]};
    float32x4_t o[4];
    for (int j = 0; j < 4; j++) {
        float32x4_t a = vmulq_n_f32(q0, vin[j][0]);
        a = vmlaq_n_f32(a, q1, vin[j][1]);
        o[j] = vmlaq_n_f32(a, q2, vin[j][2]);
        o[j] = vsetq_lane_f32(j ? vin[j][3] : 0.0f, o[j], 3);
    }
    vst1q_f32(out + 16, o[0]);
    vst1q_f32(out + 20, o[1]);
    vst1q_f32(out + 24, o[2]);
    vst1q_f32(out + 28, o[3]);
    if (nvec > 8) { /* eye = R^T (cam - T) / |R|^2 - B = (q0 * -t.x + q1 * -t.y + q2 * -t.z) / |R| - B */
        float32x4_t a = vmulq_lane_f32(q0, tl, 0);
        a = vmlaq_lane_f32(a, q1, tl, 1);
        a = vmlaq_lane_f32(a, q2, th, 0);
        const f32 b4[4] = {B[0], B[1], B[2], 0.0f};
        a = vnegq_f32(vmlaq_lane_f32(vld1q_f32(b4), a, is, 0));
        vst1q_f32(out + 32, vsetq_lane_f32(0.0f, a, 3));
    }
#else
    osk_drawblock_build_ref(out, nvec, f, W, S, B);
#endif
}

#endif
