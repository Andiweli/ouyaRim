/* Whole-data navmesh paths for the HOST quest replay (T-QUEST2).
 *
 * The replay has no streaming world, so it loads every cell payload of navmesh.osk once (the Helgen data: 337 cells,
 * 124k triangles, 6 MB) into one triangle graph (payload neighbours + resolved external links) and runs A* over it:
 * node = triangle, cost = centroid distance x flag factor (preferred / road triangles 0.5, water 3). The result is
 * the triangle centroid corridor, thinned to points at least kStep apart. Paths are cached per goal: a walker that
 * asks again from a point on the cached path gets the rest without a new search.
 *
 * Used by the replay for (a) the quest AI's logical walkers (OskQuestWorldFns.path) and (b) the simulated player's
 * own walks, so escorts and the player follow roads through the trigger volumes placed on them (MQ102A chatter
 * triggers) instead of cutting straight across the map. HOST only: the Vita app never loads the whole navmesh. */
#include "navpath.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "asset/pak.h"
#include "core/log.h"
#include <osk/actors.h>
#include <osk/navmesh.h>

typedef struct Payload {
    u8 *data;
    const OskNavHeader *h;
    const f32 *verts;
    const OskNavTri *tris;
    const OskNavLink *links;
    u32 base;           /* global triangle index of tri 0 */
    u32 world, cell;
} Payload;

static struct {
    Payload *p;
    u32 np;
    u32 ntri;
    f32 *cen;           /* [ntri][3] centroids */
    u32 *nb;            /* [ntri][3] global neighbours, ~0 none */
    u16 *flags;
    u32 *pay_of;        /* [ntri] payload index */
    u32 *comp;          /* [ntri] connected component (undirected): different components = no path, no search */
    /* A* scratch */
    f32 *g;
    u32 *from, *stamp, *heap, nheap;
    u32 gen;
    /* path cache */
    struct { f32 goal[3]; u32 world, cell; u32 n; f32 (*pts)[3]; u32 used; } cache[16];
    u32 cache_tick;
    OskNavPathStats st;
} N;

static const f32 kStep = 256.f;

static int pay_find(u32 world, u32 cell) {
    for (u32 i = 0; i < N.np; i++)
        if (N.p[i].world == world && N.p[i].cell == cell) return (int)i;
    return -1;
}

int osk_navpath_init(const char *data_root) {
    memset(&N, 0, sizeof N);
    char path[512];
    snprintf(path, sizeof path, "%snavmesh.osk", data_root);
    OskPak *pak = osk_pak_mount(path);
    if (!pak) return -1;
    u32 ne = osk_pak_entry_count(pak);
    const OskPakEntry *es = osk_pak_entries(pak);
    N.p = (Payload *)calloc(ne, sizeof(Payload));
    for (u32 i = 0; i < ne; i++) {
        u8 *m = (u8 *)malloc(es[i].size);
        if (!m || osk_pak_read_sync(pak, &es[i], 0, m, es[i].size) != (s64)es[i].size) { free(m); continue; }
        const OskNavHeader *h = (const OskNavHeader *)m;
        if (h->magic != OSK_NAV_MAGIC || !h->tri_count) { free(m); continue; }
        Payload *p = &N.p[N.np++];
        p->data = m;
        p->h = h;
        p->verts = (const f32 *)(m + h->verts_offset);
        p->tris = (const OskNavTri *)(m + h->tris_offset);
        p->links = (const OskNavLink *)(m + h->links_offset);
        p->base = N.ntri;
        p->world = h->world;
        p->cell = h->cell;
        N.ntri += h->tri_count;
    }
    osk_pak_unmount(pak);
    N.cen = (f32 *)malloc(sizeof(f32) * 3 * N.ntri);
    N.nb = (u32 *)malloc(sizeof(u32) * 3 * N.ntri);
    N.flags = (u16 *)malloc(sizeof(u16) * N.ntri);
    N.pay_of = (u32 *)malloc(sizeof(u32) * N.ntri);
    N.g = (f32 *)malloc(sizeof(f32) * N.ntri);
    N.from = (u32 *)malloc(sizeof(u32) * N.ntri);
    N.stamp = (u32 *)calloc(N.ntri, sizeof(u32));
    N.heap = (u32 *)malloc(sizeof(u32) * N.ntri * 4);
    N.comp = (u32 *)malloc(sizeof(u32) * N.ntri);
    for (u32 pi = 0; pi < N.np; pi++) {
        Payload *p = &N.p[pi];
        for (u32 t = 0; t < p->h->tri_count; t++) {
            u32 g = p->base + t;
            const OskNavTri *tr = &p->tris[t];
            for (int k = 0; k < 3; k++) N.cen[3 * g + k] = 0;
            for (int v = 0; v < 3; v++)
                for (int k = 0; k < 3; k++) N.cen[3 * g + k] += p->verts[3 * tr->v[v] + k] / 3.f;
            N.flags[g] = tr->flags;
            N.pay_of[g] = pi;
            for (int e = 0; e < 3; e++) {
                s32 n = tr->n[e];
                u32 o = ~0u;
                if (n >= 0) o = p->base + (u32)n;
                else if (n <= -2 && (u32)(-2 - n) < p->h->link_count) {
                    const OskNavLink *l = &p->links[-2 - n];
                    int q = l->target_tri != OSK_NAV_NONE ? pay_find(l->target_world, l->target_cell) : -1;
                    if (q >= 0 && l->target_tri < N.p[q].h->tri_count) o = N.p[q].base + l->target_tri;
                }
                N.nb[3 * g + e] = o;
            }
        }
    }
    /* Components (union-find over the neighbour edges, both directions): an unreachable goal used to flood its whole
     * component in A* (up to all 124k triangles, ~8 ms HOST in one quest update); now it fails without a search. */
    for (u32 t = 0; t < N.ntri; t++) N.comp[t] = t;
    for (u32 t = 0; t < N.ntri; t++)
        for (int k = 0; k < 3; k++) {
            u32 n = N.nb[3 * t + k];
            if (n == ~0u) continue;
            u32 a = t, b = n;
            while (N.comp[a] != a) a = N.comp[a] = N.comp[N.comp[a]];
            while (N.comp[b] != b) b = N.comp[b] = N.comp[N.comp[b]];
            if (a != b) N.comp[a > b ? a : b] = a < b ? a : b;
        }
    for (u32 t = 0; t < N.ntri; t++) {
        u32 a = t;
        while (N.comp[a] != a) a = N.comp[a];
        N.comp[t] = a;
    }
    OSK_LOGI("navpath: %u cell payloads, %u triangles (HOST replay paths)", N.np, N.ntri);
    return N.ntri ? 0 : -1;
}

void osk_navpath_shutdown(void) {
    for (u32 i = 0; i < N.np; i++) free(N.p[i].data);
    for (u32 i = 0; i < 16; i++) free(N.cache[i].pts);
    free(N.p); free(N.cen); free(N.nb); free(N.flags); free(N.pay_of); free(N.g); free(N.from); free(N.stamp); free(N.heap); free(N.comp);
    memset(&N, 0, sizeof N);
}

static f32 d3(const f32 *a, const f32 *b) {
    f32 dx = a[0] - b[0], dy = a[1] - b[1], dz = a[2] - b[2];
    return sqrtf(dx * dx + dy * dy + dz * dz);
}
static f32 d2(const f32 *a, const f32 *b) {
    f32 dx = a[0] - b[0], dy = a[1] - b[1];
    return sqrtf(dx * dx + dy * dy);
}

/* nearest triangle centroid in the payloads of the point's space (exterior: its cell and the 8 around it) */
static u32 locate(const f32 p[3], u32 world, u32 cell, f32 max_d) {
    u32 best = ~0u;
    f32 bd = max_d;
    if (world) {
        s32 gx = (s32)floorf(p[0] / 4096.f), gy = (s32)floorf(p[1] / 4096.f);
        for (s32 dy = -1; dy <= 1; dy++)
            for (s32 dx = -1; dx <= 1; dx++) {
                int q = pay_find(world, osk_rec_grid_key(gx + dx, gy + dy));
                if (q < 0) continue;
                const Payload *pl = &N.p[q];
                for (u32 t = 0; t < pl->h->tri_count; t++) {
                    f32 d = d3(p, &N.cen[3 * (pl->base + t)]);
                    if (d < bd) { bd = d; best = pl->base + t; }
                }
            }
    } else {
        int q = pay_find(0, cell);
        if (q < 0) return ~0u;
        const Payload *pl = &N.p[q];
        for (u32 t = 0; t < pl->h->tri_count; t++) {
            f32 d = d3(p, &N.cen[3 * (pl->base + t)]);
            if (d < bd) { bd = d; best = pl->base + t; }
        }
    }
    return best;
}

static f32 heur(u32 t, const f32 *goal) { return d3(&N.cen[3 * t], goal) * 0.5f; }
static void hpush(u32 t, const f32 *goal) {
    u32 i = N.nheap++;
    f32 f = N.g[t] + heur(t, goal);
    while (i) {
        u32 pr = (i - 1) / 2;
        u32 pt = N.heap[pr];
        if (N.g[pt] + heur(pt, goal) <= f) break;
        N.heap[i] = pt;
        i = pr;
    }
    N.heap[i] = t;
}
static u32 hpop(const f32 *goal) {
    u32 top = N.heap[0], last = N.heap[--N.nheap];
    f32 fl = N.g[last] + heur(last, goal);
    u32 i = 0;
    for (;;) {
        u32 c = 2 * i + 1;
        if (c >= N.nheap) break;
        if (c + 1 < N.nheap && N.g[N.heap[c + 1]] + heur(N.heap[c + 1], goal) < N.g[N.heap[c]] + heur(N.heap[c], goal)) c++;
        if (N.g[N.heap[c]] + heur(N.heap[c], goal) >= fl) break;
        N.heap[i] = N.heap[c];
        i = c;
    }
    N.heap[i] = last;
    return top;
}

/* full search: corridor points into a cache slot; returns the slot or -1 */
static int search(const f32 from[3], const f32 to[3], u32 world, u32 cell) {
    u32 s = locate(from, world, cell, 2048.f), e = locate(to, world, cell, 2048.f);
    N.st.searches++;
    if (s == ~0u || e == ~0u || N.comp[s] != N.comp[e]) { N.st.failed++; return -1; }
    if (++N.gen == 0) { memset(N.stamp, 0, sizeof(u32) * N.ntri); N.gen = 1; }
    const f32 *goal = &N.cen[3 * e];
    N.nheap = 0;
    N.g[s] = 0;
    N.from[s] = ~0u;
    N.stamp[s] = N.gen;
    hpush(s, goal);
    u32 exp = 0;
    int found = 0;
    while (N.nheap && exp < 400000) {
        u32 t = hpop(goal);
        exp++;
        if (t == e) { found = 1; break; }
        for (int k = 0; k < 3; k++) {
            u32 n = N.nb[3 * t + k];
            if (n == ~0u) continue;
            f32 f = (N.flags[n] & OSK_NAVT_PREFERRED) ? 0.5f : (N.flags[n] & OSK_NAVT_WATER) ? 3.f : 1.f;
            f32 g = N.g[t] + d3(&N.cen[3 * t], &N.cen[3 * n]) * f;
            if (N.stamp[n] == N.gen && g >= N.g[n]) continue;
            N.stamp[n] = N.gen;
            N.g[n] = g;
            N.from[n] = t;
            hpush(n, goal);
        }
    }
    N.st.expansions += exp;
    if (!found) { N.st.failed++; return -1; }
    /* corridor back to front, thinned */
    u32 cnt = 0;
    for (u32 t = e; t != ~0u; t = N.from[t]) cnt++;
    f32 (*tmp)[3] = (f32 (*)[3])malloc(sizeof(f32) * 3 * (cnt + 1));
    u32 n = 0;
    for (u32 t = e; t != ~0u; t = N.from[t]) { memcpy(tmp[n], &N.cen[3 * t], 12); n++; }
    /* reverse + thin + append the exact goal */
    u32 slot = 0, oldest = ~0u;
    for (u32 i = 0; i < 16; i++) {
        if (!N.cache[i].n) { slot = i; oldest = 0; break; }
        if (N.cache[i].used < oldest) { oldest = N.cache[i].used; slot = i; }
    }
    free(N.cache[slot].pts);
    f32 (*out)[3] = (f32 (*)[3])malloc(sizeof(f32) * 3 * (n + 2));
    u32 m = 0;
    f32 last[3];
    memcpy(last, from, 12);
    for (u32 i = n; i-- > 0;) {
        if (d2(tmp[i], last) < kStep && i) continue;
        memcpy(out[m++], tmp[i], 12);
        memcpy(last, tmp[i], 12);
    }
    memcpy(out[m++], to, 12);
    free(tmp);
    memcpy(N.cache[slot].goal, to, 12);
    N.cache[slot].world = world;
    N.cache[slot].cell = cell;
    N.cache[slot].n = m;
    N.cache[slot].pts = out;
    N.cache[slot].used = ++N.cache_tick;
    return (int)slot;
}

u32 osk_navpath_find(const f32 from[3], const f32 to[3], u32 world, u32 cell, f32 (*pts)[3], u32 max) {
    if (!N.ntri || !max) return 0;
    /* cached path to the same goal passing near `from`: continue from the nearest point ahead */
    for (u32 i = 0; i < 16; i++) {
        if (!N.cache[i].n || N.cache[i].world != world || N.cache[i].cell != cell || d3(N.cache[i].goal, to) > 32.f) continue;
        u32 bi = ~0u;
        f32 bd = 600.f;
        for (u32 k = 0; k < N.cache[i].n; k++) {
            f32 d = d2(N.cache[i].pts[k], from);
            if (d < bd) { bd = d; bi = k; }
        }
        if (bi == ~0u) continue;
        if (bd < 48.f && bi + 1 < N.cache[i].n) bi++; /* standing on it: the next one */
        N.cache[i].used = ++N.cache_tick;
        N.st.cache_hits++;
        u32 n = 0;
        for (u32 k = bi; k < N.cache[i].n && n < max; k++) memcpy(pts[n++], N.cache[i].pts[k], 12);
        return n;
    }
    int slot = search(from, to, world, cell);
    if (slot < 0) return 0;
    u32 n = 0;
    for (u32 k = 0; k < N.cache[slot].n && n < max; k++) memcpy(pts[n++], N.cache[slot].pts[k], 12);
    return n;
}

/* T-QUEST5: length of the navmesh path (sum of the corridor points), -1 = no path. Uses / fills the path cache. */
f32 osk_navpath_length(const f32 from[3], const f32 to[3], u32 world, u32 cell) {
    if (!N.ntri) return -1.f;
    int slot = -1;
    for (u32 i = 0; i < 16 && slot < 0; i++)
        if (N.cache[i].n && N.cache[i].world == world && N.cache[i].cell == cell && d3(N.cache[i].goal, to) <= 32.f &&
            d3(N.cache[i].pts[0], from) < 600.f)
            slot = (int)i;
    if (slot < 0) slot = search(from, to, world, cell);
    if (slot < 0) return -1.f;
    f32 len = 0.f;
    const f32 *prev = from;
    for (u32 k = 0; k < N.cache[slot].n; k++) { len += d3(prev, N.cache[slot].pts[k]); prev = N.cache[slot].pts[k]; }
    return len;
}

void osk_navpath_stats(OskNavPathStats *out) { *out = N.st; }
