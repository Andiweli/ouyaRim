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
 * object-space vectors with 4-lane multiply-accumulates; the scalar path is the reference.
 *
 * Precision: the translation column is made as viewProj * (T - cam + R*B), the small camera-relative offset summed FIRST,
 * never as viewProj*(T - cam) + (viewProj*R)*B. For land and LOD blocks (W = identity, B = the cell origin, ~1e5 at
 * Helgen) the second form adds two clip vectors of ~1e5 that cancel, leaving ~0.01 of float rounding in clip z and w that
 * changes with every camera move; the receivers' shadow lookup (M = box * inverse(viewProj), gfx_shadow_math.h) divides
 * that by z_near: up to a texel of back-and-forth jitter of every shadow on the ground. -cam + B is exact in float
 * (Sterbenz) for a camera near the block. */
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
    /* T-V3b: the 4 light vectors (sun, ambient rows 0..2) as columns, so the object-space rows come out of the same
     * "frame columns x R" product as the clip rows: lk[k] = (sun[k], amb0[k], amb1[k], amb2[k]), lw = their w */
    f32 lk[3][4];
    f32 lw[4];          /* (0, amb0.w, amb1.w, amb2.w) */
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
    for (int k = 0; k < 3; k++) {
        f->lk[k][0] = sun[k];
        for (int j = 0; j < 3; j++) f->lk[k][j + 1] = amb_rows[j][k];
    }
    f->lw[0] = 0.0f;
    for (int j = 0; j < 3; j++) f->lw[j + 1] = amb_rows[j][3];
}

/* The frame's camera-relative view_proj (OSK_F_VIEWPROJ rows): view_proj * translate(+cam), the clip of a camera-relative
 * world position. The rotation part is view_proj's own. The translation column is NOT view_proj[r][3] + view_proj[r].cam:
 * that adds terms of ~1e5 that cancel, and view_proj[r][3] already carries ~0.01 of float rounding (camera.c), different
 * in every row, so the rows disagree about where the camera is by a different amount every frame. It is proj times the
 * view's camera-relative translation (view[k][3] + view[k].cam, ~0, in double): any rounding left is one rigid offset of
 * the camera, the same in every row. Views whose proj * view is not their view_proj (filled by hand, no proj) get the
 * direct form, in double. */
static inline void osk_viewproj_crw(f32 (*out)[4], const f32 view[16], const f32 proj[16], const f32 view_proj[16],
                                    const f32 cam[3]) {
    int same = view[12] == 0.0f && view[13] == 0.0f && view[14] == 0.0f && view[15] == 1.0f;
    for (int r = 0; r < 4 && same; r++)
        for (int c = 0; c < 4; c++) {
            double pv = 0.0, mag = 0.0;
            for (int k = 0; k < 4; k++) {
                const double t = (double)proj[r * 4 + k] * (double)view[k * 4 + c];
                pv += t;
                mag += fabs(t);
            }
            if (fabs(pv - (double)view_proj[r * 4 + c]) > 1e-5 * (1.0 + mag)) { same = 0; break; }
        }
    double t[4] = {0.0, 0.0, 0.0, 1.0};
    for (int k = 0; k < 3 && same; k++)
        t[k] = (double)view[k * 4 + 3] + (double)view[k * 4] * cam[0] + (double)view[k * 4 + 1] * cam[1] +
               (double)view[k * 4 + 2] * cam[2];
    for (int r = 0; r < 4; r++) {
        const f32 *row = view_proj + r * 4;
        out[r][0] = row[0];
        out[r][1] = row[1];
        out[r][2] = row[2];
        double w = 0.0;
        if (same)
            for (int k = 0; k < 4; k++) w += (double)proj[r * 4 + k] * t[k];
        else
            w = (double)row[3] + (double)row[0] * cam[0] + (double)row[1] * cam[1] + (double)row[2] * cam[2];
        out[r][3] = (f32)w;
    }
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

#ifdef OSK_DRAWBLOCK_NEON
/* (T - cam, 0) from W's rows (lane 3 = translation); cam lane 3 is 0. T - cam is exact in float for a camera near T. */
static inline float32x4_t osk_drawblock_tc(float32x4_t r0, float32x4_t r1, float32x4_t r2, const f32 *cam) {
    const float32x4x2_t t01 = vtrnq_f32(r0, r1);                                 /* val[1] high half = (T0, T1) */
    const float32x2_t t2 = vext_f32(vget_high_f32(r2), vdup_n_f32(0.0f), 1);     /* (T2, 0) */
    return vsubq_f32(vcombine_f32(vget_high_f32(t01.val[1]), t2), vld1q_f32(cam));
}
/* T - cam + R*B, lane 3 = 0: R's columns (the transpose of the rows' lanes 0..2) times B, added to T - cam in that order
 * (for W = identity each lane is (B - cam) + 0 + 0: exact). B is 3 floats (no over-read). */
static inline float32x4_t osk_drawblock_tw(float32x4_t r0, float32x4_t r1, float32x4_t r2, float32x4_t tc, const f32 *B) {
    const float32x4x2_t a = vtrnq_f32(r0, r1), b = vtrnq_f32(r2, vdupq_n_f32(0.0f));
    const float32x4_t k0 = vcombine_f32(vget_low_f32(a.val[0]), vget_low_f32(b.val[0]));   /* (R00, R10, R20, 0) */
    const float32x4_t k1 = vcombine_f32(vget_low_f32(a.val[1]), vget_low_f32(b.val[1]));   /* (R01, R11, R21, 0) */
    const float32x4_t k2 = vcombine_f32(vget_high_f32(a.val[0]), vget_high_f32(b.val[0])); /* (R02, R12, R22, 0) */
    const float32x2_t bl = vld1_f32(B), bh = vld1_dup_f32(B + 2);
    float32x4_t t = vmlaq_lane_f32(tc, k0, bl, 0);
    t = vmlaq_lane_f32(t, k1, bl, 1);
    return vmlaq_lane_f32(t, k2, bh, 0);
}
#endif

/* T-V3 NEON path, kept for the T-V3b A/B (Vita file gfx_drawblock_v1, init selftime log). GCC routes its
 * float32x4x4_t and the per-light loop through the stack (store -> NEON reload stalls on the Cortex-A9): HARDWARE
 * 1.35 us per draw. */
static inline void osk_drawblock_build_v1(f32 *out, u32 nvec, const OskDrawBlockFrame *f, const f32 *W, const f32 S[3],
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
    /* translation column: vp col 3 + VP * (T - cam + R*B), the camera-relative offset summed first (see the top) */
    const float32x4_t tcol = osk_drawblock_tc(r0, r1, r2, f->cam);
    const float32x2_t tl = vget_low_f32(tcol), th = vget_high_f32(tcol);
    const float32x4_t tw = osk_drawblock_tw(r0, r1, r2, tcol, B);
    const float32x2_t twl = vget_low_f32(tw), twh = vget_high_f32(tw);
    float32x4x4_t clip;
    float32x4_t c3 = vmlaq_lane_f32(v3, v0, twl, 0);
    c3 = vmlaq_lane_f32(c3, v1, twl, 1);
    clip.val[3] = vmlaq_lane_f32(c3, v2, twh, 0);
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

#ifdef OSK_DRAWBLOCK_NEON
/* 4x4 transpose of the columns c0..c3 into 4 rows of out (16 floats): VTRN + 64-bit half stores. No float32x4x4_t /
 * VST4 (GCC routes VST4 operands through the stack) and no VCOMBINE (register moves). */
static inline void osk_drawblock_store_t(f32 *out, float32x4_t c0, float32x4_t c1, float32x4_t c2, float32x4_t c3) {
    const float32x4x2_t a = vtrnq_f32(c0, c1), b = vtrnq_f32(c2, c3);
    vst1_f32(out + 0, vget_low_f32(a.val[0]));
    vst1_f32(out + 2, vget_low_f32(b.val[0]));
    vst1_f32(out + 4, vget_low_f32(a.val[1]));
    vst1_f32(out + 6, vget_low_f32(b.val[1]));
    vst1_f32(out + 8, vget_high_f32(a.val[0]));
    vst1_f32(out + 10, vget_high_f32(b.val[0]));
    vst1_f32(out + 12, vget_high_f32(a.val[1]));
    vst1_f32(out + 14, vget_high_f32(b.val[1]));
}
#endif

/* T-V3b fast path (NEON when available, else the reference); same block as osk_drawblock_build_ref.
 * Clip columns (VP * R, translation column) and object-space light columns (L * R / |R|) use the same by-lane
 * multipliers R[k][c] (lanes of W's rows); each 4x4 is transposed into rows on the way out. Two phases (clip, then
 * light) keep the live set inside the 16 q registers: nothing goes through the stack and no NEON lane is moved to a
 * core register. `out` is written once, sequentially (cached or write-combined memory). */
static inline void osk_drawblock_build(f32 *restrict out, u32 nvec, const OskDrawBlockFrame *restrict f,
                                       const f32 *restrict W, const f32 *restrict S, const f32 *restrict B) {
#ifdef OSK_DRAWBLOCK_NEON
    static const f32 I[12] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
    if (!W) W = I;
    const float32x4_t r0 = vld1q_f32(W), r1 = vld1q_f32(W + 4), r2 = vld1q_f32(W + 8);
    const float32x2_t r0l = vget_low_f32(r0), r0h = vget_high_f32(r0), r1l = vget_low_f32(r1), r1h = vget_high_f32(r1),
                      r2l = vget_low_f32(r2), r2h = vget_high_f32(r2);
    /* S and B as (x, y) + (z, z) pairs: 3-float arrays, no over-read */
    const float32x2_t sl = vld1_f32(S), sh = vld1_dup_f32(S + 2), bl = vld1_f32(B), bh = vld1_dup_f32(B + 2);
    /* translation column of W minus the camera (T - cam first: small, exact-ish), then + R*B: the camera-relative offset
     * of the dequantised origin, summed before it meets the view_proj (see the top: no cancelling 1e5 clip terms) */
    const float32x4_t tc = osk_drawblock_tc(r0, r1, r2, f->cam);
    const float32x2_t tl = vget_low_f32(tc), th = vget_high_f32(tc);
    /* phase 1: clip columns c = VP * R[:, c] * S[c], translation column VP * (T - cam + R*B) + vp col 3 */
    {
        const float32x4_t tw = osk_drawblock_tw(r0, r1, r2, tc, B);
        const float32x2_t twl = vget_low_f32(tw), twh = vget_high_f32(tw);
        const float32x4_t v0 = vld1q_f32(f->vp_col[0]), v1 = vld1q_f32(f->vp_col[1]), v2 = vld1q_f32(f->vp_col[2]);
        float32x4_t c0 = vmulq_lane_f32(v0, r0l, 0), c1 = vmulq_lane_f32(v0, r0l, 1), c2 = vmulq_lane_f32(v0, r0h, 0);
        float32x4_t c3 = vmlaq_lane_f32(vld1q_f32(f->vp_col[3]), v0, twl, 0);
        c0 = vmlaq_lane_f32(c0, v1, r1l, 0); c1 = vmlaq_lane_f32(c1, v1, r1l, 1); c2 = vmlaq_lane_f32(c2, v1, r1h, 0);
        c3 = vmlaq_lane_f32(c3, v1, twl, 1);
        c0 = vmlaq_lane_f32(c0, v2, r2l, 0); c1 = vmlaq_lane_f32(c1, v2, r2l, 1); c2 = vmlaq_lane_f32(c2, v2, r2h, 0);
        c3 = vmlaq_lane_f32(c3, v2, twh, 0);
        osk_drawblock_store_t(out, vmulq_lane_f32(c0, sl, 0), vmulq_lane_f32(c1, sl, 1), vmulq_lane_f32(c2, sh, 0), c3);
    }
    /* 1/|R| from column 0 (lane 0 of r0^2 + r1^2 + r2^2), reciprocal square root estimate + 2 Newton steps */
    float32x2_t sq = vmul_f32(r0l, r0l);
    sq = vmla_f32(sq, r1l, r1l);
    sq = vmla_f32(sq, r2l, r2l);
    const float32x2_t s2 = vmax_f32(vdup_lane_f32(sq, 0), vdup_n_f32(1e-20f));
    float32x2_t is = vrsqrte_f32(s2);
    is = vmul_f32(is, vrsqrts_f32(vmul_f32(s2, is), is));
    is = vmul_f32(is, vrsqrts_f32(vmul_f32(s2, is), is));
    /* phase 2: object-space light columns l = Lk * R[:, c] / |R| (rows: sun, ambient 0..2) */
    {
        const float32x4_t k0 = vld1q_f32(f->lk[0]), k1 = vld1q_f32(f->lk[1]), k2 = vld1q_f32(f->lk[2]);
        float32x4_t l0 = vmulq_lane_f32(k0, r0l, 0), l1 = vmulq_lane_f32(k0, r0l, 1), l2 = vmulq_lane_f32(k0, r0h, 0);
        l0 = vmlaq_lane_f32(l0, k1, r1l, 0); l1 = vmlaq_lane_f32(l1, k1, r1l, 1); l2 = vmlaq_lane_f32(l2, k1, r1h, 0);
        l0 = vmlaq_lane_f32(l0, k2, r2l, 0); l1 = vmlaq_lane_f32(l1, k2, r2l, 1); l2 = vmlaq_lane_f32(l2, k2, r2h, 0);
        osk_drawblock_store_t(out + 16, vmulq_lane_f32(l0, is, 0), vmulq_lane_f32(l1, is, 0), vmulq_lane_f32(l2, is, 0),
                              vld1q_f32(f->lw));
    }
    if (nvec > 8) { /* eye = R^T (cam - T) / |R|^2 - B = -((r0 t.x + r1 t.y + r2 t.z) |R|^-2 + B), lane 3 = 0 */
        float32x4_t a = vmulq_lane_f32(r0, tl, 0);
        a = vmlaq_lane_f32(a, r1, tl, 1);
        a = vmlaq_lane_f32(a, r2, th, 0);
        const float32x4_t b4 = vcombine_f32(bl, vext_f32(bh, vdup_n_f32(0.0f), 1)); /* (B0, B1, B2, 0) */
        a = vnegq_f32(vmlaq_lane_f32(b4, a, vmul_f32(is, is), 0));
        const uint32x4_t m3 = vcombine_u32(vdup_n_u32(~0u), vcreate_u32(0xFFFFFFFFull)); /* lanes 0..2 */
        vst1q_f32(out + 32, vreinterpretq_f32_u32(vandq_u32(vreinterpretq_u32_f32(a), m3)));
    }
#else
    osk_drawblock_build_ref(out, nvec, f, W, S, B);
#endif
}

/* T-SNOW (shader_abi.h OSK_D_SNOW): the block's row 8 of a snow twin: xyz = world up in object space (R^T * (0, 0, 1) / |R|)
 * x ramp scale, w = ramp bias (osk/snow.h). W NULL = identity. */
static inline void osk_drawblock_snow(f32 out[4], const f32 *W, const f32 ramp[2]) {
    f32 up[3] = {0.0f, 0.0f, 1.0f}, k = ramp[0];
    if (W) {
        const f32 s2 = W[0] * W[0] + W[4] * W[4] + W[8] * W[8];
        if (s2 > 1e-20f) k /= sqrtf(s2);
        up[0] = W[8]; up[1] = W[9]; up[2] = W[10];
    }
    for (int c = 0; c < 3; c++) out[c] = up[c] * k;
    out[3] = ramp[1];
}

/* Object-space omni point lights uPL[0..n-1] for inc_litnm_obj_pl.cg / inc_lit_obj_pl.cg:
 *   xyz = R^T * (lp_world - T) / |R|^2 - B,  w = |R| * inv_r.
 * Each entry of d_invr[j] is (lp_world - T, inv_r); inv_r == 0 writes (0, 0, 0, 0). W NULL = identity. */
static inline void osk_drawblock_pl_obj(f32 *restrict out, u32 n, const f32 *restrict W, const f32 B[3],
                                        const f32 (*restrict d_invr)[4]) {
    /* Outputs (light_obj * w, w) where w = sc / radius so object-space shaders compute FMA (uPL.xyz - op * uPL.w). */
    if (!W) {
        for (u32 j = 0; j < n; j++) {
            f32 *o = out + j * 4u;
            const f32 iw = d_invr[j][3];
            if (iw == 0.0f) { o[0] = o[1] = o[2] = o[3] = 0.0f; continue; }
            o[0] = (d_invr[j][0] - B[0]) * iw;
            o[1] = (d_invr[j][1] - B[1]) * iw;
            o[2] = (d_invr[j][2] - B[2]) * iw;
            o[3] = iw;
        }
        return;
    }
    const f32 s2 = W[0] * W[0] + W[4] * W[4] + W[8] * W[8];
    const f32 sc = s2 > 1e-20f ? sqrtf(s2) : 1.0f;
    const f32 is2 = s2 > 1e-20f ? 1.0f / s2 : 1.0f;
#ifdef OSK_DRAWBLOCK_NEON
    const float32x4_t r0 = vmulq_n_f32(vld1q_f32(W), is2);
    const float32x4_t r1 = vmulq_n_f32(vld1q_f32(W + 4), is2);
    const float32x4_t r2 = vmulq_n_f32(vld1q_f32(W + 8), is2);
    const f32 b4[4] = {-B[0], -B[1], -B[2], 0.0f};
    const float32x4_t nb = vld1q_f32(b4);
    const float32x4_t zv = vdupq_n_f32(0.0f);
    for (u32 j = 0; j < n; j++) {
        const f32 iw = d_invr[j][3];
        if (iw == 0.0f) { vst1q_f32(out + j * 4u, zv); continue; }
        float32x4_t p = vmlaq_n_f32(nb, r0, d_invr[j][0]);
        p = vmlaq_n_f32(p, r1, d_invr[j][1]);
        p = vmlaq_n_f32(p, r2, d_invr[j][2]);
        const f32 w = sc * iw;
        p = vmulq_n_f32(p, w);
        p = vsetq_lane_f32(w, p, 3);
        vst1q_f32(out + j * 4u, p);
    }
#else
    for (u32 j = 0; j < n; j++) {
        f32 *o = out + j * 4u;
        const f32 iw = d_invr[j][3];
        if (iw == 0.0f) { o[0] = o[1] = o[2] = o[3] = 0.0f; continue; }
        const f32 dx = d_invr[j][0], dy = d_invr[j][1], dz = d_invr[j][2];
        const f32 w = sc * iw;
        o[0] = ((W[0] * dx + W[4] * dy + W[8] * dz) * is2 - B[0]) * w;
        o[1] = ((W[1] * dx + W[5] * dy + W[9] * dz) * is2 - B[1]) * w;
        o[2] = ((W[2] * dx + W[6] * dy + W[10] * dz) * is2 - B[2]) * w;
        o[3] = w;
    }
#endif
}

/* T-LODHOLE cut twins (shader_abi.h OSK_D_CUT): rows mapping float4(q.xyz, 1) to block-local cell coordinates,
 * lc = ((W * (S * q + B)).xy - origin) * inv_cell (W NULL = identity; B = the dequantisation / terrain model bias). */
static inline void osk_drawblock_lodcut_rows(f32 out[8], const f32 *W, const f32 S[3], const f32 B[3], const f32 origin[2],
                                             f32 inv_cell) {
    static const f32 I[12] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
    if (!W) W = I;
    for (int r = 0; r < 2; r++) {
        const f32 *row = W + r * 4;
        for (int k = 0; k < 3; k++) out[r * 4 + k] = row[k] * S[k] * inv_cell;
        out[r * 4 + 3] = (row[3] + row[0] * B[0] + row[1] * B[1] + row[2] * B[2] - origin[r]) * inv_cell;
    }
}

/* C mirror of inc_common.cg osk_lod_cut_hidden (host test reference): > 0.25 = hidden. exp2 is a parameter so the
 * test can feed it a rounded version. */
static inline f32 osk_lodcut_hidden_ref(f32 lx, f32 ly, const f32 rows[4], f32 (*exp2fn)(f32)) {
    f32 cx = floorf(lx), cy = floorf(ly);
    cx = cx < 0.0f ? 0.0f : cx > 3.0f ? 3.0f : cx;
    cy = cy < 0.0f ? 0.0f : cy > 3.0f ? 3.0f : cy;
    f32 r = 0.0f;
    for (int k = 0; k < 4; k++) {
        f32 o = 1.0f - fabsf(cy - (f32)k);
        r += (o < 0.0f ? 0.0f : o > 1.0f ? 1.0f : o) * rows[k];
    }
    f32 b = floorf(r * exp2fn(-cx) + 0.03125f) * 0.5f;
    return b - floorf(b);
}

#endif
