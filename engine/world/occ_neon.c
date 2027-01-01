/* NEON software triangle + terrain occlusion buffer (T-NEON2, Plan #8).
 *
 * Fixed 128x72 float32 1/w buffer:
 *  - Raw pass: watertight front-face (CCW in NDC -> negative signed area in Y-down screen space) triangle rasterisation
 *    with 4-pixel-wide NEON inner loop + near-plane clipping for straddling triangles.
 *  - Erosion pass: separable NEON 3x3 morphological min filter (raw -> eroded). Because [px, px+1] x [py, py+1] lies
 *    strictly inside the convex hull of the 3x3 pixel-center neighbourhood [px-0.5, px+1.5] x [py-0.5, py+1.5], the
 *    3x3 min of affine 1/w guarantees both:
 *      (a) every silhouette edge is pulled inward by >= 1 low-res px (>= 7.5 full-res 960x544 px), and
 *      (b) the stored 1/w is <= the minimum 1/w of the triangle across the entire pixel square,
 *    while interior shared edges between adjacent triangles remain 100% crack-free.
 *  - Hi-Z pass: NEON 8x8 tile minimum over the 16x9 tile grid.
 *  - Query: NEON 8-corner OBB/AABB projection, relative depth safety bias (1.005x), tile Hi-Z fast accept, then
 *    4-wide NEON scanline test.
 */
#include "world/occ_neon.h"

#include <math.h>
#include <string.h>

#include "asset/asset_shim.h"

#if defined(__ARM_NEON) || defined(__ARM_NEON__)
#include <arm_neon.h>
#include "core/neon_cmp.h"
#define OCCN_HAVE_NEON 1
#else
#define OCCN_HAVE_NEON 0
#endif

#define W OSK_OCCN_W
#define H OSK_OCCN_H
#define RW (W + 4u) /* 132: holds 129 pixel-corner samples x=0..128, padded to 4 for aligned NEON loads */
#define RH (H + 1u) /* 73: holds 73 pixel-corner samples y=0..72 */
#define TW OSK_OCCN_TW
#define TH OSK_OCCN_TH
#define MAX_VERTS 1024u
/* Require occluder 1/w to exceed query max(1/w) by 0.5% (absorbs quantization + LOD error on walls). */
#define DEPTH_BIAS 1.005f

typedef struct OccN {
    f32 vp[16];
    f32 cam[3];
    f32 near_w;
    f32 sx, sy, ox, oy;
    int force_scalar;
    OskOccNeonStats st;
    /* 16-byte aligned buffers for NEON loads/stores */
    f32 raw[RH * RW] __attribute__((aligned(16)));
    f32 tmp[RH * RW] __attribute__((aligned(16)));
    f32 z[H * W] __attribute__((aligned(16)));
    f32 tile_min[TH * TW] __attribute__((aligned(16)));
    /* Vertex transform scratch (BSS, avoids stack blowup on Vita) */
    f32 cx[MAX_VERTS], cy[MAX_VERTS], cw[MAX_VERTS];
    f32 vx[MAX_VERTS], vy[MAX_VERTS], vi[MAX_VERTS], xy[MAX_VERTS * 2u] __attribute__((aligned(16)));
    u8 oc[MAX_VERTS] __attribute__((aligned(16))); /* NEON stores 4 outcodes at a time (vst1_lane_u32) */
} OccN;
typedef struct OccNPub {
    f32 vp[16];
    f32 near_w;
    f32 sx, sy, ox, oy;
    int valid;
    f32 z[H * W] __attribute__((aligned(16)));
    f32 tile_min[TH * TW] __attribute__((aligned(16)));
} OccNPub;
/* ~150 KB of buffers, heap-allocated by osk_occ_neon_init() (occmesh.osk loaded): nothing resident while occ_neon is off. */
static OccN *s_n;
static OccNPub *s_pub;
#define N (*s_n)

int osk_occ_neon_init(void) {
    if (!s_n) s_n = (OccN *)oskshim_alloc(sizeof *s_n); /* zeroed, 64-byte aligned */
    return s_n != NULL;
}
void osk_occ_neon_shutdown(void) {
    oskshim_free(s_n);
    s_n = NULL;
    oskshim_free(s_pub);
    s_pub = NULL;
}

void osk_occ_neon_set_scalar_force(int scalar) {
    if (osk_occ_neon_init()) N.force_scalar = scalar != 0;
}
int osk_occ_neon_is_neon(void) { return OCCN_HAVE_NEON && !(s_n && s_n->force_scalar); }
const OskOccNeonStats *osk_occ_neon_stats(void) {
    static const OskOccNeonStats zero;
    return s_n ? &s_n->st : &zero;
}

const f32 *osk_occ_neon_buffer(u32 *w, u32 *h) {
    if (w) *w = W;
    if (h) *h = H;
    return s_n ? N.z : NULL;
}

void osk_occ_neon_begin(const f32 view_proj[16], const f32 cam[3], f32 near_w) {
    if (!osk_occ_neon_init()) return;
    memcpy(N.vp, view_proj, sizeof N.vp);
    N.cam[0] = cam[0];
    N.cam[1] = cam[1];
    N.cam[2] = cam[2];
    N.near_w = near_w > 1e-3f ? near_w : 1e-3f;
    N.sx = 0.5f * (f32)W;
    N.ox = 0.5f * (f32)W;
    N.sy = -0.5f * (f32)H;
    N.oy = 0.5f * (f32)H;
    memset(&N.st, 0, sizeof N.st);
    memset(N.raw, 0, sizeof N.raw);
}

/* Compose rows 0, 1, 3 of m = VP * [world; 0 0 0 1] (row 2 is never used by 1/w occlusion). */
static inline void compose_rows_013(f32 m[16], const f32 *world) {
    if (!world) {
        memcpy(m, N.vp, sizeof(f32) * 8);
        memcpy(m + 12, N.vp + 12, sizeof(f32) * 4);
        return;
    }
#if OCCN_HAVE_NEON
    if (!N.force_scalar) {
        const float32x4_t w0 = vld1q_f32(world);
        const float32x4_t w1 = vld1q_f32(world + 4);
        const float32x4_t w2 = vld1q_f32(world + 8);
        const f32 *v0 = N.vp, *v1 = N.vp + 4, *v3 = N.vp + 12;
        float32x4_t r0 = vmlaq_n_f32(vmlaq_n_f32(vmulq_n_f32(w0, v0[0]), w1, v0[1]), w2, v0[2]);
        float32x4_t r1 = vmlaq_n_f32(vmlaq_n_f32(vmulq_n_f32(w0, v1[0]), w1, v1[1]), w2, v1[2]);
        float32x4_t r3 = vmlaq_n_f32(vmlaq_n_f32(vmulq_n_f32(w0, v3[0]), w1, v3[1]), w2, v3[2]);
        vst1q_f32(m, r0);
        vst1q_f32(m + 4, r1);
        vst1q_f32(m + 12, r3);
        m[3] += v0[3];
        m[7] += v1[3];
        m[15] += v3[3];
        return;
    }
#endif
    static const int k_rows[3] = {0, 1, 3};
    for (int ri = 0; ri < 3; ri++) {
        const int r = k_rows[ri];
        const f32 *v = N.vp + r * 4;
        f32 *o = m + r * 4;
        o[0] = v[0] * world[0] + v[1] * world[4] + v[2] * world[8];
        o[1] = v[0] * world[1] + v[1] * world[5] + v[2] * world[9];
        o[2] = v[0] * world[2] + v[1] * world[6] + v[2] * world[10];
        o[3] = v[0] * world[3] + v[1] * world[7] + v[2] * world[11] + v[3];
    }
}

/* Compose m = VP * [world; 0 0 0 1]. Returns 0 if world has negative determinant (mirrored). */
static int compose_check(f32 m[16], const f32 *world) {
    if (world) {
        f32 det = world[0] * (world[5] * world[10] - world[6] * world[9]) -
                  world[1] * (world[4] * world[10] - world[6] * world[8]) +
                  world[2] * (world[4] * world[9] - world[5] * world[8]);
        if (det <= 1e-12f) return 0; /* skip degenerate or mirrored transforms */
    }
    compose_rows_013(m, world);
    return 1;
}

static void compose_any(f32 m[16], const f32 *world) {
    compose_rows_013(m, world);
}

/* Rasterise one screen-space triangle (x0,y0,i0), (x1,y1,i1), (x2,y2,i2).
 * Front-facing in NDC (CCW) has negative 2*area in Y-down screen coords. */
static int raster_tri_screen(f32 x0, f32 y0, f32 i0, f32 x1, f32 y1, f32 i1, f32 x2, f32 y2, f32 i2) {
    f32 sarea = (x1 - x0) * (y2 - y0) - (y1 - y0) * (x2 - x0);
    if (!(sarea < -1e-4f)) return 0; /* back-face or degenerate */
    /* Swap v1 and v2 so area > 0 in Y-down screen space: inside iff e0 >= 0 && e1 >= 0 && e2 >= 0 */
    f32 tx = x1; x1 = x2; x2 = tx;
    f32 ty = y1; y1 = y2; y2 = ty;
    f32 ti = i1; i1 = i2; i2 = ti;
    f32 area = -sarea;

    f32 fminx = x0 < x1 ? (x0 < x2 ? x0 : x2) : (x1 < x2 ? x1 : x2);
    f32 fmaxx = x0 > x1 ? (x0 > x2 ? x0 : x2) : (x1 > x2 ? x1 : x2);
    f32 fminy = y0 < y1 ? (y0 < y2 ? y0 : y2) : (y1 < y2 ? y1 : y2);
    f32 fmaxy = y0 > y1 ? (y0 > y2 ? y0 : y2) : (y1 > y2 ? y1 : y2);

    /* Sample at exact integer pixel corners (px, py) in [0..W] x [0..H].
     * In osk_occ_neon_finish(), each pixel square [px, px+1] x [py, py+1] takes the exact 2x2 min of its
     * 4 corners (px, py), (px+1, py), (px, py+1), (px+1, py+1) -> exact inner-conservative coverage + depth! */
    s32 bx0 = (s32)ceilf(fminx);
    s32 bx1 = (s32)floorf(fmaxx);
    s32 by0 = (s32)ceilf(fminy);
    s32 by1 = (s32)floorf(fmaxy);
    if (bx0 < 0) bx0 = 0;
    if (by0 < 0) by0 = 0;
    if (bx1 > (s32)W) bx1 = (s32)W;
    if (by1 > (s32)H) by1 = (s32)H;
    if (bx0 > bx1 || by0 > by1) return 0;

    /* Edge equations: e_k(x, y) = dx_k * x + dy_k * y + c_k */
    f32 dx0 = -(y1 - y0), dy0 = (x1 - x0);
    f32 dx1 = -(y2 - y1), dy1 = (x2 - x1);
    f32 dx2 = -(y0 - y2), dy2 = (x0 - x2);
    f32 inv_a = 1.0f / area;
    f32 di_dx = (dx1 * i0 + dx2 * i1 + dx0 * i2) * inv_a;
    f32 di_dy = (dy1 * i0 + dy2 * i1 + dy0 * i2) * inv_a;

#if OCCN_HAVE_NEON
    if (!N.force_scalar) {
        /* Quads start 4-aligned at or below bx0 and the last one is the one that contains bx1 (px <= bx1): the old
         * bound px <= round_up4(bx1) ran one extra, fully-outside quad on 3 of every 4 scanline end alignments.
         * The last quad may still touch up to bx1 + 3 <= W + 3 < RW = W + 4, inside the padded row. */
        s32 px0 = bx0 & ~3;
        s32 px1 = bx1;
        f32 cx0 = (f32)px0;
        f32 cy0 = (f32)by0;
        f32 re0 = (x1 - x0) * (cy0 - y0) - (y1 - y0) * (cx0 - x0);
        f32 re1 = (x2 - x1) * (cy0 - y1) - (y2 - y1) * (cx0 - x1);
        f32 re2 = (x0 - x2) * (cy0 - y2) - (y0 - y2) * (cx0 - x2);
        f32 riw = (re1 * i0 + re2 * i1 + re0 * i2) * inv_a;

        static const f32 k_off[4] = {0.0f, 1.0f, 2.0f, 3.0f};
        float32x4_t v_off = vld1q_f32(k_off);
        float32x4_t v_zero = vdupq_n_f32(0.0f);
        float32x4_t v_dx0_1 = vmulq_f32(vdupq_n_f32(dx0), v_off);
        float32x4_t v_dx1_1 = vmulq_f32(vdupq_n_f32(dx1), v_off);
        float32x4_t v_dx2_1 = vmulq_f32(vdupq_n_f32(dx2), v_off);
        float32x4_t v_di_1 = vmulq_f32(vdupq_n_f32(di_dx), v_off);
        float32x4_t v_dx0_4 = vdupq_n_f32(dx0 * 4.0f);
        float32x4_t v_dx1_4 = vdupq_n_f32(dx1 * 4.0f);
        float32x4_t v_dx2_4 = vdupq_n_f32(dx2 * 4.0f);
        float32x4_t v_di_4 = vdupq_n_f32(di_dx * 4.0f);

        for (s32 py = by0; py <= by1; py++) {
            float32x4_t ve0 = vaddq_f32(vdupq_n_f32(re0), v_dx0_1);
            float32x4_t ve1 = vaddq_f32(vdupq_n_f32(re1), v_dx1_1);
            float32x4_t ve2 = vaddq_f32(vdupq_n_f32(re2), v_dx2_1);
            float32x4_t viw = vaddq_f32(vdupq_n_f32(riw), v_di_1);
            f32 *row = N.raw + (u32)py * RW;
            for (s32 px = px0; px <= px1; px += 4) {
                uint32x4_t m0 = osk_vcgeq_f32(ve0, v_zero);
                uint32x4_t m1 = osk_vcgeq_f32(ve1, v_zero);
                uint32x4_t m2 = osk_vcgeq_f32(ve2, v_zero);
                uint32x4_t mask = vandq_u32(m0, vandq_u32(m1, m2));
                float32x4_t cur = vld1q_f32(row + px);
                float32x4_t mx = vmaxq_f32(cur, viw);
                vst1q_f32(row + px, vbslq_f32(mask, mx, cur));
                ve0 = vaddq_f32(ve0, v_dx0_4);
                ve1 = vaddq_f32(ve1, v_dx1_4);
                ve2 = vaddq_f32(ve2, v_dx2_4);
                viw = vaddq_f32(viw, v_di_4);
            }
            re0 += dy0;
            re1 += dy1;
            re2 += dy2;
            riw += di_dy;
        }
        return 1;
    }
#endif
    f32 cx0 = (f32)bx0;
    f32 cy0 = (f32)by0;
    f32 re0 = (x1 - x0) * (cy0 - y0) - (y1 - y0) * (cx0 - x0);
    f32 re1 = (x2 - x1) * (cy0 - y1) - (y2 - y1) * (cx0 - x1);
    f32 re2 = (x0 - x2) * (cy0 - y2) - (y0 - y2) * (cx0 - x2);
    f32 riw = (re1 * i0 + re2 * i1 + re0 * i2) * inv_a;
    for (s32 py = by0; py <= by1; py++) {
        f32 e0 = re0, e1 = re1, e2 = re2, iw = riw;
        f32 *row = N.raw + (u32)py * RW;
        for (s32 px = bx0; px <= bx1; px++) {
            if (e0 >= 0.0f && e1 >= 0.0f && e2 >= 0.0f) {
                if (iw > row[px]) row[px] = iw;
            }
            e0 += dx0;
            e1 += dx1;
            e2 += dx2;
            iw += di_dx;
        }
        re0 += dy0;
        re1 += dy1;
        re2 += dy2;
        riw += di_dy;
    }
    return 1;
}

typedef struct ClipV {
    f32 x, y, w;
} ClipV;

static u32 raster_tri_nearclip(ClipV a, ClipV b, ClipV c) {
    ClipV in[3] = {a, b, c};
    ClipV out[4];
    u32 n = 0;
    const f32 nw = N.near_w;
    for (u32 i = 0; i < 3; i++) {
        ClipV p = in[i], q = in[(i + 1) % 3];
        f32 dp = p.w - nw, dq = q.w - nw;
        if (dp >= 0.0f) out[n++] = p;
        if ((dp >= 0.0f) != (dq >= 0.0f)) {
            f32 t = dp / (dp - dq);
            out[n].x = p.x + (q.x - p.x) * t;
            out[n].y = p.y + (q.y - p.y) * t;
            out[n].w = nw;
            n++;
        }
    }
    if (n < 3) return 0;
    f32 sx[4], sy[4], si[4];
    for (u32 i = 0; i < n; i++) {
        f32 iw = 1.0f / out[i].w;
        sx[i] = out[i].x * iw * N.sx + N.ox;
        sy[i] = out[i].y * iw * N.sy + N.oy;
        si[i] = iw;
    }
    u32 r = (u32)raster_tri_screen(sx[0], sy[0], si[0], sx[1], sy[1], si[1], sx[2], sy[2], si[2]);
    if (n == 4) r += (u32)raster_tri_screen(sx[0], sy[0], si[0], sx[2], sy[2], si[2], sx[3], sy[3], si[3]);
    return r;
}

#if OCCN_HAVE_NEON
static inline float32x4_t neon_rcp_f32(float32x4_t x) {
    float32x4_t r = vrecpeq_f32(x);
    r = vmulq_f32(r, vrecpsq_f32(x, r));
    r = vmulq_f32(r, vrecpsq_f32(x, r));
    return r;
}
#endif

u32 osk_occ_neon_add_mesh(const f32 *world, const f32 *verts, u32 vert_count, const u16 *tris, u32 tri_count) {
    return osk_occ_neon_add_part(world, verts, 0, vert_count, tris, tri_count);
}

void osk_occ_neon_compose(f32 m[16], const f32 *world) { compose_rows_013(m, world); }

u32 osk_occ_neon_add_part(const f32 *world, const f32 *verts, u32 first_vert, u32 vert_count, const u16 *tris, u32 tri_count) {
    if (!s_n || !verts || !tris || !vert_count || !tri_count || vert_count > MAX_VERTS) return 0;
    N.st.meshes_in++;
    N.st.tris_in += tri_count;
    verts += first_vert * 3u;
    f32 m[16];
    if (!compose_check(m, world)) return 0;

    f32 *cx = N.cx, *cy = N.cy, *cw = N.cw;
    f32 *sx = N.vx, *sy = N.vy, *si = N.vi;
    u8 *oc = N.oc;

    const f32 nw = N.near_w;
    u32 i = 0;
#if OCCN_HAVE_NEON
    if (!N.force_scalar) {
        float32x4_t m00 = vdupq_n_f32(m[0]), m01 = vdupq_n_f32(m[1]), m02 = vdupq_n_f32(m[2]), m03 = vdupq_n_f32(m[3]);
        float32x4_t m10 = vdupq_n_f32(m[4]), m11 = vdupq_n_f32(m[5]), m12 = vdupq_n_f32(m[6]), m13 = vdupq_n_f32(m[7]);
        float32x4_t m30 = vdupq_n_f32(m[12]), m31 = vdupq_n_f32(m[13]), m32 = vdupq_n_f32(m[14]), m33 = vdupq_n_f32(m[15]);
        float32x4_t vsx = vdupq_n_f32(N.sx), vox = vdupq_n_f32(N.ox);
        float32x4_t vsy = vdupq_n_f32(N.sy), voy = vdupq_n_f32(N.oy);
        float32x4_t vnw = vdupq_n_f32(nw);
        const uint32x4_t b1 = vdupq_n_u32(1u), b2 = vdupq_n_u32(2u), b4 = vdupq_n_u32(4u), b8 = vdupq_n_u32(8u),
                         b16 = vdupq_n_u32(16u);
        for (; i + 4u <= vert_count; i += 4u) {
            float32x4x3_t vp = vld3q_f32(verts + i * 3u);
            float32x4_t x = vmlaq_f32(vmlaq_f32(vmlaq_f32(m03, m00, vp.val[0]), m01, vp.val[1]), m02, vp.val[2]);
            float32x4_t y = vmlaq_f32(vmlaq_f32(vmlaq_f32(m13, m10, vp.val[0]), m11, vp.val[1]), m12, vp.val[2]);
            float32x4_t w = vmlaq_f32(vmlaq_f32(vmlaq_f32(m33, m30, vp.val[0]), m31, vp.val[1]), m32, vp.val[2]);
            vst1q_f32(cx + i, x);
            vst1q_f32(cy + i, y);
            vst1q_f32(cw + i, w);
            float32x4_t safe_w = vmaxq_f32(w, vnw);
            float32x4_t iw = neon_rcp_f32(safe_w);
            float32x4x2_t at;
            at.val[0] = vmlaq_f32(vox, vmulq_f32(x, iw), vsx), at.val[1] = vmlaq_f32(voy, vmulq_f32(y, iw), vsy);
            vst1q_f32(sx + i, at.val[0]);
            vst1q_f32(sy + i, at.val[1]);
            vst2q_f32(N.xy + i * 2u, at);
            vst1q_f32(si + i, iw);
            /* outcodes in NEON (as the scalar loop: 1 = behind near, else 2/4/8/16 = outside x-/x+/y-/y+): reading the
             * just-stored cx/cy/cw back into VFP registers stalled on store forwarding every 4 vertices */
            const float32x4_t nwv = vnegq_f32(w);
            uint32x4_t c = vandq_u32(osk_vcltq_f32(x, nwv), b2);
            c = vorrq_u32(c, vandq_u32(osk_vcgtq_f32(x, w), b4));
            c = vorrq_u32(c, vandq_u32(osk_vcltq_f32(y, nwv), b8));
            c = vorrq_u32(c, vandq_u32(osk_vcgtq_f32(y, w), b16));
            c = vbslq_u32(osk_vcltq_f32(w, vnw), b1, c);
            const uint16x4_t c16 = vmovn_u32(c);
            vst1_lane_u32((uint32_t *)(void *)(oc + i), vreinterpret_u32_u8(vmovn_u16(vcombine_u16(c16, c16))), 0);
        }
    }
#endif
    for (; i < vert_count; i++) {
        f32 px = verts[i * 3u], py = verts[i * 3u + 1u], pz = verts[i * 3u + 2u];
        f32 x = m[0] * px + m[1] * py + m[2] * pz + m[3];
        f32 y = m[4] * px + m[5] * py + m[6] * pz + m[7];
        f32 w = m[12] * px + m[13] * py + m[14] * pz + m[15];
        cx[i] = x; cy[i] = y; cw[i] = w;
        u8 c = 0;
        if (w < nw) {
            c |= 1u;
            sx[i] = sy[i] = si[i] = 0.0f;
        } else {
            f32 iw = 1.0f / w;
            sx[i] = x * iw * N.sx + N.ox;
            sy[i] = y * iw * N.sy + N.oy;
            si[i] = iw;
            if (x < -w) c |= 2u;
            if (x > w) c |= 4u;
            if (y < -w) c |= 8u;
            if (y > w) c |= 16u;
        }
        oc[i] = c;
        N.xy[i * 2u] = sx[i], N.xy[i * 2u + 1u] = sy[i];
    }

    u32 drawn = 0, t = 0;
#if OCCN_HAVE_NEON
    if (!N.force_scalar) { /* four at a time: most look away, lie outside or fall between the samples */
        const float32x4_t zero = vdupq_n_f32(0.0f), right = vdupq_n_f32((f32)W), low = vdupq_n_f32((f32)H), turned = vdupq_n_f32(-1e-4f);
        for (; t + 4u <= tri_count; t += 4u) {
            const u16 *q = tris + t * 3u;
            u32 i[12], bad = 0, behind = 0;
            for (u32 k = 0; k < 12u; k++) i[k] = q[k] - first_vert, bad |= i[k] >= vert_count;
            if (bad) break; /* (the loop below sorts those out) */
            for (u32 k = 0; k < 12u; k++) behind |= oc[i[k]];
            u32 take = 15u;
            if (!(behind & 1u)) {
#define OCCN_CORNER(o) vcombine_f32(vld1_f32(&N.xy[i[(o)] * 2u]), vld1_f32(&N.xy[i[(o) + 3u] * 2u])), \
                       vcombine_f32(vld1_f32(&N.xy[i[(o) + 6u] * 2u]), vld1_f32(&N.xy[i[(o) + 9u] * 2u]))
                const float32x4x2_t a = vuzpq_f32(OCCN_CORNER(0u)), b = vuzpq_f32(OCCN_CORNER(1u)), c = vuzpq_f32(OCCN_CORNER(2u));
#undef OCCN_CORNER
                const float32x4_t area = vmlsq_f32(vmulq_f32(vsubq_f32(b.val[0], a.val[0]), vsubq_f32(c.val[1], a.val[1])),
                                                   vsubq_f32(b.val[1], a.val[1]), vsubq_f32(c.val[0], a.val[0]));
                const float32x4_t x0 = vmaxq_f32(vminq_f32(a.val[0], vminq_f32(b.val[0], c.val[0])), zero);
                const float32x4_t x1 = vminq_f32(vmaxq_f32(a.val[0], vmaxq_f32(b.val[0], c.val[0])), right);
                const float32x4_t y0 = vmaxq_f32(vminq_f32(a.val[1], vminq_f32(b.val[1], c.val[1])), zero);
                const float32x4_t y1 = vminq_f32(vmaxq_f32(a.val[1], vmaxq_f32(b.val[1], c.val[1])), low);
                /* a sample lies between them: the whole number at or below the right end is not left of the left end */
                uint32x4_t m = osk_vcltq_f32(area, turned);
                m = vandq_u32(m, osk_vcgeq_f32(vcvtq_f32_s32(vcvtq_s32_f32(x1)), x0));
                m = vandq_u32(m, osk_vcgeq_f32(vcvtq_f32_s32(vcvtq_s32_f32(y1)), y0));
                static const u32 k_bit[4] = {1u, 2u, 4u, 8u};
                m = vandq_u32(m, vld1q_u32(k_bit));
                uint32x2_t p = vorr_u32(vget_low_u32(m), vget_high_u32(m));
                p = vpadd_u32(p, p);
                take = vget_lane_u32(p, 0);
            }
            for (; take; take &= take - 1u) {
                const u32 *v = &i[3u * (u32)__builtin_ctz(take)];
                const u32 i0 = v[0], i1 = v[1], i2 = v[2];
                if (oc[i0] & oc[i1] & oc[i2]) continue;
                if ((oc[i0] | oc[i1] | oc[i2]) & 1u)
                    drawn += raster_tri_nearclip((ClipV){cx[i0], cy[i0], cw[i0]}, (ClipV){cx[i1], cy[i1], cw[i1]}, (ClipV){cx[i2], cy[i2], cw[i2]});
                else drawn += (u32)raster_tri_screen(sx[i0], sy[i0], si[i0], sx[i1], sy[i1], si[i1], sx[i2], sy[i2], si[i2]);
            }
        }
    }
#endif
    for (; t < tri_count; t++) {
        const u32 i0 = tris[t * 3u] - first_vert, i1 = tris[t * 3u + 1u] - first_vert, i2 = tris[t * 3u + 2u] - first_vert;
        if (i0 >= vert_count || i1 >= vert_count || i2 >= vert_count) continue;
        u8 c0 = oc[i0], c1 = oc[i1], c2 = oc[i2];
        if (c0 & c1 & c2) continue; /* all behind near or outside same frustum plane */
        if ((c0 | c1 | c2) & 1u) {
            ClipV a = {cx[i0], cy[i0], cw[i0]};
            ClipV b = {cx[i1], cy[i1], cw[i1]};
            ClipV c = {cx[i2], cy[i2], cw[i2]};
            drawn += raster_tri_nearclip(a, b, c);
        } else {
            drawn += (u32)raster_tri_screen(sx[i0], sy[i0], si[i0], sx[i1], sy[i1], si[i1], sx[i2], sy[i2], si[i2]);
        }
    }
    N.st.tris_raster += drawn;
    return drawn;
}

/* 5x5 coarse terrain grid -> 32 CCW triangles (outward normal +Z) */
static const u16 k_terr_tris[32 * 3] = {
    0, 1, 6, 0, 6, 5,       1, 2, 7, 1, 7, 6,       2, 3, 8, 2, 8, 7,       3, 4, 9, 3, 9, 8,
    5, 6, 11, 5, 11, 10,    6, 7, 12, 6, 12, 11,    7, 8, 13, 7, 13, 12,    8, 9, 14, 8, 14, 13,
    10, 11, 16, 10, 16, 15, 11, 12, 17, 11, 17, 16, 12, 13, 18, 12, 18, 17, 13, 14, 19, 13, 19, 18,
    15, 16, 21, 15, 21, 20, 16, 17, 22, 16, 22, 21, 17, 18, 23, 17, 23, 22, 18, 19, 24, 18, 24, 23,
};

u32 osk_occ_neon_add_terrain(f32 x0, f32 y0, const f32 h5x5[25]) {
    if (!s_n || !h5x5) return 0;
    N.st.terrain_cells++;
    f32 verts[25 * 3];
    for (u32 iy = 0; iy < 5u; iy++) {
        f32 y = y0 + (f32)iy * 1024.0f;
        for (u32 ix = 0; ix < 5u; ix++) {
            u32 idx = iy * 5u + ix;
            verts[idx * 3u + 0u] = x0 + (f32)ix * 1024.0f;
            verts[idx * 3u + 1u] = y;
            verts[idx * 3u + 2u] = h5x5[idx];
        }
    }
    return osk_occ_neon_add_mesh(NULL, verts, 25u, k_terr_tris, 32u);
}

void osk_occ_neon_finish(void) {
    if (!s_n) return;
    /* Exact 2x2 inner-conservative corner min: pixel square [x, x+1] x [y, y+1] takes min of its 4 exact corners
     * raw[y][x], raw[y][x+1], raw[y+1][x], raw[y+1][x+1] (separable: horizontal 2-tap -> vertical 2-tap). */
    for (u32 y = 0; y <= H; y++) {
        const f32 *src = N.raw + y * RW;
        f32 *dst = N.tmp + y * RW;
        u32 x = 0;
#if OCCN_HAVE_NEON
        if (!N.force_scalar) {
            for (; x < W; x += 4u) {
                float32x4_t v0 = vld1q_f32(src + x);
                float32x4_t v1 = vld1q_f32(src + x + 1u);
                vst1q_f32(dst + x, vminq_f32(v0, v1));
            }
        }
#endif
        for (; x < W; x++) {
            f32 a = src[x], b = src[x + 1u];
            dst[x] = a < b ? a : b;
        }
    }
    for (u32 y = 0; y < H; y++) {
        const f32 *r0 = N.tmp + y * RW;
        const f32 *r1 = N.tmp + (y + 1u) * RW;
        f32 *dst = N.z + y * W;
        u32 x = 0;
#if OCCN_HAVE_NEON
        if (!N.force_scalar) {
            for (; x < W; x += 4u) {
                vst1q_f32(dst + x, vminq_f32(vld1q_f32(r0 + x), vld1q_f32(r1 + x)));
            }
        }
#endif
        for (; x < W; x++) {
            f32 a = r0[x], b = r1[x];
            dst[x] = a < b ? a : b;
        }
    }

    /* Pass 3: 8x8 tile-min Hi-Z */
    u32 covered = 0;
    for (u32 ty = 0; ty < TH; ty++) {
        for (u32 tx = 0; tx < TW; tx++) {
            u32 x0 = tx * OSK_OCCN_TILE, y0 = ty * OSK_OCCN_TILE;
#if OCCN_HAVE_NEON
            if (!N.force_scalar) {
                float32x4_t vmn = vdupq_n_f32(3.4e38f);
                for (u32 y = y0; y < y0 + OSK_OCCN_TILE; y++) {
                    const f32 *row = N.z + y * W + x0;
                    vmn = vminq_f32(vmn, vminq_f32(vld1q_f32(row), vld1q_f32(row + 4)));
                }
                float32x2_t p = vpmin_f32(vget_low_f32(vmn), vget_high_f32(vmn));
                p = vpmin_f32(p, p);
                f32 mn = vget_lane_f32(p, 0);
                N.tile_min[ty * TW + tx] = mn;
                if (mn > 0.0f) covered += 64u;
                continue;
            }
#endif
            f32 mn = 3.4e38f;
            for (u32 y = y0; y < y0 + OSK_OCCN_TILE; y++) {
                const f32 *row = N.z + y * W + x0;
                for (u32 x = 0; x < OSK_OCCN_TILE; x++) {
                    if (row[x] < mn) mn = row[x];
                }
            }
            N.tile_min[ty * TW + tx] = mn;
            if (mn > 0.0f) covered += 64u;
        }
    }
    N.st.pixels_covered = covered;
}

int osk_occ_neon_test_obb(const f32 *world, const f32 mn[3], const f32 mx[3]) {
    return osk_occ_neon_test_obb_pad(world, mn, mx, 0.0f) != 0;
}

int osk_occ_neon_test_obb_pad(const f32 *world, const f32 mn[3], const f32 mx[3], f32 pad) {
    if (!s_n) return 0;
    N.st.tests++;
    f32 m[16];
    compose_any(m, world);

    f32 bx0 = m[0] * mn[0] + m[1] * mn[1] + m[2] * mn[2] + m[3];
    f32 by0 = m[4] * mn[0] + m[5] * mn[1] + m[6] * mn[2] + m[7];
    f32 bw0 = m[12] * mn[0] + m[13] * mn[1] + m[14] * mn[2] + m[15];
    f32 ex = mx[0] - mn[0], ey = mx[1] - mn[1], ez = mx[2] - mn[2];
    f32 ax0 = m[0] * ex, ay0 = m[4] * ex, aw0 = m[12] * ex;
    f32 ax1 = m[1] * ey, ay1 = m[5] * ey, aw1 = m[13] * ey;
    f32 ax2 = m[2] * ez, ay2 = m[6] * ez, aw2 = m[14] * ez;

    f32 minx = 3.4e38f, maxx = -3.4e38f, miny = 3.4e38f, maxy = -3.4e38f, maxi = 0.0f;

#if OCCN_HAVE_NEON
    if (!N.force_scalar) {
        static const f32 k_b0[4] = {0.0f, 1.0f, 0.0f, 1.0f};
        static const f32 k_b1[4] = {0.0f, 0.0f, 1.0f, 1.0f};
        float32x4_t vb0 = vld1q_f32(k_b0);
        float32x4_t vb1 = vld1q_f32(k_b1);
        float32x4_t vnw = vdupq_n_f32(N.near_w);

        float32x4_t cx0 = vmlaq_f32(vmlaq_f32(vdupq_n_f32(bx0), vdupq_n_f32(ax0), vb0), vdupq_n_f32(ax1), vb1);
        float32x4_t cy0 = vmlaq_f32(vmlaq_f32(vdupq_n_f32(by0), vdupq_n_f32(ay0), vb0), vdupq_n_f32(ay1), vb1);
        float32x4_t cw0 = vmlaq_f32(vmlaq_f32(vdupq_n_f32(bw0), vdupq_n_f32(aw0), vb0), vdupq_n_f32(aw1), vb1);

        float32x4_t cx1 = vaddq_f32(cx0, vdupq_n_f32(ax2));
        float32x4_t cy1 = vaddq_f32(cy0, vdupq_n_f32(ay2));
        float32x4_t cw1 = vaddq_f32(cw0, vdupq_n_f32(aw2));

        float32x4_t wmin = vminq_f32(cw0, cw1);
        uint32x4_t near_m = osk_vcltq_f32(wmin, vnw);
        uint32x2_t near_or = vorr_u32(vget_low_u32(near_m), vget_high_u32(near_m));
        if (vget_lane_u64(vreinterpret_u64_u32(near_or), 0) != 0ull) {
            N.st.near_visible++;
            return 0;
        }
        float32x4_t iw0 = neon_rcp_f32(cw0);
        float32x4_t iw1 = neon_rcp_f32(cw1);
        float32x4_t vsx = vdupq_n_f32(N.sx), vox = vdupq_n_f32(N.ox);
        float32x4_t vsy = vdupq_n_f32(N.sy), voy = vdupq_n_f32(N.oy);

        float32x4_t sx0 = vmlaq_f32(vox, vmulq_f32(cx0, iw0), vsx);
        float32x4_t sx1 = vmlaq_f32(vox, vmulq_f32(cx1, iw1), vsx);
        float32x4_t sy0 = vmlaq_f32(voy, vmulq_f32(cy0, iw0), vsy);
        float32x4_t sy1 = vmlaq_f32(voy, vmulq_f32(cy1, iw1), vsy);

        float32x4_t vx_lo = vminq_f32(sx0, sx1), vx_hi = vmaxq_f32(sx0, sx1);
        float32x4_t vy_lo = vminq_f32(sy0, sy1), vy_hi = vmaxq_f32(sy0, sy1);
        float32x4_t vi_hi = vmaxq_f32(iw0, iw1);

        float32x2_t p;
        p = vpmin_f32(vget_low_f32(vx_lo), vget_high_f32(vx_lo)); minx = vget_lane_f32(vpmin_f32(p, p), 0);
        p = vpmax_f32(vget_low_f32(vx_hi), vget_high_f32(vx_hi)); maxx = vget_lane_f32(vpmax_f32(p, p), 0);
        p = vpmin_f32(vget_low_f32(vy_lo), vget_high_f32(vy_lo)); miny = vget_lane_f32(vpmin_f32(p, p), 0);
        p = vpmax_f32(vget_low_f32(vy_hi), vget_high_f32(vy_hi)); maxy = vget_lane_f32(vpmax_f32(p, p), 0);
        p = vpmax_f32(vget_low_f32(vi_hi), vget_high_f32(vi_hi)); maxi = vget_lane_f32(vpmax_f32(p, p), 0);
    } else
#endif
    {
        for (int k = 0; k < 8; k++) {
            f32 x = bx0 + ((k & 1) ? ax0 : 0.0f) + ((k & 2) ? ax1 : 0.0f) + ((k & 4) ? ax2 : 0.0f);
            f32 y = by0 + ((k & 1) ? ay0 : 0.0f) + ((k & 2) ? ay1 : 0.0f) + ((k & 4) ? ay2 : 0.0f);
            f32 w = bw0 + ((k & 1) ? aw0 : 0.0f) + ((k & 2) ? aw1 : 0.0f) + ((k & 4) ? aw2 : 0.0f);
            if (w < N.near_w) {
                N.st.near_visible++;
                return 0;
            }
            f32 iw = 1.0f / w;
            f32 sx = x * iw * N.sx + N.ox;
            f32 sy = y * iw * N.sy + N.oy;
            if (sx < minx) minx = sx;
            if (sx > maxx) maxx = sx;
            if (sy < miny) miny = sy;
            if (sy > maxy) maxy = sy;
            if (iw > maxi) maxi = iw;
        }
    }

    f32 fx0 = floorf(minx - pad), fx1 = floorf(maxx + pad), fy0 = floorf(miny - pad), fy1 = floorf(maxy + pad);
    if (fx1 < 0.0f || fy1 < 0.0f || fx0 > (f32)(W - 1u) || fy0 > (f32)(H - 1u)) return 0;
    s32 x0 = fx0 < 0.0f ? 0 : (s32)fx0;
    s32 y0 = fy0 < 0.0f ? 0 : (s32)fy0;
    s32 x1 = fx1 > (f32)(W - 1u) ? (s32)W - 1 : (s32)fx1;
    s32 y1 = fy1 > (f32)(H - 1u) ? (s32)H - 1 : (s32)fy1;

    const int hidden = fx0 < 0.0f || fy0 < 0.0f || fx1 > (f32)(W - 1u) || fy1 > (f32)(H - 1u) ? 2 : 1;

    f32 test_iw = maxi * DEPTH_BIAS;

    /* 8x8 tile Hi-Z fast accept */
    u32 tx0 = (u32)x0 / OSK_OCCN_TILE, tx1 = (u32)x1 / OSK_OCCN_TILE;
    u32 ty0 = (u32)y0 / OSK_OCCN_TILE, ty1 = (u32)y1 / OSK_OCCN_TILE;
    int all = 1;
    for (u32 ty = ty0; ty <= ty1 && all; ty++)
        for (u32 tx = tx0; tx <= tx1; tx++)
            if (!(N.tile_min[ty * TW + tx] > test_iw)) {
                all = 0;
                break;
            }
    if (all) {
        N.st.hiz_accepts++;
        N.st.hidden++;
        return hidden;
    }

    /* Per-pixel scan */
#if OCCN_HAVE_NEON
    if (!N.force_scalar && x1 - x0 >= 3) {
        float32x4_t vt = vdupq_n_f32(test_iw);
        for (s32 y = y0; y <= y1; y++) {
            const f32 *row = N.z + (u32)y * W;
            s32 x = x0;
            for (; x + 4 <= x1 + 1; x += 4) {
                uint32x4_t gt = osk_vcgtq_f32(vld1q_f32(row + x), vt);
                uint32x2_t a = vand_u32(vget_low_u32(gt), vget_high_u32(gt));
                if (vget_lane_u64(vreinterpret_u64_u32(a), 0) != ~0ull) return 0;
            }
            for (; x <= x1; x++)
                if (!(row[x] > test_iw)) return 0;
        }
        N.st.hidden++;
        return hidden;
    }
#endif
    for (s32 y = y0; y <= y1; y++) {
        const f32 *row = N.z + (u32)y * W;
        for (s32 x = x0; x <= x1; x++)
            if (!(row[x] > test_iw)) return 0;
    }
    N.st.hidden++;
    return hidden;
}

int osk_occ_neon_test_aabb(const f32 mn[3], const f32 mx[3]) {
    return osk_occ_neon_test_obb(NULL, mn, mx);
}

void osk_occ_neon_publish(void) {
    if (!s_n) return;
    if (!s_pub) s_pub = (OccNPub *)oskshim_alloc(sizeof *s_pub);
    if (!s_pub) return;
    memcpy(s_pub->vp, N.vp, sizeof s_pub->vp);
    s_pub->near_w = N.near_w;
    s_pub->sx = N.sx;
    s_pub->sy = N.sy;
    s_pub->ox = N.ox;
    s_pub->oy = N.oy;
    memcpy(s_pub->tile_min, N.tile_min, sizeof s_pub->tile_min);
    memcpy(s_pub->z, N.z, sizeof s_pub->z);
    s_pub->valid = 1;
}

int osk_occ_neon_test_pub_aabb(const f32 mn[3], const f32 mx[3], f32 pad) {
    if (!s_pub || !s_pub->valid) return 0;
    const OccNPub *P = s_pub;
    const f32 *m = P->vp;
    const f32 bx0 = m[0] * mn[0] + m[1] * mn[1] + m[2] * mn[2] + m[3];
    const f32 by0 = m[4] * mn[0] + m[5] * mn[1] + m[6] * mn[2] + m[7];
    const f32 bw0 = m[12] * mn[0] + m[13] * mn[1] + m[14] * mn[2] + m[15];
    const f32 ex = mx[0] - mn[0], ey = mx[1] - mn[1], ez = mx[2] - mn[2];
    const f32 ax0 = m[0] * ex, ay0 = m[4] * ex, aw0 = m[12] * ex;
    const f32 ax1 = m[1] * ey, ay1 = m[5] * ey, aw1 = m[13] * ey;
    const f32 ax2 = m[2] * ez, ay2 = m[6] * ez, aw2 = m[14] * ez;
    f32 minx = 3.4e38f, maxx = -3.4e38f, miny = 3.4e38f, maxy = -3.4e38f, maxi = 0.0f;
#if OCCN_HAVE_NEON
    if (!(s_n && s_n->force_scalar)) {
        static const f32 k_b0[4] = {0.0f, 1.0f, 0.0f, 1.0f};
        static const f32 k_b1[4] = {0.0f, 0.0f, 1.0f, 1.0f};
        float32x4_t vb0 = vld1q_f32(k_b0), vb1 = vld1q_f32(k_b1);
        float32x4_t vnw = vdupq_n_f32(P->near_w);
        float32x4_t cx0 = vmlaq_f32(vmlaq_f32(vdupq_n_f32(bx0), vdupq_n_f32(ax0), vb0), vdupq_n_f32(ax1), vb1);
        float32x4_t cy0 = vmlaq_f32(vmlaq_f32(vdupq_n_f32(by0), vdupq_n_f32(ay0), vb0), vdupq_n_f32(ay1), vb1);
        float32x4_t cw0 = vmlaq_f32(vmlaq_f32(vdupq_n_f32(bw0), vdupq_n_f32(aw0), vb0), vdupq_n_f32(aw1), vb1);
        float32x4_t cx1 = vaddq_f32(cx0, vdupq_n_f32(ax2));
        float32x4_t cy1 = vaddq_f32(cy0, vdupq_n_f32(ay2));
        float32x4_t cw1 = vaddq_f32(cw0, vdupq_n_f32(aw2));
        uint32x4_t near_m = osk_vcltq_f32(vminq_f32(cw0, cw1), vnw);
        uint32x2_t near_or = vorr_u32(vget_low_u32(near_m), vget_high_u32(near_m));
        if (vget_lane_u64(vreinterpret_u64_u32(near_or), 0) != 0ull) return 0;
        float32x4_t iw0 = neon_rcp_f32(cw0), iw1 = neon_rcp_f32(cw1);
        float32x4_t vsx = vdupq_n_f32(P->sx), vox = vdupq_n_f32(P->ox);
        float32x4_t vsy = vdupq_n_f32(P->sy), voy = vdupq_n_f32(P->oy);
        float32x4_t sx0 = vmlaq_f32(vox, vmulq_f32(cx0, iw0), vsx), sx1 = vmlaq_f32(vox, vmulq_f32(cx1, iw1), vsx);
        float32x4_t sy0 = vmlaq_f32(voy, vmulq_f32(cy0, iw0), vsy), sy1 = vmlaq_f32(voy, vmulq_f32(cy1, iw1), vsy);
        float32x4_t vx_lo = vminq_f32(sx0, sx1), vx_hi = vmaxq_f32(sx0, sx1);
        float32x4_t vy_lo = vminq_f32(sy0, sy1), vy_hi = vmaxq_f32(sy0, sy1);
        float32x4_t vi_hi = vmaxq_f32(iw0, iw1);
        float32x2_t p;
        p = vpmin_f32(vget_low_f32(vx_lo), vget_high_f32(vx_lo)); minx = vget_lane_f32(vpmin_f32(p, p), 0);
        p = vpmax_f32(vget_low_f32(vx_hi), vget_high_f32(vx_hi)); maxx = vget_lane_f32(vpmax_f32(p, p), 0);
        p = vpmin_f32(vget_low_f32(vy_lo), vget_high_f32(vy_lo)); miny = vget_lane_f32(vpmin_f32(p, p), 0);
        p = vpmax_f32(vget_low_f32(vy_hi), vget_high_f32(vy_hi)); maxy = vget_lane_f32(vpmax_f32(p, p), 0);
        p = vpmax_f32(vget_low_f32(vi_hi), vget_high_f32(vi_hi)); maxi = vget_lane_f32(vpmax_f32(p, p), 0);
    } else
#endif
    {
        for (int k = 0; k < 8; k++) {
            f32 x = bx0 + ((k & 1) ? ax0 : 0.0f) + ((k & 2) ? ax1 : 0.0f) + ((k & 4) ? ax2 : 0.0f);
            f32 y = by0 + ((k & 1) ? ay0 : 0.0f) + ((k & 2) ? ay1 : 0.0f) + ((k & 4) ? ay2 : 0.0f);
            f32 w = bw0 + ((k & 1) ? aw0 : 0.0f) + ((k & 2) ? aw1 : 0.0f) + ((k & 4) ? aw2 : 0.0f);
            if (w < P->near_w) return 0;
            f32 iw = 1.0f / w;
            f32 sx = x * iw * P->sx + P->ox;
            f32 sy = y * iw * P->sy + P->oy;
            if (sx < minx) minx = sx;
            if (sx > maxx) maxx = sx;
            if (sy < miny) miny = sy;
            if (sy > maxy) maxy = sy;
            if (iw > maxi) maxi = iw;
        }
    }
    f32 fx0 = floorf(minx - pad), fx1 = floorf(maxx + pad), fy0 = floorf(miny - pad), fy1 = floorf(maxy + pad);
    if (fx1 < 0.0f || fy1 < 0.0f || fx0 > (f32)(W - 1u) || fy0 > (f32)(H - 1u)) return 0;
    s32 x0 = fx0 < 0.0f ? 0 : (s32)fx0;
    s32 y0 = fy0 < 0.0f ? 0 : (s32)fy0;
    s32 x1 = fx1 > (f32)(W - 1u) ? (s32)W - 1 : (s32)fx1;
    s32 y1 = fy1 > (f32)(H - 1u) ? (s32)H - 1 : (s32)fy1;
    const int hidden = fx0 < 0.0f || fy0 < 0.0f || fx1 > (f32)(W - 1u) || fy1 > (f32)(H - 1u) ? 2 : 1;
    const f32 test_iw = maxi * DEPTH_BIAS;
    u32 tx0 = (u32)x0 / OSK_OCCN_TILE, tx1 = (u32)x1 / OSK_OCCN_TILE;
    u32 ty0 = (u32)y0 / OSK_OCCN_TILE, ty1 = (u32)y1 / OSK_OCCN_TILE;
    int all = 1;
    for (u32 ty = ty0; ty <= ty1 && all; ty++)
        for (u32 tx = tx0; tx <= tx1; tx++)
            if (!(P->tile_min[ty * TW + tx] > test_iw)) { all = 0; break; }
    if (all) return hidden;
#if OCCN_HAVE_NEON
    if (!(s_n && s_n->force_scalar) && x1 - x0 >= 3) {
        float32x4_t vt = vdupq_n_f32(test_iw);
        for (s32 y = y0; y <= y1; y++) {
            const f32 *row = P->z + (u32)y * W;
            s32 x = x0;
            for (; x + 4 <= x1 + 1; x += 4) {
                uint32x4_t gt = osk_vcgtq_f32(vld1q_f32(row + x), vt);
                uint32x2_t a = vand_u32(vget_low_u32(gt), vget_high_u32(gt));
                if (vget_lane_u64(vreinterpret_u64_u32(a), 0) != ~0ull) return 0;
            }
            for (; x <= x1; x++)
                if (!(row[x] > test_iw)) return 0;
        }
        return hidden;
    }
#endif
    for (s32 y = y0; y <= y1; y++) {
        const f32 *row = P->z + (u32)y * W;
        for (s32 x = x0; x <= x1; x++)
            if (!(row[x] > test_iw)) return 0;
    }
    return hidden;
}
