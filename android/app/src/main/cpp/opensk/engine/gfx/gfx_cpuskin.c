/* T-NEON: ARM NEON + scalar CPU skinning implementation (see gfx_cpuskin.h). */
#include "gfx/gfx_cpuskin.h"

#include <math.h>
#include <string.h>

#if defined(__ARM_NEON) || defined(__ARM_NEON__)
#include <arm_neon.h>
#define OSK_CPUSKIN_NEON 1
#else
#define OSK_CPUSKIN_NEON 0
#endif

static const f32 k_id34[12] = {1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f};

int osk_cpuskin_is_neon(void) { return OSK_CPUSKIN_NEON; }

void osk_cpuskin_prep_palette_minscale(OskCpuSkinPalette *pal, const f32 *bones, u32 bone_count,
                                       const f32 in_pos_scale[3], const f32 in_pos_bias[3],
                                       f32 min_scale, f32 out_pos_scale[3]) {
    const f32 sx = in_pos_scale[0], sy = in_pos_scale[1], sz = in_pos_scale[2];
    const f32 bx = in_pos_bias[0], by = in_pos_bias[1], bz = in_pos_bias[2];
    u32 nb = (bones && bone_count) ? bone_count : 1u;
    if (nb > OSK_SKIN_MAX_PALETTE) nb = OSK_SKIN_MAX_PALETTE;
    pal->bone_count = nb;

    f32 max_abs[3] = {0.0f, 0.0f, 0.0f};
#if OSK_CPUSKIN_NEON
    float32x4_t vmax_acc = vdupq_n_f32(0.0f);
#endif

    /* Pass 1: fold input dequantisation into position columns, copy linear 3x3, track worst-case AABB bound. */
    for (u32 j = 0; j < nb; j++) {
        const f32 *b = bones ? (bones + j * 12u) : k_id34;
        OskCpuSkinBone *o = &pal->bones[j];

        o->r0[0] = b[0]; o->r0[1] = b[4]; o->r0[2] = b[8];  o->r0[3] = 0.0f;
        o->r1[0] = b[1]; o->r1[1] = b[5]; o->r1[2] = b[9];  o->r1[3] = 0.0f;
        o->r2[0] = b[2]; o->r2[1] = b[6]; o->r2[2] = b[10]; o->r2[3] = 0.0f;

        for (int r = 0; r < 3; r++) {
            const f32 *row = b + r * 4;
            const f32 f0 = row[0] * sx;
            const f32 f1 = row[1] * sy;
            const f32 f2 = row[2] * sz;
            const f32 f3 = row[3] + row[0] * bx + row[1] * by + row[2] * bz;
            o->p0[r] = f0;
            o->p1[r] = f1;
            o->p2[r] = f2;
            o->p3[r] = f3;
#if !OSK_CPUSKIN_NEON
            const f32 bound = (fabsf(f0) + fabsf(f1) + fabsf(f2)) * 32768.0f + fabsf(f3);
            if (bound > max_abs[r]) max_abs[r] = bound;
#endif
        }
        o->p0[3] = o->p1[3] = o->p2[3] = o->p3[3] = 0.0f;
#if OSK_CPUSKIN_NEON
        /* T-NEON2: the same bound per row, lanes = rows, as a NEON max (the scalar "bound > max" compiled to a vmrs per
         * row: 3 NEON/VFP pipeline drains per bone on the Cortex-A9) */
        const float32x4_t bv = vaddq_f32(
            vmulq_n_f32(vaddq_f32(vaddq_f32(vabsq_f32(vld1q_f32(o->p0)), vabsq_f32(vld1q_f32(o->p1))), vabsq_f32(vld1q_f32(o->p2))),
                        32768.0f),
            vabsq_f32(vld1q_f32(o->p3)));
        vmax_acc = vmaxq_f32(vmax_acc, bv);
#endif
    }
#if OSK_CPUSKIN_NEON
    { /* once per palette: the one NEON -> ARM transfer */
        f32 mx[4];
        vst1q_f32(mx, vmax_acc);
        max_abs[0] = mx[0];
        max_abs[1] = mx[1];
        max_abs[2] = mx[2];
    }
#endif

    f32 inv[3];
    const f32 floor_s = min_scale > (1.0f / 256.0f) ? min_scale : (1.0f / 256.0f);
    for (int r = 0; r < 3; r++) {
        f32 s = max_abs[r] * (1.0f / 32700.0f);
        if (s < floor_s) s = floor_s;
        pal->out_pos_scale[r] = s;
        if (out_pos_scale) out_pos_scale[r] = s;
        inv[r] = 1.0f / s;
    }

    /* Pass 2: fold output requantisation (1 / out_pos_scale) into position columns. */
    for (u32 j = 0; j < nb; j++) {
        OskCpuSkinBone *o = &pal->bones[j];
        for (int r = 0; r < 3; r++) {
            const f32 k = inv[r];
            o->p0[r] *= k;
            o->p1[r] *= k;
            o->p2[r] *= k;
            o->p3[r] *= k;
        }
    }
}

void osk_cpuskin_prep_palette(OskCpuSkinPalette *pal, const f32 *bones, u32 bone_count,
                              const f32 in_pos_scale[3], const f32 in_pos_bias[3],
                              f32 out_pos_scale[3]) {
    osk_cpuskin_prep_palette_minscale(pal, bones, bone_count, in_pos_scale, in_pos_bias, 0.0f, out_pos_scale);
}

/* T-NEON2: the LUT is built 4 entries per NEON op (the scalar build did 768 float compares per hair draw; every VFP
 * compare is a vmrs that drains the NEON/VFP pipeline on the Cortex-A9). Same arithmetic per entry (mul, add, mul, add,
 * clamp, truncate), so the table is unchanged; the scalar reference uses the same builder. */
static void build_hair_lut(u8 lut[256][3], const f32 tint[3]) {
    const f32 d[3] = {tint[0] - 1.0f, tint[1] - 1.0f, tint[2] - 1.0f};
#if defined(__ARM_NEON) || defined(__ARM_NEON__)
    static const f32 k_g0[4] = {0.0f, 1.0f, 2.0f, 3.0f};
    const float32x4_t inv = vdupq_n_f32(1.0f / 255.0f), one = vdupq_n_f32(1.0f), c255 = vdupq_n_f32(255.0f);
    const float32x4_t half = vdupq_n_f32(0.5f), zero = vdupq_n_f32(0.0f), four = vdupq_n_f32(4.0f);
    float32x4_t g = vld1q_f32(k_g0);
    for (u32 i = 0; i < 256u; i += 8u) { /* 8 entries x RGB per vst3 (interleaved u8[.][3]); nothing goes to ARM */
        const float32x4_t t0 = vmulq_f32(g, inv);
        g = vaddq_f32(g, four);
        const float32x4_t t1 = vmulq_f32(g, inv);
        g = vaddq_f32(g, four);
        uint8x8x3_t rgb;
        for (int k = 0; k < 3; k++) {
            const float32x4_t dk = vdupq_n_f32(d[k]);
            float32x4_t v0 = vaddq_f32(vmulq_f32(vaddq_f32(one, vmulq_f32(dk, t0)), c255), half);
            float32x4_t v1 = vaddq_f32(vmulq_f32(vaddq_f32(one, vmulq_f32(dk, t1)), c255), half);
            v0 = vminq_f32(vmaxq_f32(v0, zero), c255);
            v1 = vminq_f32(vmaxq_f32(v1, zero), c255);
            rgb.val[k] = vmovn_u16(vcombine_u16(vmovn_u32(vcvtq_u32_f32(v0)), vmovn_u32(vcvtq_u32_f32(v1))));
        }
        vst3_u8(&lut[i][0], rgb);
    }
#else
    for (u32 g = 0; g < 256u; g++) {
        const f32 t = (f32)g * (1.0f / 255.0f);
        for (int k = 0; k < 3; k++) {
            f32 v = (1.0f + d[k] * t) * 255.0f + 0.5f;
            if (v < 0.0f) v = 0.0f;
            else if (v > 255.0f) v = 255.0f;
            lut[g][k] = (u8)(int)v;
        }
    }
#endif
}

static inline s16 round_clamp_s16(f32 x) {
    f32 r = x >= 0.0f ? (x + 0.5f) : (x - 0.5f);
    if (r > 32767.0f) return 32767;
    if (r < -32768.0f) return -32768;
    return (s16)(s32)r;
}

static inline s8 round_clamp_s8_127(f32 x) {
    if (x > 127.0f) return 127;
    if (x < -127.0f) return -127;
    f32 r = x >= 0.0f ? (x + 0.5f) : (x - 0.5f);
    if (r > 127.0f) return 127;
    if (r < -127.0f) return -127;
    return (s8)(s32)r;
}

static inline void store_vert_24(OskVertStaticNm *dst, const OskVertStaticNm *tmp) {
    /* Fixed 24-byte copy: compiles to sequential word stores so uncached/write-combined ring memory coalesces. */
    memcpy(dst, tmp, sizeof *dst);
}

static inline void norm_store_s8_scalar(s8 out[4], f32 x, f32 y, f32 z, s8 w) {
    const f32 len2 = x * x + y * y + z * z;
    if (len2 > 1e-12f) {
        const f32 s = 127.0f / sqrtf(len2);
        out[0] = round_clamp_s8_127(x * s);
        out[1] = round_clamp_s8_127(y * s);
        out[2] = round_clamp_s8_127(z * s);
    } else {
        out[0] = out[1] = out[2] = 0;
    }
    out[3] = w;
}

/* ---- Scalar reference (always compiled) ------------------------------------------------------- */

void osk_cpuskin_submesh_ref(const OskVertSkinned *src, OskVertStaticNm *dst, u32 vertex_count,
                             const OskCpuSkinPalette *pal, int skin_tangent, const f32 hair_tint[3]) {
    if (!vertex_count || !src || !dst || !pal || !pal->bone_count) return;
    const u32 nb = pal->bone_count;
    const OskCpuSkinBone *bones = pal->bones;
    u8 hair_lut[256][3];
    if (hair_tint) build_hair_lut(hair_lut, hair_tint);
    const f32 inv255 = 1.0f / 255.0f;

    for (u32 i = 0; i < vertex_count; i++) {
        const OskVertSkinned *v = &src[i];
        OskVertStaticNm tmp;

        const f32 px = (f32)v->pos[0], py = (f32)v->pos[1], pz = (f32)v->pos[2];
        const f32 nx = (f32)v->nrm[0], ny = (f32)v->nrm[1], nz = (f32)v->nrm[2];
        const f32 tx = skin_tangent ? (f32)v->tan[0] : 0.0f;
        const f32 ty = skin_tangent ? (f32)v->tan[1] : 0.0f;
        const f32 tz = skin_tangent ? (f32)v->tan[2] : 0.0f;

        u32 wpack;
        memcpy(&wpack, v->bone_wt, 4);

        f32 opx, opy, opz, onx, ony, onz, otx = 0.0f, oty = 0.0f, otz = 0.0f;

        if (wpack == 0x000000FFu) {
            u32 b0 = v->bone_idx[0];
            if (b0 >= nb) b0 = 0;
            const OskCpuSkinBone *m = &bones[b0];
            opx = m->p0[0] * px + m->p1[0] * py + m->p2[0] * pz + m->p3[0];
            opy = m->p0[1] * px + m->p1[1] * py + m->p2[1] * pz + m->p3[1];
            opz = m->p0[2] * px + m->p1[2] * py + m->p2[2] * pz + m->p3[2];
            onx = m->r0[0] * nx + m->r1[0] * ny + m->r2[0] * nz;
            ony = m->r0[1] * nx + m->r1[1] * ny + m->r2[1] * nz;
            onz = m->r0[2] * nx + m->r1[2] * ny + m->r2[2] * nz;
            if (skin_tangent) {
                otx = m->r0[0] * tx + m->r1[0] * ty + m->r2[0] * tz;
                oty = m->r0[1] * tx + m->r1[1] * ty + m->r2[1] * tz;
                otz = m->r0[2] * tx + m->r1[2] * ty + m->r2[2] * tz;
            }
        } else {
            f32 p0[3] = {0, 0, 0}, p1[3] = {0, 0, 0}, p2[3] = {0, 0, 0}, p3[3] = {0, 0, 0};
            f32 r0[3] = {0, 0, 0}, r1[3] = {0, 0, 0}, r2[3] = {0, 0, 0};
            const u32 kmax = (wpack & 0xFFFF0000u) == 0u ? 2u : 4u;
            for (u32 k = 0; k < kmax; k++) {
                const u8 wu = v->bone_wt[k];
                if (!wu) continue;
                const f32 w = (f32)wu * inv255;
                u32 bi = v->bone_idx[k];
                if (bi >= nb) bi = 0;
                const OskCpuSkinBone *m = &bones[bi];
                for (int r = 0; r < 3; r++) {
                    p0[r] += m->p0[r] * w;
                    p1[r] += m->p1[r] * w;
                    p2[r] += m->p2[r] * w;
                    p3[r] += m->p3[r] * w;
                    r0[r] += m->r0[r] * w;
                    r1[r] += m->r1[r] * w;
                    r2[r] += m->r2[r] * w;
                }
            }
            opx = p0[0] * px + p1[0] * py + p2[0] * pz + p3[0];
            opy = p0[1] * px + p1[1] * py + p2[1] * pz + p3[1];
            opz = p0[2] * px + p1[2] * py + p2[2] * pz + p3[2];
            onx = r0[0] * nx + r1[0] * ny + r2[0] * nz;
            ony = r0[1] * nx + r1[1] * ny + r2[1] * nz;
            onz = r0[2] * nx + r1[2] * ny + r2[2] * nz;
            if (skin_tangent) {
                otx = r0[0] * tx + r1[0] * ty + r2[0] * tz;
                oty = r0[1] * tx + r1[1] * ty + r2[1] * tz;
                otz = r0[2] * tx + r1[2] * ty + r2[2] * tz;
            }
        }

        tmp.pos[0] = round_clamp_s16(opx);
        tmp.pos[1] = round_clamp_s16(opy);
        tmp.pos[2] = round_clamp_s16(opz);
        tmp.pos[3] = 0;

        norm_store_s8_scalar(tmp.nrm, onx, ony, onz, 0);

        tmp.uv[0] = v->uv[0];
        tmp.uv[1] = v->uv[1];

        if (hair_tint) {
            const u8 *hc = hair_lut[v->col[1]];
            tmp.col[0] = hc[0];
            tmp.col[1] = hc[1];
            tmp.col[2] = hc[2];
            tmp.col[3] = v->col[3];
        } else {
            memcpy(tmp.col, v->col, 4);
        }

        if (skin_tangent) {
            norm_store_s8_scalar(tmp.tan, otx, oty, otz, v->tan[3]);
        } else {
            tmp.tan[0] = tmp.tan[1] = tmp.tan[2] = tmp.tan[3] = 0;
        }

        store_vert_24(&dst[i], &tmp);
    }
}

/* ---- ARM NEON path (ARMv7 Cortex-A9 + AArch64 compatible, zero NEON->core stalls) ------------- */

#if OSK_CPUSKIN_NEON

static inline void neon_norm_store_s8(s8 out[4], float32x4_t v, s8 w,
                                      float32x2_t eps2, float32x2_t one2, float32x2_t zero2,
                                      float32x2_t c127_2, float32x4_t zero4,
                                      float32x4_t phalf, float32x4_t nhalf,
                                      float32x4_t c127_4, float32x4_t cm127_4) {
    float32x4_t sq = vmulq_f32(v, v);
    float32x2_t s2 = vpadd_f32(vget_low_f32(sq), vget_high_f32(sq));
    float32x2_t d2 = vpadd_f32(s2, s2);
    uint32x2_t ok = vcgt_f32(d2, eps2);
    float32x2_t safe_d2 = vbsl_f32(ok, d2, one2);
    float32x2_t rs = vrsqrte_f32(safe_d2);
    rs = vmul_f32(rs, vrsqrts_f32(vmul_f32(safe_d2, rs), rs));
    rs = vmul_f32(rs, vrsqrts_f32(vmul_f32(safe_d2, rs), rs));
    float32x2_t sc = vbsl_f32(ok, vmul_f32(rs, c127_2), zero2);
    float32x4_t vn = vmulq_lane_f32(v, sc, 0);
    vn = vmaxq_f32(vminq_f32(vn, c127_4), cm127_4);
    float32x4_t adj = vbslq_f32(vcltq_f32(vn, zero4), nhalf, phalf);
    int32x4_t iv = vcvtq_s32_f32(vaddq_f32(vn, adj));
    int16x4_t q16 = vqmovn_s32(iv);
    int8x8_t q8 = vqmovn_s16(vcombine_s16(q16, q16));
    s32 packed;
    vst1_lane_s32(&packed, vreinterpret_s32_s8(q8), 0);
    memcpy(out, &packed, 4);
    out[3] = w;
}

/* T-NEON v1 kernel (kept for the on-device A/B in gfx_cpuskin_selftime). HARDWARE (1f18c1b / d6bd4b5 startup
 * selftime): 1.68 us/vertex, slower than the scalar reference (1.26 us): every vertex is assembled in a stack
 * temporary that NEON stores into and the ARM core then reads back (vst1 -> memcpy, vst1_lane -> memcpy,
 * out[3] = w), and on the Cortex-A9 each such read waits for the decoupled NEON pipeline to drain, so no two
 * vertices ever overlap. */
void osk_cpuskin_submesh_v1(const OskVertSkinned *src, OskVertStaticNm *dst, u32 vertex_count,
                            const OskCpuSkinPalette *pal, int skin_tangent, const f32 hair_tint[3]) {
    if (!vertex_count || !src || !dst || !pal || !pal->bone_count) return;
    const u32 nb = pal->bone_count;
    const OskCpuSkinBone *bones = pal->bones;
    u8 hair_lut[256][3];
    if (hair_tint) build_hair_lut(hair_lut, hair_tint);

    const float32x4_t zero4 = vdupq_n_f32(0.0f);
    const float32x4_t phalf = vdupq_n_f32(0.5f);
    const float32x4_t nhalf = vdupq_n_f32(-0.5f);
    const float32x4_t c127_4 = vdupq_n_f32(127.0f);
    const float32x4_t cm127_4 = vdupq_n_f32(-127.0f);
    const float32x2_t eps2 = vdup_n_f32(1e-12f);
    const float32x2_t one2 = vdup_n_f32(1.0f);
    const float32x2_t zero2 = vdup_n_f32(0.0f);
    const float32x2_t c127_2 = vdup_n_f32(127.0f);
    const f32 inv255 = 1.0f / 255.0f;

    for (u32 i = 0; i < vertex_count; i++) {
        if (i + 4u < vertex_count) __builtin_prefetch(&src[i + 4u], 0, 1);
        const OskVertSkinned *v = &src[i];
        OskVertStaticNm tmp;

        /* Load quantized s16 pos[4] -> float32x4_t, s8 nrm[4] -> float32x4_t (reads +8..+15 inside struct). */
        const float32x4_t pf = vcvtq_f32_s32(vmovl_s16(vld1_s16(v->pos)));
        const float32x2_t pf_lo = vget_low_f32(pf);
        const float32x2_t pf_hi = vget_high_f32(pf);

        const int16x8_t n16 = vmovl_s8(vld1_s8(v->nrm));
        const float32x4_t nf = vcvtq_f32_s32(vmovl_s16(vget_low_s16(n16)));
        const float32x2_t nf_lo = vget_low_f32(nf);
        const float32x2_t nf_hi = vget_high_f32(nf);

        float32x4_t p0, p1, p2, p3, r0, r1, r2;
        u32 wpack;
        memcpy(&wpack, v->bone_wt, 4);

        if (wpack == 0x000000FFu) {
            /* 1-bone unit-weight fast path (~73.4% of actors_npc.osk vertices). */
            u32 b0 = v->bone_idx[0];
            if (b0 >= nb) b0 = 0;
            const OskCpuSkinBone *m = &bones[b0];
            p0 = vld1q_f32(m->p0);
            p1 = vld1q_f32(m->p1);
            p2 = vld1q_f32(m->p2);
            p3 = vld1q_f32(m->p3);
            r0 = vld1q_f32(m->r0);
            r1 = vld1q_f32(m->r1);
            r2 = vld1q_f32(m->r2);
        } else if ((wpack & 0xFFFF0000u) == 0u) {
            /* 2-bone fast path (~17.6% of actors_npc.osk vertices; 91% covered with 1-bone). */
            const f32 w0 = (f32)v->bone_wt[0] * inv255;
            const f32 w1 = (f32)v->bone_wt[1] * inv255;
            u32 b0 = v->bone_idx[0], b1 = v->bone_idx[1];
            if (b0 >= nb) b0 = 0;
            if (b1 >= nb) b1 = 0;
            const OskCpuSkinBone *m0 = &bones[b0];
            const OskCpuSkinBone *m1 = &bones[b1];
            p0 = vmlaq_n_f32(vmulq_n_f32(vld1q_f32(m0->p0), w0), vld1q_f32(m1->p0), w1);
            p1 = vmlaq_n_f32(vmulq_n_f32(vld1q_f32(m0->p1), w0), vld1q_f32(m1->p1), w1);
            p2 = vmlaq_n_f32(vmulq_n_f32(vld1q_f32(m0->p2), w0), vld1q_f32(m1->p2), w1);
            p3 = vmlaq_n_f32(vmulq_n_f32(vld1q_f32(m0->p3), w0), vld1q_f32(m1->p3), w1);
            r0 = vmlaq_n_f32(vmulq_n_f32(vld1q_f32(m0->r0), w0), vld1q_f32(m1->r0), w1);
            r1 = vmlaq_n_f32(vmulq_n_f32(vld1q_f32(m0->r1), w0), vld1q_f32(m1->r1), w1);
            r2 = vmlaq_n_f32(vmulq_n_f32(vld1q_f32(m0->r2), w0), vld1q_f32(m1->r2), w1);
        } else {
            /* 3- or 4-bone general path (~9% of vertices). */
            const f32 w0 = (f32)v->bone_wt[0] * inv255;
            const f32 w1 = (f32)v->bone_wt[1] * inv255;
            const f32 w2 = (f32)v->bone_wt[2] * inv255;
            u32 b0 = v->bone_idx[0], b1 = v->bone_idx[1], b2 = v->bone_idx[2];
            if (b0 >= nb) b0 = 0;
            if (b1 >= nb) b1 = 0;
            if (b2 >= nb) b2 = 0;
            const OskCpuSkinBone *m0 = &bones[b0];
            const OskCpuSkinBone *m1 = &bones[b1];
            const OskCpuSkinBone *m2 = &bones[b2];
            p0 = vmlaq_n_f32(vmlaq_n_f32(vmulq_n_f32(vld1q_f32(m0->p0), w0), vld1q_f32(m1->p0), w1), vld1q_f32(m2->p0), w2);
            p1 = vmlaq_n_f32(vmlaq_n_f32(vmulq_n_f32(vld1q_f32(m0->p1), w0), vld1q_f32(m1->p1), w1), vld1q_f32(m2->p1), w2);
            p2 = vmlaq_n_f32(vmlaq_n_f32(vmulq_n_f32(vld1q_f32(m0->p2), w0), vld1q_f32(m1->p2), w1), vld1q_f32(m2->p2), w2);
            p3 = vmlaq_n_f32(vmlaq_n_f32(vmulq_n_f32(vld1q_f32(m0->p3), w0), vld1q_f32(m1->p3), w1), vld1q_f32(m2->p3), w2);
            r0 = vmlaq_n_f32(vmlaq_n_f32(vmulq_n_f32(vld1q_f32(m0->r0), w0), vld1q_f32(m1->r0), w1), vld1q_f32(m2->r0), w2);
            r1 = vmlaq_n_f32(vmlaq_n_f32(vmulq_n_f32(vld1q_f32(m0->r1), w0), vld1q_f32(m1->r1), w1), vld1q_f32(m2->r1), w2);
            r2 = vmlaq_n_f32(vmlaq_n_f32(vmulq_n_f32(vld1q_f32(m0->r2), w0), vld1q_f32(m1->r2), w1), vld1q_f32(m2->r2), w2);
            if (v->bone_wt[3]) {
                const f32 w3 = (f32)v->bone_wt[3] * inv255;
                u32 b3 = v->bone_idx[3];
                if (b3 >= nb) b3 = 0;
                const OskCpuSkinBone *m3 = &bones[b3];
                p0 = vmlaq_n_f32(p0, vld1q_f32(m3->p0), w3);
                p1 = vmlaq_n_f32(p1, vld1q_f32(m3->p1), w3);
                p2 = vmlaq_n_f32(p2, vld1q_f32(m3->p2), w3);
                p3 = vmlaq_n_f32(p3, vld1q_f32(m3->p3), w3);
                r0 = vmlaq_n_f32(r0, vld1q_f32(m3->r0), w3);
                r1 = vmlaq_n_f32(r1, vld1q_f32(m3->r1), w3);
                r2 = vmlaq_n_f32(r2, vld1q_f32(m3->r2), w3);
            }
        }

        /* Transform position -> round + saturate to s16[4]. Lane 3 of p0..p3 is 0, so lane 3 of op is 0. */
        float32x4_t op = vmlaq_lane_f32(p3, p0, pf_lo, 0);
        op = vmlaq_lane_f32(op, p1, pf_lo, 1);
        op = vmlaq_lane_f32(op, p2, pf_hi, 0);
        float32x4_t padj = vbslq_f32(vcltq_f32(op, zero4), nhalf, phalf);
        int16x4_t op16 = vqmovn_s32(vcvtq_s32_f32(vaddq_f32(op, padj)));
        vst1_s16(tmp.pos, op16);
        tmp.pos[3] = 0;

        /* Transform normal -> normalise to 127 -> store s8[4]. */
        float32x4_t on = vmulq_lane_f32(r0, nf_lo, 0);
        on = vmlaq_lane_f32(on, r1, nf_lo, 1);
        on = vmlaq_lane_f32(on, r2, nf_hi, 0);
        neon_norm_store_s8(tmp.nrm, on, 0, eps2, one2, zero2, c127_2, zero4, phalf, nhalf, c127_4, cm127_4);

        tmp.uv[0] = v->uv[0];
        tmp.uv[1] = v->uv[1];

        if (hair_tint) {
            const u8 *hc = hair_lut[v->col[1]];
            tmp.col[0] = hc[0];
            tmp.col[1] = hc[1];
            tmp.col[2] = hc[2];
            tmp.col[3] = v->col[3];
        } else {
            memcpy(tmp.col, v->col, 4);
        }

        if (skin_tangent) {
            /* Reads +20..+27 (tan[4] + bone_idx[4]) inside OskVertSkinned. */
            const int16x8_t t16 = vmovl_s8(vld1_s8(v->tan));
            const float32x4_t tf = vcvtq_f32_s32(vmovl_s16(vget_low_s16(t16)));
            const float32x2_t tf_lo = vget_low_f32(tf);
            const float32x2_t tf_hi = vget_high_f32(tf);
            float32x4_t ot = vmulq_lane_f32(r0, tf_lo, 0);
            ot = vmlaq_lane_f32(ot, r1, tf_lo, 1);
            ot = vmlaq_lane_f32(ot, r2, tf_hi, 0);
            neon_norm_store_s8(tmp.tan, ot, v->tan[3], eps2, one2, zero2, c127_2, zero4, phalf, nhalf, c127_4, cm127_4);
        } else {
            tmp.tan[0] = tmp.tan[1] = tmp.tan[2] = tmp.tan[3] = 0;
        }

        store_vert_24(&dst[i], &tmp);
    }
}

/* ---- T-NEON2 kernel: no NEON -> ARM traffic per vertex ------------------------------------------------------------
 * The ARM core only reads the source vertex (bone indices / weight pattern for addressing and branching) and never
 * anything NEON produced, so the in-order A9 integer pipe runs ahead and the NEON queue stays full. Every output byte
 * is assembled in NEON registers (pos from the rounded s16 lanes, nrm / tan from one saturating narrow, uv / col /
 * tan.w byte-selected from the source dwords) and a vertex pair (48 B) goes out as three 16-byte stores: write-only,
 * sequential, nothing read back from the uncached ring. Two vertices per iteration share one rsqrte chain
 * ({|n0|^2, |t0|^2, |n1|^2, |t1|^2}) and give the scheduler two independent dependency chains to interleave.
 * Arithmetic per lane is the v1 kernel's (same ops, same order), so the output is bit-identical to v1
 * (tests/gfx_test_cpuskin.c checks it). */
typedef struct CsV {
    float32x4_t op, on, ot;
    uint8x8_t s1, s2; /* source bytes 8..15 (nrm, uv) and 16..23 (col, tan) */
} CsV;

static inline __attribute__((always_inline)) void cs_blend(const OskVertSkinned *v, const OskCpuSkinBone *bones,
                                                           u32 nb, int tan, const u8 (*lut)[3], CsV *o) {
    const u8 *sv = (const u8 *)v;
    u32 wpack, ipack;
    memcpy(&wpack, sv + 28, 4); /* ARM loads of the cached source only */
    memcpy(&ipack, sv + 24, 4);
    const float32x4_t pf = vcvtq_f32_s32(vmovl_s16(vld1_s16(v->pos)));
    o->s1 = vld1_u8(sv + 8);
    o->s2 = vld1_u8(sv + 16);
    const float32x4_t nf = vcvtq_f32_s32(vmovl_s16(vget_low_s16(vmovl_s8(vreinterpret_s8_u8(o->s1)))));
    float32x4_t p0, p1, p2, p3, r0, r1, r2;
    u32 b0 = ipack & 0xFFu;
    if (b0 >= nb) b0 = 0;
    const OskCpuSkinBone *m0 = &bones[b0];
    if (wpack == 0x000000FFu) { /* 1 bone, unit weight */
        p0 = vld1q_f32(m0->p0); p1 = vld1q_f32(m0->p1); p2 = vld1q_f32(m0->p2); p3 = vld1q_f32(m0->p3);
        r0 = vld1q_f32(m0->r0); r1 = vld1q_f32(m0->r1); r2 = vld1q_f32(m0->r2);
    } else {
        /* weights in NEON (u8 -> f32, * 1/255: the same single rounding as v1's scalar (f32)w * inv255) */
        const float32x4_t wv = vmulq_n_f32(
            vcvtq_f32_u32(vmovl_u16(vget_low_u16(vmovl_u8(vreinterpret_u8_u32(vdup_n_u32(wpack)))))), 1.0f / 255.0f);
        const float32x2_t wl = vget_low_f32(wv), wh = vget_high_f32(wv);
        u32 b1 = (ipack >> 8) & 0xFFu;
        if (b1 >= nb) b1 = 0;
        const OskCpuSkinBone *m1 = &bones[b1];
        p0 = vmlaq_lane_f32(vmulq_lane_f32(vld1q_f32(m0->p0), wl, 0), vld1q_f32(m1->p0), wl, 1);
        p1 = vmlaq_lane_f32(vmulq_lane_f32(vld1q_f32(m0->p1), wl, 0), vld1q_f32(m1->p1), wl, 1);
        p2 = vmlaq_lane_f32(vmulq_lane_f32(vld1q_f32(m0->p2), wl, 0), vld1q_f32(m1->p2), wl, 1);
        p3 = vmlaq_lane_f32(vmulq_lane_f32(vld1q_f32(m0->p3), wl, 0), vld1q_f32(m1->p3), wl, 1);
        r0 = vmlaq_lane_f32(vmulq_lane_f32(vld1q_f32(m0->r0), wl, 0), vld1q_f32(m1->r0), wl, 1);
        r1 = vmlaq_lane_f32(vmulq_lane_f32(vld1q_f32(m0->r1), wl, 0), vld1q_f32(m1->r1), wl, 1);
        r2 = vmlaq_lane_f32(vmulq_lane_f32(vld1q_f32(m0->r2), wl, 0), vld1q_f32(m1->r2), wl, 1);
        if (wpack & 0xFFFF0000u) { /* 3 or 4 bones */
            u32 b2 = (ipack >> 16) & 0xFFu;
            if (b2 >= nb) b2 = 0;
            const OskCpuSkinBone *m2 = &bones[b2];
            p0 = vmlaq_lane_f32(p0, vld1q_f32(m2->p0), wh, 0);
            p1 = vmlaq_lane_f32(p1, vld1q_f32(m2->p1), wh, 0);
            p2 = vmlaq_lane_f32(p2, vld1q_f32(m2->p2), wh, 0);
            p3 = vmlaq_lane_f32(p3, vld1q_f32(m2->p3), wh, 0);
            r0 = vmlaq_lane_f32(r0, vld1q_f32(m2->r0), wh, 0);
            r1 = vmlaq_lane_f32(r1, vld1q_f32(m2->r1), wh, 0);
            r2 = vmlaq_lane_f32(r2, vld1q_f32(m2->r2), wh, 0);
            if (wpack & 0xFF000000u) {
                u32 b3 = ipack >> 24;
                if (b3 >= nb) b3 = 0;
                const OskCpuSkinBone *m3 = &bones[b3];
                p0 = vmlaq_lane_f32(p0, vld1q_f32(m3->p0), wh, 1);
                p1 = vmlaq_lane_f32(p1, vld1q_f32(m3->p1), wh, 1);
                p2 = vmlaq_lane_f32(p2, vld1q_f32(m3->p2), wh, 1);
                p3 = vmlaq_lane_f32(p3, vld1q_f32(m3->p3), wh, 1);
                r0 = vmlaq_lane_f32(r0, vld1q_f32(m3->r0), wh, 1);
                r1 = vmlaq_lane_f32(r1, vld1q_f32(m3->r1), wh, 1);
                r2 = vmlaq_lane_f32(r2, vld1q_f32(m3->r2), wh, 1);
            }
        }
    }
    const float32x2_t pl = vget_low_f32(pf), ph = vget_high_f32(pf);
    float32x4_t op = vmlaq_lane_f32(p3, p0, pl, 0);
    op = vmlaq_lane_f32(op, p1, pl, 1);
    o->op = vmlaq_lane_f32(op, p2, ph, 0);
    const float32x2_t nl = vget_low_f32(nf), nh = vget_high_f32(nf);
    float32x4_t on = vmulq_lane_f32(r0, nl, 0);
    on = vmlaq_lane_f32(on, r1, nl, 1);
    o->on = vmlaq_lane_f32(on, r2, nh, 0);
    if (tan) { /* source tan = bytes 20..23 = lanes 4..7 of the widened 16..23 dword pair */
        const float32x4_t tf = vcvtq_f32_s32(vmovl_s16(vget_high_s16(vmovl_s8(vreinterpret_s8_u8(o->s2)))));
        const float32x2_t tl = vget_low_f32(tf), th = vget_high_f32(tf);
        float32x4_t ot = vmulq_lane_f32(r0, tl, 0);
        ot = vmlaq_lane_f32(ot, r1, tl, 1);
        o->ot = vmlaq_lane_f32(ot, r2, th, 0);
    } else {
        o->ot = vdupq_n_f32(0.0f);
    }
    if (lut) { /* HAIR: col.rgb from the tint LUT on col.g, col.a kept (ARM -> NEON insert: no stall) */
        const u8 *hc = lut[sv[17]];
        const u32 col = (u32)hc[0] | ((u32)hc[1] << 8) | ((u32)hc[2] << 16) | ((u32)sv[19] << 24);
        o->s2 = vreinterpret_u8_u32(vset_lane_u32(col, vreinterpret_u32_u8(o->s2), 0));
    }
}

/* Round half away from zero + saturate to s16. v1 used vbsl(x < 0, -0.5, 0.5), but GCC (VitaSDK 15.2, no
 * -ffast-math) implements vcltq_f32 / vcgtq_f32 / vcgeq_f32 as generic vector compares and, because ARMv7 NEON is not
 * IEEE (denormals flush), scalarises them: vcmpe.f32 + vmrs + vmov per lane, a full NEON drain each (56 vmrs in this
 * function before the fix). copysign(0.5, x) by bit ops instead: the same integer for every x (x = -0 gives -0.5,
 * truncated to 0 like +0.5). */
static inline __attribute__((always_inline)) int16x4_t cs_round_s16(float32x4_t x, uint32x4_t sign, uint32x4_t half_bits) {
    const float32x4_t adj = vreinterpretq_f32_u32(vorrq_u32(vandq_u32(vreinterpretq_u32_f32(x), sign), half_bits));
    return vqmovn_s32(vcvtq_s32_f32(vaddq_f32(x, adj)));
}

/* v1 neon_norm_store_s8 minus the store: clamp to +-127 after scaling, round half away, narrow to s16 lanes. */
static inline __attribute__((always_inline)) int16x4_t cs_dir_s16(float32x4_t v, float32x2_t sc, int lane,
                                                                  float32x4_t c127, float32x4_t cm127, uint32x4_t sign,
                                                                  uint32x4_t half_bits) {
    float32x4_t vn = lane ? vmulq_lane_f32(v, sc, 1) : vmulq_lane_f32(v, sc, 0);
    vn = vmaxq_f32(vminq_f32(vn, c127), cm127);
    return cs_round_s16(vn, sign, half_bits);
}

/* {|a|^2, |b|^2} with v1's summation order ((x^2 + y^2) + (z^2 + w^2), w = 0). */
static inline __attribute__((always_inline)) float32x2_t cs_len2(float32x4_t a, float32x4_t b) {
    const float32x4_t qa = vmulq_f32(a, a), qb = vmulq_f32(b, b);
    return vpadd_f32(vpadd_f32(vget_low_f32(qa), vget_high_f32(qa)), vpadd_f32(vget_low_f32(qb), vget_high_f32(qb)));
}

static inline __attribute__((always_inline)) void cs_kernel(const OskVertSkinned *src, OskVertStaticNm *dst,
                                                            u32 vertex_count, const OskCpuSkinPalette *pal,
                                                            const int tan, const u8 (*lut)[3]) {
    const u32 nb = pal->bone_count;
    const OskCpuSkinBone *bones = pal->bones;
    const float32x4_t zero4 = vdupq_n_f32(0.0f), one = vdupq_n_f32(1.0f);
    const float32x4_t c127 = vdupq_n_f32(127.0f), cm127 = vdupq_n_f32(-127.0f);
    const uint32x4_t sign = vdupq_n_u32(0x80000000u), half_bits = vreinterpretq_u32_f32(vdupq_n_f32(0.5f));
    /* d2 >= +0 always (sum of squares), so "d2 > 1e-12f" is an unsigned compare of the bit patterns (integer
     * compares stay in NEON) */
    const uint32x4_t eps_bits = vreinterpretq_u32_f32(vdupq_n_f32(1e-12f));
    /* byte masks: out1 = {nrm.xyz, 0 | src uv}, out2 = {src col | tan.xyz, src tan.w} (or tan.w = 0 untangented) */
    static const u8 k_lo4[8] = {0xFF, 0xFF, 0xFF, 0xFF, 0, 0, 0, 0};
    static const u8 k_tan3[8] = {0, 0, 0, 0, 0xFF, 0xFF, 0xFF, 0};
    static const u8 k_tan4[8] = {0, 0, 0, 0, 0xFF, 0xFF, 0xFF, 0xFF};
    const uint8x8_t m_lo4 = vld1_u8(k_lo4), m_tan = vld1_u8(tan ? k_tan3 : k_tan4);
    u8 *out = (u8 *)dst;
    for (u32 i = 0; i < vertex_count; i += 2u) {
        const int pair = i + 1u < vertex_count;
        __builtin_prefetch(&src[i + 8u], 0, 1);
        CsV a, b;
        cs_blend(&src[i], bones, nb, tan, lut, &a);
        cs_blend(&src[pair ? i + 1u : i], bones, nb, tan, lut, &b);
        /* {|n0|^2, |t0|^2, |n1|^2, |t1|^2}: one rsqrte + 2 Newton steps for all four (v1: one chain per vector) */
        const float32x4_t d2 = vcombine_f32(cs_len2(a.on, a.ot), cs_len2(b.on, b.ot));
        const uint32x4_t ok = vcgtq_u32(vreinterpretq_u32_f32(d2), eps_bits);
        const float32x4_t safe = vbslq_f32(ok, d2, one);
        float32x4_t rs = vrsqrteq_f32(safe);
        rs = vmulq_f32(rs, vrsqrtsq_f32(vmulq_f32(safe, rs), rs));
        rs = vmulq_f32(rs, vrsqrtsq_f32(vmulq_f32(safe, rs), rs));
        const float32x4_t sc = vbslq_f32(ok, vmulq_f32(rs, c127), zero4);
        const float32x2_t sca = vget_low_f32(sc), scb = vget_high_f32(sc);
        const int8x8_t nta = vqmovn_s16(vcombine_s16(cs_dir_s16(a.on, sca, 0, c127, cm127, sign, half_bits),
                                                     cs_dir_s16(a.ot, sca, 1, c127, cm127, sign, half_bits)));
        const int8x8_t ntb = vqmovn_s16(vcombine_s16(cs_dir_s16(b.on, scb, 0, c127, cm127, sign, half_bits),
                                                     cs_dir_s16(b.ot, scb, 1, c127, cm127, sign, half_bits)));
        /* pos lane 3: p0..p3 lane 3 are 0, so op lane 3 is +0 -> 0 (v1 stored pos[3] = 0) */
        const uint8x8_t a0 = vreinterpret_u8_s16(cs_round_s16(a.op, sign, half_bits));
        const uint8x8_t a1 = vbsl_u8(m_lo4, vreinterpret_u8_s8(nta), a.s1);
        const uint8x8_t a2 = vbsl_u8(m_tan, vreinterpret_u8_s8(nta), a.s2);
        if (pair) {
            const uint8x8_t b0 = vreinterpret_u8_s16(cs_round_s16(b.op, sign, half_bits));
            const uint8x8_t b1 = vbsl_u8(m_lo4, vreinterpret_u8_s8(ntb), b.s1);
            const uint8x8_t b2 = vbsl_u8(m_tan, vreinterpret_u8_s8(ntb), b.s2);
            vst1q_u8(out, vcombine_u8(a0, a1));
            vst1q_u8(out + 16, vcombine_u8(a2, b0));
            vst1q_u8(out + 32, vcombine_u8(b1, b2));
            out += 48;
        } else {
            vst1q_u8(out, vcombine_u8(a0, a1));
            vst1_u8(out + 16, a2);
        }
    }
}

void osk_cpuskin_submesh(const OskVertSkinned *src, OskVertStaticNm *dst, u32 vertex_count,
                         const OskCpuSkinPalette *pal, int skin_tangent, const f32 hair_tint[3]) {
    if (!vertex_count || !src || !dst || !pal || !pal->bone_count) return;
    u8 hair_lut[256][3];
    if (hair_tint) build_hair_lut(hair_lut, hair_tint);
    const u8 (*lut)[3] = hair_tint ? (const u8 (*)[3])hair_lut : NULL;
    /* constant-folded specialisations: the per-vertex body has no tangent branch */
    if (skin_tangent) cs_kernel(src, dst, vertex_count, pal, 1, lut);
    else cs_kernel(src, dst, vertex_count, pal, 0, lut);
}

#else

void osk_cpuskin_submesh(const OskVertSkinned *src, OskVertStaticNm *dst, u32 vertex_count,
                         const OskCpuSkinPalette *pal, int skin_tangent, const f32 hair_tint[3]) {
    osk_cpuskin_submesh_ref(src, dst, vertex_count, pal, skin_tangent, hair_tint);
}

#endif
