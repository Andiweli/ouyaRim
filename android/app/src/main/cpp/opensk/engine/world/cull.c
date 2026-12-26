#include "world/cull.h"

#include <math.h>

#if defined(__ARM_NEON) || defined(__ARM_NEON__)
#include <arm_neon.h>
#define OSK_CULL_NEON 1
#include "core/neon_cmp.h"
#endif

static int s_cull_single_transfer = 0; /* T-NEON2: default OFF (cpu_opt.txt / OSK_CPU_OPT) */
void osk_cull_set_single_transfer(int on) { s_cull_single_transfer = on ? 1 : 0; }
int osk_cull_single_transfer(void) { return s_cull_single_transfer; }

void osk_frustum_from_matrix(OskFrustum *f, const f32 m[16]) {
    const f32 *r0 = m, *r1 = m + 4, *r2 = m + 8, *r3 = m + 12;
    for (int i = 0; i < 4; i++) {
        f->p[0][i] = r3[i] + r0[i]; /* left   */
        f->p[1][i] = r3[i] - r0[i]; /* right  */
        f->p[2][i] = r3[i] + r1[i]; /* bottom */
        f->p[3][i] = r3[i] - r1[i]; /* top    */
        f->p[4][i] = r3[i] + r2[i]; /* near (conservative) */
        f->p[5][i] = r3[i] - r2[i]; /* far    */
    }
    for (int k = 0; k < 6; k++) {
        f32 l = sqrtf(f->p[k][0] * f->p[k][0] + f->p[k][1] * f->p[k][1] + f->p[k][2] * f->p[k][2]);
        if (l > 0) {
            f32 inv = 1.0f / l;
            for (int i = 0; i < 4; i++) f->p[k][i] *= inv;
        }
    }
}

int osk_frustum_aabb(const OskFrustum *f, const f32 mn[3], const f32 mx[3]) {
    int inside = 1;
    for (int k = 0; k < 6; k++) {
        const f32 *p = f->p[k];
        /* positive vertex (furthest along the normal) and negative vertex */
        f32 px = p[0] >= 0 ? mx[0] : mn[0], nx = p[0] >= 0 ? mn[0] : mx[0];
        f32 py = p[1] >= 0 ? mx[1] : mn[1], ny = p[1] >= 0 ? mn[1] : mx[1];
        f32 pz = p[2] >= 0 ? mx[2] : mn[2], nz = p[2] >= 0 ? mn[2] : mx[2];
        if (p[0] * px + p[1] * py + p[2] * pz + p[3] < 0) return OSK_CULL_OUT;
        if (p[0] * nx + p[1] * ny + p[2] * nz + p[3] < 0) inside = 0;
    }
    return inside ? OSK_CULL_IN : OSK_CULL_PARTIAL;
}

int osk_frustum_sphere(const OskFrustum *f, const f32 c[3], f32 r) {
    for (int k = 0; k < 6; k++)
        if (f->p[k][0] * c[0] + f->p[k][1] * c[1] + f->p[k][2] * c[2] + f->p[k][3] < -r) return 0;
    return 1;
}

u32 osk_cull_spheres_ref(const f32 *x, const f32 *y, const f32 *z, const f32 *r, u32 n4, const OskCullParams *cp,
                         u16 *out, u32 *size_culled) {
    u32 n = 0, sc = 0;
    for (u32 i = 0; i < n4; i++) {
        int vis = r[i] > -1e29f;
        for (u32 k = 0; vis && k < cp->test_planes; k++) {
            const f32 *p = cp->frustum->p[k];
            vis = p[0] * x[i] + p[1] * y[i] + p[2] * z[i] + p[3] >= -r[i];
        }
        if (!vis) continue;
        f32 dx = x[i] - cp->cam[0], dy = y[i] - cp->cam[1], dz = z[i] - cp->cam[2];
        if (r[i] * r[i] < cp->size_k * (dx * dx + dy * dy + dz * dz)) {
            sc++;
            continue;
        }
        out[n++] = (u16)i;
    }
    if (size_culled) *size_culled = sc;
    return n;
}

#if OSK_CULL_NEON
u32 osk_cull_spheres(const f32 *x, const f32 *y, const f32 *z, const f32 *r, u32 n4, const OskCullParams *cp,
                     u16 *out, u32 *size_culled) {
    u32 n = 0, sc = 0;
    const u32 np = cp->test_planes;
    float32x4_t pa[6], pb[6], pc[6], pd[6];
    for (u32 k = 0; k < np; k++) {
        pa[k] = vdupq_n_f32(cp->frustum->p[k][0]);
        pb[k] = vdupq_n_f32(cp->frustum->p[k][1]);
        pc[k] = vdupq_n_f32(cp->frustum->p[k][2]);
        pd[k] = vdupq_n_f32(cp->frustum->p[k][3]);
    }
    const float32x4_t cx = vdupq_n_f32(cp->cam[0]), cy = vdupq_n_f32(cp->cam[1]), cz = vdupq_n_f32(cp->cam[2]);
    const float32x4_t sk = vdupq_n_f32(cp->size_k), padr = vdupq_n_f32(-1e29f);
    if (s_cull_single_transfer) {
        /* T-NEON2: evaluate frustum AND size in NEON, pack both 4-lane masks into 8x8 bits and issue
         * exactly ONE NEON->ARM transfer (vmov rLo, rHi, dN) per 4-sphere group. Avoids the second
         * ~20-cycle NEON->core pipeline stall on Cortex-A9 for every group with any frustum-visible ref.
         * The compares go through core/neon_cmp.h: GCC scalarises vcgeq_f32 / vcgtq_f32 on ARMv7 (vcmpe + vmrs per
         * lane: the default path below has 24 vmrs in the Vita build), which made the transfer count moot. */
        for (u32 i = 0; i < n4; i += 4) {
            float32x4_t vx = vld1q_f32(x + i), vy = vld1q_f32(y + i), vz = vld1q_f32(z + i), vr = vld1q_f32(r + i);
            float32x4_t nr = vnegq_f32(vr);
            uint32x4_t m = osk_vcgtq_f32(vr, padr);
            for (u32 k = 0; k < np; k++) {
                float32x4_t d = vmlaq_f32(pd[k], pa[k], vx);
                d = vmlaq_f32(d, pb[k], vy);
                d = vmlaq_f32(d, pc[k], vz);
                m = vandq_u32(m, osk_vcgeq_f32(d, nr));
            }
            float32x4_t dx = vsubq_f32(vx, cx), dy = vsubq_f32(vy, cy), dz = vsubq_f32(vz, cz);
            float32x4_t d2 = vmulq_f32(dx, dx);
            d2 = vmlaq_f32(d2, dy, dy);
            d2 = vmlaq_f32(d2, dz, dz);
            uint32x4_t vis = vandq_u32(m, osk_vcgeq_f32(vmulq_f32(vr, vr), vmulq_f32(sk, d2)));
            uint8x8_t mv8 = vmovn_u16(vcombine_u16(vmovn_u32(m), vmovn_u32(vis)));
            u64 mv = vget_lane_u64(vreinterpret_u64_u8(mv8), 0);
            u32 m32 = (u32)mv;
            if (!m32) continue;
            u32 v32 = (u32)(mv >> 32);
            u32 cb = m32 & ~v32;
            sc += (cb & 1u) + ((cb >> 8) & 1u) + ((cb >> 16) & 1u) + ((cb >> 24) & 1u);
            out[n] = (u16)i;
            n += v32 & 1u;
            out[n] = (u16)(i + 1);
            n += (v32 >> 8) & 1u;
            out[n] = (u16)(i + 2);
            n += (v32 >> 16) & 1u;
            out[n] = (u16)(i + 3);
            n += (v32 >> 24) & 1u;
        }
        if (size_culled) *size_culled = sc;
        return n;
    }
    for (u32 i = 0; i < n4; i += 4) {
        float32x4_t vx = vld1q_f32(x + i), vy = vld1q_f32(y + i), vz = vld1q_f32(z + i), vr = vld1q_f32(r + i);
        float32x4_t nr = vnegq_f32(vr);
        uint32x4_t m = osk_vcgtq_f32(vr, padr);
        for (u32 k = 0; k < np; k++) {
            float32x4_t d = vmlaq_f32(pd[k], pa[k], vx);
            d = vmlaq_f32(d, pb[k], vy);
            d = vmlaq_f32(d, pc[k], vz);
            m = vandq_u32(m, osk_vcgeq_f32(d, nr));
        }
        /* one NEON->core transfer per group (expensive on Cortex-A9): narrow the mask to 4x16 bits */
        u64 mb = vget_lane_u64(vreinterpret_u64_u16(vmovn_u32(m)), 0);
        if (!mb) continue;
        float32x4_t dx = vsubq_f32(vx, cx), dy = vsubq_f32(vy, cy), dz = vsubq_f32(vz, cz);
        float32x4_t d2 = vmulq_f32(dx, dx);
        d2 = vmlaq_f32(d2, dy, dy);
        d2 = vmlaq_f32(d2, dz, dz);
        uint32x4_t vis = vandq_u32(m, osk_vcgeq_f32(vmulq_f32(vr, vr), vmulq_f32(sk, d2)));
        u64 vb = vget_lane_u64(vreinterpret_u64_u16(vmovn_u32(vis)), 0);
        u64 cb = mb & ~vb;
        sc += (u32)((cb & 1) + ((cb >> 16) & 1) + ((cb >> 32) & 1) + ((cb >> 48) & 1));
        out[n] = (u16)i;
        n += (u32)(vb & 1);
        out[n] = (u16)(i + 1);
        n += (u32)((vb >> 16) & 1);
        out[n] = (u16)(i + 2);
        n += (u32)((vb >> 32) & 1);
        out[n] = (u16)(i + 3);
        n += (u32)((vb >> 48) & 1);
    }
    if (size_culled) *size_culled = sc;
    return n;
}
#else
/* Portable 4-wide formulation (auto-vectorisable); same math as the NEON path. */
u32 osk_cull_spheres(const f32 *x, const f32 *y, const f32 *z, const f32 *r, u32 n4, const OskCullParams *cp,
                     u16 *out, u32 *size_culled) {
    u32 n = 0, sc = 0;
    for (u32 i = 0; i < n4; i += 4) {
        u32 m[4], v[4];
        for (u32 l = 0; l < 4; l++) {
            u32 j = i + l, ok = r[j] > -1e29f;
            for (u32 k = 0; k < cp->test_planes; k++) {
                const f32 *p = cp->frustum->p[k];
                ok &= (p[0] * x[j] + p[1] * y[j] + p[2] * z[j] + p[3]) >= -r[j];
            }
            f32 dx = x[j] - cp->cam[0], dy = y[j] - cp->cam[1], dz = z[j] - cp->cam[2];
            m[l] = ok;
            v[l] = ok & (r[j] * r[j] >= cp->size_k * (dx * dx + dy * dy + dz * dz));
        }
        for (u32 l = 0; l < 4; l++) {
            sc += m[l] & ~v[l] & 1;
            out[n] = (u16)(i + l);
            n += v[l];
        }
    }
    if (size_culled) *size_culled = sc;
    return n;
}
#endif
