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
            const f32 bound = (fabsf(f0) + fabsf(f1) + fabsf(f2)) * 32768.0f + fabsf(f3);
            if (bound > max_abs[r]) max_abs[r] = bound;
        }
        o->p0[3] = o->p1[3] = o->p2[3] = o->p3[3] = 0.0f;
    }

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

static inline void build_hair_lut(u8 lut[256][3], const f32 tint[3]) {
    const f32 dr = tint[0] - 1.0f, dg = tint[1] - 1.0f, db = tint[2] - 1.0f;
    for (u32 g = 0; g < 256u; g++) {
        const f32 t = (f32)g * (1.0f / 255.0f);
        f32 c[3] = {1.0f + dr * t, 1.0f + dg * t, 1.0f + db * t};
        for (int k = 0; k < 3; k++) {
            f32 v = c[k] * 255.0f + 0.5f;
            if (v < 0.0f) v = 0.0f;
            else if (v > 255.0f) v = 255.0f;
            lut[g][k] = (u8)(int)v;
        }
    }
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

void osk_cpuskin_submesh(const OskVertSkinned *src, OskVertStaticNm *dst, u32 vertex_count,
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

#else

void osk_cpuskin_submesh(const OskVertSkinned *src, OskVertStaticNm *dst, u32 vertex_count,
                         const OskCpuSkinPalette *pal, int skin_tangent, const f32 hair_tint[3]) {
    osk_cpuskin_submesh_ref(src, dst, vertex_count, pal, skin_tangent, hair_tint);
}

#endif
