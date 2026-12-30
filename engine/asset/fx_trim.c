/* See fx_trim.h. */
#include "asset/fx_trim.h"
#include "asset/fx_clear.h"

#include <stdlib.h>
#include <string.h>
#if defined(__ARM_NEON)
#include <arm_neon.h>
#endif

#include "gfx/gfx_matanim.h"

typedef struct Vert { /* object space, normal of any length */
    f32 p[3];
    s8 n[3];
    u8 a;
} Vert;

enum { MAX_VERTS = 2048 };

static const Vert *verts_of(const OskFxTrim *t) { return (const Vert *)((const OskFxTrimList *)(t + 1) + t->submeshes); }

/* Does an animation change the falloff of this material? */
static int falloff_moves(const OskMeshHeader *h, u32 size, u32 material) {
    const OskMatAnimTable *at = osk_matanim_table(h, size);
    if (!at) return 0;
    const OskMatAnimMaterial *am = (const OskMatAnimMaterial *)(at + 1);
    const OskMatAnimTrack *tr = (const OskMatAnimTrack *)(am + at->material_count);
    for (u32 i = 0; i < at->material_count; i++)
        for (u32 k = 0; am[i].material == material && k < am[i].track_count; k++) {
            const u8 g = tr[am[i].track_first + k].target;
            if (g >= OSK_MATANIM_FALLOFF_START && g <= OSK_MATANIM_FALLOFF_STOP_OPACITY) return 1;
        }
    return 0;
}

/* Skyrim's palettes (textures/effects/gradients) whose first row has no opacity to speak of: at most 5 of 255. With one of them, too, a
 * vertex opacity of 0 leaves nothing: osk_path_key of each, sorted. */
static int clear_palette(u64 key) {
    static const u64 k[] = {
        0x0018ee4218304486ull, 0x014b6f2d2016d431ull, 0x02166f2780371664ull, 0x02bda8a451793fdfull, 0x02eb153791d5387dull, 0x0335ab6005da0ac0ull,
        0x08d4f0efe3f54e57ull, 0x0a929c18a0c33f9eull, 0x0b8ff02fd8009acdull, 0x0d17c736bc650806ull, 0x0d194f5e6c4a7270ull, 0x0dde5c2bff026728ull,
        0x0e993aba1129daceull, 0x0ebd4f9b8ffe2063ull, 0x0fa37ac99bcff6efull, 0x1106a6167ec28b45ull, 0x141f1e86e07eed0eull, 0x146c270cbca86792ull,
        0x1500439bca4caf7full, 0x1851a1591023bd89ull, 0x19d053b665f91b9full, 0x1d225ed6ab568831ull, 0x1d56a6ac76172993ull, 0x1e0982fb5ddb8800ull,
        0x2048c6d38951e152ull, 0x232bd811408229a5ull, 0x245ed63545617895ull, 0x272de0e2a99db98cull, 0x2a2075ae755bb1d1ull, 0x2ed14060d6810beaull,
        0x3218d876fd7db952ull, 0x35421281a3e4e624ull, 0x35b3b564e6e9cc36ull, 0x37f1aa41005b5d80ull, 0x38a89f2d67280e87ull, 0x38ea6cf3bc7abcf2ull,
        0x3a41299abfe7c41full, 0x3d83843953e67e85ull, 0x3e275e799be709d0ull, 0x4080a67df2c47109ull, 0x40ff6f6cc6e63049ull, 0x414d2d29c40c64bcull,
        0x452d8459d4d4541cull, 0x48e22d2d6c32f23cull, 0x49a020d46f220789ull, 0x4a591dce3d1b3555ull, 0x4b6d20aee487cc30ull, 0x4c1353dd2603ed59ull,
        0x517ec44d9d24100cull, 0x542b95b4dc14649dull, 0x54bb400ee845bba5ull, 0x5577eed81b1433e1ull, 0x55a7c160c8a33f55ull, 0x56525b9073ca961aull,
        0x56b307f2289b4fcdull, 0x56dba4398394ab25ull, 0x57d2fd6c1fb422d8ull, 0x584c45b7a39bd9b2ull, 0x584cb790ddf48a17ull, 0x587898be0570891dull,
        0x588da93eb6451184ull, 0x5d29c60e8175c884ull, 0x5dd94ef692948c1eull, 0x5e85670646cc0ab3ull, 0x5ea6449bfd3a1cd2ull, 0x5eb392a26eabc768ull,
        0x5fb25974501e942eull, 0x5fe5c3595b88773bull, 0x619e6a257e7fe0a1ull, 0x626f41dc1f06dab0ull, 0x635dc4100db6e776ull, 0x648eb6ca5e15ccc0ull,
        0x64fc28f31d674fcfull, 0x6520c373dfd44742ull, 0x6623590cd8e95041ull, 0x6737d53285ce0d70ull, 0x67aac9750fac28ecull, 0x68898e6d75178c9eull,
        0x68a64343d615c851ull, 0x6944e8f51dfe3819ull, 0x6b84b44a8a4aa92aull, 0x6cba6f91965c6ff6ull, 0x6d26e2e2906fc02full, 0x6e01944aa918426cull,
        0x6f61a43a74a9f09dull, 0x714fbf60ad7359fcull, 0x71983c899637b117ull, 0x73cee19ab61025dcull, 0x74bc93b4ffb653a0ull, 0x76e03397ce6297bdull,
        0x76ecb203e4a81ff6ull, 0x77c61135e102326cull, 0x7886a39a126aff2dull, 0x78b865ed317097faull, 0x796868864783d1ecull, 0x79721ad61d0345abull,
        0x7a6aa4dbf28fc561ull, 0x7af699e7968e0717ull, 0x7b6ddff15291cd1full, 0x7c0e8a7b9d7dacabull, 0x7c9da539591357c3ull, 0x7cb9df88db60be6cull,
        0x7d54c728ae1e9cd8ull, 0x7dd216176432c627ull, 0x7fc619b697f5cc08ull};
    u32 lo = 0, hi = sizeof k / sizeof *k;
    while (lo < hi) {
        const u32 mid = (lo + hi) / 2u;
        if (k[mid] < key) lo = mid + 1u;
        else hi = mid;
    }
    return lo < sizeof k / sizeof *k && k[lo] == key;
}

static int fades_out(const OskMeshHeader *h, u32 size, const OskMaterial *m, u32 index) {
    const u32 need = OSK_MAT_EFFECT | OSK_MAT_ALPHA_BLEND | OSK_MAT_EFFECT_FALLOFF;
    const f32 d = m->specular[0] - m->specular[1];
    return (m->flags & need) == need && (!(m->flags & OSK_MAT_PALETTE_ALPHA) || clear_palette(m->env_mask_key)) && m->blend_src == 6 && /* source alpha onto ... */
           (m->blend_dst == 0 || m->blend_dst == 7) &&                                               /* ... one, or 1 - alpha */
           m->specular[3] == 0.f && (d > 0.01f || d < -0.01f) && !falloff_moves(h, size, index);
}

static f32 half(u16 v) {
    const int e = v >> 10 & 31, m = v & 1023;
    const f32 f = !e ? ldexpf((f32)m, -24) : e == 31 ? 1e9f : ldexpf((f32)(m + 1024), e - 25);
    return v >> 15 ? -f : f;
}
/* A cloud bank: one submesh, the clouds' picture and palette (textures/clouds, effects/gradients). The payload's header is checked. */
static OskFxTrim *clear_build(const u8 *pl, u32 size, const OskMeshHeader *h) {
    const OskSubmesh *q = (const OskSubmesh *)(pl + h->submesh_offset);
    const OskMaterial *m = (const OskMaterial *)(pl + h->material_offset);
    const u32 need = OSK_MAT_EFFECT | OSK_MAT_ALPHA_BLEND | OSK_MAT_PALETTE_ALPHA;
    if (h->submesh_count != 1u || !h->material_count || q->material >= h->material_count) return NULL;
    m += q->material;
    if (m->diffuse_key != 0x798b9fe54c20ecd3ull || m->env_mask_key != 0x4f7a5e5feca87676ull || (m->flags & need) != need ||
        m->blend_src != 6 || m->blend_dst != 7 || !(m->alpha <= 1.f) || !q->index_count || q->index_count % 3u ||
        (u64)q->vertex_first + q->vertex_count > h->vertex_count || (u64)h->index_offset + ((u64)q->index_first + q->index_count) * 2u > size) return NULL;
    const u16 *ix = (const u16 *)(pl + h->index_offset) + q->index_first;
    const u8 *vb = pl + h->vertex_offset + (size_t)q->vertex_first * h->vertex_stride;
    const u32 tris = q->index_count / 3u, bytes = (u32)sizeof(OskFxTrim) + osk_fx_clear_bytes(tris);
    OskFxTrim *t = (OskFxTrim *)calloc(1, bytes);
    if (!t) return NULL;
    t->bytes = bytes, t->clear = 1;
    OskFxClear *c = osk_fx_trim_clear(t);
    OskFxClearTri *o = osk_fx_clear_tris(c);
    c->tris = tris, c->clamp = m->clamp_mode;
    for (u32 i = 0; i < tris; i++, o++) {
        f32 lo[2] = {1e9f, 1e9f}, hi[2] = {-1e9f, -1e9f};
        for (u32 k = 0; k < 3u; k++) {
            const u32 v = ix[i * 3u + k];
            if (v >= q->vertex_count) { free(t); return NULL; }
            const u8 *b = vb + (size_t)v * h->vertex_stride;
            u16 uv[2];
            memcpy(uv, b + 12, sizeof uv);
            for (int a = 0; a < 2; a++) {
                const f32 f = half(uv[a]);
                if (f < lo[a]) lo[a] = f;
                if (f > hi[a]) hi[a] = f;
                if (fabsf(f) > c->umax) c->umax = fabsf(f);
            }
            o->ix[k] = (u16)v;
            if (b[19] > o->a) o->a = b[19];
        }
        if (c->umax > 7.9f) { free(t); return NULL; }
        o->u0 = (s16)floorf(lo[0] * OSK_FX_CLEAR_UV), o->v0 = (s16)floorf(lo[1] * OSK_FX_CLEAR_UV);
        o->u1 = (s16)ceilf(hi[0] * OSK_FX_CLEAR_UV), o->v1 = (s16)ceilf(hi[1] * OSK_FX_CLEAR_UV);
    }
    return t;
}

OskFxTrim *osk_fx_trim_build(const void *payload, u32 size) {
    const u8 *pl = (const u8 *)payload;
    const OskMeshHeader *h = (const OskMeshHeader *)payload;
    if (size < sizeof *h || h->magic != OSK_MESH_MAGIC || h->version != OSK_MESH_VERSION || !h->submesh_count ||
        (h->vertex_format != OSK_VF_STATIC && h->vertex_format != OSK_VF_STATIC_NM) || h->vertex_stride < 20u ||
        (u64)h->submesh_offset + (u64)h->submesh_count * sizeof(OskSubmesh) > size ||
        (u64)h->material_offset + (u64)h->material_count * sizeof(OskMaterial) > size ||
        (u64)h->vertex_offset + (u64)h->vertex_count * h->vertex_stride > size || (h->index_offset & 1u))
        return NULL;
    const OskSubmesh *sm = (const OskSubmesh *)(pl + h->submesh_offset);
    const OskMaterial *mt = (const OskMaterial *)(pl + h->material_offset);
    u32 nv = 0, ni = 0;
    OskFxTrim *t = clear_build(pl, size, h);
    if (t) return t;
    for (int pass = 0; pass < 2; pass++) { /* counts, then copies */
        if (pass) {
            if (!nv) return NULL;
            const u32 bytes = (u32)(sizeof *t + h->submesh_count * sizeof(OskFxTrimList) + nv * sizeof(Vert) + ni * sizeof(u16));
            t = (OskFxTrim *)calloc(1, bytes);
            if (!t) return NULL;
            t->bytes = bytes;
            t->submeshes = h->submesh_count;
            t->vertices = nv;
        }
        Vert *vo = t ? (Vert *)verts_of(t) : NULL;
        u16 *io = t ? (u16 *)(vo + nv) : NULL;
        u32 v = 0, i = 0;
        for (u32 s = 0; s < h->submesh_count; s++) {
            const OskSubmesh *q = &sm[s];
            if (q->material >= h->material_count || !fades_out(h, size, &mt[q->material], q->material) || !q->index_count ||
                q->index_count % 3u || q->vertex_count > MAX_VERTS || (u64)q->vertex_first + q->vertex_count > h->vertex_count ||
                (u64)h->index_offset + ((u64)q->index_first + q->index_count) * 2u > size) continue;
            const u16 *ix = (const u16 *)(pl + h->index_offset) + q->index_first;
            u32 bad = 0;
            for (u32 k = 0; k < q->index_count; k++) bad |= ix[k] >= q->vertex_count;
            if (bad) continue;
            if (t) {
                const f32 cs = mt[q->material].specular[0], ce = mt[q->material].specular[1];
                OskFxTrimList *l = (OskFxTrimList *)(t + 1) + s;
                l->vertex_first = v, l->vertices = q->vertex_count, l->index_first = i, l->indices = q->index_count;
                l->beyond = cs < ce;
                l->edge = ce + (ce - cs) * 0.01f; /* a little inside, for the shader's rounding */
                for (u32 k = 0; k < q->vertex_count; k++) {
                    const u8 *b = pl + h->vertex_offset + (size_t)(q->vertex_first + k) * h->vertex_stride;
                    s16 p[3];
                    memcpy(p, b, sizeof p);
                    for (int a = 0; a < 3; a++) vo[v + k].p[a] = (f32)p[a] * h->pos_scale[a] + h->pos_bias[a];
                    memcpy(vo[v + k].n, b + 8, 3);
                    vo[v + k].a = b[19];
                }
                memcpy(io + i, ix, q->index_count * sizeof *ix);
            }
            v += q->vertex_count;
            i += q->index_count;
        }
        nv = v, ni = i;
    }
    return t;
}

u32 osk_fx_trim(const OskFxTrim *t, const OskFxTrimList *l, const f32 eye[3], u16 *out) {
    const Vert *all = verts_of(t), *v = all + l->vertex_first;
    const u16 *ix = (const u16 *)(all + t->vertices) + l->index_first;
    _Alignas(8) u8 none[MAX_VERTS];
    const f32 e2 = l->edge > 0.f ? l->edge * l->edge : 0.f;
    u32 i = 0;
#if defined(__ARM_NEON)
    const float32x4_t vx = vdupq_n_f32(eye[0]), vy = vdupq_n_f32(eye[1]), vz = vdupq_n_f32(eye[2]);
    const uint32x4_t inner = vdupq_n_u32(l->beyond || !(l->edge > 0.f) ? 0u : ~0u), outer = vdupq_n_u32(l->beyond ? ~0u : 0u);
    for (; i + 4u <= l->vertices; i += 4u) {
        const float32x4x4_t f = vld4q_f32(v[i].p); /* x, y, z, the normal and the opacity in a word */
        const int32x4_t w = vreinterpretq_s32_f32(f.val[3]);
        const float32x4_t x = vsubq_f32(f.val[0], vx), y = vsubq_f32(f.val[1], vy), z = vsubq_f32(f.val[2], vz);
        const float32x4_t nx = vcvtq_f32_s32(vshrq_n_s32(vshlq_n_s32(w, 24), 24)), ny = vcvtq_f32_s32(vshrq_n_s32(vshlq_n_s32(w, 16), 24)),
                          nz = vcvtq_f32_s32(vshrq_n_s32(vshlq_n_s32(w, 8), 24));
        const float32x4_t dn = vmlaq_f32(vmlaq_f32(vmulq_f32(x, nx), y, ny), z, nz);
        const float32x4_t dd = vmlaq_f32(vmlaq_f32(vmulq_f32(x, x), y, y), z, z), nn = vmlaq_f32(vmlaq_f32(vmulq_f32(nx, nx), ny, ny), nz, nz);
        const float32x4_t lim = vmulq_n_f32(vmulq_f32(dd, nn), e2), d2 = vmulq_f32(dn, dn);
        const uint32x4_t clear = vceqq_u32(vshrq_n_u32(vreinterpretq_u32_s32(w), 24), vdupq_n_u32(0));
        const uint32x4_t r = vorrq_u32(clear, vorrq_u32(vandq_u32(vcgtq_f32(d2, lim), outer), vandq_u32(vcltq_f32(d2, lim), inner)));
        const uint8x8_t b = vmovn_u16(vcombine_u16(vmovn_u32(r), vmovn_u32(r)));
        vst1_lane_u32((uint32_t *)(void *)(none + i), vreinterpret_u32_u8(b), 0);
    }
#endif
    for (; i < l->vertices; i++) {
        const f32 d[3] = {v[i].p[0] - eye[0], v[i].p[1] - eye[1], v[i].p[2] - eye[2]};
        const f32 n[3] = {(f32)v[i].n[0], (f32)v[i].n[1], (f32)v[i].n[2]};
        const f32 dn = d[0] * n[0] + d[1] * n[1] + d[2] * n[2];
        const f32 lim = e2 * (d[0] * d[0] + d[1] * d[1] + d[2] * d[2]) * (n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
        none[i] = (!v[i].a || (l->beyond ? dn * dn > lim : l->edge > 0.f && dn * dn < lim)) ? 0xFFu : 0u;
    }
    u32 k = 0;
    for (i = 0; i < l->indices; i += 3u) {
        if (none[ix[i]] & none[ix[i + 1u]] & none[ix[i + 2u]]) continue;
        out[k] = ix[i], out[k + 1u] = ix[i + 1u], out[k + 2u] = ix[i + 2u];
        k += 3u;
    }
    return k;
}

u32 osk_fx_split(const OskFxTrim *t, const OskFxTrimList *l, const u16 *ix, u32 n, const f32 (*ball)[4], u32 balls, u16 *out) {
    const Vert *all = verts_of(t), *v = all + l->vertex_first;
    if (!ix) ix = (const u16 *)(all + t->vertices) + l->index_first;
    u16 *far = out + n;
    u32 k = 0, f = 0;
    for (u32 i = 0; i < n; i += 3u) {
        const f32 *a = v[ix[i]].p, *b = v[ix[i + 1u]].p, *c = v[ix[i + 2u]].p;
        int hit = 0;
        for (u32 q = 0; q < balls && !hit; q++) { /* the box around the triangle and the lamp's reach */
            f32 d2 = 0.0f;
            for (int x = 0; x < 3; x++) {
                const f32 ab = a[x] < b[x] ? a[x] : b[x], AB = a[x] < b[x] ? b[x] : a[x], lo = ab < c[x] ? ab : c[x], hi = AB > c[x] ? AB : c[x];
                const f32 p = ball[q][x], d = p < lo ? lo - p : p > hi ? p - hi : 0.0f;
                d2 += d * d;
            }
            hit = d2 <= ball[q][3] * ball[q][3];
        }
        u16 *o = hit ? out + k : far + f;
        o[0] = ix[i], o[1] = ix[i + 1u], o[2] = ix[i + 2u];
        if (hit) k += 3u;
        else f += 3u;
    }
    return k;
}
