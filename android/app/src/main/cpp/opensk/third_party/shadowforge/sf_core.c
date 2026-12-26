/*
 * ShadowForge core — proxy prisms ("tile-resident proxy shadow volumes").
 *
 * Every proxy reduces to a convex silhouette loop seen from the light (analytic for spheres and
 * capsules, a 2-D convex hull for point sets). The loop is extruded away from the light only as far
 * as the first receiver (receiver clamping) and closed with a near and a far cap, giving a small
 * closed prism. Prisms are emitted as stencil-only triangle batches, drawn z-pass unless the near
 * plane is close to the prism (then z-fail). No adjacency, no meshes, no per-frame allocation.
 *
 * C99. Portable to arm-vita-eabi (Cortex-A9) and any desktop/mobile compiler.
 */
#include "shadowforge.h"
#include <math.h>
#include <string.h>
#include <stdlib.h>

#define SF_MAX_LOOP 64
#define SF_MAX_PLANES 16
#define SF_PI 3.14159265358979f

typedef struct { float x, y, z; } v3;
static inline v3 V(float x, float y, float z) { v3 r = {x, y, z}; return r; }
static inline v3 vadd(v3 a, v3 b) { return V(a.x + b.x, a.y + b.y, a.z + b.z); }
static inline v3 vsub(v3 a, v3 b) { return V(a.x - b.x, a.y - b.y, a.z - b.z); }
static inline v3 vmul(v3 a, float s) { return V(a.x * s, a.y * s, a.z * s); }
static inline float vdot(v3 a, v3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static inline v3 vcross(v3 a, v3 b) { return V(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x); }
static inline float vlen(v3 a) { return sqrtf(vdot(a, a)); }
static inline v3 vnorm(v3 a) { float l = vlen(a); return l > 1e-20f ? vmul(a, 1.0f / l) : V(0, 0, 0); }
static inline v3 vload(const float *p) { return V(p[0], p[1], p[2]); }
static inline void vstore(float *p, v3 a) { p[0] = a.x; p[1] = a.y; p[2] = a.z; }
static inline float sf_minf(float a, float b) { return a < b ? a : b; }
static inline float sf_maxf(float a, float b) { return a > b ? a : b; }
static void basis(v3 n, v3 *t, v3 *b) {
    *t = fabsf(n.x) > 0.9f ? vnorm(vcross(n, V(0, 1, 0))) : vnorm(vcross(n, V(1, 0, 0)));
    *b = vcross(n, *t);
}
static v3 xform_point(const float m[16], v3 p) {
    return V(m[0] * p.x + m[4] * p.y + m[8] * p.z + m[12], m[1] * p.x + m[5] * p.y + m[9] * p.z + m[13], m[2] * p.x + m[6] * p.y + m[10] * p.z + m[14]);
}

typedef struct proxy {
    sf_proxy_type type;
    v3 a, b; float r;          /* object space */
    int pts, npts;             /* offset/count in point pool (hull) */
    v3 wa, wb; float wr;       /* world space (spheres/capsules) */
    int world_override;
    uint32_t flags;
    const void *owner;
} proxy;

typedef struct caster {
    int used;
    uint32_t flags;
    int first, count;
    float m[16];
    float scale;
} caster;

typedef struct worker {
    float *verts; uint16_t *idx; sf_batch *batches; int nv, ni, nb, maxv, maxi, maxb;
    v3 scratch[64]; v3 lmin, lmax; int any, drawn, culled, zfail;
} worker;

struct sf_context {
    sf_config cfg;
    sf_allocator al;
    caster *casters;
    proxy *proxies; int nproxies;
    v3 *pool; int npool, cappool;
    sf_light *lights; uint8_t *light_on;
    sf_plane planes[SF_MAX_PLANES]; int nplanes;
    sf_heightgrid grid; int has_grid;
    float *verts; uint16_t *idx; sf_batch *batches; sf_resolve *resolves;
    int nv, ni, nb, nr;
    /* resident static prisms (cfg.static_resident) */
    float *sverts; uint16_t *sidx; sf_batch *sbatches;
    int snv, sni, snb;
    int static_dirty; uint32_t static_gen; int static_overflow;
    sf_light static_key[8]; uint8_t static_key_on[8];
    v3 static_min[8], static_max[8]; int static_any[8];
    struct sprism { uint32_t first_index, index_count, base_vertex, first_vertex; uint16_t n; uint8_t light, sample; v3 bmin, bmax; float T; } *sprisms;
    int nsp, maxsp;
    sf_batch *sframe; int nsframe;   /* per-frame draw ranges over the resident static buffers */
    sf_drawlist dl;
    v3 *scratch_w;             /* world points of one hull proxy */
    struct worker *workers; int nworkers;
    /* precomputed loop tables (capsule_segments) */
    float hc[SF_MAX_LOOP][2];   /* cos/sin of -pi/2 + pi*i/seg, i = 0..seg (half circle) */
    float cc_[SF_MAX_LOOP][2];  /* cos/sin of pi*i/seg, i = 0..2seg-1 (full circle) */
    float loop_scale;           /* 1/cos(pi/(2 seg)) */
    float cos_cache_angle;
    /* static prism cache */
};


/* ------------------------------------------------------------------ allocation */
/* number of prism sets per light: K jittered samples, or N nested penumbra layers */
static int num_sets(const sf_config *c) {
    int K = c->light_samples > 16 ? 16 : (c->light_samples < 1 ? 1 : c->light_samples);
    if (K > 1) return K;
    if (c->penumbra_bracket <= 0) return 1;
    return c->penumbra_bracket == 1 ? 2 : (c->penumbra_bracket > 8 ? 8 : c->penumbra_bracket);
}

static void *def_alloc(void *u, size_t s, size_t a) { (void)u; (void)a; return malloc(s); }
static void def_free(void *u, void *p) { (void)u; free(p); }
static void *A(sf_context *c, size_t s) { void *p = c->al.alloc(c->al.user, s ? s : 1, 16); if (p) memset(p, 0, s); return p; }

void sf_config_preset(sf_config *c, sf_quality_preset q) {
    memset(c, 0, sizeof *c);
    c->max_casters = 256; c->max_proxies = 2048; c->max_lights = 4;
    c->max_vertices = 65535 * 2; c->max_indices = 65535 * 6; c->max_batches = 64;
    c->hull_max_loop = 16; c->light_samples = 1; c->penumbra_bracket = 0;
    c->static_cache_angle = 0.002f; c->skip_hidden_caps = 1;
    c->static_resident = 1; c->max_static_vertices = 0; c->max_static_indices = 0; /* 0 = sized from max_proxies */
    c->default_max_extrusion = 30.0f; c->clamp_margin = 0.05f; c->near_margin = 0.05f; c->min_screen_size = 0.5f;
    switch (q) {
    case SF_QUALITY_VITA_LOW: c->capsule_segments = 3; c->hull_max_loop = 8; c->default_max_extrusion = 15.0f; break;
    case SF_QUALITY_VITA: c->capsule_segments = 4; c->hull_max_loop = 12; break;
    case SF_QUALITY_MOBILE: c->capsule_segments = 6; c->penumbra_bracket = 1; break;
    case SF_QUALITY_HIGH: c->capsule_segments = 8; c->hull_max_loop = 24; c->penumbra_bracket = 4; break;
    }
}

sf_context *sf_create(const sf_config *cfg, const sf_allocator *al) {
    sf_allocator d = {def_alloc, def_free, NULL};
    if (!al) al = &d;
    sf_context *c = (sf_context *)al->alloc(al->user, sizeof(sf_context), 16);
    if (!c) return NULL;
    memset(c, 0, sizeof *c);
    c->al = *al; c->cfg = *cfg;
    if (c->cfg.capsule_segments < 2) c->cfg.capsule_segments = 2;
    if (c->cfg.capsule_segments > SF_MAX_LOOP / 2 - 1) c->cfg.capsule_segments = SF_MAX_LOOP / 2 - 1;
    {
        int seg = c->cfg.capsule_segments;
        for (int i = 0; i <= seg; i++) { float a = -SF_PI * 0.5f + SF_PI * i / seg; c->hc[i][0] = cosf(a); c->hc[i][1] = sinf(a); }
        for (int i = 0; i < 2 * seg; i++) { float a = SF_PI * i / seg; c->cc_[i][0] = cosf(a); c->cc_[i][1] = sinf(a); }
        c->loop_scale = 1.0f / cosf(SF_PI / (2 * seg));
        c->cos_cache_angle = cosf(c->cfg.static_cache_angle);
    }
    if (c->cfg.hull_max_loop < 3) c->cfg.hull_max_loop = 3;
    if (c->cfg.hull_max_loop > SF_MAX_LOOP) c->cfg.hull_max_loop = SF_MAX_LOOP;
    if (c->cfg.light_samples < 1) c->cfg.light_samples = 1;
    c->casters = (caster *)A(c, sizeof(caster) * cfg->max_casters);
    c->proxies = (proxy *)A(c, sizeof(proxy) * cfg->max_proxies);
    c->cappool = cfg->max_hull_points > 0 ? cfg->max_hull_points : cfg->max_proxies * 26;
    c->pool = (v3 *)A(c, sizeof(v3) * c->cappool);
    c->lights = (sf_light *)A(c, sizeof(sf_light) * cfg->max_lights);
    c->light_on = (uint8_t *)A(c, cfg->max_lights);
    c->verts = (float *)A(c, sizeof(float) * 3 * cfg->max_vertices);
    c->idx = (uint16_t *)A(c, sizeof(uint16_t) * cfg->max_indices);
    c->batches = (sf_batch *)A(c, sizeof(sf_batch) * cfg->max_batches);
    c->resolves = (sf_resolve *)A(c, sizeof(sf_resolve) * cfg->max_lights);
    c->scratch_w = (v3 *)A(c, sizeof(v3) * 64);
    if (c->cfg.max_lights > 8) c->cfg.max_lights = 8;
    if (c->cfg.static_resident) {
        int sets_ = num_sets(&c->cfg);
        int loopv = c->cfg.hull_max_loop > 2 * c->cfg.capsule_segments + 2 ? c->cfg.hull_max_loop : 2 * c->cfg.capsule_segments + 2;
        long autov = (long)c->cfg.max_proxies * sets_ * 2 * loopv;
        if (autov > 4 * 65535) autov = 4 * 65535;
        if (c->cfg.max_static_vertices <= 0) c->cfg.max_static_vertices = (int)autov;
        if (c->cfg.max_static_indices <= 0) c->cfg.max_static_indices = c->cfg.max_static_vertices * 5;
        c->sverts = (float *)A(c, sizeof(float) * 3 * c->cfg.max_static_vertices);
        c->sidx = (uint16_t *)A(c, sizeof(uint16_t) * c->cfg.max_static_indices);
        c->sbatches = (sf_batch *)A(c, sizeof(sf_batch) * c->cfg.max_batches);
        c->maxsp = c->cfg.max_proxies * num_sets(&c->cfg) * c->cfg.max_lights;
        c->sprisms = (struct sprism *)A(c, sizeof(*c->sprisms) * c->maxsp);
        c->sframe = (sf_batch *)A(c, sizeof(sf_batch) * (c->maxsp + 16));
        if (!c->sverts || !c->sidx || !c->sbatches || !c->sprisms || !c->sframe) { sf_destroy(c); return NULL; }
    }
    c->static_dirty = 1;
    c->nworkers = (c->cfg.workers > 1 && c->cfg.parallel_for) ? (c->cfg.workers > 8 ? 8 : c->cfg.workers) : 0;
    if (c->nworkers) {
        c->workers = (struct worker *)A(c, sizeof(struct worker) * c->nworkers);
        if (!c->workers) { sf_destroy(c); return NULL; }
        for (int w = 0; w < c->nworkers; w++) {
            struct worker *W = &c->workers[w];
            W->maxv = c->cfg.max_vertices / c->nworkers; W->maxi = c->cfg.max_indices / c->nworkers; W->maxb = 16;
            W->verts = (float *)A(c, sizeof(float) * 3 * W->maxv); W->idx = (uint16_t *)A(c, sizeof(uint16_t) * W->maxi);
            W->batches = (sf_batch *)A(c, sizeof(sf_batch) * W->maxb);
            if (!W->verts || !W->idx || !W->batches) { sf_destroy(c); return NULL; }
        }
    }

    if (!c->casters || !c->proxies || !c->pool || !c->lights || !c->verts || !c->idx || !c->batches || !c->resolves || !c->scratch_w) { sf_destroy(c); return NULL; }
    return c;
}

void sf_destroy(sf_context *c) {
    if (!c) return;
    if (c->workers) for (int w = 0; w < c->nworkers; w++) {
        if (c->workers[w].verts) c->al.free(c->al.user, c->workers[w].verts);
        if (c->workers[w].idx) c->al.free(c->al.user, c->workers[w].idx);
        if (c->workers[w].batches) c->al.free(c->al.user, c->workers[w].batches);
    }
    void *p[] = {c->workers, c->casters, c->proxies, c->pool, c->lights, c->light_on, c->verts, c->idx, c->batches, c->resolves, c->scratch_w, c->sverts, c->sidx, c->sbatches, c->sprisms, c->sframe};
    for (size_t i = 0; i < sizeof p / sizeof p[0]; i++) if (p[i]) c->al.free(c->al.user, p[i]);
    c->al.free(c->al.user, c);
}

/* ------------------------------------------------------------------ casters */
sf_caster sf_caster_create(sf_context *c, const sf_proxy_desc *pd, int n, uint32_t flags) {
    int slot = -1;
    for (int i = 0; i < c->cfg.max_casters; i++) if (!c->casters[i].used) { slot = i; break; }
    if (slot < 0 || c->nproxies + n > c->cfg.max_proxies) return -1;
    int need = 0;
    for (int i = 0; i < n; i++) if (pd[i].type == SF_PROXY_HULL) need += pd[i].num_points > 64 ? 64 : pd[i].num_points;
    if (c->npool + need > c->cappool) return -1;
    caster *k = &c->casters[slot];
    memset(k, 0, sizeof *k);
    if (flags & SF_CASTER_STATIC) c->static_dirty = 1;
    k->used = 1; k->flags = flags; k->first = c->nproxies; k->count = n; k->scale = 1;
    for (int i = 0; i < 16; i++) k->m[i] = (i % 5 == 0) ? 1.f : 0.f;
    for (int i = 0; i < n; i++) {
        proxy *p = &c->proxies[c->nproxies++];
        memset(p, 0, sizeof *p);
        p->type = pd[i].type; p->flags = pd[i].flags; p->owner = k; p->a = vload(pd[i].a); p->b = vload(pd[i].b); p->r = pd[i].radius;
        if (p->type == SF_PROXY_HULL) {
            int np = pd[i].num_points > 64 ? 64 : pd[i].num_points;
            p->pts = c->npool; p->npts = np;
            for (int j = 0; j < np; j++) c->pool[c->npool++] = vload(pd[i].points + 3 * j);
        }
        p->wa = p->a; p->wb = p->b; p->wr = p->r;
    }
    return slot;
}

void sf_caster_destroy(sf_context *c, sf_caster h) {
    if (h < 0 || h >= c->cfg.max_casters) return;
    if (c->casters[h].flags & SF_CASTER_STATIC) c->static_dirty = 1;
    c->casters[h].used = 0; /* proxies leak until reset (append-only pool) */
}
void sf_caster_set_flags(sf_context *c, sf_caster h, uint32_t f) {
    if (h < 0 || h >= c->cfg.max_casters) return;
    if ((c->casters[h].flags | f) & SF_CASTER_STATIC) if (c->casters[h].flags != f) c->static_dirty = 1;
    c->casters[h].flags = f;
}
void sf_invalidate_static(sf_context *c) { c->static_dirty = 1; }

void sf_caster_set_transform(sf_context *c, sf_caster h, const float m[16]) {
    if (h < 0 || h >= c->cfg.max_casters || !c->casters[h].used) return;
    caster *k = &c->casters[h];
    if (memcmp(k->m, m, sizeof k->m) != 0 && (k->flags & SF_CASTER_STATIC)) c->static_dirty = 1;
    memcpy(k->m, m, sizeof k->m);
    k->scale = vlen(V(m[0], m[1], m[2]));
    for (int i = 0; i < k->count; i++) {
        proxy *p = &c->proxies[k->first + i];
        if (p->world_override) continue;
        p->wa = xform_point(m, p->a); p->wb = xform_point(m, p->b); p->wr = p->r * k->scale;
    }
}

void sf_caster_set_world_capsule(sf_context *c, sf_caster h, int pi, const float a[3], const float b[3], float r) {
    if (h < 0 || !c->casters[h].used || pi >= c->casters[h].count) return;
    proxy *p = &c->proxies[c->casters[h].first + pi];
    p->wa = vload(a); p->wb = vload(b); p->wr = r; p->world_override = 1;
    if (p->type == SF_PROXY_SPHERE && vlen(vsub(p->wa, p->wb)) > 0) p->type = SF_PROXY_CAPSULE;
}

/* ------------------------------------------------------------------ fitting helpers */
void sf_fit_capsule(const float *xyz, int n, int inscribed, sf_proxy_desc *out) {
    memset(out, 0, sizeof *out);
    if (n <= 0) return;
    v3 c = V(0, 0, 0);
    for (int i = 0; i < n; i++) c = vadd(c, vload(xyz + 3 * i));
    c = vmul(c, 1.0f / n);
    float C[3][3] = {{0}};
    for (int i = 0; i < n; i++) {
        v3 d = vsub(vload(xyz + 3 * i), c); float dd[3] = {d.x, d.y, d.z};
        for (int a = 0; a < 3; a++) for (int b = 0; b < 3; b++) C[a][b] += dd[a] * dd[b];
    }
    v3 ax = V(0.577f, 0.577f, 0.577f);
    for (int it = 0; it < 48; it++) {
        v3 m = V(C[0][0] * ax.x + C[0][1] * ax.y + C[0][2] * ax.z, C[1][0] * ax.x + C[1][1] * ax.y + C[1][2] * ax.z, C[2][0] * ax.x + C[2][1] * ax.y + C[2][2] * ax.z);
        if (vlen(m) < 1e-20f) break;
        ax = vnorm(m);
    }
    float tmin = 1e30f, tmax = -1e30f, rmax = 0;
    for (int i = 0; i < n; i++) {
        v3 d = vsub(vload(xyz + 3 * i), c); float t = vdot(d, ax);
        tmin = sf_minf(tmin, t); tmax = sf_maxf(tmax, t);
        rmax = sf_maxf(rmax, vlen(vsub(d, vmul(ax, t))));
    }
    float r;
    if (inscribed) {
        /* inscribed: radius = smallest extent of the cross-section (min over 8 directions around the
         * axis of the max support), segment shortened so the end caps stay inside the extent. */
        v3 t1, t2; basis(ax, &t1, &t2);
        float rin = 1e30f;
        for (int k = 0; k < 8; k++) {
            float ang = SF_PI * k / 8; v3 dir = vadd(vmul(t1, cosf(ang)), vmul(t2, sinf(ang)));
            float lo = 1e30f, hi = -1e30f;
            for (int i = 0; i < n; i++) { float s = vdot(vsub(vload(xyz + 3 * i), c), dir); lo = sf_minf(lo, s); hi = sf_maxf(hi, s); }
            rin = sf_minf(rin, sf_minf(-lo, hi));
        }
        r = sf_maxf(rin, 1e-4f);
    } else r = rmax;
    float s0 = tmin + r, s1 = tmax - r;
    if (s0 > s1) s0 = s1 = 0.5f * (tmin + tmax);
    v3 A_ = vadd(c, vmul(ax, s0)), B_ = vadd(c, vmul(ax, s1));
    if (!inscribed) { /* make conservative w.r.t. the shortened segment */
        float rc = 0; v3 ab = vsub(B_, A_); float L2 = vdot(ab, ab);
        for (int i = 0; i < n; i++) {
            v3 p = vload(xyz + 3 * i); float t = L2 > 0 ? vdot(vsub(p, A_), ab) / L2 : 0; t = t < 0 ? 0 : (t > 1 ? 1 : t);
            rc = sf_maxf(rc, vlen(vsub(p, vadd(A_, vmul(ab, t)))));
        }
        r = rc;
    }
    out->type = SF_PROXY_CAPSULE; vstore(out->a, A_); vstore(out->b, B_); out->radius = r;
}

int sf_fit_hull_points(const float *xyz, int n, float *out, int max_out) {
    static const signed char D[26][3] = {{1,0,0},{-1,0,0},{0,1,0},{0,-1,0},{0,0,1},{0,0,-1},{1,1,0},{1,-1,0},{-1,1,0},{-1,-1,0},{1,0,1},{1,0,-1},{-1,0,1},{-1,0,-1},{0,1,1},{0,1,-1},{0,-1,1},{0,-1,-1},{1,1,1},{1,1,-1},{1,-1,1},{1,-1,-1},{-1,1,1},{-1,1,-1},{-1,-1,1},{-1,-1,-1}};
    int sel[26], ns = 0;
    for (int d = 0; d < 26 && n > 0; d++) {
        v3 dir = V(D[d][0], D[d][1], D[d][2]); int best = 0; float bv = -1e30f;
        for (int i = 0; i < n; i++) { float s = vdot(vload(xyz + 3 * i), dir); if (s > bv) { bv = s; best = i; } }
        int dup = 0; for (int k = 0; k < ns; k++) if (sel[k] == best) dup = 1;
        if (!dup) sel[ns++] = best;
    }
    if (ns > max_out) ns = max_out;
    for (int k = 0; k < ns; k++) memcpy(out + 3 * k, xyz + 3 * sel[k], 3 * sizeof(float));
    return ns;
}

/* ------------------------------------------------------------------ lights & receivers */
int sf_set_light(sf_context *c, int s, const sf_light *l) {
    if (s < 0 || s >= c->cfg.max_lights) return -1;
    c->lights[s] = *l; c->light_on[s] = 1;
    if (c->lights[s].stencil_bits <= 0 || c->lights[s].stencil_bits > 8) c->lights[s].stencil_bits = 4;
    return 0;
}
void sf_clear_light(sf_context *c, int s) { if (s >= 0 && s < c->cfg.max_lights) c->light_on[s] = 0; }
void sf_set_receiver_planes(sf_context *c, const sf_plane *p, int n) {
    c->nplanes = n > SF_MAX_PLANES ? SF_MAX_PLANES : n;
    memcpy(c->planes, p, sizeof(sf_plane) * c->nplanes);
    c->static_dirty = 1;
}
void sf_set_receiver_heightgrid(sf_context *c, const sf_heightgrid *g) { if (g) { c->grid = *g; c->has_grid = 1; } else c->has_grid = 0; c->static_dirty = 1; }

/* distance along unit d from p until p passes below/behind the first receiver */
static float clamp_distance(const sf_context *c, v3 p, v3 d, float maxlen, int *byPlane) {
    float t = maxlen;
    for (int i = 0; i < c->nplanes; i++) {
        v3 n = vload(c->planes[i].n);
        float dn = vdot(n, d), s = vdot(n, p) + c->planes[i].d;
        if (dn < -1e-6f && s > 0) t = sf_minf(t, s / -dn);
        else if (s <= 0 && dn < 0) t = sf_minf(t, 0); /* already behind the plane: nothing to shadow beyond */
    }
    if (byPlane) *byPlane = t < maxlen;
    if (c->has_grid && d.y < -1e-4f) {
        const sf_heightgrid *g = &c->grid;
        float step = g->cell * 0.5f;
        for (float s = 0; s < t; s += step) {
            v3 q = vadd(p, vmul(d, s));
            int i = (int)floorf((q.x - g->origin_x) / g->cell), j = (int)floorf((q.z - g->origin_z) / g->cell);
            if (i < 0 || j < 0 || i >= g->nx || j >= g->nz) continue;
            if (q.y < g->min_height[j * g->nx + i]) { t = sf_minf(t, s + step); break; }
        }
    }
    return t < 0 ? 0 : t;
}

/* ------------------------------------------------------------------ loops */
/* 2-D convex hull (Andrew monotone chain) of points (u,v); returns CCW indices. */
static int hull2d(const float *u, const float *v, int n, int *out) {
    int idx[64]; for (int i = 0; i < n; i++) idx[i] = i;
    for (int i = 1; i < n; i++) { int k = idx[i], j = i - 1; while (j >= 0 && (u[idx[j]] > u[k] || (u[idx[j]] == u[k] && v[idx[j]] > v[k]))) { idx[j + 1] = idx[j]; j--; } idx[j + 1] = k; }
    int h[130], m = 0;
    for (int i = 0; i < n; i++) {
        while (m >= 2) { int a = h[m - 2], b = h[m - 1], cc = idx[i]; float cr = (u[b] - u[a]) * (v[cc] - v[a]) - (v[b] - v[a]) * (u[cc] - u[a]); if (cr <= 0) m--; else break; }
        h[m++] = idx[i];
    }
    for (int i = n - 2, lo = m + 1; i >= 0; i--) {
        while (m >= lo) { int a = h[m - 2], b = h[m - 1], cc = idx[i]; float cr = (u[b] - u[a]) * (v[cc] - v[a]) - (v[b] - v[a]) * (u[cc] - u[a]); if (cr <= 0) m--; else break; }
        h[m++] = idx[i];
    }
    m = m > 1 ? m - 1 : m;
    for (int i = 0; i < m; i++) out[i] = h[i];
    return m;
}

/* Builds the silhouette loop of proxy p seen along d (unit, light travel direction) from light
 * position lp (point lights; NULL = directional). Loop is CCW around +d when seen from the light,
 * i.e. CCW in the (t, b) frame with t x b = -d. */
static int build_loop(sf_context *c, const proxy *p, v3 d, v3 t, v3 b, const v3 *lp, v3 *loop, const v3 *scratch) {
    /* (t, b) is a basis of the plane orthogonal to d with t x b = -d */
    int n = 0;
    if (p->type == SF_PROXY_SPHERE || p->type == SF_PROXY_CAPSULE) {
        int seg = c->cfg.capsule_segments;
        v3 A_ = p->wa, B_ = p->type == SF_PROXY_CAPSULE ? p->wb : p->wa;
        v3 ab = vsub(B_, A_);
        float ad = vdot(ab, d);
        v3 perp = vsub(ab, vmul(d, ad));
        /* circumscribed polygon: radius scaled by 1/cos(pi/(2 seg)) so the polygon contains the disc */
        float r = p->wr * c->loop_scale;
        float pl2 = vdot(perp, perp), ab2 = vdot(ab, ab);
        if (pl2 < 1e-10f * (1 + ab2)) {
            /* sphere, or segment parallel to the light: a circle around the end nearer the light */
            v3 cc = ad > 0 ? A_ : B_;
            v3 tr = vmul(t, r), br = vmul(b, r);
            for (int i = 0; i < 2 * seg; i++)
                loop[n++] = vadd(cc, vadd(vmul(tr, c->cc_[i][0]), vmul(br, c->cc_[i][1])));
        } else {
            v3 u = vmul(perp, r / sqrtf(pl2));           /* r * unit perp */
            v3 w = vcross(vmul(d, -1), u);               /* |w| = r, u x w ~ -d: CCW like (t, b) */
            /* half circle around B from +w through +u to -w, then around A from -w through -u to +w */
            for (int i = 0; i <= seg; i++)
                loop[n++] = vadd(B_, vadd(vmul(u, c->hc[i][0]), vmul(w, c->hc[i][1])));
            for (int i = 0; i <= seg; i++) /* angle + pi */
                loop[n++] = vsub(A_, vadd(vmul(u, c->hc[i][0]), vmul(w, c->hc[i][1])));
        }
    } else if (p->type == SF_PROXY_BOX) {
        /* Silhouette of an oriented box: the 6 corners adjacent to the corner nearest the light,
         * in cyclic order (flip x, xy, y, yz, z, zx). Degenerates gracefully to 4 distinct corners. */
        const caster *kc = (const caster *)p->owner;
        const float *m = kc->m;
        v3 X = vmul(V(m[0], m[1], m[2]), p->b.x), Y = vmul(V(m[4], m[5], m[6]), p->b.y), Z = vmul(V(m[8], m[9], m[10]), p->b.z);
        v3 C = xform_point(m, p->a);
        if (lp) d = vnorm(vsub(C, *lp));
        /* corner nearest the light: signs opposite to d along each axis */
        float sx = vdot(X, d) > 0 ? -1.f : 1.f, sy = vdot(Y, d) > 0 ? -1.f : 1.f, sz = vdot(Z, d) > 0 ? -1.f : 1.f;
        static const signed char F[6][3] = {{-1, 1, 1}, {-1, -1, 1}, {1, -1, 1}, {1, -1, -1}, {1, 1, -1}, {-1, 1, -1}};
        for (int i = 0; i < 6; i++)
            loop[n++] = vadd(C, vadd(vmul(X, sx * F[i][0]), vadd(vmul(Y, sy * F[i][1]), vmul(Z, sz * F[i][2]))));
        /* orientation: the hexagon is convex, so the triangle (0, 2, 4) has its winding */
        float u0 = vdot(loop[0], t), v0 = vdot(loop[0], b), u2 = vdot(loop[2], t), v2 = vdot(loop[2], b), u4 = vdot(loop[4], t), v4 = vdot(loop[4], b);
        float area = (u2 - u0) * (v4 - v0) - (v2 - v0) * (u4 - u0);
        if (area < 0) for (int i = 0; i < 3; i++) { v3 tmp = loop[i]; loop[i] = loop[5 - i]; loop[5 - i] = tmp; }
    } else {
        int np = p->npts;
        if (np < 3) return 0;
        const caster *k = NULL; (void)k;
        float uu[64], vv[64];
        for (int i = 0; i < np; i++) {
            v3 q = scratch[i];
            if (lp) { v3 rel = vsub(q, *lp); float z = vdot(rel, d); if (z < 1e-4f) z = 1e-4f; uu[i] = vdot(rel, t) / z; vv[i] = vdot(rel, b) / z; }
            else { uu[i] = vdot(q, t); vv[i] = vdot(q, b); }
        }
        int hi[64];
        int m = hull2d(uu, vv, np, hi);
        int maxl = c->cfg.hull_max_loop;
        if (m <= maxl) {
            for (int i = 0; i < m; i++) loop[n++] = scratch[hi[i]];
        } else {
            /* Conservative reduction: repeatedly remove the edge whose removal (extending its two
             * neighbouring edges to their intersection) adds the least area. The polygon only grows,
             * so the shadow stays conservative. */
            float U[64], W[64], Z[64];
            for (int i = 0; i < m; i++) {
                v3 q = scratch[hi[i]];
                U[i] = uu[hi[i]]; W[i] = vv[hi[i]];
                Z[i] = lp ? vdot(vsub(q, *lp), d) : vdot(q, d);
            }
            while (m > maxl) {
                int best = -1; float bestA = 1e30f, bx = 0, by = 0;
                for (int i = 0; i < m; i++) {
                    int ip = (i + m - 1) % m, i1 = (i + 1) % m, i2 = (i + 2) % m;
                    float d1x = U[i] - U[ip], d1y = W[i] - W[ip];      /* direction of edge prev->i */
                    float d2x = U[i1] - U[i2], d2y = W[i1] - W[i2];    /* direction of edge next->i+1 (reversed) */
                    float den = d1x * d2y - d1y * d2x;
                    if (fabsf(den) < 1e-12f) continue;
                    float ex = U[i1] - U[i], ey = W[i1] - W[i];
                    float s_ = (ex * d2y - ey * d2x) / den, r_ = (ex * d1y - ey * d1x) / den;
                    if (s_ <= 0 || r_ <= 0) continue;
                    float X = U[i] + s_ * d1x, Y = W[i] + s_ * d1y;
                    float A2 = fabsf((U[i1] - U[i]) * (Y - W[i]) - (W[i1] - W[i]) * (X - U[i]));
                    if (A2 < bestA) { bestA = A2; best = i; bx = X; by = Y; }
                }
                if (best < 0) break;
                int i1 = (best + 1) % m;
                U[best] = bx; W[best] = by; Z[best] = 0.5f * (Z[best] + Z[i1]);
                for (int k2 = i1; k2 + 1 < m; k2++) { U[k2] = U[k2 + 1]; W[k2] = W[k2 + 1]; Z[k2] = Z[k2 + 1]; }
                m--;
                if (i1 == 0) { /* removed index 0: rotate so arrays stay consistent */ }
            }
            for (int i = 0; i < m; i++) {
                if (lp) loop[n++] = vadd(*lp, vmul(vadd(vadd(vmul(t, U[i]), vmul(b, W[i])), d), Z[i]));
                else loop[n++] = vadd(vadd(vmul(t, U[i]), vmul(b, W[i])), vmul(d, Z[i]));
            }
        }
    }
    return n;
}

/* ------------------------------------------------------------------ emission */
typedef struct target { float *verts; uint16_t *idx; sf_batch *batches; int *nv, *ni, *nb; int maxv, maxi, maxb; } target;

static int push_batch(target *g, sf_stencil_mode mode, int light, int sample) {
    if (*g->nb >= g->maxb) return -1;
    sf_batch *b = &g->batches[(*g->nb)++];
    b->first_index = (uint32_t)*g->ni; b->index_count = 0; b->base_vertex = (uint32_t)*g->nv; b->mode = mode; b->light = light; b->sample = sample;
    return *g->nb - 1;
}

/* returns 0 on capacity failure */
/* Prism = loop (n vertices, CCW seen from the light), far loop (n), and the "dark apex": the proxy's
 * point farthest along the light direction. The near cap is the fan apex -> loop, which follows the
 * proxy's dark side (exactly so for boxes), so a circumscribed proxy never shadows the lit side of
 * its own caster. Vertex layout: loop[0..n), far[n..2n), apex[2n]. Returns 0 on capacity failure. */
static int emit_prism(target *g, int *batch, const v3 *loop, const v3 *far_, v3 apex, int n, int nearCap, int farCap) {
    int nv = 2 * n + 1, ni = 6 * n + 3 * n * nearCap + 3 * (n - 2) * farCap;
    sf_batch *b = &g->batches[*batch];
    if (*g->nv + nv > g->maxv || *g->ni + ni > g->maxi) return 0;
    if ((*g->nv + nv) - (int)b->base_vertex > 65535) {
        int nb = push_batch(g, b->mode, b->light, b->sample);
        if (nb < 0) return 0;
        *batch = nb; b = &g->batches[nb];
    }
    uint32_t base = (uint32_t)*g->nv - b->base_vertex;
    float *vo = g->verts + 3 * *g->nv;
    for (int i = 0; i < n; i++) { vstore(vo, loop[i]); vo += 3; }
    for (int i = 0; i < n; i++) { vstore(vo, far_[i]); vo += 3; }
    vstore(vo, apex);
    *g->nv += nv;
    uint16_t *o = g->idx + *g->ni;
    /* Sides: outward normals. Near cap faces the light, far cap away. */
    for (int i = 0; i < n; i++) {
        int i1 = i + 1 == n ? 0 : i + 1;
        uint16_t a = (uint16_t)(base + i), bb = (uint16_t)(base + i1), fa = (uint16_t)(base + n + i), fb = (uint16_t)(base + n + i1);
        *o++ = a; *o++ = fa; *o++ = fb;
        *o++ = a; *o++ = fb; *o++ = bb;
    }
    if (nearCap) {
        uint16_t ap = (uint16_t)(base + 2 * n);
        for (int i = 0; i < n; i++) { *o++ = ap; *o++ = (uint16_t)(base + i); *o++ = (uint16_t)(base + (i + 1 == n ? 0 : i + 1)); }
    }
    if (farCap) for (int i = 1; i + 1 < n; i++) { *o++ = (uint16_t)(base + n); *o++ = (uint16_t)(base + n + i + 1); *o++ = (uint16_t)(base + n + i); }
    int written = (int)(o - (g->idx + *g->ni));
    *g->ni += written; b->index_count += (uint32_t)written;
    return 1;
}

/* Is point q within margin of the prism (convex loop swept along d to length T)? */
static int point_near_prism(v3 q, const v3 *loop, int n, v3 d, v3 t, v3 b, const v3 *lp, float T, float margin) {
    v3 c0 = V(0, 0, 0); for (int i = 0; i < n; i++) c0 = vadd(c0, loop[i]); c0 = vmul(c0, 1.0f / n);
    float along = vdot(vsub(q, c0), d);
    float extent = 0; for (int i = 0; i < n; i++) extent = sf_maxf(extent, fabsf(vdot(vsub(loop[i], c0), d)));
    if (along < -extent - margin || along > T + extent + margin) return 0;
    float qu = vdot(q, t), qv = vdot(q, b);
    float grow = lp ? 1.0f : 1.0f; (void)grow;
    /* point lights: the cross-section grows with distance; test against the loop scaled about the light */
    float sc = 1;
    if (lp) { float dl = vdot(vsub(c0, *lp), d); float dq = vdot(vsub(q, *lp), d); if (dl > 1e-4f && dq > dl) sc = dq / dl; }
    float cu = vdot(c0, t), cv = vdot(c0, b);
    int inside = 1;
    for (int i = 0; i < n; i++) {
        v3 pa = loop[i], pb = loop[(i + 1) % n];
        float au = cu + (vdot(pa, t) - cu) * sc, av = cv + (vdot(pa, b) - cv) * sc;
        float bu = cu + (vdot(pb, t) - cu) * sc, bv = cv + (vdot(pb, b) - cv) * sc;
        float ex = bu - au, ey = bv - av, len = sqrtf(ex * ex + ey * ey) + 1e-20f;
        float cr = (ex * (qv - av) - ey * (qu - au)) / len; /* > 0 : left of edge (inside for CCW) */
        if (cr < -margin) { inside = 0; break; }
    }
    return inside;
}

static const float SF_DISK[16][2] = {
    {0.177f, 0.000f}, {-0.226f, 0.207f}, {0.044f, -0.394f}, {0.290f, 0.354f}, {-0.535f, -0.075f}, {0.511f, -0.290f}, {-0.163f, 0.626f}, {-0.312f, -0.594f},
    {0.705f, 0.199f}, {-0.682f, 0.343f}, {0.278f, -0.746f}, {0.343f, 0.756f}, {-0.802f, -0.326f}, {0.835f, -0.318f}, {-0.380f, 0.854f}, {-0.292f, -0.912f}};


/* AABB of a prism's loop and far vertices. translated = 1: far_ = loop + T*d (directional, no tilt),
 * so only the loop is scanned and the box is extended by the offset. NEON on ARM. */
#if defined(__ARM_NEON) || defined(__ARM_NEON__)
#include <arm_neon.h>
#endif
static void aabb2(const v3 *loop, const v3 *far_, int n, int translated, v3 *omin, v3 *omax) {
#if defined(__ARM_NEON) || defined(__ARM_NEON__)
    float32x4_t mn = vld1q_f32(&loop[0].x), mx = mn;           /* reads 1 float past loop[0]: loop has SF_MAX_LOOP slots */
    for (int i = 1; i < n; i++) { float32x4_t q = vld1q_f32(&loop[i].x); mn = vminq_f32(mn, q); mx = vmaxq_f32(mx, q); }
    if (translated) {
        float32x4_t dd = vsubq_f32(vld1q_f32(&far_[0].x), vld1q_f32(&loop[0].x)), z = vdupq_n_f32(0);
        mn = vaddq_f32(mn, vminq_f32(dd, z)); mx = vaddq_f32(mx, vmaxq_f32(dd, z));
    } else for (int i = 0; i < n; i++) { float32x4_t q = vld1q_f32(&far_[i].x); mn = vminq_f32(mn, q); mx = vmaxq_f32(mx, q); }
    float a[4], b[4]; vst1q_f32(a, mn); vst1q_f32(b, mx);
    *omin = V(a[0], a[1], a[2]); *omax = V(b[0], b[1], b[2]);
#else
    v3 mn = loop[0], mx = loop[0];
    for (int i = 1; i < n; i++) {
        mn.x = sf_minf(mn.x, loop[i].x); mn.y = sf_minf(mn.y, loop[i].y); mn.z = sf_minf(mn.z, loop[i].z);
        mx.x = sf_maxf(mx.x, loop[i].x); mx.y = sf_maxf(mx.y, loop[i].y); mx.z = sf_maxf(mx.z, loop[i].z);
    }
    if (translated) {
        v3 dd = vsub(far_[0], loop[0]);
        mn = vadd(mn, V(sf_minf(dd.x, 0), sf_minf(dd.y, 0), sf_minf(dd.z, 0)));
        mx = vadd(mx, V(sf_maxf(dd.x, 0), sf_maxf(dd.y, 0), sf_maxf(dd.z, 0)));
    } else for (int i = 0; i < n; i++) {
        mn.x = sf_minf(mn.x, far_[i].x); mn.y = sf_minf(mn.y, far_[i].y); mn.z = sf_minf(mn.z, far_[i].z);
        mx.x = sf_maxf(mx.x, far_[i].x); mx.y = sf_maxf(mx.y, far_[i].y); mx.z = sf_maxf(mx.z, far_[i].z);
    }
    *omin = mn; *omax = mx;
#endif
}

enum { PASS_DYNAMIC = 0, PASS_STATIC = 1 };

/* Builds the prisms of light li for the casters selected by pass into target g. Returns 1 if any
 * prism was emitted, -1 on capacity failure; accumulates the prisms' world AABB. */
typedef struct light_ctx {
    const sf_light *L; int li, pass, dirl, K, sets;
    v3 Ld, Lp, Lt, Lb; float tanSize, zm;
    const v3 *nc;
    int bz, bf;            /* z-pass / z-fail batch of this light in the target */
    v3 lmin, lmax; int any;
    int drawn, culled, zfail;   /* per-call stats (workers run concurrently) */
    v3 *scratch;                /* 64 world points (hull proxies) */
    int c0, c1;                 /* caster index range */
} light_ctx;

/* Far vertices for one set (tilt 0 = hard; +-1 = penumbra boundaries), AABB, z-pass/z-fail choice,
 * emission. Returns 0 on capacity failure. */
/* base[i] = loop[i] + T * d_i (untilted far vertex); tiltv[i] = outward unit vector * tan(alpha) * T
 * (shared by all penumbra layers of a proxy) */
static int finish_prism(sf_context *c, target *g, light_ctx *x, const proxy *p, const v3 *loop, int n, v3 apex, v3 d,
                        const v3 *lpp, float T, int allClamped, float tilt, const v3 *base, const v3 *tiltv, int set) {
    v3 far_[SF_MAX_LOOP + 1];
    if (tilt != 0) for (int i = 0; i < n; i++) far_[i] = vadd(base[i], vmul(tiltv[i], tilt));
    else for (int i = 0; i < n; i++) far_[i] = base[i];
    v3 bmin, bmax;
    aabb2(loop, far_, n, x->dirl && tilt == 0, &bmin, &bmax);
    x->lmin.x = sf_minf(x->lmin.x, bmin.x); x->lmin.y = sf_minf(x->lmin.y, bmin.y); x->lmin.z = sf_minf(x->lmin.z, bmin.z);
    x->lmax.x = sf_maxf(x->lmax.x, bmax.x); x->lmax.y = sf_maxf(x->lmax.y, bmax.y); x->lmax.z = sf_maxf(x->lmax.z, bmax.z);
    /* z-pass unless the near-plane rectangle may be inside the prism (resident static prisms are stored
     * in z-pass form; near-camera ones are re-emitted per frame by sf_build) */
    int zfail = 0;
    const v3 q = x->nc[4]; float zm = x->zm;
    if (x->pass != PASS_STATIC && q.x > bmin.x - zm && q.x < bmax.x + zm && q.y > bmin.y - zm && q.y < bmax.y + zm && q.z > bmin.z - zm && q.z < bmax.z + zm) {
        v3 Pt, Pb;
        if (x->dirl && x->K == 1) { Pt = x->Lt; Pb = x->Lb; } else basis(vmul(d, -1), &Pt, &Pb);
        zfail = point_near_prism(q, loop, n, d, Pt, Pb, lpp, T, zm);
    }
    int *bt = zfail ? &x->bf : &x->bz;
    int skip = !zfail && c->cfg.skip_hidden_caps;
    uint32_t fi0 = (uint32_t)*g->ni, fv0 = (uint32_t)*g->nv;
    if (!emit_prism(g, bt, loop, far_, apex, n, !(skip && (p->flags & SF_PROXY_INSIDE)), !(skip && allClamped))) return 0;
    if (x->pass == PASS_STATIC && c->nsp < c->maxsp) {
        struct sprism *sp = &c->sprisms[c->nsp++];
        sp->first_index = fi0; sp->index_count = (uint32_t)*g->ni - fi0; sp->first_vertex = fv0;
        sp->base_vertex = g->batches[*bt].base_vertex; sp->n = (uint16_t)n; sp->light = (uint8_t)x->li; sp->sample = 0; (void)set; /* all sets share one stencil count: ranges merge */
        sp->bmin = bmin; sp->bmax = bmax; sp->T = T;
    }
    x->any = 1;
    x->drawn++;
    if (zfail) x->zfail++;
    return 1;
}

/* Builds the prisms of light li for the casters selected by pass into target g. Every set (layers or
 * jittered samples) counts into the same stencil, so one z-pass and one z-fail batch suffice.
 * Returns 1 if any prism was emitted, 0 if none, -1 on capacity failure; accumulates the AABB. */
static int build_light_range(sf_context *c, int li, int pass, target *g, const v3 *nc, float nearRad, v3 *lminOut, v3 *lmaxOut,
                             int c0, int c1, int cstep, v3 *scratch, int *drawn, int *culled, int *zfailOut) {
    light_ctx X; light_ctx *x = &X;
    x->drawn = x->culled = x->zfail = 0; x->scratch = scratch; x->c0 = c0; x->c1 = c1;
    v3 loop[SF_MAX_LOOP + 1];
    x->L = &c->lights[li]; x->li = li; x->pass = pass; x->nc = nc;
    x->dirl = x->L->type == SF_LIGHT_DIRECTIONAL;
    x->Ld = vnorm(vload(x->L->direction)); x->Lp = vload(x->L->position);
    x->K = c->cfg.light_samples > 16 ? 16 : (c->cfg.light_samples < 1 ? 1 : c->cfg.light_samples);
    x->sets = num_sets(&c->cfg);
    x->tanSize = tanf(x->L->size > 0 ? x->L->size : 0);
    basis(vmul(x->Ld, -1), &x->Lt, &x->Lb);
    x->zm = nearRad + c->cfg.near_margin;
    x->lmin = *lminOut; x->lmax = *lmaxOut; x->any = 0;
    x->bz = push_batch(g, SF_ZPASS, li, 0);
    x->bf = pass == PASS_STATIC ? -1 : push_batch(g, SF_ZFAIL, li, 0);
    if (x->bz < 0 || (pass != PASS_STATIC && x->bf < 0)) return -1;
    const sf_light *L = x->L;
    float maxlen = c->cfg.default_max_extrusion;
    if (!x->dirl && L->range > 0) maxlen = sf_minf(maxlen, L->range);
    for (int ci = c0; ci < c1; ci += cstep) {
        caster *k = &c->casters[ci];
        if (!k->used || (k->flags & SF_CASTER_HIDDEN)) continue;
        int isStatic = (k->flags & SF_CASTER_STATIC) != 0;
        if (c->cfg.static_resident && !c->static_overflow && (pass == PASS_STATIC) != isStatic) continue;
        for (int pi = 0; pi < k->count; pi++) {
            proxy *p = &c->proxies[k->first + pi];
            v3 cen;
            if (p->type == SF_PROXY_HULL) {
                if (p->npts < 3) continue;
                cen = V(0, 0, 0);
                for (int j = 0; j < p->npts; j++) { scratch[j] = xform_point(k->m, c->pool[p->pts + j]); cen = vadd(cen, scratch[j]); }
                cen = vmul(cen, 1.0f / p->npts);
            } else if (p->type == SF_PROXY_BOX) cen = xform_point(k->m, p->a);
            else cen = p->type == SF_PROXY_CAPSULE ? vmul(vadd(p->wa, p->wb), 0.5f) : p->wa;
            /* light-range / spot culling (on the centre light position) */
            if (!x->dirl) {
                float dist = vlen(vsub(cen, x->Lp));
                if (L->range > 0 && dist > L->range + 4.0f) { x->culled++; continue; }
                if (L->type == SF_LIGHT_SPOT && L->spot_cos_outer > -1) {
                    float cs = vdot(vmul(vsub(cen, x->Lp), 1.0f / sf_maxf(dist, 1e-6f)), x->Ld);
                    if (cs < L->spot_cos_outer - 0.3f) { x->culled++; continue; }
                }
            }
            /* jittered samples need a loop per sample; layers share one loop */
            int loops = x->K > 1 ? x->K : 1;
            for (int s = 0; s < loops; s++) {
                v3 d, lpS = x->Lp; const v3 *lpp = NULL;
                float ju = 0, jv = 0;
                if (x->K > 1) { ju = SF_DISK[(s * 16) / x->K][0] * 1.1f; jv = SF_DISK[(s * 16) / x->K][1] * 1.1f; }
                if (x->dirl) {
                    d = x->Ld;
                    if (x->K > 1) d = vnorm(vadd(x->Ld, vadd(vmul(x->Lt, ju * x->tanSize), vmul(x->Lb, jv * x->tanSize))));
                } else {
                    if (x->K > 1) { v3 t, b; basis(vnorm(vsub(cen, x->Lp)), &t, &b); lpS = vadd(x->Lp, vadd(vmul(t, ju * L->size), vmul(b, jv * L->size))); }
                    d = vnorm(vsub(cen, lpS)); lpp = &lpS;
                }
                v3 Dt, Db;
                if (x->dirl && x->K == 1) { Dt = x->Lt; Db = x->Lb; } else basis(vmul(d, -1), &Dt, &Db);
                int n = build_loop(c, p, d, Dt, Db, lpp, loop, scratch);
                if (n < 3) continue;
                /* dark apex: the proxy's point farthest along the light direction */
                v3 apex;
                if (p->type == SF_PROXY_HULL) {
                    float best = -1e30f; apex = scratch[0];
                    for (int j = 0; j < p->npts; j++) { float q = vdot(scratch[j], d); if (q > best) { best = q; apex = scratch[j]; } }
                } else if (p->type == SF_PROXY_BOX) {
                    const float *m = k->m;
                    v3 Xa = vmul(V(m[0], m[1], m[2]), p->b.x), Ya = vmul(V(m[4], m[5], m[6]), p->b.y), Za = vmul(V(m[8], m[9], m[10]), p->b.z);
                    apex = vadd(cen, vadd(vmul(Xa, vdot(Xa, d) > 0 ? 1.f : -1.f), vadd(vmul(Ya, vdot(Ya, d) > 0 ? 1.f : -1.f), vmul(Za, vdot(Za, d) > 0 ? 1.f : -1.f))));
                } else apex = vadd(cen, vmul(d, p->wr * 0.999f));
                /* extrusion & receiver clamp (uniform length = max over loop vertices) */
                float T = 0; int allClamped = 1;
                if (x->dirl && c->nplanes == 1 && !c->has_grid && (p->type == SF_PROXY_CAPSULE || p->type == SF_PROXY_SPHERE)) {
                    /* closed form: every loop vertex lies within r' = r * loop_scale of the segment, so
                     * the deepest vertex is at most max(s(A), s(B)) + r' above the plane */
                    v3 pn = vload(c->planes[0].n);
                    float dn = vdot(pn, d);
                    float sA = vdot(pn, p->wa) + c->planes[0].d, sB = vdot(pn, p->type == SF_PROXY_CAPSULE ? p->wb : p->wa) + c->planes[0].d;
                    float sMax = sf_maxf(sA, sB) + p->wr * c->loop_scale;
                    if (dn < -1e-6f && sMax > 0) T = sf_minf(maxlen, sMax / -dn);
                    else { T = maxlen; allClamped = 0; }
                    if (T >= maxlen) allClamped = 0;
                } else for (int i = 0; i < n; i++) {
                    v3 di = x->dirl ? d : vnorm(vsub(loop[i], *lpp));
                    int bp = 0;
                    float ti = clamp_distance(c, loop[i], di, maxlen, &bp);
                    if (!bp) allClamped = 0; /* only exact planes guarantee a hidden far cap */
                    T = sf_maxf(T, ti);
                }
                if (T <= 0) { x->culled++; continue; }
                T += c->cfg.clamp_margin;
                v3 base[SF_MAX_LOOP + 1], tiltv[SF_MAX_LOOP + 1];
                for (int i = 0; i < n; i++) {
                    v3 di = x->dirl ? d : vnorm(vsub(loop[i], *lpp));
                    base[i] = vadd(loop[i], vmul(di, T));
                }
                if (x->K == 1 && x->sets > 1) {
                    v3 lc = V(0, 0, 0);
                    for (int i = 0; i < n; i++) lc = vadd(lc, loop[i]);
                    lc = vmul(lc, 1.0f / n);
                    for (int i = 0; i < n; i++) {
                        v3 di = x->dirl ? d : vnorm(vsub(loop[i], *lpp));
                        float tg = x->dirl ? x->tanSize : L->size / sf_maxf(vlen(vsub(loop[i], x->Lp)), 1e-3f); /* tan(atan(q)) = q */
                        v3 out = vsub(loop[i], lc); out = vsub(out, vmul(di, vdot(out, di)));
                        tiltv[i] = vmul(out, tg * T / sf_maxf(vlen(out), 1e-12f));
                    }
                }
                if (x->K > 1) {
                    if (!finish_prism(c, g, x, p, loop, n, apex, d, lpp, T, allClamped, 0.0f, base, tiltv, s)) return -1;
                } else {
                    /* nested penumbra layers: tilt -1 = umbra boundary, +1 = outer penumbra boundary;
                     * layer l sits where a linear penumbra ramp crosses level (l + 0.5) / N */
                    for (int l = 0; l < x->sets; l++) {
                        float tilt = x->sets > 1 ? -1.0f + 2.0f * (l + 0.5f) / x->sets : 0.0f;
                        if (!finish_prism(c, g, x, p, loop, n, apex, d, lpp, T, allClamped, tilt, base, tiltv, l)) return -1;
                    }
                }
            }
        }
    }
    *lminOut = x->lmin; *lmaxOut = x->lmax;
    *drawn += x->drawn; *culled += x->culled; *zfailOut += x->zfail;
    return x->any;
}

static int build_light(sf_context *c, int li, int pass, target *g, const v3 *nc, float nearRad, v3 *lminOut, v3 *lmaxOut) {
    return build_light_range(c, li, pass, g, nc, nearRad, lminOut, lmaxOut, 0, c->cfg.max_casters, 1, c->scratch_w,
                             &c->dl.stats.proxies_drawn, &c->dl.stats.proxies_culled, &c->dl.stats.proxies_zfail);
}

/* ---- multi-worker dynamic build: casters are interleaved across workers, each worker writes its
 * own target; stencil counting is order-independent, so the results are simply concatenated. */
typedef struct mt_job { sf_context *c; int li; const v3 *nc; float nearRad; } mt_job;
static void mt_run(void *arg, int w) {
    mt_job *j = (mt_job *)arg; sf_context *c = j->c; worker *W = &c->workers[w];
    /* interleaved assignment balances dynamic casters even when they are registered in clusters */
    int c0 = w, c1 = c->cfg.max_casters;
    W->nv = W->ni = W->nb = 0; W->any = W->drawn = W->culled = W->zfail = 0;
    W->lmin = V(1e30f, 1e30f, 1e30f); W->lmax = V(-1e30f, -1e30f, -1e30f);
    target g = {W->verts, W->idx, W->batches, &W->nv, &W->ni, &W->nb, W->maxv, W->maxi, W->maxb};
    int r = build_light_range(c, j->li, PASS_DYNAMIC, &g, j->nc, j->nearRad, &W->lmin, &W->lmax, c0, c1, c->nworkers, W->scratch, &W->drawn, &W->culled, &W->zfail);
    W->any = r;
}

static int light_key_changed(const sf_context *c, int li) {
    if (c->light_on[li] != c->static_key_on[li]) return 1;
    if (!c->light_on[li]) return 0;
    const sf_light *a = &c->lights[li], *b = &c->static_key[li];
    if (a->type != b->type || a->size != b->size || a->range != b->range || a->spot_cos_outer != b->spot_cos_outer) return 1;
    v3 da = vnorm(vload(a->direction)), db = vnorm(vload(b->direction));
    if (a->type != SF_LIGHT_POINT && vdot(da, db) < c->cos_cache_angle) return 1;
    if (a->type != SF_LIGHT_DIRECTIONAL && vlen(vsub(vload(a->position), vload(b->position))) > 1e-3f) return 1;
    return 0;
}

static void rebuild_static(sf_context *c, const v3 *nc, float nearRad) {
    c->snv = c->sni = c->snb = 0; c->nsp = 0;
    target g = {c->sverts, c->sidx, c->sbatches, &c->snv, &c->sni, &c->snb, c->cfg.max_static_vertices, c->cfg.max_static_indices, c->cfg.max_batches};
    c->static_overflow = 0;
    for (int li = 0; li < c->cfg.max_lights; li++) {
        c->static_any[li] = 0;
        c->static_min[li] = V(1e30f, 1e30f, 1e30f); c->static_max[li] = V(-1e30f, -1e30f, -1e30f);
        c->static_key[li] = c->lights[li]; c->static_key_on[li] = c->light_on[li];
        if (!c->light_on[li]) continue;
        int r = build_light(c, li, PASS_STATIC, &g, nc, nearRad, &c->static_min[li], &c->static_max[li]);
        if (r < 0) { c->static_overflow = 1; break; }
        c->static_any[li] = r > 0;
    }
    if (c->static_overflow) { /* does not fit: static casters are drawn as dynamic ones until the next rebuild */
        c->snv = c->sni = c->snb = 0; c->nsp = 0;
        for (int li = 0; li < c->cfg.max_lights; li++) c->static_any[li] = 0;
    }
    int w = 0;
    for (int i = 0; i < c->snb; i++) if (c->sbatches[i].index_count) c->sbatches[w++] = c->sbatches[i];
    c->snb = w;
    c->static_dirty = 0;
    c->static_gen++;
}

const sf_drawlist *sf_build(sf_context *c, const sf_view *view) {
    c->nv = c->ni = c->nb = c->nr = 0;
    memset(&c->dl.stats, 0, sizeof c->dl.stats);
    v3 nc[5];
    v3 eyeC = V(0, 0, 0);
    for (int i = 0; i < 4; i++) { nc[i] = vload(view->near_corners[i]); eyeC = vadd(eyeC, nc[i]); }
    nc[4] = vmul(eyeC, 0.25f);
    float nearRad = 0; for (int i = 0; i < 4; i++) nearRad = sf_maxf(nearRad, vlen(vsub(nc[i], nc[4])));
    const float *M = view->view_proj;
    if (c->cfg.static_resident) {
        int dirty = c->static_dirty;
        for (int li = 0; li < c->cfg.max_lights && !dirty; li++) dirty = light_key_changed(c, li);
        if (dirty) { rebuild_static(c, nc, nearRad); c->dl.stats.cache_misses = 1; }
        else c->dl.stats.cache_hits = 1;
    }
    target g = {c->verts, c->idx, c->batches, &c->nv, &c->ni, &c->nb, c->cfg.max_vertices, c->cfg.max_indices, c->cfg.max_batches};
    c->nsframe = 0;
    for (int li = 0; li < c->cfg.max_lights; li++) {
        if (!c->light_on[li]) continue;
        const sf_light *L = &c->lights[li];
        int sets = num_sets(&c->cfg);
        v3 lmin = V(1e30f, 1e30f, 1e30f), lmax = V(-1e30f, -1e30f, -1e30f);
        int any;
        if (c->nworkers) {
            mt_job job = {c, li, nc, nearRad};
            c->cfg.parallel_for(c->cfg.parallel_user, c->nworkers, mt_run, &job);
            any = 0;
            for (int w = 0; w < c->nworkers; w++) {
                struct worker *W = &c->workers[w];
                c->dl.stats.proxies_drawn += W->drawn; c->dl.stats.proxies_culled += W->culled; c->dl.stats.proxies_zfail += W->zfail;
                if (W->any < 0) c->dl.stats.capacity_overflow = 1;
                if (W->any <= 0 && W->ni == 0) continue;
                if (c->nv + W->nv > c->cfg.max_vertices || c->ni + W->ni > c->cfg.max_indices || c->nb + W->nb > c->cfg.max_batches) { c->dl.stats.capacity_overflow = 1; continue; }
                memcpy(c->verts + 3 * c->nv, W->verts, sizeof(float) * 3 * W->nv);
                memcpy(c->idx + c->ni, W->idx, sizeof(uint16_t) * W->ni);
                for (int b = 0; b < W->nb; b++) {
                    sf_batch bb = W->batches[b];
                    if (!bb.index_count) continue;
                    bb.first_index += (uint32_t)c->ni; bb.base_vertex += (uint32_t)c->nv;
                    c->batches[c->nb++] = bb;
                }
                c->nv += W->nv; c->ni += W->ni;
                lmin.x = sf_minf(lmin.x, W->lmin.x); lmin.y = sf_minf(lmin.y, W->lmin.y); lmin.z = sf_minf(lmin.z, W->lmin.z);
                lmax.x = sf_maxf(lmax.x, W->lmax.x); lmax.y = sf_maxf(lmax.y, W->lmax.y); lmax.z = sf_maxf(lmax.z, W->lmax.z);
                if (W->any > 0) any = 1;
            }
        } else {
            any = build_light(c, li, PASS_DYNAMIC, &g, nc, nearRad, &lmin, &lmax);
            if (any < 0) { c->dl.stats.capacity_overflow = 1; break; }
        }
        if (c->cfg.static_resident && !c->static_overflow && c->static_any[li]) {
            /* draw ranges over the resident static prisms of this light; prisms near the camera are
             * skipped here and re-emitted closed into a dynamic z-fail batch */
            float zm = nearRad + c->cfg.near_margin;
            int zb = -1;
            for (int i = 0; i < c->nsp; i++) {
                struct sprism *sp = &c->sprisms[i];
                if (sp->light != li) continue;
                int near_ = nc[4].x > sp->bmin.x - zm && nc[4].x < sp->bmax.x + zm && nc[4].y > sp->bmin.y - zm && nc[4].y < sp->bmax.y + zm && nc[4].z > sp->bmin.z - zm && nc[4].z < sp->bmax.z + zm;
                if (near_) {
                    v3 lp_[SF_MAX_LOOP], fp_[SF_MAX_LOOP];
                    for (int k2 = 0; k2 < sp->n; k2++) { lp_[k2] = vload(c->sverts + 3 * (sp->first_vertex + k2)); fp_[k2] = vload(c->sverts + 3 * (sp->first_vertex + sp->n + k2)); }
                    v3 ap_ = vload(c->sverts + 3 * (sp->first_vertex + 2 * sp->n));
                    if (zb < 0) zb = push_batch(&g, SF_ZFAIL, li, sp->sample);
                    if (zb >= 0 && emit_prism(&g, &zb, lp_, fp_, ap_, sp->n, 1, 1)) { c->dl.stats.proxies_zfail++; continue; }
                }
                /* extend the previous range if contiguous */
                sf_batch *prev = c->nsframe ? &c->sframe[c->nsframe - 1] : NULL;
                if (prev && prev->light == li && prev->sample == sp->sample && prev->base_vertex == sp->base_vertex && prev->first_index + prev->index_count == sp->first_index)
                    prev->index_count += sp->index_count;
                else if (c->nsframe < c->maxsp + 16) {
                    sf_batch *b = &c->sframe[c->nsframe++];
                    b->first_index = sp->first_index; b->index_count = sp->index_count; b->base_vertex = sp->base_vertex;
                    b->mode = SF_ZPASS; b->light = li; b->sample = sp->sample;
                }
            }
            any = 1;
            lmin.x = sf_minf(lmin.x, c->static_min[li].x); lmin.y = sf_minf(lmin.y, c->static_min[li].y); lmin.z = sf_minf(lmin.z, c->static_min[li].z);
            lmax.x = sf_maxf(lmax.x, c->static_max[li].x); lmax.y = sf_maxf(lmax.y, c->static_max[li].y); lmax.z = sf_maxf(lmax.z, c->static_max[li].z);
        }
        float rx0 = 1e30f, ry0 = 1e30f, rx1 = -1e30f, ry1 = -1e30f;
        if (any) { /* project the light's prism AABB once */
            for (int k8 = 0; k8 < 8; k8++) {
                v3 q = V((k8 & 1) ? lmax.x : lmin.x, (k8 & 2) ? lmax.y : lmin.y, (k8 & 4) ? lmax.z : lmin.z);
                float cx = M[0] * q.x + M[4] * q.y + M[8] * q.z + M[12], cy = M[1] * q.x + M[5] * q.y + M[9] * q.z + M[13], cw = M[3] * q.x + M[7] * q.y + M[11] * q.z + M[15];
                if (cw <= 1e-4f) { rx0 = 0; ry0 = 0; rx1 = (float)view->viewport_w; ry1 = (float)view->viewport_h; break; }
                float iw = 1.0f / cw;
                float sx = (cx * iw * 0.5f + 0.5f) * view->viewport_w, sy = (0.5f - cy * iw * 0.5f) * view->viewport_h;
                rx0 = sf_minf(rx0, sx); ry0 = sf_minf(ry0, sy); rx1 = sf_maxf(rx1, sx); ry1 = sf_maxf(ry1, sy);
            }
        }
        if (any && c->nr < c->cfg.max_lights) {
            sf_resolve *r = &c->resolves[c->nr++];
            r->light = li; r->levels = sets;
            r->stencil_mask = (uint8_t)((1u << L->stencil_bits) - 1);
            int x0 = (int)floorf(sf_maxf(0, rx0)), y0 = (int)floorf(sf_maxf(0, ry0));
            int x1 = (int)ceilf(sf_minf((float)view->viewport_w, rx1 + 1)), y1 = (int)ceilf(sf_minf((float)view->viewport_h, ry1 + 1));
            r->rect[0] = x0; r->rect[1] = y0; r->rect[2] = x1 > x0 ? x1 : x0; r->rect[3] = y1 > y0 ? y1 : y0;
        }
    }

    /* drop empty batches */
    int w = 0;
    for (int i = 0; i < c->nb; i++) if (c->batches[i].index_count) c->batches[w++] = c->batches[i];
    c->nb = w;
    for (int i = 0; i < c->cfg.max_casters; i++) if (c->casters[i].used) c->dl.stats.casters++;
    c->dl.vertices = c->verts; c->dl.indices = c->idx; c->dl.batches = c->batches; c->dl.resolves = c->resolves;
    c->dl.num_vertices = c->nv; c->dl.num_indices = c->ni; c->dl.num_batches = c->nb; c->dl.num_resolves = c->nr;
    c->dl.static_vertices = c->sverts; c->dl.static_indices = c->sidx; c->dl.static_batches = c->sframe;
    c->dl.num_static_vertices = c->cfg.static_resident ? c->snv : 0; c->dl.num_static_indices = c->cfg.static_resident ? c->sni : 0;
    c->dl.num_static_batches = c->cfg.static_resident ? c->nsframe : 0; c->dl.static_generation = c->static_gen;
    c->dl.stats.vertices = c->nv; c->dl.stats.triangles = c->ni / 3; c->dl.stats.batches = c->nb;
    c->dl.stats.static_overflow = c->static_overflow;
    c->dl.stats.static_triangles = 0;
    for (int i = 0; i < c->dl.num_static_batches; i++) c->dl.stats.static_triangles += (int)c->sframe[i].index_count / 3;
    return &c->dl;
}

void sf_view_from_matrices(sf_view *v, const float vp[16], const float ivp[16], int w, int h) {
    memcpy(v->view_proj, vp, sizeof v->view_proj);
    v->viewport_w = w; v->viewport_h = h;
    static const float nx[4] = {-1, 1, 1, -1}, ny[4] = {-1, -1, 1, 1};
    for (int i = 0; i < 4; i++) {
        float x = nx[i], y = ny[i], z = -1;
        float X = ivp[0] * x + ivp[4] * y + ivp[8] * z + ivp[12], Y = ivp[1] * x + ivp[5] * y + ivp[9] * z + ivp[13];
        float Z = ivp[2] * x + ivp[6] * y + ivp[10] * z + ivp[14], W = ivp[3] * x + ivp[7] * y + ivp[11] * z + ivp[15];
        v->near_corners[i][0] = X / W; v->near_corners[i][1] = Y / W; v->near_corners[i][2] = Z / W;
    }
    /* eye: unproject a point at clip w->0 along the centre is ill-defined; use the near centre minus a tiny offset */
    for (int k = 0; k < 3; k++) v->eye[k] = 0.25f * (v->near_corners[0][k] + v->near_corners[1][k] + v->near_corners[2][k] + v->near_corners[3][k]);
}
