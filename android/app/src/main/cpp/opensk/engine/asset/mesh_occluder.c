/* See mesh_occluder.h.
 *
 * Until 1.3 this kept the 48 largest triangles of a mesh. That is a house or a rock, but the walls of a ruin are thousands of
 * stones, and 48 of them hide nothing: of the 131,000 triangles behind the ring of Ustengrav, 4,000 were left out.
 * Now the mesh is made simpler edge by edge (quadric error, a vertex goes where its neighbour is) and so stays closed. An edge
 * goes only when that cannot close a hole or join two sides (the "link condition"), so a gap between two posts stays one, and
 * only when the surface goes inwards there: stones lose their tips, hollows are never filled. So what it covers, the mesh
 * covers too, and it need not be made smaller by the error (a thin roof would come out at its underside).
 * A mesh that stays too big for that, or was read only in part, is its largest triangles: some of a wall hides what is behind
 * those. (Until 1.5 it was none: Windhelm's outer wall, Riften's canals, the whole front of the Forgotten Vale's castle.) */
#include "asset/mesh_occluder.h"

#include <math.h>
#include <string.h>

#include "asset/asset_shim.h"

enum { MAX_SUBS = 64u, MAX_MATS = 256u, MAX_RAW = 40000u, MAX_POINTS = 8192u, MAX_TRIS = 14000u, MAX_OUT_POINTS = 1000u, MAX_OUT_TRIS = 1600u, MAX_PARTS = 128u, HASH_SHIFT = 18u, HASH = 1u << (32u - HASH_SHIFT), GONE = 0xFFFFu };

struct OskMeshOccluderReader {
    OskSubmesh subs[MAX_SUBS];
    OskMaterial mats[MAX_MATS];
    u8 stage[4096] __attribute__((aligned(16)));
    u32 base[MAX_SUBS]; /* where the points of a submesh's vertices begin in `to` */
    u16 to[MAX_RAW];
    u16 hash[HASH]; /* 1 + a point */
    u32 np, nt;
    f32 p[MAX_POINTS][3];
    u16 t[MAX_TRIS][3];
};
struct OskMeshOccluderWork {
    u32 np, nt;
    f32 p[MAX_POINTS][3];
    f32 q[MAX_POINTS][10]; /* the planes of the triangles that were there, squared */
    u16 t[MAX_TRIS][3];
    u8 border[MAX_POINTS], busy[MAX_POINTS];
    u16 first[MAX_POINTS + 1u], list[MAX_TRIS * 3u], mark[MAX_POINTS];
    u16 stamp, pass;
    u16 changed[MAX_POINTS]; /* the pass that last changed a triangle there */
    f32 ask[MAX_TRIS]; /* the error the cheapest untried edge of a triangle asks for, squared */
    /* the end */
    f32 n[MAX_OUT_POINTS][3], mid[MAX_OUT_POINTS][3], weight[MAX_OUT_POINTS];
    f32 was[MAX_OUT_TRIS][3];
    OskMeshOccluderPart part[MAX_PARTS];
    f32 op[MAX_OUT_TRIS * 3u][3]; /* the points, each part its own */
    u16 ot[MAX_OUT_TRIS][3];
};

size_t osk_mesh_occluder_reader_size(void) { return sizeof(OskMeshOccluderReader); }
size_t osk_mesh_occluder_work_size(void) { return sizeof(OskMeshOccluderWork); }

static int hides(const OskMaterial *mt, const OskSubmesh *sm) {
    if (mt->flags & (OSK_MAT_ALPHA_TEST | OSK_MAT_ALPHA_BLEND | OSK_MAT_NO_ZWRITE | OSK_MAT_DECAL | OSK_MAT_EFFECT |
                     OSK_MAT_SKY | OSK_MAT_WATER | OSK_MAT_REFRACTION | OSK_MAT_TREE_ANIM | OSK_MAT_TWO_SIDED))
        return 0;
    if (mt->shader_class == OSK_SHADER_FOLIAGE || mt->shader_class == OSK_SHADER_EFFECT ||
        mt->shader_class == OSK_SHADER_SKY || mt->shader_class == OSK_SHADER_WATER || mt->shader_class == OSK_SHADER_LOD)
        return 0;
    if (mt->diffuse_key && mt->diffuse_key == mt->normal_key) return 0;
    return !(sm->flags & (OSK_SUBMESH_ANIMATED | OSK_SUBMESH_BILLBOARD | OSK_SUBMESH_WEAPON_BLOOD));
}

#define MIN_AREA 25000.0f
#define ENOUGH 0.35f /* of the surface: half of a house looks away from whoever is there, and what a shape of 96 triangles leaves out is nooks */

static void cross_of(const f32 *a, const f32 *b, const f32 *c, f32 n[3]) {
    const f32 x0 = b[0] - a[0], y0 = b[1] - a[1], z0 = b[2] - a[2], x1 = c[0] - a[0], y1 = c[1] - a[1], z1 = c[2] - a[2];
    n[0] = y0 * z1 - z0 * y1, n[1] = z0 * x1 - x0 * z1, n[2] = x0 * y1 - y0 * x1;
}
static f32 dot(const f32 *a, const f32 *b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }

static u32 slot_of_key(u32 key) { return (key * 2654435761u) >> HASH_SHIFT; }

/* The vertices, those at one place as one point; the parts of the widest reach first, and those there is no more room for not. */
static int read_points(OskMeshOccluderReader *w, const OskMeshHeader *h, const u8 *pl, u32 sz) {
    const u32 stride = h->vertex_stride, per = sizeof w->stage / stride;
    u32 n = 0;
    u8 order[MAX_SUBS];
    w->np = 0;
    memset(w->hash, 0, sizeof w->hash);
    for (u32 s = 0; s < h->submesh_count; s++) {
        u32 at = s;
        for (; at && w->subs[order[at - 1u]].sphere[3] < w->subs[s].sphere[3]; at--) order[at] = order[at - 1u];
        order[at] = (u8)s;
        w->base[s] = ~0u;
    }
    for (u32 i = 0; i < h->submesh_count; i++) {
        const u32 s = order[i];
        const OskSubmesh *sm = &w->subs[s];
        if (sm->material >= h->material_count || !hides(&w->mats[sm->material], sm) || sm->index_count < 3u || !sm->vertex_count) continue;
        if ((u64)h->vertex_offset + ((u64)sm->vertex_first + sm->vertex_count) * stride > sz) continue;
        if (sm->vertex_count > MAX_RAW - n) continue;
        const u32 n0 = n;
        w->base[s] = n;
        for (u32 v0 = 0; v0 < sm->vertex_count && w->base[s] != ~0u; v0 += per) { /* (it may be in the graphics memory: copied out in bursts) */
            const u32 cnt = sm->vertex_count - v0 < per ? sm->vertex_count - v0 : per;
            memcpy(w->stage, pl + h->vertex_offset + (size_t)(sm->vertex_first + v0) * stride, (size_t)(cnt - 1u) * stride + 6u);
            for (u32 j = 0; j < cnt; j++, n++) {
                s16 q[3];
                f32 p[3];
                memcpy(q, w->stage + (size_t)j * stride, 6u);
                u32 key = 0;
                for (u32 a = 0; a < 3u; a++) {
                    p[a] = (f32)q[a] * h->pos_scale[a] + h->pos_bias[a];
                    key = key * 73856093u + (u32)(s32)floorf(p[a] + 0.5f);
                }
                u32 at = slot_of_key(key);
                for (; w->hash[at]; at = (at + 1u) & (HASH - 1u)) {
                    const f32 *o = w->p[w->hash[at] - 1u];
                    if (fabsf(o[0] - p[0]) < 0.6f && fabsf(o[1] - p[1]) < 0.6f && fabsf(o[2] - p[2]) < 0.6f) break;
                }
                if (!w->hash[at]) {
                    if (w->np == MAX_POINTS) {
                        w->base[s] = ~0u, n = n0;
                        break;
                    }
                    memcpy(w->p[w->np], p, sizeof p);
                    w->hash[at] = (u16)++w->np;
                }
                w->to[n] = (u16)(w->hash[at] - 1u);
            }
        }
    }
    return w->np != 0;
}

static int read_triangles(OskMeshOccluderReader *w, const OskMeshHeader *h, const u8 *pl, u32 sz, const OskMeshLodRange *lod) {
    w->nt = 0;
    for (u32 s = 0; s < h->submesh_count; s++) {
        if (w->base[s] == ~0u) continue;
        const u32 first = lod ? lod[s].index_first : w->subs[s].index_first;
        const u32 n = (lod ? lod[s].index_count : w->subs[s].index_count) / 3u * 3u;
        if (!n || (u64)h->index_offset + ((u64)first + n) * 2u > sz) continue;
        for (u32 i0 = 0; i0 < n; i0 += 2046u) {
            const u32 cnt = n - i0 < 2046u ? n - i0 : 2046u;
            const u16 *ix = (const u16 *)(const void *)w->stage;
            memcpy(w->stage, pl + h->index_offset + (size_t)(first + i0) * 2u, (size_t)cnt * 2u);
            for (u32 k = 0; k < cnt; k += 3u) {
                if (ix[k] >= w->subs[s].vertex_count || ix[k + 1u] >= w->subs[s].vertex_count || ix[k + 2u] >= w->subs[s].vertex_count) return 0;
                const u16 a = w->to[w->base[s] + ix[k]], b = w->to[w->base[s] + ix[k + 1u]], c = w->to[w->base[s] + ix[k + 2u]];
                if (a == b || b == c || c == a) continue;
                if (w->nt == MAX_TRIS) return 1;
                w->t[w->nt][0] = a, w->t[w->nt][1] = b, w->t[w->nt][2] = c, w->nt++;
            }
        }
    }
    return w->nt != 0;
}

/* Which triangles are at a point. */
static void lists(OskMeshOccluderWork *w) {
    memset(w->first, 0, (w->np + 1u) * sizeof w->first[0]);
    for (u32 t = 0; t < w->nt; t++)
        for (u32 k = 0; k < 3u; k++) w->first[w->t[t][k] + 1u]++;
    for (u32 v = 0; v < w->np; v++) w->first[v + 1u] = (u16)(w->first[v + 1u] + w->first[v]);
    for (u32 t = 0; t < w->nt; t++)
        for (u32 k = 0; k < 3u; k++) w->list[w->first[w->t[t][k]]++] = (u16)t;
    for (u32 v = w->np; v; v--) w->first[v] = w->first[v - 1u];
    w->first[0] = 0;
}

static int has(const u16 *t, u32 v) { return t[0] == v || t[1] == v || t[2] == v; }

/* How many triangles have the edge a-b. */
static u32 sides(const OskMeshOccluderWork *w, u32 a, u32 b) {
    u32 n = 0;
    for (u32 i = w->first[a]; i < w->first[a + 1u]; i++) {
        const u16 *t = w->t[w->list[i]];
        if (t[0] != GONE && has(t, a) && has(t, b)) n++;
    }
    return n;
}

static void add_plane(f32 *q, const f32 *n, const f32 *at) {
    const f32 d = -dot(n, at);
    q[0] += n[0] * n[0], q[1] += n[0] * n[1], q[2] += n[0] * n[2], q[3] += n[0] * d, q[4] += n[1] * n[1];
    q[5] += n[1] * n[2], q[6] += n[1] * d, q[7] += n[2] * n[2], q[8] += n[2] * d, q[9] += d * d;
}
/* The squares of a place's distances from all the planes, added up: no less than the greatest. */
static f32 off2(const f32 *a, const f32 *b, const f32 *p) {
    f32 q[10];
    for (u32 i = 0; i < 10u; i++) q[i] = a[i] + (b ? b[i] : 0.0f);
    const f32 e = q[0] * p[0] * p[0] + q[4] * p[1] * p[1] + q[7] * p[2] * p[2] + q[9] +
                  2.0f * (q[1] * p[0] * p[1] + q[2] * p[0] * p[2] + q[3] * p[0] + q[5] * p[1] * p[2] + q[6] * p[1] + q[8] * p[2]);
    return e > 0.0f ? e : 0.0f;
}

static void planes(OskMeshOccluderWork *w) {
    memset(w->q, 0, w->np * sizeof w->q[0]);
    memset(w->border, 0, w->np);
    for (u32 t = 0; t < w->nt; t++) {
        const u16 *v = w->t[t];
        f32 n[3];
        cross_of(w->p[v[0]], w->p[v[1]], w->p[v[2]], n);
        const f32 l = sqrtf(dot(n, n));
        if (l < 1e-3f) continue;
        for (u32 k = 0; k < 3u; k++) n[k] /= l;
        for (u32 k = 0; k < 3u; k++) add_plane(w->q[v[k]], n, w->p[v[k]]);
        for (u32 k = 0; k < 3u; k++) {
            const u32 a = v[k], b = v[(k + 1u) % 3u];
            if (sides(w, a, b) == 2u) continue;
            /* the rim: a plane that stands on it keeps it where it is */
            const f32 *pa = w->p[a], *pb = w->p[b];
            const f32 e[3] = {pb[0] - pa[0], pb[1] - pa[1], pb[2] - pa[2]};
            f32 r[3] = {e[1] * n[2] - e[2] * n[1], e[2] * n[0] - e[0] * n[2], e[0] * n[1] - e[1] * n[0]};
            const f32 rl = sqrtf(dot(r, r));
            if (rl > 1e-3f) {
                r[0] /= rl, r[1] /= rl, r[2] /= rl;
                add_plane(w->q[a], r, pa), add_plane(w->q[b], r, pb);
            }
            w->border[a] = w->border[b] = 1u;
        }
    }
}

#define OUTWARDS 1.0f /* units: as good as flat */
#define RIM2 4.0f /* how far a rim may move, squared */

/* May v go where u is? Not when a hole would close (they have more common neighbours than triangles between them), the rim
 * would leave its line, a triangle would turn over, or the surface would come out over where v was. */
static int may_go(OskMeshOccluderWork *w, u32 v, u32 u) {
    const u32 between = sides(w, v, u);
    if (between < 1u || between > 2u) return 0;
    if (w->border[v] && between != 1u) return 0;
    if (w->border[v] && !w->border[u]) return 0;
    if (++w->stamp > 0xFFF0u) memset(w->mark, 0, sizeof w->mark), w->stamp = 1u;
    const u16 near_u = w->stamp++, both = w->stamp;
    for (u32 i = w->first[u]; i < w->first[u + 1u]; i++) {
        const u16 *t = w->t[w->list[i]];
        if (t[0] != GONE) w->mark[t[0]] = w->mark[t[1]] = w->mark[t[2]] = near_u;
    }
    u32 common = 0;
    for (u32 i = w->first[v]; i < w->first[v + 1u]; i++) {
        const u16 *t = w->t[w->list[i]];
        if (t[0] == GONE) continue;
        for (u32 k = 0; k < 3u; k++)
            if (t[k] != u && t[k] != v && w->mark[t[k]] == near_u) w->mark[t[k]] = both, common++;
        if (has(t, u)) continue;
        f32 a[3], b[3];
        const f32 *p[3], *q[3];
        for (u32 k = 0; k < 3u; k++) p[k] = w->p[t[k]], q[k] = t[k] == v ? w->p[u] : p[k];
        cross_of(p[0], p[1], p[2], a), cross_of(q[0], q[1], q[2], b);
        const f32 ab = dot(a, b);
        const f32 bb = dot(b, b);
        if (ab <= 0.0f || ab * ab < 0.12f * dot(a, a) * bb) return 0;
        const f32 out = dot(b, w->p[u]) - dot(b, w->p[v]); /* the new triangle above v, times the length of b */
        if (out > 0.0f && out * out > OUTWARDS * OUTWARDS * bb) return 0;
    }
    return common == between;
}

/* Collapses what is within `err`. A triangle is looked at again only when something at one of its corners has changed or `err`
 * has reached what its cheapest edge asks for: an edge that was refused is refused until then. */
static u32 one_pass(OskMeshOccluderWork *w, f32 err, u32 want) {
    const f32 err2 = err * err;
    const u16 now = ++w->pass;
    u32 gone = 0, left = w->nt;
    lists(w);
    memset(w->busy, 0, w->np);
    for (u32 t = 0; t < w->nt && left > want; t++) {
        const u16 *c = w->t[t];
        if (c[0] == GONE) continue;
        if (w->ask[t] > err2 && w->changed[c[0]] + 1u < now && w->changed[c[1]] + 1u < now && w->changed[c[2]] + 1u < now) continue;
        f32 ask = 1e30f;
        for (u32 k = 0; k < 3u && c[0] != GONE; k++) {
            u32 v = c[k], u = c[(k + 1u) % 3u];
            if (v > u && !w->border[v] && !w->border[u]) continue; /* (the triangle on the other side does it) */
            if (w->busy[u] || w->busy[v]) { ask = 0.0f; continue; }
            f32 vu = off2(w->q[v], w->q[u], w->p[u]), uv = off2(w->q[v], w->q[u], w->p[v]);
            if (uv < vu) { const u32 x = u; u = v, v = x; const f32 y = uv; uv = vu, vu = y; }
            if (vu > (w->border[v] ? RIM2 : err2)) {
                if (!w->border[v] && vu < ask) ask = vu;
                if (!w->border[u] && uv < ask) ask = uv;
                continue;
            }
            if (!may_go(w, v, u)) {
                if (uv > (w->border[u] ? RIM2 : err2)) {
                    if (!w->border[u] && uv < ask) ask = uv;
                    continue;
                }
                if (!may_go(w, u, v)) continue;
                const u32 x = u;
                u = v, v = x;
            }
            for (u32 i = w->first[v]; i < w->first[v + 1u]; i++) {
                u16 *x = w->t[w->list[i]];
                if (x[0] == GONE) continue;
                w->changed[x[0]] = w->changed[x[1]] = w->changed[x[2]] = now;
                if (has(x, u)) { x[0] = GONE, gone++, left--; continue; }
                for (u32 j = 0; j < 3u; j++) if (x[j] == v) x[j] = (u16)u;
            }
            w->changed[u] = now;
            for (u32 i = 0; i < 10u; i++) w->q[u][i] += w->q[v][i];
            w->busy[u] = w->busy[v] = 1u; /* (u's list has not got v's triangles) */
        }
        w->ask[t] = ask;
    }
    u32 n = 0;
    for (u32 t = 0; t < w->nt; t++)
        if (w->t[t][0] != GONE) w->ask[n] = w->ask[t], memmove(w->t[n++], w->t[t], sizeof w->t[0]);
    w->nt = n;
    return gone;
}

/* What is left of it: its `keep` largest triangles, fewer if they have too many points. */
static void largest(OskMeshOccluderWork *w, u32 keep) {
    f32 *size = w->ask, hi = 0.0f;
    for (u32 t = 0; t < w->nt; t++) {
        f32 c[3];
        cross_of(w->p[w->t[t][0]], w->p[w->t[t][1]], w->p[w->t[t][2]], c);
        size[t] = sqrtf(dot(c, c));
        if (size[t] > hi) hi = size[t];
    }
    f32 lo = 0.0f; /* (more than `keep` are at least that large; at most that many are larger than `hi`) */
    for (u32 i = 0; i < 24u; i++) {
        const f32 mid = 0.5f * (lo + hi);
        u32 n = 0, points = 0;
        w->stamp++;
        for (u32 t = 0; t < w->nt; t++) {
            if (!(size[t] > mid)) continue;
            n++;
            for (u32 k = 0; k < 3u; k++)
                if (w->mark[w->t[t][k]] != w->stamp) w->mark[w->t[t][k]] = w->stamp, points++;
        }
        if (n > keep || points > MAX_OUT_POINTS) lo = mid;
        else hi = mid;
    }
    u32 n = 0;
    for (u32 t = 0; t < w->nt; t++)
        if (size[t] > hi) memmove(w->t[n++], w->t[t], sizeof w->t[0]);
    w->nt = n;
}

/* Triangles a..b in halves across their longest side until few enough: neighbours stay together. Returns how many parts there are. */
static u32 part_split(OskMeshOccluderWork *w, u32 a, u32 b, u32 parts) {
    if (b - a <= OSK_MESH_OCCLUDER_PART || parts + 2u > MAX_PARTS) {
        w->part[parts].tri_first = (u16)a, w->part[parts].tri_count = (u16)(b - a);
        return parts + 1u;
    }
    f32 lo[3] = {1e30f, 1e30f, 1e30f}, hi[3] = {-1e30f, -1e30f, -1e30f};
    for (u32 t = a; t < b; t++)
        for (u32 k = 0; k < 3u; k++) {
            const f32 m = w->p[w->t[t][0]][k] + w->p[w->t[t][1]][k] + w->p[w->t[t][2]][k];
            w->was[t][k] = m;
            if (m < lo[k]) lo[k] = m;
            if (m > hi[k]) hi[k] = m;
        }
    u32 x = hi[1] - lo[1] > hi[0] - lo[0];
    if (hi[2] - lo[2] > hi[x] - lo[x]) x = 2u;
    for (u32 gap = (b - a) / 2u; gap; gap = gap == 2u ? 1u : gap * 5u / 11u)
        for (u32 i = a + gap; i < b; i++) {
            const f32 key = w->was[i][x];
            u16 tri[3];
            memcpy(tri, w->t[i], sizeof tri);
            u32 j = i;
            for (; j >= a + gap && w->was[j - gap][x] > key; j -= gap) w->was[j][x] = w->was[j - gap][x], memcpy(w->t[j], w->t[j - gap], sizeof tri);
            w->was[j][x] = key, memcpy(w->t[j], tri, sizeof tri);
        }
    const u32 mid = a + (b - a) / 2u;
    return part_split(w, mid, b, part_split(w, a, mid, parts));
}

/* The points of each part one after the other, and where it is. Returns how many points there are. */
static u32 part_points(OskMeshOccluderWork *w, u32 parts) {
    u32 np = 0;
    memset(w->mark, 0xFF, sizeof w->mark);
    for (u32 i = 0; i < parts; i++) {
        OskMeshOccluderPart *s = &w->part[i];
        const u32 a = s->tri_first, b = a + s->tri_count, first = np;
        f32 lo[3] = {1e30f, 1e30f, 1e30f}, hi[3] = {-1e30f, -1e30f, -1e30f}, r2 = 0.0f;
        memset(s->facing, 0, sizeof s->facing), s->area = 0.0f;
        for (u32 t = a; t < b; t++) {
            f32 c[3];
            cross_of(w->p[w->t[t][0]], w->p[w->t[t][1]], w->p[w->t[t][2]], c);
            s->area += 0.5f * sqrtf(dot(c, c));
            for (u32 k = 0; k < 3u; k++) {
                const u16 v = w->t[t][k];
                s->facing[k] += 0.5f * c[k];
                if (w->mark[v] == 0xFFFFu || w->mark[v] < first) {
                    for (u32 x = 0; x < 3u; x++) {
                        if (w->p[v][x] < lo[x]) lo[x] = w->p[v][x];
                        if (w->p[v][x] > hi[x]) hi[x] = w->p[v][x];
                    }
                    memcpy(w->op[np], w->p[v], sizeof w->op[0]);
                    w->mark[v] = (u16)np++;
                }
                w->ot[t][k] = w->mark[v];
            }
        }
        for (u32 k = 0; k < 3u; k++) s->mid[k] = 0.5f * (lo[k] + hi[k]);
        for (u32 v = first; v < np; v++) {
            const f32 d[3] = {w->op[v][0] - s->mid[0], w->op[v][1] - s->mid[1], w->op[v][2] - s->mid[2]};
            if (dot(d, d) > r2) r2 = dot(d, d);
        }
        s->radius = sqrtf(r2), s->vert_first = (u16)first, s->vert_count = (u16)(np - first);
    }
    return np;
}

static OskMeshOccluder *finish(OskMeshOccluderWork *w, f32 lod_err) {
    f32 (*n)[3] = w->n, (*mid)[3] = w->mid, *weight = w->weight;
    /* only the points still used */
    memset(w->mark, 0xFF, w->np * sizeof w->mark[0]);
    u32 np = 0;
    for (u32 t = 0; t < w->nt; t++)
        for (u32 k = 0; k < 3u; k++) if (w->mark[w->t[t][k]] == 0xFFFFu) w->mark[w->t[t][k]] = 0;
    for (u32 v = 0; v < w->np; v++)
        if (w->mark[v] != 0xFFFFu) {
            memmove(w->p[np], w->p[v], sizeof w->p[0]), memmove(w->q[np], w->q[v], sizeof w->q[0]);
            w->border[np] = w->border[v];
            w->mark[v] = (u16)np++;
        }
    w->np = np;
    if (np > MAX_OUT_POINTS || w->nt > MAX_OUT_TRIS) return NULL;
    memset(n, 0, np * sizeof n[0]), memset(mid, 0, np * sizeof mid[0]), memset(weight, 0, np * sizeof weight[0]);
    for (u32 t = 0; t < w->nt; t++) {
        u16 *v = w->t[t];
        for (u32 k = 0; k < 3u; k++) v[k] = w->mark[v[k]];
        f32 *c = w->was[t];
        cross_of(w->p[v[0]], w->p[v[1]], w->p[v[2]], c);
        const f32 a = 0.5f * sqrtf(dot(c, c));
        for (u32 k = 0; k < 3u; k++) {
            for (u32 i = 0; i < 3u; i++) {
                n[v[k]][i] += c[i];
                mid[v[k]][i] += (w->p[v[0]][i] + w->p[v[1]][i] + w->p[v[2]][i]) * (a / 3.0f);
            }
            weight[v[k]] += a;
        }
    }
    for (u32 v = 0; v < np; v++) { /* a little inwards; the rim towards the middle too */
        f32 *p = w->p[v];
        const f32 l = sqrtf(dot(n[v], n[v])), in = 2.0f + 1.25f * lod_err;
        for (u32 k = 0; k < 3u; k++) n[v][k] = l > 1e-4f ? n[v][k] / l : 0.0f, p[k] -= n[v][k] * in;
        if (!w->border[v] || weight[v] < 1e-4f) continue;
        f32 d[3];
        for (u32 k = 0; k < 3u; k++) d[k] = mid[v][k] / weight[v] - p[k];
        const f32 up = dot(d, n[v]);
        for (u32 k = 0; k < 3u; k++) d[k] -= n[v][k] * up;
        const f32 dl = sqrtf(dot(d, d));
        if (dl < 1e-3f) continue;
        const f32 pull = 3.0f < dl * 0.35f ? 3.0f : dl * 0.35f;
        for (u32 k = 0; k < 3u; k++) p[k] += d[k] * (pull / dl);
    }
    u32 nt = 0;
    f32 area = 0.0f;
    for (u32 t = 0; t < w->nt; t++) { /* what turned over on the way in does not count */
        const u16 *v = w->t[t];
        f32 c[3];
        cross_of(w->p[v[0]], w->p[v[1]], w->p[v[2]], c);
        const f32 l = sqrtf(dot(c, c)), was = sqrtf(dot(w->was[t], w->was[t]));
        if (l < 1.0f || dot(c, w->was[t]) <= 0.1f * l * was) continue;
        memmove(w->t[nt++], v, sizeof w->t[0]);
        area += 0.5f * l;
    }
    if (!nt || area < MIN_AREA) return NULL;
    const u32 parts = part_split(w, 0, nt, 0);
    np = part_points(w, parts);
    const size_t at_parts = sizeof(OskMeshOccluder) + (size_t)np * 12u, at_tris = at_parts + parts * sizeof(OskMeshOccluderPart);
    OskMeshOccluder *o = (OskMeshOccluder *)oskshim_alloc(at_tris + (size_t)nt * 6u);
    if (!o) return NULL;
    o->vert_count = (u16)np, o->tri_count = (u16)nt, o->part_count = (u16)parts, o->pad = 0, o->area_score = area;
    memcpy(o + 1, w->op, (size_t)np * 12u);
    memcpy((u8 *)o + at_parts, w->part, parts * sizeof(OskMeshOccluderPart));
    memcpy((u8 *)o + at_tris, w->ot, (size_t)nt * 6u);
    return o;
}

OskMeshOccluderInput *osk_mesh_occluder_read(OskMeshOccluderReader *w, const u8 *pl, u32 sz, f32 have) {
    OskMeshHeader h;
    if (!w || sz < sizeof h) return NULL;
    memcpy(&h, pl, sizeof h);
    if ((h.vertex_format != OSK_VF_STATIC && h.vertex_format != OSK_VF_STATIC_NM) || (h.flags & OSK_MESH_F_LODCELLS) || h.vertex_stride < 6u ||
        h.vertex_stride > 64u || !h.submesh_count || h.submesh_count > MAX_SUBS || !h.material_count || h.material_count > MAX_MATS)
        return NULL;
    f32 size = 0.0f;
    for (u32 a = 0; a < 3u; a++) {
        if (h.bounds_max[a] - h.bounds_min[a] > size) size = h.bounds_max[a] - h.bounds_min[a];
        if (!(fabsf(h.pos_bias[a]) + 32768.0f * fabsf(h.pos_scale[a]) < 1e8f)) return NULL; /* (a damaged header) */
    }
    if (size < 200.0f) return NULL;
    if ((u64)h.index_offset + (u64)h.index_count * 2u > sz || (u64)h.submesh_offset + (u64)h.submesh_count * sizeof(OskSubmesh) > sz ||
        (u64)h.material_offset + (u64)h.material_count * sizeof(OskMaterial) > sz)
        return NULL;
    memcpy(w->subs, pl + h.submesh_offset, (size_t)h.submesh_count * sizeof(OskSubmesh));
    memcpy(w->mats, pl + h.material_offset, (size_t)h.material_count * sizeof(OskMaterial));
    if (!read_points(w, &h, pl, sz)) return NULL;

    /* From the coarsest of its own levels that is as good as the model. */
    OskMeshLodRange lod[MAX_SUBS];
    f32 lod_err = 0.0f;
    int use_lod = 0;
    if ((h.flags & OSK_MESH_F_LODS) && h.reserved[0] && (u64)h.reserved[0] + sizeof(OskMeshLodTable) <= sz) {
        OskMeshLodTable lt;
        memcpy(&lt, pl + h.reserved[0], sizeof lt);
        if (lt.magic == OSK_MESH_LOD_MAGIC && lt.level_count <= OSK_MESH_MAX_LODS && lt.submesh_count == h.submesh_count)
            for (u32 lv = lt.level_count; lv-- && !use_lod;) {
                const u64 at = (u64)h.reserved[0] + sizeof lt + (u64)lv * h.submesh_count * sizeof(OskMeshLodRange);
                if (!(lt.error[lv] <= 1.5f) || at + (u64)h.submesh_count * sizeof(OskMeshLodRange) > sz) continue;
                memcpy(lod, pl + at, (size_t)h.submesh_count * sizeof(OskMeshLodRange));
                use_lod = 1, lod_err = lt.error[lv] > 0.0f ? lt.error[lv] : 0.0f;
            }
    }
    if (!read_triangles(w, &h, pl, sz, use_lod ? lod : NULL)) return NULL;
    f32 area = 0.0f;
    for (u32 t = 0; t < w->nt; t++) {
        f32 c[3];
        cross_of(w->p[w->t[t][0]], w->p[w->t[t][1]], w->p[w->t[t][2]], c);
        area += 0.5f * sqrtf(dot(c, c));
    }
    if (area < MIN_AREA) return NULL; /* (it does not grow) */
    const u32 bytes = (u32)sizeof(OskMeshOccluderInput) + w->np * 12u + w->nt * 6u;
    OskMeshOccluderInput *in = (OskMeshOccluderInput *)oskshim_alloc(bytes);
    if (!in) return NULL;
    in->bytes = bytes, in->point_count = w->np, in->tri_count = w->nt;
    in->size = size, in->lod_err = lod_err, in->late = have >= ENOUGH * area;
    memcpy(in + 1, w->p, (size_t)w->np * 12u);
    memcpy((u8 *)(in + 1) + (size_t)w->np * 12u, w->t, (size_t)w->nt * 6u);
    return in;
}

OskMeshOccluder *osk_mesh_occluder_build(OskMeshOccluderWork *w, const OskMeshOccluderInput *in) {
    if (!w || !in || in->point_count > MAX_POINTS || in->tri_count > MAX_TRIS) return NULL;
    w->np = in->point_count, w->nt = in->tri_count;
    memcpy(w->p, in + 1, (size_t)w->np * 12u);
    memcpy(w->t, (const u8 *)(in + 1) + (size_t)w->np * 12u, (size_t)w->nt * 6u);
    const f32 size = in->size;
    memset(w->mark, 0, sizeof w->mark), w->stamp = 0;
    memset(w->changed, 0, sizeof w->changed), memset(w->ask, 0, w->nt * sizeof w->ask[0]), w->pass = 1u;
    lists(w);
    planes(w);
    const u32 want = size >= 1000.0f ? 400u : size >= 500.0f ? 200u : 100u;
    static const f32 step[] = {1.0f, 3.0f, 6.0f, 12.0f, 20.0f, 32.0f, 48.0f};
    for (u32 i = 0; i < OSK_ARRAY_COUNT(step) && w->nt > want; i++)
        for (u32 k = 0; k < 12u && w->nt > want; k++)
            if (one_pass(w, step[i], want) * 25u < w->nt) break;
    if (w->nt > want * 4u) largest(w, want + want / 2u);
    return finish(w, in->lod_err);
}
