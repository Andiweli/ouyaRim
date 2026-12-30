/* The holes of distant houses (carved gables, fences, scaffolds). The game cuts them out by the alpha of their texture; the
 * converted blocks of distant objects (.bto) do not say so, and they came out as black plates. All that is small in a block is
 * one submesh with one texture, the houses as well as the rocks, so the few triangles (one in 60) that show a hole become a
 * submesh of their own, which is alpha-tested. The rest keeps its cheap program, its normal map and its snow per pixel: no
 * program for distant objects has those and the test.
 * No new data and no larger payload: the place for the longer tables comes from the coarsest detail level, which goes (the
 * finer reduced one is drawn in its place), only in blocks with holes. Anything unexpected leaves the block as it was. */
#ifndef OSK_ASSET_LOD_HOLES_H
#define OSK_ASSET_LOD_HOLES_H

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include <osk/mesh.h>
#include <osk/texture.h>

#include "gfx/gfx_meshlod.h"
#include "gfx/gfx_texlayout.h"

/* Where the texture `key` has holes: one bit per texel of its level of at most 128 x 128. */
#define OSK_HOLE_DIM 128u
#define OSK_HOLE_ALPHA 240u /* (the level's texels are means: any hole in them counts) */
typedef struct OskHoleMask {
    u64 key;
    u32 w, h;
    u8 bit[OSK_HOLE_DIM][OSK_HOLE_DIM / 8u];
} OskHoleMask;

/* The level to make it from. */
static inline u32 osk_hole_level(const OskTextureHeader *t) {
    u32 k = 0;
    while (k + 1u < t->mip_count && k + 1u < OSK_TEXTURE_MAX_MIPS && ((u32)t->width >> k > OSK_HOLE_DIM || (u32)t->height >> k > OSK_HOLE_DIM)) k++;
    return k;
}

/* `blocks`: that level's data. 1 = made. */
static inline int osk_hole_mask(OskHoleMask *m, u64 key, const OskTextureHeader *t, const u8 *blocks) {
    const u32 k = osk_hole_level(t), w = (u32)t->width >> k, h = (u32)t->height >> k;
    memset(m, 0, sizeof *m);
    if ((t->format != OSK_TEX_UBC2 && t->format != OSK_TEX_UBC3) || t->layout != OSK_TEX_LAYOUT_SWIZZLED || w < 4u || h < 4u || w > OSK_HOLE_DIM || h > OSK_HOLE_DIM)
        return 0;
    for (u32 y = 0; y < h; y++)
        for (u32 x = 0; x < w; x++) {
            const u8 *b = blocks + 16u * gfx_tl_swizzle_index(x / 4u, y / 4u, w / 4u, h / 4u);
            const u32 i = (y & 3u) * 4u + (x & 3u);
            u32 a;
            if (t->format == OSK_TEX_UBC2) a = ((b[i / 2u] >> (4u * (i & 1u))) & 15u) * 17u;
            else {
                const u32 at = 16u + 3u * i, c = (((u32)b[at / 8u] | (at / 8u < 7u ? (u32)b[at / 8u + 1u] << 8 : 0u)) >> (at & 7u)) & 7u, n = b[0] > b[1] ? 7u : 5u;
                a = c < 2u ? b[c] : c > n ? (c == 7u) * 255u : ((n + 1u - c) * b[0] + (c - 1u) * b[1]) / n;
            }
            if (a < OSK_HOLE_ALPHA) m->bit[y][x / 8u] |= (u8)(1u << (x & 7u));
        }
    m->key = key, m->w = w, m->h = h;
    return 1;
}

static inline f32 osk_hole_half(u16 v) { /* (no texture coordinate is infinite) */
    const u32 e = (v >> 10) & 31u;
    const f32 f = ldexpf((f32)((v & 1023u) | (e ? 1024u : 0u)), (int)(e ? e : 1u) - 25);
    return v & 0x8000u ? -f : f;
}

static inline int osk_hole_texel(f32 at, u32 n) { return at < 0.f ? 0 : at < (f32)n ? (int)at : (int)n - 1; }

/* Does the triangle with these corners (in texels of the mask) show a hole? Row by row, every texel it touches. */
static inline int osk_hole_shows(const OskHoleMask *m, const f32 p[3][2]) {
    const f32 in = 0.05f; /* a shape's edge lies on that of its neighbour in the texture */
    const f32 y0 = fminf(p[0][1], fminf(p[1][1], p[2][1])), y1 = fmaxf(p[0][1], fmaxf(p[1][1], p[2][1]));
    const int r0 = osk_hole_texel(y0 + in, m->h), r1 = osk_hole_texel(fmaxf(y1 - in, y0 + in), m->h);
    for (int r = r0; r <= r1; r++) {
        const f32 a = fmaxf((f32)r, y0), b = fminf((f32)r + 1.f, y1);
        f32 x0 = 1e9f, x1 = -1e9f;
        for (int e = 0; e < 3; e++) { /* the reach of this edge between a and b */
            const f32 *u = p[e], *v = p[(e + 1) % 3];
            if (u[1] > v[1]) { const f32 *t = u; u = v, v = t; }
            if (v[1] < a || u[1] > b) continue;
            const f32 d = v[1] - u[1], k = d > 1e-6f ? (v[0] - u[0]) / d : 0.f;
            const f32 xa = d > 1e-6f && a > u[1] ? u[0] + (a - u[1]) * k : u[0], xb = d > 1e-6f && b < v[1] ? u[0] + (b - u[1]) * k : v[0];
            x0 = fminf(x0, fminf(xa, xb)), x1 = fmaxf(x1, fmaxf(xa, xb));
        }
        if (x1 < x0) continue;
        const int c0 = osk_hole_texel(x0 + in, m->w), c1 = osk_hole_texel(fmaxf(x1 - in, x0 + in), m->w);
        for (int c = c0; c <= c1; c++)
            if (m->bit[r][c / 8] & (1u << (c & 7))) return 1;
    }
    return 0;
}

/* `pl` is the whole payload in writable memory, its materials as they are going to be. 1 = the holes are taken apart, 2 = the
 * whole submesh is tested (nothing else in it, or no detail level to make place). */
static inline int osk_lod_holes_split(const OskHoleMask *masks, u32 nmask, u8 *pl, u32 size) {
    enum { SUBS = 4, MATS = 4 };
    OskMeshHeader *h = (OskMeshHeader *)(void *)pl;
    if (!nmask || size < sizeof *h || h->magic != OSK_MESH_MAGIC || h->version != OSK_MESH_VERSION || h->vertex_format != OSK_VF_STATIC || h->vertex_stride < 16u ||
        (h->flags & ~(u32)(OSK_MESH_F_LODS | OSK_MESH_F_LODCELLS)) || h->reserved[1] || !h->submesh_count || h->submesh_count > SUBS || !h->material_count ||
        h->material_count > MATS || (u64)h->submesh_offset + h->submesh_count * sizeof(OskSubmesh) > size ||
        (u64)h->material_offset + h->material_count * sizeof(OskMaterial) > size || (u64)h->vertex_offset + (u64)h->vertex_count * h->vertex_stride > size)
        return 0;
    const u32 ns = h->submesh_count, nm = h->material_count;
    OskSubmesh sm[SUBS + 1];
    OskMaterial mt[MATS + 1];
    memcpy(sm, pl + h->submesh_offset, ns * sizeof *sm), memcpy(mt, pl + h->material_offset, nm * sizeof *mt);
    const OskHoleMask *mask = NULL;
    u32 s = 0;
    for (u32 i = 0; i < ns && !mask; i++) { /* the shapes of high detail (vertex colours) are rock with a texture of its own */
        if (sm[i].material >= nm) return 0;
        const OskMaterial *a = &mt[sm[i].material];
        if (a->shader_class != OSK_SHADER_LOD || (a->flags & (OSK_MAT_ALPHA_TEST | OSK_MAT_VERTEX_COLOR))) continue;
        for (u32 k = 0; k < nmask; k++)
            if (masks[k].key == a->diffuse_key) mask = &masks[k], s = i;
    }
    if (!mask) return 0;
    const OskMeshLodTable *lt = osk_meshlod_table(h, size);
    const OskMeshCellRange *cells = osk_mesh_cell_table(h, size);
    if (((h->flags & OSK_MESH_F_LODS) && !lt) || ((h->flags & OSK_MESH_F_LODCELLS) && !cells)) return 0;
    const u32 levels = lt ? lt->level_count : 0u, keep = levels > 1u ? 2u : 1u; /* lists that stay: the full one and the finer reduced one */
    OskMeshLodRange lr[2 * SUBS + 2];
    if (lt) memcpy(lr, osk_meshlod_ranges(lt), levels * ns * sizeof *lr);
    const u32 nv = sm[s].vertex_count, room = (size - h->index_offset) / 2u;
    if (h->index_offset > size || (u64)sm[s].vertex_first + nv > h->vertex_count) return 0;

    /* which corners' triangles show a hole */
    u32 first[2] = {sm[s].index_first, lt ? lr[s].index_first : 0u}, count[2] = {sm[s].index_count, lt ? lr[s].index_count : 0u}, holed[2] = {0, 0};
    u16 *ib = (u16 *)(void *)(pl + h->index_offset);
    for (u32 l = 0; l < keep; l++)
        if ((u64)first[l] + count[l] > room || count[l] % 3u) return 0;
    const u32 most = count[0] > count[1] && keep > 1u ? count[0] : keep > 1u ? count[1] : count[0];
    f32(*uv)[2] = (f32(*)[2])malloc((size_t)nv * sizeof *uv + (size_t)most * 2u + (count[0] + count[1]) / 3u + 4u);
    if (!uv) return 0;
    u16 *tmp = (u16 *)(void *)(uv + nv);
    u8 *is[2] = {(u8 *)(tmp + most), (u8 *)(tmp + most) + count[0] / 3u};
    const u8 *vb = pl + h->vertex_offset + (size_t)sm[s].vertex_first * h->vertex_stride + 12u;
    for (u32 v = 0; v < nv; v++) {
        u16 q[2];
        memcpy(q, vb + (size_t)v * h->vertex_stride, sizeof q);
        uv[v][0] = osk_hole_half(q[0]) * (f32)mask->w, uv[v][1] = osk_hole_half(q[1]) * (f32)mask->h;
    }
    for (u32 l = 0; l < keep; l++)
        for (u32 t = 0; t < count[l] / 3u; t++) {
            const u16 *i = ib + first[l] + t * 3u;
            if (i[0] >= nv || i[1] >= nv || i[2] >= nv) { free(uv); return 0; }
            const f32 p[3][2] = {{uv[i[0]][0], uv[i[0]][1]}, {uv[i[1]][0], uv[i[1]][1]}, {uv[i[2]][0], uv[i[2]][1]}};
            is[l][t] = (u8)osk_hole_shows(mask, p);
            holed[l] += is[l][t] * 3u;
        }

    /* the lists of the coarsest level have to be the last ones, and long enough for the new tables */
    u32 used = 0;
    int fits = keep == 2u && holed[0] < count[0];
    for (u32 l = 0; l < keep; l++)
        for (u32 i = 0; i < ns; i++) {
            const u32 end = l ? lr[i].index_first + lr[i].index_count : sm[i].index_first + sm[i].index_count;
            if (end > used) used = end;
        }
    for (u32 i = 0; i < ns && keep == 2u; i++)
        if (lr[ns + i].index_count && lr[ns + i].index_first < used) fits = 0;
    const u32 sub_at = (h->index_offset + used * 2u + 15u) & ~15u, mat_at = (u32)(sub_at + (ns + 1u) * sizeof *sm + 15u) & ~15u;
    const u32 lod_at = (u32)(mat_at + (nm + 1u) * sizeof *mt + 15u) & ~15u, cell_at = (u32)(lod_at + sizeof *lt + (ns + 1u) * sizeof *lr + 15u) & ~15u;
    if (cell_at + (cells ? 2u * (ns + 1u) * sizeof *cells : 0u) > size) fits = 0;

    OskMaterial cut = mt[sm[s].material];
    cut.flags = (cut.flags & ~(u32)(OSK_MAT_MODEL_SPACE_NORMALS | OSK_MAT_NORMAL_MAP)) | OSK_MAT_ALPHA_TEST;
    cut.normal_key = 0, cut.alpha_ref = 128;
    if (!holed[0] || !fits) {
        free(uv);
        if (holed[0] * 4u < count[0] || !holed[0]) return 0;
        memcpy(pl + h->material_offset + sm[s].material * sizeof cut, &cut, sizeof cut);
        return 2;
    }

    /* each list anew: what is whole, then what has holes, both in the order of the cells */
    OskMeshCellRange cr[2 * (SUBS + 1)];
    for (u32 l = 0; l < 2u; l++) {
        const OskMeshCellRange *from = cells ? &cells[l * ns] : NULL;
        for (u32 i = 0; from && i < ns; i++) cr[l * (ns + 1u) + i] = from[i];
        u32 at = 0;
        for (u32 w = 0; w < 2u; w++) {
            OskMeshCellRange *to = &cr[l * (ns + 1u) + (w ? ns : s)];
            for (u32 c = 0; c < (from ? OSK_MESH_LOD_CELLS : 1u); c++) {
                const u32 a = from ? from[s].offsets[c] - first[l] : 0u, b = from ? from[s].offsets[c + 1u] - first[l] : count[l];
                to->offsets[c] = first[l] + at;
                for (u32 i = a; i < b; i += 3u)
                    if (is[l][i / 3u] == w) memcpy(tmp + at, ib + first[l] + i, 6u), at += 3u;
            }
            to->offsets[OSK_MESH_LOD_CELLS] = first[l] + at;
        }
        memcpy(ib + first[l], tmp, (size_t)count[l] * 2u);
    }
    free(uv);
    sm[ns] = sm[s], sm[ns].material = (u16)nm, mt[nm] = cut;
    sm[ns].index_first += count[0] - holed[0], sm[ns].index_count = holed[0], sm[s].index_count -= holed[0];
    lr[ns].index_first = first[1] + count[1] - holed[1], lr[ns].index_count = holed[1], lr[s].index_count -= holed[1];
    OskMeshLodTable nt;
    memset(&nt, 0, sizeof nt);
    nt.magic = OSK_MESH_LOD_MAGIC, nt.level_count = 1, nt.submesh_count = (u16)(ns + 1u), nt.error[0] = lt->error[0], nt.reserved[0] = cells ? cell_at : 0u;
    memcpy(pl + sub_at, sm, (ns + 1u) * sizeof *sm), memcpy(pl + mat_at, mt, (nm + 1u) * sizeof *mt);
    memcpy(pl + lod_at, &nt, sizeof nt), memcpy(pl + lod_at + sizeof nt, lr, (ns + 1u) * sizeof *lr);
    if (cells) memcpy(pl + cell_at, cr, 2u * (ns + 1u) * sizeof *cr);
    h->submesh_offset = sub_at, h->material_offset = mat_at, h->reserved[0] = lod_at;
    h->submesh_count = (u16)(ns + 1u), h->material_count = (u16)(nm + 1u);
    return 1;
}

#endif /* OSK_ASSET_LOD_HOLES_H */
