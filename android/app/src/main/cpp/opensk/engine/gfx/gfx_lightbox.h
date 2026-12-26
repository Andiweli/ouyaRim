/* T-LIGHTSETS: how near a point light comes to the GEOMETRY of a draw.
 *
 * A building's submesh (one draw: all the planks of a house, all the stones of a wall) has a bounding sphere of 1000-2500
 * units; a lamp reaches 300-500. HOST, Whiterun market: a lamp's sphere met the spheres of 71 draws, but the triangles of
 * only 12 - the other 59 ran the point-light program for nothing. So a large static submesh that a lamp's sphere meets
 * gets a cover of 16 boxes (a k-d split of its triangles, in the mesh's own s16 vertex units, 192 B), and the light must
 * reach one of them. The boxes contain every triangle, so a light is never missed, and before a submesh has its boxes it
 * counts as lit (no visible difference, only the cost).
 *
 * The cover is built once per submesh (a few thousand triangles: a job on a worker while the frame's draws go out, at most
 * OSK_LBOX_FRAME_TRIS triangles a frame), and kept in a 512-entry cache: 105 KB + 246 KB of build scratch, allocated on
 * first use. Header-only, no Vita code: gfx_submit.c and osk-sim's mock submit share it. Test: tests/gfx_test_lightset.c. */
#ifndef OSK_GFX_LIGHTBOX_H
#define OSK_GFX_LIGHTBOX_H

#include <stdlib.h>
#include <string.h>
#include <osk/types.h>
#if defined(__ARM_NEON) || defined(__ARM_NEON__)
#include <arm_neon.h>
#endif

#define OSK_LBOX_N 16u
#define OSK_LBOX_MIN_R 160.0f      /* world radius: below it the sphere is tight enough */
#define OSK_LBOX_MAX_V 16384u      /* larger submeshes keep the sphere */
#define OSK_LBOX_MAX_P 8192u       /* build primitives (a triangle, or k neighbours in index order of a larger submesh) */
#define OSK_LBOX_FRAME_TRIS 4000u  /* build budget per frame (one submesh may exceed it) */
#define OSK_LBOX_REQS 4u
#define OSK_LBOX_STAGE 4096u       /* bytes of vertex buffer copied per burst (uncached CDRAM -> cached scratch) */

typedef struct OskLightBoxes {
    s16 lo[3][OSK_LBOX_N], hi[3][OSK_LBOX_N]; /* vertex units (OSK_VF_STATIC pos); unused boxes repeat box 0 */
} OskLightBoxes;

typedef struct OskLightBoxScratch {
    s16 v[OSK_LBOX_MAX_V][4];
    s16 p[OSK_LBOX_MAX_P][6]; /* lo xyz, hi xyz */
    u16 o[OSK_LBOX_MAX_P];
    u8 stage[OSK_LBOX_STAGE] __attribute__((aligned(16))); /* burst copy of the vertex buffer */
} OskLightBoxScratch;

static inline void osk_lbox_bounds_(const OskLightBoxScratch *t, u32 a, u32 b, s16 out[6]) {
    memcpy(out, t->p[t->o[a]], 12);
    for (u32 i = a + 1; i < b; i++) {
        const s16 *p = t->p[t->o[i]];
        for (int c = 0; c < 3; c++) {
            if (p[c] < out[c]) out[c] = p[c];
            if (p[3 + c] > out[3 + c]) out[3 + c] = p[3 + c];
        }
    }
}

/* Builds the cover of a submesh: vb = its first vertex (s16 xyz at +0, `stride` apart), ib = its triangle list, scale = the
 * mesh's pos_scale. Reads vb and ib once (they may be uncached). Returns 0 when the submesh is not eligible. */
static inline int osk_lbox_build(OskLightBoxes *out, const void *vb, u32 stride, u32 vc, const u16 *ib, u32 ic,
                                 const f32 scale[3], OskLightBoxScratch *t) {
    const u32 nt = ic / 3u;
    if (!vb || !ib || !nt || !vc || vc > OSK_LBOX_MAX_V) return 0;
    if (stride < 6u) return 0;
    const u32 psz = stride < 8u ? stride : 8u; /* s16 xyz (+ w when the stride has room) */
    /* Burst copies of up to 4 KiB (whole vertices) into cached scratch, then the positions from there: a scalar 8 B read
     * per vertex straight from uncached CDRAM cost one bus round trip each (16384 of them for the largest submesh). The
     * last burst stops at the last vertex's position, never past the buffer. */
    const u32 per = stride <= OSK_LBOX_STAGE ? OSK_LBOX_STAGE / stride : 1u;
    for (u32 i = 0; i < vc; i += per) {
        const u32 cnt = vc - i < per ? vc - i : per;
        const size_t bytes = (size_t)(cnt - 1u) * stride + psz;
        memcpy(t->stage, (const u8 *)vb + (size_t)i * stride, bytes);
        for (u32 j = 0; j < cnt; j++) memcpy(t->v[i + j], t->stage + (size_t)j * stride, psz);
    }
    const u32 k = (nt + OSK_LBOX_MAX_P - 1u) / OSK_LBOX_MAX_P, n = (nt + k - 1u) / k;
    u16 ix[192]; /* the indices in cached memory, a few at a time */
    for (u32 i = 0; i < n; i++) {
        s16 *p = t->p[i];
        t->o[i] = (u16)i;
        u32 a = i * k * 3u, b = a + k * 3u;
        if (b > nt * 3u) b = nt * 3u;
        for (u32 j = a; j < b; j++) {
            if (j % 192u == 0) memcpy(ix, ib + j, (nt * 3u - j < 192u ? nt * 3u - j : 192u) * sizeof ix[0]);
            const u32 vi = ix[j % 192u];
            if (vi >= vc) return 0;
            const s16 *v = t->v[vi];
            for (int c = 0; c < 3; c++) {
                if (j == a || v[c] < p[c]) p[c] = v[c];
                if (j == a || v[c] > p[3 + c]) p[3 + c] = v[c];
            }
        }
    }
    u32 st[OSK_LBOX_N], en[OSK_LBOX_N], nb = 1;
    s16 bx[OSK_LBOX_N][6];
    st[0] = 0; en[0] = n;
    osk_lbox_bounds_(t, 0, n, bx[0]);
    while (nb < OSK_LBOX_N) {
        u32 w = OSK_LBOX_N; /* split the box with the largest surface */
        f32 best = 0.0f;
        int ax = 0;
        for (u32 i = 0; i < nb; i++) {
            if (en[i] - st[i] < 2u) continue;
            f32 e[3];
            for (int c = 0; c < 3; c++) e[c] = (f32)(bx[i][3 + c] - bx[i][c]) * scale[c];
            f32 s = e[0] * e[1] + e[1] * e[2] + e[2] * e[0] + 1e-3f * (e[0] + e[1] + e[2]);
            if (s > best) {
                best = s;
                w = i;
                ax = e[0] >= e[1] ? (e[0] >= e[2] ? 0 : 2) : (e[1] >= e[2] ? 1 : 2);
            }
        }
        if (w == OSK_LBOX_N) break;
        const int mid2 = bx[w][ax] + bx[w][3 + ax]; /* primitives by their centre, below / above the middle */
        u32 a = st[w], b = en[w];
        while (a < b) {
            const u16 pa = t->o[a];
            if (t->p[pa][ax] + t->p[pa][3 + ax] < mid2) { a++; continue; }
            b--;
            t->o[a] = t->o[b];
            t->o[b] = pa;
        }
        if (a == st[w] || a == en[w]) a = (st[w] + en[w]) / 2u;
        st[nb] = a; en[nb] = en[w]; en[w] = a;
        osk_lbox_bounds_(t, st[w], en[w], bx[w]);
        osk_lbox_bounds_(t, st[nb], en[nb], bx[nb]);
        nb++;
    }
    for (u32 i = 0; i < OSK_LBOX_N; i++)
        for (int c = 0; c < 3; c++) {
            out->lo[c][i] = bx[i < nb ? i : 0][c];
            out->hi[c][i] = bx[i < nb ? i : 0][3 + c];
        }
    return 1;
}

/* A draw's boxes in the world: W = its 3x4 row-major world matrix (NULL = identity; rotation x uniform scale). */
typedef struct OskLightBoxDraw {
    const OskLightBoxes *b;
    const f32 *W, *scale, *bias; /* the mesh's pos_scale, pos_bias */
} OskLightBoxDraw;

/* Squared world distance from the point L to the nearest box (0 = inside one), given precomputed W column norm^2 and its reciprocal. */
static inline f32 osk_lbox_dist2_inv(const OskLightBoxDraw *d, f32 s2, f32 inv_s2, f32 lx, f32 ly, f32 lz) {
    const f32 *W = d->W;
    f32 p[3] = {lx, ly, lz}, s = 1.0f;
    if (W) {
        if (!(s2 > 1e-12f)) return 0.0f;
        const f32 t0 = lx - W[3], t1 = ly - W[7], t2 = lz - W[11];
        p[0] = (W[0] * t0 + W[4] * t1 + W[8] * t2) * inv_s2;
        p[1] = (W[1] * t0 + W[5] * t1 + W[9] * t2) * inv_s2;
        p[2] = (W[2] * t0 + W[6] * t1 + W[10] * t2) * inv_s2;
        s = s2;
    }
#if defined(__ARM_NEON) || defined(__ARM_NEON__)
    const float32x4_t zero = vdupq_n_f32(0.0f);
    const float32x4_t k0 = vdupq_n_f32(d->scale[0]), q0 = vdupq_n_f32(p[0] - d->bias[0]);
    const float32x4_t k1 = vdupq_n_f32(d->scale[1]), q1 = vdupq_n_f32(p[1] - d->bias[1]);
    const float32x4_t k2 = vdupq_n_f32(d->scale[2]), q2 = vdupq_n_f32(p[2] - d->bias[2]);
    float32x4_t best = vdupq_n_f32(3.4e38f);
    for (u32 i = 0; i < OSK_LBOX_N; i += 4) {
        const float32x4_t lo0 = vmulq_f32(vcvtq_f32_s32(vmovl_s16(vld1_s16(d->b->lo[0] + i))), k0);
        const float32x4_t hi0 = vmulq_f32(vcvtq_f32_s32(vmovl_s16(vld1_s16(d->b->hi[0] + i))), k0);
        const float32x4_t e0 = vmaxq_f32(vmaxq_f32(vsubq_f32(lo0, q0), vsubq_f32(q0, hi0)), zero);
        float32x4_t sum = vmulq_f32(e0, e0);

        const float32x4_t lo1 = vmulq_f32(vcvtq_f32_s32(vmovl_s16(vld1_s16(d->b->lo[1] + i))), k1);
        const float32x4_t hi1 = vmulq_f32(vcvtq_f32_s32(vmovl_s16(vld1_s16(d->b->hi[1] + i))), k1);
        const float32x4_t e1 = vmaxq_f32(vmaxq_f32(vsubq_f32(lo1, q1), vsubq_f32(q1, hi1)), zero);
        sum = vmlaq_f32(sum, e1, e1);

        const float32x4_t lo2 = vmulq_f32(vcvtq_f32_s32(vmovl_s16(vld1_s16(d->b->lo[2] + i))), k2);
        const float32x4_t hi2 = vmulq_f32(vcvtq_f32_s32(vmovl_s16(vld1_s16(d->b->hi[2] + i))), k2);
        const float32x4_t e2 = vmaxq_f32(vmaxq_f32(vsubq_f32(lo2, q2), vsubq_f32(q2, hi2)), zero);
        sum = vmlaq_f32(sum, e2, e2);

        best = vminq_f32(best, sum);
    }
    float32x2_t m = vpmin_f32(vget_low_f32(best), vget_high_f32(best));
    m = vpmin_f32(m, m);
    return vget_lane_f32(m, 0) * s;
#else
    f32 best = 3.4e38f;
    const f32 q0 = p[0] - d->bias[0], q1 = p[1] - d->bias[1], q2 = p[2] - d->bias[2];
    const f32 k0 = d->scale[0], k1 = d->scale[1], k2 = d->scale[2];
    for (u32 i = 0; i < OSK_LBOX_N; i++) {
        f32 a0 = (f32)d->b->lo[0][i] * k0 - q0, b0 = q0 - (f32)d->b->hi[0][i] * k0;
        f32 e0 = a0 > b0 ? a0 : b0;
        f32 sum = e0 > 0.0f ? e0 * e0 : 0.0f;
        f32 a1 = (f32)d->b->lo[1][i] * k1 - q1, b1 = q1 - (f32)d->b->hi[1][i] * k1;
        f32 e1 = a1 > b1 ? a1 : b1;
        if (e1 > 0.0f) sum += e1 * e1;
        f32 a2 = (f32)d->b->lo[2][i] * k2 - q2, b2 = q2 - (f32)d->b->hi[2][i] * k2;
        f32 e2 = a2 > b2 ? a2 : b2;
        if (e2 > 0.0f) sum += e2 * e2;
        if (sum < best) best = sum;
    }
    return best * s;
#endif
}

/* Squared world distance from the point L to the nearest box (0 = inside one). */
static inline f32 osk_lbox_dist2(const OskLightBoxDraw *d, f32 lx, f32 ly, f32 lz) {
    f32 s2 = 1.0f, inv_s2 = 1.0f;
    if (d->W) {
        s2 = d->W[0] * d->W[0] + d->W[4] * d->W[4] + d->W[8] * d->W[8];
        if (!(s2 > 1e-12f)) return 0.0f;
        inv_s2 = 1.0f / s2;
    }
    return osk_lbox_dist2_inv(d, s2, inv_s2, lx, ly, lz);
}

/* ---- cache: (mesh handle, submesh) -> boxes. Handles carry a generation, so an entry of a destroyed mesh is never found
 * again and is reused when it is the oldest of its window. ---- */
#define OSK_LBOX_CACHE 1024u /* power of two (8 KiB L1 tag table; prevents thrashing in 350+ mesh dungeons) */
#define OSK_LBOX_PROBE 8u
enum { OSK_LBOX_EMPTY = 0, OSK_LBOX_QUEUED = 1, OSK_LBOX_READY = 2, OSK_LBOX_NONE = 3 /* not eligible: the sphere */ };
typedef struct OskLightBoxEntry {
    u32 mesh, frame; /* frame it was last used */
    u16 sub;
    u8 state, pad;
    OskLightBoxes b;
} OskLightBoxEntry;

typedef struct OskLightBoxReq { /* one build: filled by the game thread, run by osk_lbox_run */
    u32 slot;
    const void *vb;
    const u16 *ib;
    u32 stride, vc, ic;
    f32 scale[3];
} OskLightBoxReq;

/* Compact 8-byte lookup tag (512 entries = 4 KiB L1-resident; 8-slot probe fits in 1 single 64 B cache line). */
typedef struct OskLightBoxTag {
    u32 mesh;
    u16 sub;
    u8 state, pad;
} OskLightBoxTag;

typedef struct OskLightBoxCache {
    OskLightBoxEntry *e;
    OskLightBoxScratch *t;
    OskLightBoxReq req[OSK_LBOX_REQS];
    u32 nreq, req_tris, frame, built;
    OskLightBoxTag tag[OSK_LBOX_CACHE];
} OskLightBoxCache;

/* Call once per frame on the game thread (no build running). Returns 0 without memory: the caller skips the cache. */
static inline int osk_lbox_begin(OskLightBoxCache *c, u32 frame) {
    c->nreq = c->req_tris = 0;
    c->frame = frame;
    if (c->e) return c->t != NULL;
    memset(c->tag, 0, sizeof c->tag);
    c->e = (OskLightBoxEntry *)calloc(OSK_LBOX_CACHE, sizeof *c->e);
    c->t = c->e ? (OskLightBoxScratch *)malloc(sizeof *c->t) : NULL;
    return c->t != NULL;
}
/* Releases the cache and its scratch (renderer shutdown; no build running). Safe to call twice. */
static inline void osk_lbox_free(OskLightBoxCache *c) {
    free(c->t);
    free(c->e);
    c->t = NULL;
    c->e = NULL;
    c->nreq = c->req_tris = 0;
    memset(c->tag, 0, sizeof c->tag);
}
static inline u32 osk_lbox_hash_(u32 mesh, u32 sub) { return (((mesh * 0x9E3779B1u) ^ (sub * 0x85EBCA77u)) >> 16) & (OSK_LBOX_CACHE - 1u); }

/* Entry of a submesh (workers: read-only), 0xFFFF = not in the cache. */
static inline u32 osk_lbox_find(const OskLightBoxCache *c, u32 mesh, u32 sub) {
    u32 h = osk_lbox_hash_(mesh, sub);
    for (u32 i = 0; i < OSK_LBOX_PROBE; i++) {
        const u32 s = (h + i) & (OSK_LBOX_CACHE - 1u);
        const OskLightBoxTag *t = &c->tag[s];
        if (t->state && t->mesh == mesh && t->sub == sub) return s;
    }
    return 0xFFFFu;
}
/* Game thread: asks for a submesh's boxes (from the next frame on). 0 = no room this frame. */
static inline int osk_lbox_request(OskLightBoxCache *c, u32 mesh, u32 sub, const void *vb, u32 stride, u32 vc, const u16 *ib,
                                   u32 ic, const f32 scale[3]) {
    if (c->nreq >= OSK_LBOX_REQS || (c->nreq && c->req_tris + ic / 3u > OSK_LBOX_FRAME_TRIS)) return 0;
    u32 h = osk_lbox_hash_(mesh, sub), pick = OSK_LBOX_CACHE, oldest = 0;
    for (u32 i = 0; i < OSK_LBOX_PROBE; i++) {
        const u32 s = (h + i) & (OSK_LBOX_CACHE - 1u);
        OskLightBoxTag *t = &c->tag[s];
        if (t->state && t->mesh == mesh && t->sub == sub) return 1;
        const u32 age = t->state ? c->frame - c->e[s].frame : 0xFFFFFFFFu;
        if (t->state != OSK_LBOX_QUEUED && age > oldest) { oldest = age; pick = s; }
    }
    if (pick == OSK_LBOX_CACHE || oldest < 2u) return 0; /* all in use now */
    OskLightBoxEntry *e = &c->e[pick];
    OskLightBoxTag *t = &c->tag[pick];
    e->mesh = mesh; e->sub = (u16)sub; e->frame = c->frame; e->state = OSK_LBOX_QUEUED;
    t->mesh = mesh; t->sub = (u16)sub; t->state = OSK_LBOX_QUEUED;
    OskLightBoxReq *r = &c->req[c->nreq++];
    r->slot = pick; r->vb = vb; r->ib = ib; r->stride = stride; r->vc = vc; r->ic = ic;
    memcpy(r->scale, scale, sizeof r->scale);
    c->req_tris += ic / 3u;
    return 1;
}
/* Builds this frame's requests (any one thread; not while osk_lbox_find runs). */
static inline void osk_lbox_run(OskLightBoxCache *c) {
    for (u32 i = 0; i < c->nreq; i++) {
        const OskLightBoxReq *r = &c->req[i];
        OskLightBoxEntry *e = &c->e[r->slot];
        const u8 st = (u8)(osk_lbox_build(&e->b, r->vb, r->stride, r->vc, r->ib, r->ic, r->scale, c->t) ? OSK_LBOX_READY : OSK_LBOX_NONE);
        e->state = st;
        c->tag[r->slot].state = st;
        c->built++;
    }
    c->nreq = 0;
}

#endif
