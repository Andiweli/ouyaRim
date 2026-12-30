/* See mesh_brim.h. */
#include "asset/mesh_brim.h"

#include <stdlib.h>
#include <string.h>

#include "gfx/gfx_meshlod.h"

#define NONE 0xFFFFFFFFu
#define BRIM_THIN (1.0f / 32.0f) /* of what the level is off by: a level that is off by 2 pixels leaves gaps of 0.06 at most */
#define WAY_MAX 256u /* corners left out between two that stayed */

typedef struct Edge { /* between two places, from a to b as its first triangle goes round */
    u32 a, b;
    u32 n;            /* triangles at it */
    u32 tri;          /* that triangle: its first index */
    u16 ia, ib, sub;  /* its vertices there, its submesh */
    u16 has;          /* the last level (from 1) this edge was given back to */
    u16 fan, tip;     /* the last level that gets a triangle from this edge to that vertex */
} Edge;
typedef struct Edges {
    Edge *e;
    u32 n, bits;
    u32 *slot;        /* 1 << bits: which edge, NONE = free */
} Edges;
typedef struct Brim {
    const OskMeshHeader *h;
    const OskSubmesh *sm;
    const u8 *vb;
    const u16 *ib;
    u8 *skip;         /* submeshes that take no part */
    /* the full mesh's edges between vertices: those of vertex v of submesh s and a later one, to[at[v] .. at[v + 1]) with
     * at = B->at + at0[s], and the number of triangles at each */
    u32 *at0, *at;
    u16 *to;
    u8 *tris;
    u32 *place;       /* vertex -> the first vertex at the same place, which stands for the place; NONE = not at an open edge */
    u32 *next;        /* the next vertex at the same place */
    u32 (*open)[2];   /* place -> its two open edges */
    u8 *nopen, *stays;
    Edges full, lev;
} Brim;

static inline u32 hash2(u32 a, u32 b) { return ((a * 0x9E3779B1u) ^ (b * 0x85EBCA77u + (a >> 7))) * 2654435761u; }

static int edges_new(Edges *t, u32 cap) {
    free(t->e), free(t->slot);
    for (t->bits = 4; 1u << t->bits < cap * 2u; t->bits++) {}
    t->n = 0;
    t->e = (Edge *)malloc((cap ? cap : 1u) * sizeof(Edge)), t->slot = (u32 *)malloc(4u << t->bits);
    if (t->slot) memset(t->slot, 0xFF, 4u << t->bits);
    return t->e && t->slot;
}

static u32 *edge_slot(const Edges *t, u32 a, u32 b) {
    const u32 mask = (1u << t->bits) - 1u;
    for (u32 i = (a < b ? hash2(a, b) : hash2(b, a)) >> (32u - t->bits);; i = (i + 1u) & mask) {
        if (t->slot[i] == NONE) return &t->slot[i];
        const Edge *e = &t->e[t->slot[i]];
        if ((e->a == a && e->b == b) || (e->a == b && e->b == a)) return &t->slot[i];
    }
}

static inline Edge *edge_at(const Edges *t, u32 a, u32 b) {
    const u32 i = *edge_slot(t, a, b);
    return i == NONE ? NULL : &t->e[i];
}

static void edge_add(Edges *t, u32 a, u32 b, u32 sub, u32 tri, u16 ia, u16 ib) {
    u32 *s = edge_slot(t, a, b);
    if (*s == NONE) *s = t->n, t->e[t->n++] = (Edge){a, b, 0, tri, ia, ib, (u16)sub, 0, 0, 0};
    t->e[*s].n++;
}

/* The triangles at the edge between two vertices of a submesh. */
static u32 tris_at(const Brim *B, u32 sub, u32 a, u32 b) {
    const u32 *at = B->at + B->at0[sub], lo = a < b ? a : b, hi = a < b ? b : a;
    for (u32 j = at[lo]; j < at[lo + 1u] && B->tris[j]; j++)
        if (B->to[j] == hi) return B->tris[j];
    return 0;
}

static void count_tris(Brim *B, u32 sub, u32 base) {
    const OskSubmesh *m = &B->sm[sub];
    const u16 *ix = B->ib + m->index_first;
    u32 *at = B->at + B->at0[sub];
    for (u32 i = 0; i + 2u < m->index_count; i += 3u)
        for (u32 k = 0; k < 3u; k++) {
            const u32 a = ix[i + k], b = ix[i + (k + 1u) % 3u];
            at[(a < b ? a : b) + 1u]++;
        }
    at[0] = base;
    for (u32 v = 0; v < m->vertex_count; v++) at[v + 1u] += at[v];
    for (u32 i = 0; i + 2u < m->index_count; i += 3u)
        for (u32 k = 0; k < 3u; k++) {
            const u32 a = ix[i + k], b = ix[i + (k + 1u) % 3u], hi = a < b ? b : a;
            u32 j = at[a < b ? a : b];
            while (B->tris[j] && B->to[j] != hi) j++;
            B->to[j] = (u16)hi;
            if (B->tris[j] < 255u) B->tris[j]++;
        }
}

/* The full mesh's open edges, and those that only a border of the texture or of the shading splits. */
static int full_edges(Brim *B, u32 indices) {
    u32 n = 0;
    for (u32 i = 0; i < indices; i++) n += B->tris[i] == 1u;
    u32 bits = 6;
    while (1u << bits < n * 2u && 1u << bits < B->h->vertex_count * 2u) bits++;
    const u32 mask = (1u << bits) - 1u, stride = B->h->vertex_stride;
    u32 *t = (u32 *)malloc(4u << bits); /* place -> its first vertex */
    if (!t || !edges_new(&B->full, n)) {
        free(t);
        return 0;
    }
    memset(t, 0xFF, 4u << bits);
    for (u32 s = 0; s < B->h->submesh_count; s++) {
        if (B->skip[s]) continue;
        const u32 v0 = B->sm[s].vertex_first, first = B->sm[s].index_first;
        const u16 *ix = B->ib + first;
        for (u32 i = 0; i + 2u < B->sm[s].index_count; i += 3u)
            for (u32 k = 0; k < 3u; k++) {
                const u16 ends[2] = {ix[i + k], ix[i + (k + 1u) % 3u]};
                if (tris_at(B, s, ends[0], ends[1]) != 1u) continue;
                for (u32 q = 0; q < 2u; q++) {
                    const u32 v = v0 + ends[q];
                    if (B->place[v] != NONE) continue;
                    u16 p[3];
                    memcpy(p, B->vb + (size_t)v * stride, sizeof p);
                    u32 j = hash2(p[0] | (u32)p[1] << 16, p[2]) >> (32u - bits);
                    while (t[j] != NONE && memcmp(B->vb + (size_t)t[j] * stride, p, sizeof p)) j = (j + 1u) & mask;
                    if (t[j] == NONE) { t[j] = B->place[v] = v, B->next[v] = NONE; continue; }
                    B->place[v] = t[j];
                    B->next[v] = B->next[t[j]], B->next[t[j]] = v;
                }
                const u32 a = B->place[v0 + ends[0]], b = B->place[v0 + ends[1]];
                if (a != b) edge_add(&B->full, a, b, s, first + i, ends[0], ends[1]);
            }
    }
    free(t);
    return 1;
}

/* A level's edges between places at the full mesh's open edges, into B->lev (or only their number). */
static u32 level_edges(Brim *B, const OskMeshLodRange *lr, int count) {
    u32 n = 0;
    for (u32 s = 0; s < B->h->submesh_count; s++) {
        if (B->skip[s]) continue;
        const u16 *ix = B->ib + lr[s].index_first;
        const u32 *place = B->place + B->sm[s].vertex_first;
        for (u32 i = 0; i + 2u < lr[s].index_count; i += 3u) {
            const u32 p[3] = {place[ix[i]], place[ix[i + 1u]], place[ix[i + 2u]]};
            if ((p[0] == NONE) + (p[1] == NONE) + (p[2] == NONE) > 1) continue;
            for (u32 k = 0; k < 3u; k++) {
                const u32 k1 = (k + 1u) % 3u;
                if (p[k] == NONE || p[k1] == NONE || p[k] == p[k1]) continue;
                if (count) n++;
                else edge_add(&B->lev, p[k], p[k1], s, lr[s].index_first + i, ix[i + k], ix[i + k1]);
            }
        }
    }
    return n;
}

/* the vertex a submesh has at a place, or NONE */
static u32 vertex_of(const Brim *B, u32 place, u32 sub) {
    const u32 first = B->sm[sub].vertex_first, n = B->sm[sub].vertex_count;
    for (u32 v = place; v != NONE; v = B->next[v])
        if (v - first < n) return v - first;
    return NONE;
}

/* the full mesh's open edges from place a, starting with edge `at`, to the next corner the level still has */
static u32 way(const Brim *B, u32 a, u32 at, u32 b, u32 *w) {
    u32 n = 0;
    for (;;) {
        const Edge *e = &B->full.e[at];
        const u32 to = e->a == a ? e->b : e->a;
        if (n == WAY_MAX) return 0;
        w[n++] = at;
        if (to == b) return n;
        if (B->stays[to] || B->nopen[to] != 2u) return 0;
        at = B->open[to][0] == at ? B->open[to][1] : B->open[to][0];
        a = to;
    }
}

/* From each new straight edge of a level a fan to the corners it left out. */
static void fans(Brim *B, u16 lv) {
    u32 w[2][WAY_MAX];
    for (u32 i = 0; i < B->lev.n; i++) {
        const Edge *l = &B->lev.e[i];
        if (l->n != 1u || edge_at(&B->full, l->a, l->b) || tris_at(B, l->sub, l->ia, l->ib)) continue;
        u32 n = 0, k = 0;
        for (u32 d = 0; d < 2u && d < B->nopen[l->a]; d++) {
            const u32 m = way(B, l->a, B->open[l->a][d], l->b, w[d]);
            if (m && (!n || m < n)) n = m, k = d;
        }
        for (u32 j = 0; j < n; j++) {
            Edge *e = &B->full.e[w[k][j]];
            u32 tip = vertex_of(B, l->b, e->sub);
            if (tip == NONE && e->a != l->a && e->b != l->a) tip = vertex_of(B, l->a, e->sub);
            if (tip == NONE) continue;
            if (e->a != l->b && e->b != l->b) e->fan = lv, e->tip = (u16)tip;
            else if (!j || B->full.e[w[k][j - 1u]].sub != e->sub) continue;
            e->has = lv; /* (the last one is a side of the fan) */
        }
    }
}

static void corner(const Brim *B, u32 sub, u32 v, f32 out[3]) {
    s16 q[3];
    memcpy(q, B->vb + (size_t)(B->sm[sub].vertex_first + v) * B->h->vertex_stride, sizeof q);
    for (int a = 0; a < 3; a++) out[a] = (f32)q[a] * B->h->pos_scale[a];
}

/* n = the normal of triangle a, b, c, as long as twice its area. Returns its longest edge squared. */
static f32 normal(const f32 a[3], const f32 b[3], const f32 c[3], f32 n[3]) {
    const f32 u[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]}, v[3] = {c[0] - a[0], c[1] - a[1], c[2] - a[2]};
    const f32 w[3] = {c[0] - b[0], c[1] - b[1], c[2] - b[2]};
    const f32 uu = u[0] * u[0] + u[1] * u[1] + u[2] * u[2], vv = v[0] * v[0] + v[1] * v[1] + v[2] * v[2], ww = w[0] * w[0] + w[1] * w[1] + w[2] * w[2];
    n[0] = u[1] * v[2] - u[2] * v[1], n[1] = u[2] * v[0] - u[0] * v[2], n[2] = u[0] * v[1] - u[1] * v[0];
    return uu > vv ? (uu > ww ? uu : ww) : (vv > ww ? vv : ww);
}

/* Up to `most` corners along the open edges from place p, coming over edge `at`, into out. */
static u32 along(const Brim *B, u32 p, u32 at, u32 most, f32 out[][3]) {
    u32 n = 0;
    while (n < most && B->nopen[p] == 2u) {
        at = B->open[p][0] == at ? B->open[p][1] : B->open[p][0];
        const Edge *e = &B->full.e[at];
        const u32 to = e->a == p ? e->b : e->a;
        corner(B, e->sub, to == e->a ? e->ia : e->ib, out[n++]);
        p = to;
    }
    return n;
}

/* Do these corners lie in one plane, whichever way it is turned? */
static int in_plane(f32 (*p)[3], u32 c, f32 off) {
    f32 n[3] = {0.f, 0.f, 0.f}, most = 0.f;
    for (u32 i = 1; i < c; i++)
        for (u32 j = i + 1u; j < c; j++) {
            f32 m[3];
            normal(p[0], p[i], p[j], m);
            const f32 l = m[0] * m[0] + m[1] * m[1] + m[2] * m[2];
            if (l > most) most = l, memcpy(n, m, sizeof n);
        }
    for (u32 i = 1; i < c; i++) {
        const f32 d = n[0] * (p[i][0] - p[0][0]) + n[1] * (p[i][1] - p[0][1]) + n[2] * (p[i][2] - p[0][2]);
        if (d * d > off * off * most) return 0;
    }
    return 1;
}

/* Can another piece meet this one along open edge e? The pieces of walls, floors and caves end in a plane there. The hem of a
 * mountain or a rock goes up and down and in and out, nothing fits it, and it is half of its triangles: a brim there doubled every
 * mountain in sight. So: does e lie in one plane with JOINT_EDGES of the edges beside it (before it, after it or around it: a
 * piece has corners)? */
#define JOINT_EDGES 5u
static int joint(const Brim *B, const Edge *e) {
    f32 back[JOINT_EDGES][3], p[2u + 2u * JOINT_EDGES][3];
    const u32 at = (u32)(e - B->full.e), before = along(B, e->a, at, JOINT_EDGES, back);
    for (u32 i = 0; i < before; i++) memcpy(p[before - 1u - i], back[i], sizeof p[0]);
    corner(B, e->sub, e->ia, p[before]), corner(B, e->sub, e->ib, p[before + 1u]);
    const u32 c = before + 2u + along(B, e->b, at, JOINT_EDGES, p + before + 2u), many = c < JOINT_EDGES + 2u ? c : JOINT_EDGES + 2u;
    const f32 off = 1.0f + 2.0f * (B->h->pos_scale[0] + B->h->pos_scale[1] + B->h->pos_scale[2]); /* units: the rounding here, and the modeller's */
    for (u32 i = 0; i + many <= c; i++)
        if (in_plane(p + i, many, off)) return 1;
    return 0;
}

/* What edge e of the full mesh adds to a level: a fan's triangle, or, where the level's edge went another way, the full mesh's own
 * at the edge. The fan's triangle is left out where it is thinner than `thin` (a straight wall loses corners that made no
 * difference). One that lies in the surface is there for whoever sees the surface, and not at all where the level reaches past the
 * full edge; any other is seen from both sides (the corners left out may lie to either side of the level's edge). */
static u32 brim_at(Brim *B, Edge *e, u16 lv, f32 thin, u16 *out) {
    if (e->n != 1u) return 0;
    if (e->fan == lv) {
        const u16 t[6] = {e->tip, e->ia, e->ib, e->tip, e->ib, e->ia}, *f = B->ib + e->tri;
        f32 p[3][3], q[3][3], n[3], m[3];
        for (u32 k = 0; k < 3u; k++) corner(B, e->sub, t[k], p[k]), corner(B, e->sub, f[k], q[k]);
        const f32 longest = normal(p[0], p[1], p[2], n), nn = n[0] * n[0] + n[1] * n[1] + n[2] * n[2];
        if (nn <= longest * thin * thin) return 0; /* (its height over the longest edge) */
        normal(q[0], q[1], q[2], m);
        const f32 c = n[0] * m[0] + n[1] * m[1] + n[2] * m[2], cc = nn * (m[0] * m[0] + m[1] * m[1] + m[2] * m[2]);
        const int flat = c * c > 0.9f * cc; /* within 18 degrees */
        if ((flat && c < 0.0f) || !joint(B, e)) return 0;
        memcpy(out, t, sizeof t);
        return flat ? 3 : 6;
    }
    if (e->has == lv || edge_at(&B->lev, e->a, e->b) || !joint(B, e)) return 0;
    const u16 *t = B->ib + e->tri;
    const u32 *place = B->place + B->sm[e->sub].vertex_first;
    memcpy(out, t, 6);
    for (u32 k = 0; k < 3u; k++) { /* once for all its open edges */
        const u32 a = place[t[k]], b = place[t[(k + 1u) % 3u]];
        Edge *o = a != NONE && b != NONE && a != b ? edge_at(&B->full, a, b) : NULL;
        if (o) o->has = lv;
    }
    return 3;
}

OskMeshLevels *osk_mesh_levels_build(const void *payload, u32 size) {
    const u8 *pl = (const u8 *)payload;
    const OskMeshHeader *h = (const OskMeshHeader *)payload;
    if (size < sizeof *h || h->magic != OSK_MESH_MAGIC || h->version != OSK_MESH_VERSION || !h->submesh_count ||
        (h->vertex_format != OSK_VF_STATIC && h->vertex_format != OSK_VF_STATIC_NM) || h->vertex_stride < 8u ||
        (u64)h->submesh_offset + (u64)h->submesh_count * sizeof(OskSubmesh) > size ||
        (u64)h->material_offset + (u64)h->material_count * sizeof(OskMaterial) > size ||
        (u64)h->vertex_offset + (u64)h->vertex_count * h->vertex_stride > size || (h->index_offset & 1u) || osk_mesh_cell_table(h, size))
        return NULL;
    const OskMeshLodTable *lt = osk_meshlod_table(h, size);
    if (!lt) return NULL;
    const OskMeshLodRange *lr = osk_meshlod_ranges(lt);
    const u32 ns = h->submesh_count, nl = lt->level_count, nv = h->vertex_count;
    const OskMaterial *mt = (const OskMaterial *)(pl + h->material_offset);
    Brim B = {.h = h, .sm = (const OskSubmesh *)(pl + h->submesh_offset), .vb = pl + h->vertex_offset, .ib = (const u16 *)(pl + h->index_offset)};
    OskMeshLevels *r = NULL;
    B.skip = (u8 *)calloc(ns, 1), B.at0 = (u32 *)malloc(ns * 4u);
    if (!B.skip || !B.at0) goto done;
    u32 nat = 0, indices = 0, lists = 0;
    for (u32 s = 0; s < ns; s++) {
        const OskSubmesh *m = &B.sm[s];
        if ((u64)m->vertex_first + m->vertex_count > nv || m->material >= h->material_count || mt[m->material].shader_class == OSK_SHADER_LOD) goto done;
        for (u32 l = 0; l <= nl; l++) {
            const u32 first = l ? lr[(l - 1u) * ns + s].index_first : m->index_first, n = l ? lr[(l - 1u) * ns + s].index_count : m->index_count;
            if ((u64)h->index_offset + ((u64)first + n) * 2u > size || n % 3u) goto done;
            for (u32 i = 0; i < n; i++)
                if (B.ib[first + i] >= m->vertex_count) goto done;
            if (l) lists += n;
        }
        B.skip[s] = (mt[m->material].flags & (OSK_MAT_ALPHA_TEST | OSK_MAT_ALPHA_BLEND | OSK_MAT_EFFECT | OSK_MAT_WATER | OSK_MAT_TREE_ANIM)) != 0;
        if (B.skip[s]) continue;
        B.at0[s] = nat;
        nat += m->vertex_count + 1u, indices += m->index_count;
    }
    if (!indices) goto done;
    B.at = (u32 *)calloc(nat, 4), B.to = (u16 *)malloc(indices * 2u), B.tris = (u8 *)calloc(indices, 1);
    B.place = (u32 *)malloc(nv * 4u), B.next = (u32 *)malloc(nv * 4u);
    if (!B.at || !B.to || !B.tris || !B.place || !B.next) goto done;
    memset(B.place, 0xFF, nv * 4u);
    for (u32 s = 0, base = 0; s < ns; s++)
        if (!B.skip[s]) count_tris(&B, s, base), base += B.sm[s].index_count;
    if (!full_edges(&B, indices)) goto done;
    B.open = (u32(*)[2])malloc(nv * 8u);
    B.nopen = (u8 *)calloc(nv, 1), B.stays = (u8 *)malloc(nv);
    if (!B.open || !B.nopen || !B.stays) goto done;
    u32 nopen = 0;
    for (u32 i = 0; i < B.full.n; i++) {
        const Edge *e = &B.full.e[i];
        if (e->n != 1u) continue;
        nopen++;
        for (u32 k = 0; k < 2u; k++) {
            const u32 p = k ? e->b : e->a;
            if (B.nopen[p] < 2u) B.open[p][B.nopen[p]] = i;
            if (B.nopen[p] < 255u) B.nopen[p]++;
        }
    }
    if (!nopen) goto done;
    for (u32 v = 0; v < nv; v++)
        if (B.place[v] != NONE && !B.nopen[B.place[v]]) B.place[v] = NONE;
    const size_t head = sizeof *r + (size_t)nl * ns * sizeof *lr;
    r = (OskMeshLevels *)malloc(head + ((size_t)lists + (size_t)nl * nopen * 6u) * 2u);
    if (!r) goto done;
    OskMeshLodRange *rg = (OskMeshLodRange *)(r + 1);
    u16 *out = (u16 *)((u8 *)r + head);
    u32 n = 0, brims = 0;
    for (u32 l = 0; l < nl; l++, lr += ns) {
        const u16 lv = (u16)(l + 1u);
        if (!edges_new(&B.lev, level_edges(&B, lr, 1))) { brims = 0; break; }
        level_edges(&B, lr, 0);
        memset(B.stays, 0, nv);
        for (u32 i = 0; i < B.lev.n; i++)
            if (B.lev.e[i].n == 1u) B.stays[B.lev.e[i].a] = B.stays[B.lev.e[i].b] = 1;
        fans(&B, lv);
        for (u32 s = 0, i = 0; s < ns; s++) {
            const u32 first = n;
            memcpy(out + n, B.ib + lr[s].index_first, (size_t)lr[s].index_count * 2u);
            n += lr[s].index_count;
            for (; i < B.full.n && B.full.e[i].sub <= s; i++) /* (they are in the submeshes' order) */
                if (lr[s].index_count) n += brim_at(&B, &B.full.e[i], lv, lt->error[l] * BRIM_THIN, out + n);
            if (n - first > lr[s].index_count) {
                brims++;
                if (n - first >= B.sm[s].index_count && lr[s].index_count < B.sm[s].index_count) { /* then rather all of it */
                    memcpy(out + first, B.ib + B.sm[s].index_first, (size_t)B.sm[s].index_count * 2u);
                    n = first + B.sm[s].index_count;
                }
            }
            *rg++ = (OskMeshLodRange){.index_first = first, .index_count = n - first};
        }
    }
    if (brims) {
        *r = (OskMeshLevels){n, (u16)ns, (u16)nl};
        OskMeshLevels *fit = (OskMeshLevels *)realloc(r, head + (size_t)n * 2u);
        if (fit) r = fit;
    } else {
        free(r);
        r = NULL;
    }
done:
    free(B.skip), free(B.at0), free(B.at), free(B.to), free(B.tris), free(B.place), free(B.next), free(B.open), free(B.nopen), free(B.stays);
    free(B.full.e), free(B.full.slot), free(B.lev.e), free(B.lev.slot);
    return r;
}
