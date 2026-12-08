/* Host test: T-V3 per-draw vertex block (engine/gfx/gfx_drawblock.h). The object-space quantities the new static
 * vertex programs compute must equal the world-space uModel path (inc_lit_vert.cg / inc_litnm_vert.cg) up to float
 * rounding: clip position, N.L, directional ambient, tangent-space sun and half vector. Also NEON == scalar reference,
 * and the per-draw CPU cost (HOST ns; label HOST). */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

#include "gfx/gfx_drawblock.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

static u32 s_rng = 12345u;
static f32 rnd(void) { s_rng = s_rng * 1664525u + 1013904223u; return (f32)(s_rng >> 8) / 16777216.0f; } /* [0,1) */
static f32 rnds(void) { return rnd() * 2.0f - 1.0f; }

static f32 dot3(const f32 *a, const f32 *b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
static f32 dot4(const f32 *a, const f32 *b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3]; }
static void norm3(f32 *v) { f32 l = sqrtf(dot3(v, v)); if (l > 0) { v[0] /= l; v[1] /= l; v[2] /= l; } }
static void cross3(const f32 *a, const f32 *b, f32 *o) {
    o[0] = a[1] * b[2] - a[2] * b[1]; o[1] = a[2] * b[0] - a[0] * b[2]; o[2] = a[0] * b[1] - a[1] * b[0];
}
static void rnd_unit(f32 *v) { do { v[0] = rnds(); v[1] = rnds(); v[2] = rnds(); } while (dot3(v, v) < 0.05f); norm3(v); }

/* random rotation (Gram-Schmidt of random vectors) * uniform scale s, translation t */
static void rnd_world(f32 *W, f32 s, const f32 *t) {
    f32 a[3], b[3], c[3];
    rnd_unit(a);
    rnd_unit(b);
    cross3(a, b, c); norm3(c);
    cross3(c, a, b);
    for (int r = 0; r < 3; r++) {
        W[r * 4 + 0] = a[r] * s; W[r * 4 + 1] = b[r] * s; W[r * 4 + 2] = c[r] * s; W[r * 4 + 3] = t[r];
    }
}

static f32 relerr(f32 a, f32 b, f32 scale) { return fabsf(a - b) / (scale > 1e-6f ? scale : 1e-6f); }

int main(void) {
    f32 maxe_clip = 0, maxe_ndl = 0, maxe_amb = 0, maxe_ts = 0, maxe_h = 0, maxe_neon = 0, maxe_v1 = 0;
    for (int trial = 0; trial < 2000; trial++) {
        /* frame: camera far from the origin (Skyrim coordinates), perspective view_proj made camera-relative */
        f32 cam[3] = {rnds() * 200000.f, rnds() * 200000.f, rnds() * 8000.f};
        f32 vp[16];
        for (int i = 0; i < 16; i++) vp[i] = rnds();
        vp[12] = rnds() * 0.1f; vp[13] = rnds() * 0.1f; vp[14] = 1.0f; vp[15] = 0.0f; /* w row ~ view depth */
        f32 vpc[16]; /* frame OSK_F_VIEWPROJ = vp * translate(cam) */
        for (int r = 0; r < 4; r++) {
            for (int c = 0; c < 3; c++) vpc[r * 4 + c] = vp[r * 4 + c];
            vpc[r * 4 + 3] = vp[r * 4 + 3] + vp[r * 4] * cam[0] + vp[r * 4 + 1] * cam[1] + vp[r * 4 + 2] * cam[2];
        }
        f32 sun[3]; rnd_unit(sun);
        f32 amb[12];
        for (int i = 0; i < 12; i++) amb[i] = rnd() * 0.5f;
        OskDrawBlockFrame F;
        osk_drawblock_frame(&F, (const f32(*)[4])vpc, sun, (const f32(*)[4])amb, cam);

        /* ref near the camera, uniform scale 0.3..3, mesh dequantisation */
        f32 t[3] = {cam[0] + rnds() * 4000.f, cam[1] + rnds() * 4000.f, cam[2] + rnds() * 1000.f};
        f32 W[12];
        rnd_world(W, 0.3f + rnd() * 2.7f, t);
        const f32 *Wp = (trial % 7 == 0) ? NULL : W; /* NULL = identity (terrain / LOD blocks) */
        f32 S[3] = {0.001f + rnd() * 0.05f, 0.001f + rnd() * 0.05f, 0.001f + rnd() * 0.05f};
        f32 B[3] = {rnds() * 300.f, rnds() * 300.f, rnds() * 300.f};
        if (!Wp) { B[0] += cam[0]; B[1] += cam[1]; B[2] += cam[2]; } /* terrain: absolute model_bias near the camera */
        f32 blk[36], blk_ref[36], blk_v1[36], blk8[36];
        for (int i = 0; i < 36; i++) blk8[i] = 12345.0f;
        osk_drawblock_build(blk, 9, &F, Wp, S, B);
        osk_drawblock_build(blk8, 8, &F, Wp, S, B);
        osk_drawblock_build_v1(blk_v1, 9, &F, Wp, S, B);
        osk_drawblock_build_ref(blk_ref, 9, &F, Wp, S, B);
        for (int i = 0; i < 36; i++) { /* relative to the float4's magnitude (operation order differs) */
            const f32 *row = blk_ref + (i & ~3);
            f32 mag = fabsf(row[0]) + fabsf(row[1]) + fabsf(row[2]) + fabsf(row[3]);
            f32 e = relerr(blk[i], blk_ref[i], mag);
            if (e > maxe_neon) maxe_neon = e;
            e = relerr(blk_v1[i], blk_ref[i], mag);
            if (e > maxe_v1) maxe_v1 = e;
        }
        CHECK(blk[35] == 0.0f && blk[19] == 0.0f);           /* eye.w, sun.w */
        for (int i = 0; i < 32; i++) CHECK(blk8[i] == blk[i]); /* nvec 8: the same 8 rows ... */
        for (int i = 32; i < 36; i++) CHECK(blk8[i] == 12345.0f); /* ... and nothing past them */
        static const f32 I[12] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
        const f32 *M = Wp ? Wp : I;
        f32 sc = sqrtf(M[0] * M[0] + M[4] * M[4] + M[8] * M[8]);

        for (int v = 0; v < 8; v++) {
            f32 q[4] = {(f32)(rand() % 65535 - 32767), (f32)(rand() % 65535 - 32767), (f32)(rand() % 65535 - 32767), 1};
            /* old path (inc_common.cg osk_world_pos + osk_clip) */
            f32 p[4] = {q[0] * S[0] + B[0], q[1] * S[1] + B[1], q[2] * S[2] + B[2], 1};
            f32 um[12];
            for (int r = 0; r < 3; r++) {
                for (int c = 0; c < 3; c++) um[r * 4 + c] = M[r * 4 + c];
                um[r * 4 + 3] = M[r * 4 + 3] - cam[r];
            }
            f32 wp[4] = {dot4(um, p), dot4(um + 4, p), dot4(um + 8, p), 1};
            f32 clip_old[4] = {dot4(vpc, wp), dot4(vpc + 4, wp), dot4(vpc + 8, wp), dot4(vpc + 12, wp)};
            f32 clip_new[4] = {dot4(blk, q), dot4(blk + 4, q), dot4(blk + 8, q), dot4(blk + 12, q)};
            f32 cs = fabsf(clip_old[3]) + sqrtf(dot3(clip_old, clip_old));
            for (int k = 0; k < 4; k++) {
                f32 e = relerr(clip_new[k], clip_old[k], cs);
                if (e > maxe_clip) maxe_clip = e;
            }
            /* normal / tangent (unit object space), old: normalize(R n) */
            f32 on[3], ot[3], tmp[3];
            rnd_unit(on);
            rnd_unit(tmp);
            cross3(on, tmp, ot); norm3(ot);
            f32 wn[3] = {dot3(M, on), dot3(M + 4, on), dot3(M + 8, on)};
            f32 wt[3] = {dot3(M, ot), dot3(M + 4, ot), dot3(M + 8, ot)};
            norm3(wn); norm3(wt);
            f32 ndl_old = dot3(wn, sun), ndl_new = dot3(on, blk + 16);
            if (fabsf(ndl_old - ndl_new) > maxe_ndl) maxe_ndl = fabsf(ndl_old - ndl_new);
            for (int c = 0; c < 3; c++) {
                f32 n1o[4] = {wn[0], wn[1], wn[2], 1}, n1n[4] = {on[0], on[1], on[2], 1};
                f32 e = fabsf(dot4(amb + c * 4, n1o) - dot4(blk + 20 + c * 4, n1n));
                if (e > maxe_amb) maxe_amb = e;
            }
            /* tangent-space sun (litnm) and half vector (litnm_spec) */
            f32 wb[3], ob[3];
            cross3(wn, wt, wb);
            cross3(on, ot, ob);
            f32 ts_old[3] = {dot3(wt, sun), dot3(wb, sun), dot3(wn, sun)};
            f32 ts_new[3] = {dot3(ot, blk + 16), dot3(ob, blk + 16), dot3(on, blk + 16)};
            for (int k = 0; k < 3; k++) if (fabsf(ts_old[k] - ts_new[k]) > maxe_ts) maxe_ts = fabsf(ts_old[k] - ts_new[k]);
            f32 vo[3] = {-wp[0], -wp[1], -wp[2]};
            norm3(vo);
            f32 ho[3] = {vo[0] + sun[0], vo[1] + sun[1], vo[2] + sun[2]};
            norm3(ho);
            f32 vn[3] = {blk[32] - q[0] * S[0], blk[33] - q[1] * S[1], blk[34] - q[2] * S[2]};
            norm3(vn);
            f32 hn[3] = {vn[0] + blk[16], vn[1] + blk[17], vn[2] + blk[18]};
            norm3(hn);
            f32 h_old[3] = {dot3(wt, ho), dot3(wb, ho), dot3(wn, ho)};
            f32 h_new[3] = {dot3(ot, hn), dot3(ob, hn), dot3(on, hn)};
            for (int k = 0; k < 3; k++) if (fabsf(h_old[k] - h_new[k]) > maxe_h) maxe_h = fabsf(h_old[k] - h_new[k]);
            (void)sc;
        }
    }
    printf("drawblock: max error clip %.2e (rel. to |clip|), N.L %.2e, ambient %.2e, TS sun %.2e, TS half %.2e, "
           "fast vs ref %.2e, T-V3 v1 vs ref %.2e (%s)\n",
           (double)maxe_clip, (double)maxe_ndl, (double)maxe_amb, (double)maxe_ts, (double)maxe_h, (double)maxe_neon,
           (double)maxe_v1,
#ifdef OSK_DRAWBLOCK_NEON
           "NEON"
#else
           "scalar"
#endif
    );
    CHECK(maxe_clip < 2e-5f);
    CHECK(maxe_ndl < 1e-5f);
    CHECK(maxe_amb < 1e-5f);
    CHECK(maxe_ts < 1e-5f);
    CHECK(maxe_h < 1e-3f); /* far cameras: -wp is ~1e4 units, the old path itself rounds there */
    CHECK(maxe_neon < 1e-4f);
    CHECK(maxe_v1 < 1e-4f); /* both are roundings of the same sums (fused vs separate multiply-add, cancellation of
                                 the ~2e5 camera offset); the old-path checks above are the accuracy criterion */

    /* HOST cost per draw (label HOST; the Vita logs its own figure at gfx init, gfx_gxm.c) */
    {
        OskDrawBlockFrame F;
        f32 vpc[16], sun[3] = {0.3f, 0.4f, 0.866f}, amb[12], cam[3] = {20000, -40000, 100};
        for (int i = 0; i < 16; i++) vpc[i] = rnds();
        for (int i = 0; i < 12; i++) amb[i] = rnd();
        osk_drawblock_frame(&F, (const f32(*)[4])vpc, sun, (const f32(*)[4])amb, cam);
        enum { NW = 1024, ITER = 200 };
        static f32 Ws[NW][12], out[NW][36];
        for (int i = 0; i < NW; i++) {
            f32 t[3] = {rnds() * 1e4f, rnds() * 1e4f, rnds() * 1e3f};
            rnd_world(Ws[i], 1.0f, t);
        }
        f32 S[3] = {0.01f, 0.01f, 0.01f}, B[3] = {1, 2, 3};
        struct timespec a, b;
        double ns[2];
        f32 chk = 0;
        for (int v = 0; v < 2; v++) {
            clock_gettime(CLOCK_MONOTONIC, &a);
            for (int it = 0; it < ITER; it++)
                for (int i = 0; i < NW; i++) {
                    if (v) osk_drawblock_build_v1(out[i], 8, &F, Ws[i], S, B);
                    else osk_drawblock_build(out[i], 8, &F, Ws[i], S, B);
                }
            clock_gettime(CLOCK_MONOTONIC, &b);
            ns[v] = ((b.tv_sec - a.tv_sec) * 1e9 + (b.tv_nsec - a.tv_nsec)) / (double)(NW * ITER);
            for (int i = 0; i < NW; i++) chk += out[i][0];
        }
        printf("drawblock: HOST %.1f ns per draw (T-V3 v1 %.1f; %d draws, checksum %g)\n", ns[0], ns[1], NW * ITER,
               (double)chk);
    }
    if (fails) printf("%d failure(s)\n", fails);
    else printf("drawblock: all checks passed\n");
    return fails ? 1 : 0;
}
