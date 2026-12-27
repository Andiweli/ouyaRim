/* See mesh_brim.h. */
#include "asset/mesh_brim.h"

#include <stdlib.h>
#include <string.h>

#include "gfx/gfx_meshlod.h"

#define NONE 0xFFFFFFFFu
#define WAY_MAX 256u /* corners left out between two that stayed */

typedef struct Edge { /* an edge between two places, from a to b as its first triangle goes round */
    u32 a, b;         /* a = NONE: free */
    u32 n;            /* triangles at it */
    u32 sub, tri;     /* that triangle: its first index */
    u16 ia, ib;       /* its vertices there */
    u32 has;          /* the last level (from 1) this edge was given back to */
} Edge;
typedef struct Brim {
    const OskMeshHeader *h;
    const OskSubmesh *sm;
    const u8 *vb;
    const u16 *ib;
    u32 nv, bits;
    u32 *place;       /* vertex -> the first vertex at the same place, which stands for the place */
    u32 *next;        /* the next vertex at the same place */
    Edge *full, *lev; /* 1 << bits each */
    u32 (*open)[2];   /* place -> its two open edges in the full mesh */
    u8 *nopen, *stays;
    u8 *skip;         /* submeshes that take no part */
    u16 *out;
    u32 n, cap;
} Brim;

static inline u32 hash2(u32 a, u32 b) { return (a * 0x9E3779B1u) ^ (b * 0x85EBCA77u + (a >> 7)); }

static Edge *edge_at(Edge *t, u32 bits, u32 a, u32 b) {
    const u32 mask = (1u << bits) - 1u, lo = a < b ? a : b, hi = a < b ? b : a;
    u32 i = (hash2(lo, hi) * 2654435761u) >> (32u - bits);
    while (t[i].a != NONE && !((t[i].a == a && t[i].b == b) || (t[i].a == b && t[i].b == a))) i = (i + 1u) & mask;
    return &t[i];
}

static void edges(const Brim *B, Edge *t, const OskMeshLodRange *lr) {
    for (u32 i = 0; i < 1u << B->bits; i++) t[i].a = NONE;
    for (u32 s = 0; s < B->h->submesh_count; s++) {
        if (B->skip[s]) continue;
        const u16 *ix = B->ib + (lr ? lr[s].index_first : B->sm[s].index_first);
        const u32 n = lr ? lr[s].index_count : B->sm[s].index_count, v0 = B->sm[s].vertex_first;
        for (u32 i = 0; i + 2u < n; i += 3u)
            for (u32 k = 0; k < 3u; k++) {
                const u16 ia = ix[i + k], ib = ix[i + (k + 1u) % 3u];
                const u32 a = B->place[v0 + ia], b = B->place[v0 + ib];
                if (a == b) continue;
                Edge *e = edge_at(t, B->bits, a, b);
                if (e->a == NONE) *e = (Edge){a, b, 0, s, (u32)(ix - B->ib) + i, ia, ib, 0};
                e->n++;
            }
    }
}

static int places(Brim *B) { /* vertices at one place: texture and normal borders split them */
    u32 bits = 6;
    while (1u << bits < B->nv * 2u) bits++;
    const u32 mask = (1u << bits) - 1u, stride = B->h->vertex_stride;
    u32 *t = (u32 *)malloc(4u << bits);
    if (!t) return 0;
    memset(t, 0xFF, 4u << bits);
    for (u32 v = 0; v < B->nv; v++) {
        u16 p[3], q[3];
        memcpy(p, B->vb + (size_t)v * stride, sizeof p);
        u32 i = (hash2(p[0] | (u32)p[1] << 16, p[2]) * 2654435761u) >> (32u - bits);
        for (; t[i] != NONE; i = (i + 1u) & mask) {
            memcpy(q, B->vb + (size_t)t[i] * stride, sizeof q);
            if (p[0] == q[0] && p[1] == q[1] && p[2] == q[2]) break;
        }
        B->next[v] = NONE;
        if (t[i] == NONE) { t[i] = B->place[v] = v; continue; }
        B->place[v] = t[i];
        B->next[v] = B->next[t[i]], B->next[t[i]] = v;
    }
    free(t);
    return 1;
}

/* the vertex a submesh has at a place, or NONE */
static u32 vertex_of(const Brim *B, u32 place, u32 sub) {
    const u32 first = B->sm[sub].vertex_first, n = B->sm[sub].vertex_count;
    for (u32 v = place; v != NONE; v = B->next[v])
        if (v - first < n) return v - first;
    return NONE;
}

static int put(Brim *B, u16 a, u16 b, u16 c, int both) {
    if (B->n + 6u > B->cap) {
        const u32 cap = B->cap ? B->cap * 2u : 384u;
        u16 *o = (u16 *)realloc(B->out, cap * 2u);
        if (!o) return 0;
        B->out = o, B->cap = cap;
    }
    u16 *o = B->out + B->n;
    o[0] = a, o[1] = b, o[2] = c, o[3] = a, o[4] = c, o[5] = b;
    B->n += both ? 6u : 3u;
    return 1;
}

/* the full mesh's open edges from place a, starting with edge `at`, to the next corner the level still has */
static u32 way(const Brim *B, u32 a, u32 at, u32 b, u32 *w) {
    u32 n = 0;
    for (;;) {
        const Edge *e = &B->full[at];
        const u32 to = e->a == a ? e->b : e->a;
        if (n == WAY_MAX) return 0;
        w[n++] = at;
        if (to == b) return n;
        if (B->stays[to] || B->nopen[to] != 2u) return 0;
        at = B->open[to][0] == at ? B->open[to][1] : B->open[to][0];
        a = to;
    }
}

static int level(Brim *B, u32 lv, u32 sub) {
    u32 w[2][WAY_MAX];
    /* from each new straight edge a fan to the corners it left out, seen from both sides: they may lie to either side of it */
    for (u32 i = 0; i < 1u << B->bits; i++) {
        const Edge *l = &B->lev[i];
        if (l->a == NONE || l->n != 1u || edge_at(B->full, B->bits, l->a, l->b)->a != NONE) continue;
        u32 n = 0, k = 0;
        for (u32 d = 0; d < 2u && d < B->nopen[l->a]; d++) {
            const u32 m = way(B, l->a, B->open[l->a][d], l->b, w[d]);
            if (m && (!n || m < n)) n = m, k = d;
        }
        for (u32 j = 0; j < n; j++) {
            Edge *e = &B->full[w[k][j]];
            if (e->sub != sub) continue;
            u32 tip = vertex_of(B, l->b, sub);
            if (tip == NONE && e->a != l->a && e->b != l->a) tip = vertex_of(B, l->a, sub);
            if (tip == NONE) continue;
            if (e->a != l->b && e->b != l->b && !put(B, (u16)tip, e->ia, e->ib, 1)) return 0;
            if (n > 1u) e->has = lv; /* (the last one is a side of the fan) */
        }
    }
    /* where the level's edge went another way: the full mesh's triangle at the edge */
    for (u32 i = 0; i < 1u << B->bits; i++) {
        Edge *e = &B->full[i];
        if (e->a == NONE || e->n != 1u || e->sub != sub || e->has == lv || edge_at(B->lev, B->bits, e->a, e->b)->a != NONE) continue;
        const u16 *t = B->ib + e->tri;
        if (!put(B, t[0], t[1], t[2], 0)) return 0;
        for (u32 k = 0; k < 3u; k++) {
            const u32 v0 = B->sm[sub].vertex_first, a = B->place[v0 + t[k]], b = B->place[v0 + t[(k + 1u) % 3u]];
            if (a != b) edge_at(B->full, B->bits, a, b)->has = lv;
        }
    }
    return 1;
}

OskMeshBrim *osk_mesh_brim_build(const void *payload, u32 size) {
    const u8 *pl = (const u8 *)payload;
    const OskMeshHeader *h = (const OskMeshHeader *)payload;
    if (size < sizeof *h || h->magic != OSK_MESH_MAGIC || h->version != OSK_MESH_VERSION || !h->submesh_count ||
        (h->vertex_format != OSK_VF_STATIC && h->vertex_format != OSK_VF_STATIC_NM) || h->vertex_stride < 8u ||
        (u64)h->submesh_offset + (u64)h->submesh_count * sizeof(OskSubmesh) > size ||
        (u64)h->material_offset + (u64)h->material_count * sizeof(OskMaterial) > size ||
        (u64)h->vertex_offset + (u64)h->vertex_count * h->vertex_stride > size || (h->index_offset & 1u) || osk_mesh_cell_table(h, size))
        return NULL;
    const OskMeshLodTable *lt = osk_meshlod_table(h, size);
    const OskMeshLodRange *lr = lt ? osk_meshlod_ranges(lt) : NULL;
    if (!lt || !lt->level_count) return NULL;
    const u32 ns = h->submesh_count, nl = lt->level_count;
    const OskMaterial *mt = (const OskMaterial *)(pl + h->material_offset);
    Brim B = {.h = h, .sm = (const OskSubmesh *)(pl + h->submesh_offset), .vb = pl + h->vertex_offset, .ib = (const u16 *)(pl + h->index_offset), .nv = h->vertex_count};
    OskMeshBrim *r = NULL;
    OskMeshLodRange *rg = (OskMeshLodRange *)calloc((size_t)nl * ns, sizeof *rg);
    B.skip = (u8 *)calloc(ns, 1);
    if (!rg || !B.skip) goto done;
    u32 total = 0;
    for (u32 s = 0; s < ns; s++) {
        const OskSubmesh *m = &B.sm[s];
        if ((u64)m->vertex_first + m->vertex_count > h->vertex_count) goto done;
        for (u32 l = 0; l <= nl; l++) {
            const u32 first = l ? lr[(l - 1u) * ns + s].index_first : m->index_first, n = l ? lr[(l - 1u) * ns + s].index_count : m->index_count;
            if ((u64)h->index_offset + ((u64)first + n) * 2u > size) goto done;
            for (u32 i = 0; i < n; i++)
                if (B.ib[first + i] >= m->vertex_count) goto done;
        }
        B.skip[s] = m->material >= h->material_count || mt[m->material].shader_class == OSK_SHADER_LOD ||
                    (mt[m->material].flags & (OSK_MAT_ALPHA_TEST | OSK_MAT_ALPHA_BLEND | OSK_MAT_EFFECT | OSK_MAT_WATER | OSK_MAT_TREE_ANIM));
        if (!B.skip[s]) total += m->index_count;
    }
    if (!total) goto done;
    B.bits = 6;
    while (1u << B.bits < total + total / 4u) B.bits++; /* a closed mesh has half as many edges as indices, loose triangles as many */
    B.place = (u32 *)malloc((size_t)B.nv * 4u), B.next = (u32 *)malloc((size_t)B.nv * 4u);
    B.full = (Edge *)malloc(sizeof(Edge) << B.bits), B.lev = (Edge *)malloc(sizeof(Edge) << B.bits);
    B.open = (u32(*)[2])malloc((size_t)B.nv * 8u);
    B.nopen = (u8 *)calloc(B.nv, 1), B.stays = (u8 *)malloc(B.nv);
    if (!B.place || !B.next || !B.full || !B.lev || !B.open || !B.nopen || !B.stays || !places(&B)) goto done;
    edges(&B, B.full, NULL);
    u32 any = 0;
    for (u32 i = 0; i < 1u << B.bits; i++) {
        const Edge *e = &B.full[i];
        if (e->a == NONE || e->n != 1u) continue;
        any = 1;
        for (u32 k = 0; k < 2u; k++) {
            const u32 p = k ? e->b : e->a;
            if (B.nopen[p] < 2u) B.open[p][B.nopen[p]] = i;
            if (B.nopen[p] < 255u) B.nopen[p]++;
        }
    }
    for (u32 l = 0; any && l < nl; l++) {
        edges(&B, B.lev, &lr[l * ns]);
        memset(B.stays, 0, B.nv);
        for (u32 i = 0; i < 1u << B.bits; i++)
            if (B.lev[i].a != NONE && B.lev[i].n == 1u) B.stays[B.lev[i].a] = B.stays[B.lev[i].b] = 1;
        for (u32 s = 0; s < ns; s++) {
            rg[l * ns + s].index_first = B.n;
            if (!B.skip[s] && !level(&B, l + 1u, s)) goto done;
            rg[l * ns + s].index_count = B.n - rg[l * ns + s].index_first;
        }
    }
    if (!B.n) goto done;
    r = (OskMeshBrim *)malloc(sizeof *r + (size_t)nl * ns * sizeof *rg + B.n * 2u);
    if (!r) goto done;
    *r = (OskMeshBrim){B.n, (u16)ns, (u16)nl};
    memcpy(r + 1, rg, (size_t)nl * ns * sizeof *rg);
    memcpy((u8 *)(r + 1) + (size_t)nl * ns * sizeof *rg, B.out, B.n * 2u);
done:
    free(rg), free(B.skip), free(B.place), free(B.next), free(B.full), free(B.lev), free(B.open), free(B.nopen), free(B.stays), free(B.out);
    return r;
}
