/* The triangles of the cloud banks (world_clouds.c) that show nothing just now.
 *
 * Their opacity comes from a palette, looked up by the picture's opacity and the vertex's. Three quarters of what they cover has
 * none at all, and every one of those pixels costs as much as one that shows (two pictures read, one after the other). Which they are
 * changes only with the drift of the picture over the bank: a triangle is left out when no texel it can touch, now or until the picture
 * has moved by a texel, is dense enough to show at the highest vertex opacity it has. That is a quarter of what they cover, and
 * nothing of it would have changed the picture. What is left keeps its order. Pure logic. */
#ifndef OSK_ASSET_FX_CLEAR_H
#define OSK_ASSET_FX_CLEAR_H

#include <math.h>
#include <string.h>

#include <osk/mesh.h>
#include <osk/types.h>

typedef struct OskFxClearTri {
    s16 u0, v0, u1, v1; /* the box around its texture coordinates, 1 / OSK_FX_CLEAR_UV each, before the material's transform */
    u16 ix[3];
    u8 a, zero;         /* its highest vertex opacity */
} OskFxClearTri;
#define OSK_FX_CLEAR_UV 4096.f

typedef struct OskFxClear {
    u32 tris, clamp;    /* clamp: OSK_CLAMP_S, _T: beyond its edge the picture goes on as it is there, instead of beginning again */
    f32 umax;           /* the largest of its texture coordinates */
    f32 uv[4], k;       /* the transform (scale, offset) and the factor on the vertex opacity `show` holds for */
    u32 map;            /* the number of the map it was made with, 0 = none yet */
    u32 frame, now;     /* the renderer's: two lists by turns, `now` was written in that frame and is drawn until the next */
    u16 *ib[2];         /* NULL = no room asked for yet */
    u32 left;           /* triangles that show */
    /* OskFxClearTri tri[tris]; u32 show[(tris + 31) / 32]; */
} OskFxClear;
static inline OskFxClearTri *osk_fx_clear_tris(const OskFxClear *c) { return (OskFxClearTri *)(void *)(c + 1); }
static inline u32 *osk_fx_clear_show(const OskFxClear *c) { return (u32 *)(void *)(osk_fx_clear_tris(c) + c->tris); }
static inline u32 osk_fx_clear_bytes(u32 tris) { return (u32)(sizeof(OskFxClear) + tris * sizeof(OskFxClearTri) + (tris + 31u) / 32u * 4u); }

/* The picture's opacity that shows nothing (less than half of 1 / 255 out of the palette) at vertex opacities up to i / 32: of the
 * clouds' palette, the least of its levels 0 and 2. */
static inline u8 osk_fx_clear_most(f32 vertex) {
    static const u8 k[33] = {246, 217, 203, 193, 185, 178, 170, 166, 161, 157, 153, 149, 145, 142, 138, 135, 130, 127, 124, 121, 115, 110,
                             105, 99, 93, 87, 82, 74, 66, 58, 47, 31, 8};
    const f32 i = ceilf(vertex * 32.f);
    return k[i <= 0.f ? 0 : i >= 32.f ? 32 : (int)i];
}

/* most[y * w + x] = the highest of the 4 x 4 texels from x, y on, the picture repeating (sides are powers of two >= 4). `a`: w * h
 * opacities, spoilt. */
static inline void osk_fx_clear_map(u8 *a, u8 *most, u32 w, u32 h) {
#define OSK_FXC_MAX(p, q) ((p) > (q) ? (p) : (q))
    for (u32 y = 0; y < h; y++)
        for (u32 x = 0; x < w; x++) {
            const u8 *r = a + y * w;
            const u8 p = OSK_FXC_MAX(r[x], r[(x + 1u) & (w - 1u)]), q = OSK_FXC_MAX(r[(x + 2u) & (w - 1u)], r[(x + 3u) & (w - 1u)]);
            most[y * w + x] = OSK_FXC_MAX(p, q);
        }
    memcpy(a, most, (size_t)w * h);
    for (u32 y = 0; y < h; y++) {
        const u8 *r0 = a + y * w, *r1 = a + ((y + 1u) & (h - 1u)) * w, *r2 = a + ((y + 2u) & (h - 1u)) * w, *r3 = a + ((y + 3u) & (h - 1u)) * w;
        for (u32 x = 0; x < w; x++) {
            const u8 p = OSK_FXC_MAX(r0[x], r1[x]), q = OSK_FXC_MAX(r2[x], r3[x]);
            most[y * w + x] = OSK_FXC_MAX(p, q);
        }
    }
#undef OSK_FXC_MAX
}

/* Does what was worked out still hold for this transform and factor? */
static inline int osk_fx_clear_holds(const OskFxClear *c, u32 map, u32 w, u32 h, const f32 uv[4], f32 k) {
    if (c->map != map || k > c->k || k < c->k - 0.08f) return 0;
    const f32 du = fabsf(uv[0] - c->uv[0]) * c->umax + fabsf(uv[2] - c->uv[2]), dv = fabsf(uv[1] - c->uv[1]) * c->umax + fabsf(uv[3] - c->uv[3]);
    return du * (f32)w < 0.9f && dv * (f32)h < 0.9f;
}

/* uv: scale and offset of the texture coordinates; k: what the vertices' opacity is multiplied by at the most. */
static inline u32 osk_fx_clear_in(u32 x, u32 n) { return x < 1024u * n ? 0u : x >= 1025u * n ? n - 1u : x - 1024u * n; }
static inline void osk_fx_clear_update(OskFxClear *c, u32 map, const u8 *most, u32 w, u32 h, const f32 uv[4], f32 k) {
    const OskFxClearTri *t = osk_fx_clear_tris(c);
    u32 *show = osk_fx_clear_show(c), left = 0, word = 0;
    u8 lim[256];
    memcpy(c->uv, uv, sizeof c->uv);
    c->map = map, c->k = k + 0.02f;
    for (u32 i = 0; i < 256u; i++) lim[i] = osk_fx_clear_most((f32)i * (1.f / 255.f) * c->k);
    const f32 su = uv[0] * (f32)w / OSK_FX_CLEAR_UV, sv = uv[1] * (f32)h / OSK_FX_CLEAR_UV;
    const f32 ou = uv[2] * (f32)w + 1024.f * (f32)w - 1.5f, ov = uv[3] * (f32)h + 1024.f * (f32)h - 1.5f; /* (half a texel, the texel it may move) */
    const int whole = !(su > 0.f) || !(sv > 0.f) || !(fabsf(uv[2]) < 512.f) || !(fabsf(uv[3]) < 512.f);
    for (u32 i = 0; i < c->tris; i++) {
        int on = whole;
        if (!whole) {
            u32 x0 = (u32)((f32)t[i].u0 * su + ou), x1 = (u32)((f32)t[i].u1 * su + ou) + 3u; /* (the one beside it, the texel it may move) */
            u32 y0 = (u32)((f32)t[i].v0 * sv + ov), y1 = (u32)((f32)t[i].v1 * sv + ov) + 3u;
            if (c->clamp & OSK_CLAMP_S) x0 = osk_fx_clear_in(x0, w), x1 = osk_fx_clear_in(x1, w);
            if (c->clamp & OSK_CLAMP_T) y0 = osk_fx_clear_in(y0, h), y1 = osk_fx_clear_in(y1, h);
            const u8 l = lim[t[i].a];
            for (u32 y = y0; !on; y = y + 4u + 3u > y1 ? y1 - 3u : y + 4u) {
                const u8 *r = most + (y & (h - 1u)) * w;
                for (u32 x = x0; !on; x = x + 4u + 3u > x1 ? x1 - 3u : x + 4u) {
                    on = r[x & (w - 1u)] > l;
                    if (x + 3u >= x1) break;
                }
                if (y + 3u >= y1) break;
            }
        }
        word |= (u32)on << (i & 31u), left += (u32)on;
        if ((i & 31u) == 31u || i + 1u == c->tris) show[i >> 5] = word, word = 0;
    }
    c->left = left;
}

/* The triangles that show into out[left * 3]; returns the number of indices. */
static inline u32 osk_fx_clear_list(const OskFxClear *c, u16 *out) {
    const OskFxClearTri *t = osk_fx_clear_tris(c);
    const u32 *show = osk_fx_clear_show(c);
    u32 n = 0;
    for (u32 i = 0; i < c->tris; i++) {
        if (!(show[i >> 5] >> (i & 31u) & 1u)) continue;
        out[n] = t[i].ix[0], out[n + 1u] = t[i].ix[1], out[n + 2u] = t[i].ix[2];
        n += 3u;
    }
    return n;
}
#endif
