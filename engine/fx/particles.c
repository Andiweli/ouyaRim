/* T-PARTICLES runtime: see particles.h (design) and osk/particles.h (data + simulation rules). */
#include "fx/particles.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include <osk/hash.h>
#include <osk/mesh.h>
#include <osk/pak.h>
#include <osk/particles.h>

#include "asset/resource.h"
#include "core/fidelity.h"
#include "core/frame.h"
#include "core/jobs.h"
#include "core/log.h"
#include "core/profile.h"
#include "world/synth_mesh.h"

typedef struct Particle { /* 48 B */
    f32 p[3], v[3];
    f32 age, life, size, rot, rspd;
    u16 frame, id; /* id: spread evenly over 0..65535 by birth order, the draw order of the fill budget's thinning */
} Particle;

typedef struct Inst { /* 32 B: draw.h OskParticleDraw / particle_v */
    f32 pos[3], half;
    u8 col[4];
    s16 rot[2];
    u16 uv[4];
} Inst;
OSK_STATIC_ASSERT(sizeof(Particle) == 48, "Particle size");
OSK_STATIC_ASSERT(sizeof(Inst) == 32, "Inst size");

typedef struct Cand {
    u32 cell_id, ref_index, form_id, base;
    u32 set;
    f32 world[12];
    f32 center[3], radius, scale;
    f32 dist;          /* last scan: camera to bounds (radius capped at 1024: the converter's bounds are conservative) */
    f32 dist_c;        /* last scan: camera to the set centre (LOD, batching, budget order) */
    f32 prio;          /* last scan: dist over the set's size (activation / eviction order, small = first) */
    u16 slots;         /* active emitter slots */
    u8 enabled;
    u8 fx;             /* issue #4: started by gameplay (osk_particles_fx_start), not a ref of a cell */
    u8 fx_stop;        /* births stopped; removed once its particles are gone */
    u32 fx_id;
    f32 fx_left;       /* seconds until the births stop (<= 0 with fx_stop 0: until osk_particles_fx_stop) */
} Cand;
#define FX_CELL 0xFFFFFFFEu /* Cand.cell_id of gameplay effects */

enum { TRAIL = 32, TRAIL_PARTS = 32, TRAIL_SLOTS = 4, TRAIL_TILES = 1024, FORCES = 6 };

typedef struct Force { /* an OskPsysForce in the world */
    f32 c[3], a[3];
    f32 k, decay, falloff;
    u8 kind, fade;
} Force;

typedef struct Slot {
    s32 cand;          /* -1 free */
    u32 emitter;       /* OSPS emitter index */
    f32 W[12];         /* ref world (mesh -> world) */
    f32 E[12];         /* emitter frame -> world */
    f32 grav[3];
    Force f[FORCES];
    u32 nf;
    u32 clip, nclip;   /* OskPsysClip: the emitter's */
    f32 light;         /* strength of its material */
    f32 rate;          /* particles / s by a clip, < 0 = its own */
    f32 scale;         /* ref uniform scale */
    f32 clock, accum, rate_scale;
    u32 rng;
    u32 n, cap, allow; /* live, capacity, births allowed this frame */
    f32 dist, lod_emit, lod_size;
    f32 center[3], bound; /* live particles: sphere (last simulation) */
    u32 ninst, nseen, births, deaths; /* ninst = drawn instances, nseen = before the fill budget's thinning */
    u32 serial;
    f32 est_px;
    u8 visible, additive;
    u8 stopped;        /* issue #4: no more births (a stopped gameplay effect) */
    u8 fx;             /* issue #4: a gameplay effect's emitter: its own fill share (FX_BUDGET), never thinned */
    Particle *pt;
    Inst *inst;
    f32 (*trail)[TRAIL][3]; /* strips (gameplay & menu): each particle's way, newest first */
    f32 trail_t, trail_step, trail_life; /* seconds since the last point; between two; that one stays */
    s8 trail_idx; /* 0..TRAIL_SLOTS-1 when owning a trail slot, -1 none */
} Slot;

typedef struct MatMesh {
    OskResMesh res;
    u32 last_frame;
    u8 want; /* T-RTIDLE: make it in osk_particles_idle */
    f32 cost, scale;  /* fill budget: smoothed estimated pixels; current quad scale (additive) or drawn share of the
                       * particles (blended); 0 = left out */
    u32 budget_frame; /* P.frame of both; not last frame = start over */
} MatMesh;

typedef struct State {
    int ok, enabled;
    OskParticlesConfig cfg;
    u32 init_max_particles;
    const u8 *pl;
    const OskPsysHeader *h;
    const OskPsysSet *sets;
    const OskPsysBase *bases;
    const OskPsysEmitter *em;
    const OskMaterial *mats;
    const f32 *points;
    const u16 *uvs;
    const OskPsysMore *more; /* NULL = a file of 1.0 */
    const OskPsysForce *force;
    const OskPsysClip *clips;
    const f32 *keys;
    int exact;               /* OSK_PSYS_HF_EXACT */
    Cand *cand;
    u32 ncand;
    u32 fx_count; /* candidates with fx = 1 (gameplay effects): fx_update has nothing to do while 0 */
    Slot *slot;
    Particle *pool;
    Inst *ipool;
    MatMesh *mm;
    u32 frame, gen, live;
    int rescan;
    OskParticlesStats st;
    u64 menu_key; /* the menu's: the model shown */
    f32 (*trail)[TRAIL][3];
    u32 trail_used; /* bitmask of allocated trail slots (recycled in free_slot) */
    f32 menu_alpha;
    f32 right[3], up[3]; /* the camera's */
} State;
static State s_state[2], *s_p = s_state; /* the world's, the menu's */
#define P (*s_p)
#define MENU (s_p != s_state)

/* ---------------------------------------------------------------- validation */
const char *osk_particles_validate(const void *payload, u32 size) {
    const u8 *b = (const u8 *)payload;
    if (!b || size < sizeof(OskPsysHeader)) return "too small";
    const OskPsysHeader *h = (const OskPsysHeader *)b;
    if (h->magic != OSK_PSYS_MAGIC) return "bad magic";
    if (h->version != OSK_PSYS_VERSION) return "unsupported version";
    struct { u32 off, count, elem; } sec[6] = {{h->set_offset, h->set_count, sizeof(OskPsysSet)},
                                              {h->base_offset, h->base_count, sizeof(OskPsysBase)},
                                              {h->emitter_offset, h->emitter_count, sizeof(OskPsysEmitter)},
                                              {h->material_offset, h->material_count, sizeof(OskMaterial)},
                                              {h->point_offset, h->point_count, 16},
                                              {h->uv_offset, h->uv_count, 8}};
    for (int i = 0; i < 6; i++) {
        if (sec[i].off & 15u) return "section not 16-byte aligned";
        if ((u64)sec[i].off + (u64)sec[i].count * sec[i].elem > size) return "section out of range";
    }
    if (h->more_offset) {
        if (h->more_offset & 15u || (u64)h->more_offset + sizeof(OskPsysMore) > size) return "more: out of range";
        const OskPsysMore *m = (const OskPsysMore *)(b + h->more_offset);
        if ((m->force_offset | m->clip_offset | m->key_offset) & 15u || (u64)m->force_offset + (u64)m->force_count * sizeof(OskPsysForce) > size ||
            (u64)m->clip_offset + (u64)m->clip_count * sizeof(OskPsysClip) > size || (u64)m->key_offset + (u64)m->key_count * 8u > size)
            return "more: section out of range";
        const OskPsysForce *f = (const OskPsysForce *)(b + m->force_offset);
        for (u32 i = 1; i < m->force_count; i++)
            if (f[i].emitter < f[i - 1].emitter) return "forces not sorted";
        const OskPsysClip *c = (const OskPsysClip *)(b + m->clip_offset);
        for (u32 i = 0; i < m->clip_count; i++)
            if ((i && c[i].emitter < c[i - 1].emitter) || (u64)c[i].key_first + c[i].alpha_count + c[i].rate_count > m->key_count) return "clips";
    }
    const OskPsysSet *s = (const OskPsysSet *)(b + h->set_offset);
    for (u32 i = 0; i < h->set_count; i++) {
        if (i && s[i].mesh_key <= s[i - 1].mesh_key) return "sets not sorted";
        if ((u64)s[i].emitter_first + s[i].emitter_count > h->emitter_count) return "set emitter range";
    }
    const OskPsysBase *bs = (const OskPsysBase *)(b + h->base_offset);
    for (u32 i = 0; i < h->base_count; i++) {
        if (i && bs[i].form_id <= bs[i - 1].form_id) return "bases not sorted";
        if (bs[i].set_index >= h->set_count) return "base set index";
    }
    const OskPsysEmitter *e = (const OskPsysEmitter *)(b + h->emitter_offset);
    for (u32 i = 0; i < h->emitter_count; i++) {
        if (e[i].material >= h->material_count) return "emitter material";
        if (e[i].shape > OSK_PSYS_SHAPE_MESH) return "emitter shape";
        if (e[i].shape == OSK_PSYS_SHAPE_MESH && (!e[i].point_count || (u64)e[i].point_first + e[i].point_count > h->point_count))
            return "emitter points";
        if ((u64)e[i].uv_first + e[i].uv_count > h->uv_count) return "emitter uvs";
        if (e[i].birth_key_count > OSK_PSYS_MAX_BIRTH_KEYS || e[i].vis_key_count > 4 || e[i].scale_count > OSK_PSYS_MAX_SCALES)
            return "emitter key counts";
        if (!(e[i].life > 0.f) || !(e[i].radius >= 0.f) || !(e[i].birth_rate >= 0.f)) return "emitter values";
    }
    return NULL;
}

/* ---------------------------------------------------------------- small helpers */
static inline u32 rng_u32(u32 *s) {
    u32 x = *s;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    return *s = x ? x : 0x9E3779B9u;
}
static inline f32 rnd(u32 *s) { return (f32)(rng_u32(s) >> 8) * (1.0f / 16777216.0f); } /* [0, 1) */
static inline f32 clampf(f32 x, f32 a, f32 b) { return x < a ? a : (x > b ? b : x); }

static void m34_mul(f32 *o, const f32 *A, const f32 *B) {
    for (int r = 0; r < 3; r++) {
        const f32 *a = &A[r * 4];
        for (int c = 0; c < 4; c++) o[r * 4 + c] = a[0] * B[c] + a[1] * B[4 + c] + a[2] * B[8 + c] + (c == 3 ? a[3] : 0.f);
    }
}
static inline void m34_point(const f32 *M, const f32 *p, f32 *o) {
    for (int r = 0; r < 3; r++) o[r] = M[r * 4] * p[0] + M[r * 4 + 1] * p[1] + M[r * 4 + 2] * p[2] + M[r * 4 + 3];
}
static inline void m34_dir(const f32 *M, const f32 *v, f32 *o) {
    for (int r = 0; r < 3; r++) o[r] = M[r * 4] * v[0] + M[r * 4 + 1] * v[1] + M[r * 4 + 2] * v[2];
}

static const OskPsysBase *base_find(u32 form) {
    u32 lo = 0, hi = P.h->base_count;
    while (lo < hi) {
        u32 mid = (lo + hi) >> 1;
        if (P.bases[mid].form_id < form) lo = mid + 1;
        else hi = mid;
    }
    return lo < P.h->base_count && P.bases[lo].form_id == form ? &P.bases[lo] : NULL;
}

/* ---------------------------------------------------------------- config / init */
void osk_particles_default_config(OskParticlesConfig *c) {
    memset(c, 0, sizeof *c);
    c->max_emitters = 64;
    c->max_per_emitter = 64;
    c->max_particles = 2048;
    c->max_candidates = 2048;
    c->radius = 4096.f;
    c->lod_distance = 20000.f;
    c->birth_scale = 1.f;
    c->fill_budget_px = 0.f;
    c->max_px = 96.f;
    c->viewport_h = 544.f;
    c->scan_frames = 4;
    c->activate_per_frame = 6;
    c->prewarm_s = 3.f;
    c->par_min = 12;
}

static OskParticlesRoomFn s_room_test = NULL;
void osk_particles_set_room_test(OskParticlesRoomFn fn) { s_room_test = fn; }

static void free_slot(Slot *s);

OskResult osk_particles_init(const OskParticlesConfig *cfg, const void *payload, u32 size) {
    osk_particles_shutdown();
    const char *why = osk_particles_validate(payload, size);
    if (why) {
        OSK_LOGW("particles: invalid OSPS payload (%s)", why);
        return OSK_ERR_FORMAT;
    }
    u32 gen = P.gen + 1;
    memset(&P, 0, sizeof P);
    P.gen = gen;
    if (cfg) P.cfg = *cfg;
    else osk_particles_default_config(&P.cfg);
    if (P.cfg.max_per_emitter > 256) P.cfg.max_per_emitter = 256;
    if (!P.cfg.max_per_emitter) P.cfg.max_per_emitter = 64;
    if (!P.cfg.max_emitters) P.cfg.max_emitters = 64;
    if (!P.cfg.max_candidates) P.cfg.max_candidates = 2048;
    if (!P.cfg.scan_frames) P.cfg.scan_frames = 4;
    P.init_max_particles = P.cfg.max_particles;
    P.pl = (const u8 *)payload;
    P.h = (const OskPsysHeader *)P.pl;
    P.sets = (const OskPsysSet *)(P.pl + P.h->set_offset);
    P.bases = (const OskPsysBase *)(P.pl + P.h->base_offset);
    P.em = (const OskPsysEmitter *)(P.pl + P.h->emitter_offset);
    P.mats = (const OskMaterial *)(P.pl + P.h->material_offset);
    P.points = (const f32 *)(P.pl + P.h->point_offset);
    P.uvs = (const u16 *)(P.pl + P.h->uv_offset);
    P.exact = (P.h->flags & OSK_PSYS_HF_EXACT) != 0;
    if (P.h->more_offset) {
        P.more = (const OskPsysMore *)(P.pl + P.h->more_offset);
        P.force = (const OskPsysForce *)(P.pl + P.more->force_offset);
        P.clips = (const OskPsysClip *)(P.pl + P.more->clip_offset);
        P.keys = (const f32 *)(P.pl + P.more->key_offset);
    }
    const u32 ne = P.cfg.max_emitters, np = ne * P.cfg.max_per_emitter;
    P.cand = (Cand *)calloc(P.cfg.max_candidates, sizeof(Cand));
    P.slot = (Slot *)calloc(ne, sizeof(Slot));
    P.pool = (Particle *)malloc((size_t)np * sizeof(Particle));
    P.ipool = (Inst *)malloc((size_t)np * sizeof(Inst));
    P.mm = (MatMesh *)calloc(P.h->material_count ? P.h->material_count : 1, sizeof(MatMesh));
    P.trail = malloc(TRAIL_SLOTS * TRAIL_PARTS * sizeof *P.trail);
    if (!P.cand || !P.slot || !P.pool || !P.ipool || !P.mm || !P.trail) {
        osk_particles_shutdown();
        return OSK_ERR_NOMEM;
    }
    for (u32 i = 0; i < ne; i++) {
        P.slot[i].cand = -1;
        P.slot[i].trail_idx = -1;
        P.slot[i].pt = P.pool + (size_t)i * P.cfg.max_per_emitter;
        P.slot[i].inst = P.ipool + (size_t)i * P.cfg.max_per_emitter;
    }
    P.ok = P.enabled = 1;
    P.st.enabled = 1;
    P.st.sets = P.h->set_count;
    P.st.emitters_total = P.h->emitter_count;
    OSK_LOGI("particles: %u sets, %u bases, %u emitters, %u materials; pools %u emitters x %u particles (%u KB)",
             P.h->set_count, P.h->base_count, P.h->emitter_count, P.h->material_count, ne, P.cfg.max_per_emitter,
             (unsigned)((size_t)np * (sizeof(Particle) + sizeof(Inst)) >> 10));
    /* cells that are already ready (the listener does not replay them); the menu's model has no world cells, and
     * replaying them into its single-candidate table would fill it with the world's emitters */
    if (!MENU) {
        const OskWorldCell *cells[256];
        u32 nc = osk_world_ready_cells(cells, 256);
        for (u32 i = 0; i < nc; i++) osk_particles_cell_event(OSK_WORLD_CELL_READY, cells[i]);
    }
    return OSK_OK;
}

void osk_particles_shutdown(void) {
    if (P.mm && P.h)
        for (u32 i = 0; i < P.h->material_count; i++)
            if (P.mm[i].res) osk_res_release(P.mm[i].res);
    free(P.cand);
    free(P.slot);
    free(P.pool);
    free(P.ipool);
    free(P.mm);
    free(P.trail);
    u32 gen = P.gen;
    memset(&P, 0, sizeof P);
    P.gen = gen;
}

void osk_particles_set_enabled(int on) {
    if (!P.ok) return;
    on = on != 0;
    if (P.enabled && !on)
        for (u32 i = 0; i < P.cfg.max_emitters; i++)
            if (P.slot[i].cand >= 0) free_slot(&P.slot[i]);
    P.enabled = on;
    P.st.enabled = (u32)on;
    P.rescan = 1;
}
int osk_particles_enabled(void) { return P.ok && P.enabled; }

void osk_particles_set_config(const OskParticlesConfig *c) {
    if (!P.ok || !c) return;
    u32 ne = P.cfg.max_emitters, npe = P.cfg.max_per_emitter, nc = P.cfg.max_candidates;
    P.cfg = *c;
    P.cfg.max_emitters = ne;
    P.cfg.max_per_emitter = npe;
    P.cfg.max_candidates = nc;
    if (P.cfg.max_particles > P.init_max_particles) P.cfg.max_particles = P.init_max_particles;
    if (!P.cfg.scan_frames) P.cfg.scan_frames = 4;
    P.rescan = 1;
}

void osk_particles_set_fill_budget(f32 px) { P.cfg.fill_budget_px = px; }

/* ---------------------------------------------------------------- candidates */
static void free_slot(Slot *s) {
    if (s->cand >= 0 && (u32)s->cand < P.ncand && P.cand[s->cand].slots) P.cand[s->cand].slots--;
    if (s->trail_idx >= 0 && s->trail_idx < TRAIL_SLOTS) P.trail_used &= ~(1u << s->trail_idx);
    s->trail = NULL;
    s->trail_idx = -1;
    s->inst = P.ipool + (size_t)(s - P.slot) * P.cfg.max_per_emitter;
    P.live -= s->n;
    s->cand = -1;
    s->n = s->ninst = 0;
}

void osk_particles_cell_event(int event, const OskWorldCell *c) {
    if (!P.ok || !c) return;
    if (event == OSK_WORLD_CELL_UNLOADING) {
        for (u32 i = 0; i < P.ncand;) {
            if (P.cand[i].cell_id != c->id) { i++; continue; }
            for (u32 k = 0; k < P.cfg.max_emitters; k++)
                if (P.slot[k].cand == (s32)i) free_slot(&P.slot[k]);
            if (P.cand[i].fx && P.fx_count) P.fx_count--;
            u32 last = --P.ncand;
            if (i != last) {
                P.cand[i] = P.cand[last];
                for (u32 k = 0; k < P.cfg.max_emitters; k++)
                    if (P.slot[k].cand == (s32)last) P.slot[k].cand = (s32)i;
            }
        }
        P.rescan = 1;
        return;
    }
    if (event != OSK_WORLD_CELL_READY) return;
    u32 dropped = 0;
    for (u32 r = 0; r < c->ref_count; r++) {
        const OskCellRef *ref = &c->refs[r];
        const OskPsysBase *b = base_find(ref->base_form_id);
        if (!b) continue;
        if (P.ncand >= P.cfg.max_candidates) { dropped++; continue; }
        Cand *k = &P.cand[P.ncand++];
        memset(k, 0, sizeof *k);
        k->cell_id = c->id;
        k->ref_index = r;
        k->form_id = ref->form_id;
        k->base = ref->base_form_id;
        k->set = b->set_index;
        memcpy(k->world, ref->world, sizeof k->world);
        const OskPsysSet *s = &P.sets[b->set_index];
        k->scale = sqrtf(ref->world[0] * ref->world[0] + ref->world[4] * ref->world[4] + ref->world[8] * ref->world[8]);
        m34_point(ref->world, s->sphere, k->center);
        k->radius = s->sphere[3] * k->scale;
        k->dist = 1e30f;
        k->enabled = 1;
    }
    if (dropped) OSK_LOGW("particles: candidate table full (%u refs of cell %u dropped)", dropped, c->form_id);
    P.rescan = 1;
}

/* ---------------------------------------------------------------- emitter activation */
static f32 lifetime_mean(const OskPsysEmitter *e) { return e->life > 0.05f ? e->life : 0.05f; }

static void sim_slot(Slot *s, f32 dt, int build, const f32 cam[3], f32 proj_scale, const f32 (*frust)[4], int nplanes);

/* The first of a table's records (both begin with their emitter) for emitter e or a later one. */
static u32 more_first(const void *table, u32 count, u32 stride, u32 e) {
    u32 lo = 0, hi = count;
    while (lo < hi) {
        const u32 mid = (lo + hi) >> 1, x = *(const u32 *)(const void *)((const u8 *)table + (size_t)mid * stride);
        if (x < e) lo = mid + 1;
        else hi = mid;
    }
    return lo;
}

/* The emitter's forces where it stands now. */
static void forces_place(Slot *s) {
    const OskPsysEmitter *e = &P.em[s->emitter];
    const int world = (e->flags & OSK_PSYS_F_GRAVITY_WORLD) != 0;
    if (world) memcpy(s->grav, e->gravity, sizeof s->grav);
    else m34_dir(s->W, e->gravity, s->grav);
    s->nf = 0;
    if (e->flags & OSK_PSYS_F_SPHERICAL_GRAVITY && e->gravity_sph != 0.f) { /* 1.0 */
        Force *f = &s->f[s->nf++];
        memset(f, 0, sizeof *f);
        f->kind = OSK_PSYS_GRAVITY_POINT, f->k = e->gravity_sph * s->scale;
        if (world) memcpy(f->c, e->gravity_center, sizeof f->c);
        else m34_point(s->W, e->gravity_center, f->c);
    }
    if (!P.more) return;
    for (u32 i = more_first(P.force, P.more->force_count, sizeof *P.force, s->emitter); i < P.more->force_count && P.force[i].emitter == s->emitter; i++) {
        const OskPsysForce *g = &P.force[i];
        if (g->kind == OSK_PSYS_TRAIL || s->nf == FORCES) continue;
        Force *f = &s->f[s->nf++];
        m34_point(s->W, g->center, f->c);
        m34_dir(s->W, g->axis, f->a);
        const f32 l = sqrtf(f->a[0] * f->a[0] + f->a[1] * f->a[1] + f->a[2] * f->a[2]);
        for (int k = 0; k < 3; k++) f->a[k] = l > 1e-6f ? f->a[k] / l : 0.f;
        const int fades = g->kind == OSK_PSYS_GRAVITY || g->kind == OSK_PSYS_GRAVITY_POINT;
        f->k = g->kind == OSK_PSYS_DRAG ? g->strength : g->strength * s->scale;
        f->decay = fades && s->scale > 1e-4f ? g->decay / s->scale : g->decay * s->scale; /* one over a length; a length */
        f->falloff = g->falloff * s->scale;
        f->kind = g->kind, f->fade = g->fade;
    }
}

/* What the forces with a place do in dt to a particle at p with the speed v. */
static void forces_push(const Slot *s, f32 dt, const f32 p[3], f32 v[3]) {
    for (u32 i = 0; i < s->nf; i++) {
        const Force *f = &s->f[i];
        f32 d[3] = {p[0] - f->c[0], p[1] - f->c[1], p[2] - f->c[2]}, k = f->k * dt;
        const f32 dist = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]), along = d[0] * f->a[0] + d[1] * f->a[1] + d[2] * f->a[2];
        f32 x = dist;
        switch (f->kind) {
        case OSK_PSYS_GRAVITY:
            memcpy(d, f->a, sizeof d);
            if (f->decay != 0.f) k *= expf(-f->decay * fabsf(along));
            break;
        case OSK_PSYS_GRAVITY_POINT:
            if (dist < 1e-3f) continue;
            if (f->decay != 0.f) k *= expf(-f->decay * dist);
            k = -k / dist;
            break;
        case OSK_PSYS_DRAG: {
            if (dist > f->decay) {
                if (dist >= f->falloff) continue;
                k *= 1.f - (dist - f->decay) / (f->falloff - f->decay);
            }
            k *= 30.f;
            k = -(k < 1.f ? k : 1.f) * (v[0] * f->a[0] + v[1] * f->a[1] + v[2] * f->a[2]);
            memcpy(d, f->a, sizeof d);
            break;
        }
        default: /* bombs */
            if (f->fade && dist > f->decay) continue;
            if (f->kind == OSK_PSYS_BOMB_PLANE) {
                x = fabsf(along);
                if (along < 0.f) k = -k;
                memcpy(d, f->a, sizeof d);
            } else {
                if (f->kind == OSK_PSYS_BOMB_AXIS) {
                    for (int c = 0; c < 3; c++) d[c] -= f->a[c] * along;
                    x = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
                }
                if (x < 1e-3f) continue;
                k /= x;
            }
            if (f->fade == 1) k *= 1.f - x / f->decay;
            else if (f->fade == 2) k *= expf(-x / f->decay);
        }
        for (int c = 0; c < 3; c++) v[c] += d[c] * k;
    }
}

static f32 key_at(const f32 (*k)[2], u32 n, f32 t) {
    u32 i = 0;
    while (i < n && k[i][0] <= t) i++;
    if (!i) return k[0][1];
    if (i == n) return k[n - 1][1];
    const f32 w = k[i][0] - k[i - 1][0];
    return w > 1e-6f ? k[i - 1][1] + (k[i][1] - k[i - 1][1]) * ((t - k[i - 1][0]) / w) : k[i][1];
}
static OskParticlesClipFn s_clip_fn;
void osk_particles_set_clip_query(OskParticlesClipFn fn) { s_clip_fn = fn; }
/* How strong the emitter is and how much it emits, by the clip its model is in; what that clip leaves stays as it was. */
static void clip_follow(Slot *s, int first) {
    const Cand *k = &P.cand[s->cand];
    if (first) s->light = 1.f, s->rate = -1.f;
    if (!s->nclip) return;
    u32 name = OSK_PSYS_CLIP_OWN;
    f32 t = s->clock;
    const int world = !MENU && !k->fx && !(P.em[s->emitter].flags & OSK_PSYS_F_ADDON);
    if (world && !(s_clip_fn && s_clip_fn(k->form_id, k->base, &name, &t)) && P.sets[k->set].flags & OSK_PSYS_SETF_EVENT) name = OSK_PSYS_CLIP_REST;
    for (u32 pass = first && world ? 0u : 1u; pass < 2u; pass++)
        for (u32 i = 0; i < s->nclip; i++) {
            const OskPsysClip *c = &P.clips[s->clip + i];
            if (c->name != (pass ? name : OSK_PSYS_CLIP_REST)) continue;
            const f32(*key)[2] = (const f32(*)[2])(const void *)(P.keys + 2u * c->key_first), len = c->stop - c->start;
            f32 at = t * c->frequency;
            if (len > 1e-4f && c->cycle != 2) {
                at = fmodf(at, c->cycle == 1 ? 2.f * len : len);
                if (at > len) at = 2.f * len - at;
            }
            if (c->alpha_count) s->light = key_at(key, c->alpha_count, c->start + at);
            if (c->rate_count) s->rate = key_at(key + c->alpha_count, c->rate_count, c->start + at);
        }
}

static void activate(u32 ci, u32 rng_seed) {
    Cand *k = &P.cand[ci];
    const OskPsysSet *set = &P.sets[k->set];
    for (u32 j = 0; j < set->emitter_count; j++) {
        const OskPsysEmitter *e = &P.em[set->emitter_first + j];
        const u32 cl = P.more ? more_first(P.clips, P.more->clip_count, sizeof *P.clips, set->emitter_first + j) : 0u;
        const int started = P.more && cl < P.more->clip_count && P.clips[cl].emitter == set->emitter_first + j && P.clips[cl].name == OSK_PSYS_CLIP_REST && (P.clips[cl].rate_count || !(e->flags & OSK_PSYS_F_BURST));
        if (!k->fx && !started && ((e->flags & OSK_PSYS_F_BURST) || (!MENU && set->flags & OSK_PSYS_SETF_EVENT))) continue; /* one-shot effects need their gameplay trigger */
        Slot *s = NULL;
        for (u32 i = 0; i < P.cfg.max_emitters; i++)
            if (P.slot[i].cand < 0) { s = &P.slot[i]; break; }
        if (!s && k->fx) { /* gameplay/spell FX evicts the farthest ambient emitter instead of dropping */
            f32 best_d = -1.f;
            for (u32 i = 0; i < P.cfg.max_emitters; i++)
                if (!P.slot[i].fx && P.slot[i].dist > best_d) best_d = P.slot[i].dist, s = &P.slot[i];
            if (s) { free_slot(s); P.rescan = 1; }
        }
        if (!s) break;
        memset(s, 0, sizeof *s);
        s->trail_idx = -1;
        s->pt = P.pool + (size_t)(s - P.slot) * P.cfg.max_per_emitter;
        s->inst = P.ipool + (size_t)(s - P.slot) * P.cfg.max_per_emitter;
        s->cand = (s32)ci;
        s->fx = k->fx;
        s->emitter = set->emitter_first + j;
        memcpy(s->W, k->world, sizeof s->W);
        m34_mul(s->E, s->W, e->xform);
        s->scale = k->scale;
        forces_place(s);
        if (P.more && P.more->clip_count) {
            s->clip = cl;
            while (s->clip + s->nclip < P.more->clip_count && P.clips[s->clip + s->nclip].emitter == s->emitter) s->nclip++;
        }
        clip_follow(s, 1);
        s->rng = (rng_seed ^ (k->form_id * 0x9E3779B1u) ^ (j * 0x85EBCA6Bu)) | 1u;
        u32 cap = e->max_particles ? e->max_particles : P.cfg.max_per_emitter;
        if (cap > P.cfg.max_per_emitter) cap = P.cfg.max_per_emitter;
        if (cap < 4) cap = 4;
        if ((e->flags & OSK_PSYS_F_STRIP) && P.trail) {
            for (int ts = 0; ts < TRAIL_SLOTS; ts++) {
                if (!(P.trail_used & (1u << ts))) {
                    P.trail_used |= (1u << ts);
                    s->trail_idx = (s8)ts;
                    s->trail = P.trail + TRAIL_PARTS * (u32)ts;
                    if (cap > TRAIL_PARTS) cap = TRAIL_PARTS;
                    s->trail_life = 17.f / 60.f; /* (most of them; files of 1.0 don't say) */
                    if (P.more)
                        for (u32 i = more_first(P.force, P.more->force_count, sizeof *P.force, s->emitter); i < P.more->force_count && P.force[i].emitter == s->emitter; i++)
                            if (P.force[i].kind == OSK_PSYS_TRAIL && P.force[i].points > 1) s->trail_life = (f32)P.force[i].points / 60.f;
                    s->trail_step = s->trail_life / (f32)(TRAIL - 1);
                    if (s->trail_step < 1.f / 60.f) s->trail_step = 1.f / 60.f;
                    break;
                }
            }
        }
        s->cap = cap;
        /* density cap: steady state rate x life <= 90 % of the slab (fewer, not missing, particles) */
        f32 need = s->trail ? 0.f : e->birth_rate * lifetime_mean(e); /* (a strip has as many as in the game) */
        s->rate_scale = need > 0.9f * (f32)cap ? 0.9f * (f32)cap / need : 1.f;
        s->lod_emit = s->lod_size = 1.f;
        s->dist = k->dist_c;
        const OskMaterial *m = &P.mats[e->material];
        s->additive = (m->flags & OSK_MAT_ALPHA_BLEND) && m->blend_dst == 0;
        memcpy(s->center, k->center, sizeof s->center);
        s->bound = k->radius;
        k->slots++;
        /* prewarm: the emitter has been running for a while when it comes into range */
        f32 pw = k->fx ? 0.f : e->life + 0.5f * e->life_var; /* a gameplay effect starts now */
        if (pw > P.cfg.prewarm_s) pw = P.cfg.prewarm_s;
        for (f32 t = 0.f; t < pw; t += 0.1f) {
            s->allow = s->cap - s->n;
            sim_slot(s, 0.1f, 0, NULL, 0.f, NULL, 0);
        }
        P.st.activations++;
    }
}

static OskParticlesEnableFn s_enable_fn = osk_world_ref_enabled;
void osk_particles_set_enable_query(OskParticlesEnableFn fn) { s_enable_fn = fn ? fn : osk_world_ref_enabled; }

/* emitter slots go to what is seen most: a smoke column a few hundred units off before an ember at the player's feet
 * (Helgen's brazier plume lost its slots to nearby sparks). Bounds radius 256 = plain distance; bigger sets count as
 * up to 4x nearer, smaller ones up to 2x farther. */
static f32 cand_prio(const Cand *k) {
    f32 s = k->radius * (1.f / 256.f);
    s = s < 0.5f ? 0.5f : s > 4.f ? 4.f : s;
    return k->dist / s;
}
static int cand_cmp_dist(const void *a, const void *b) {
    f32 da = P.cand[*(const u32 *)a].prio, db = P.cand[*(const u32 *)b].prio;
    return da < db ? -1 : (da > db ? 1 : 0);
}

static void scan(const f32 cam[3]) {
    u32 *order = (u32 *)osk_frame_alloc((size_t)(P.ncand ? P.ncand : 1) * sizeof(u32), 4);
    if (!order) return;
    u32 n = 0;
    const f32 R = P.cfg.radius;
    for (u32 i = 0; i < P.ncand; i++) {
        Cand *k = &P.cand[i];
        f32 d[3] = {k->center[0] - cam[0], k->center[1] - cam[1], k->center[2] - cam[2]};
        k->dist_c = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
        k->dist = k->dist_c - (k->radius < 1024.f ? k->radius : 1024.f);
        if (k->dist < 0.f) k->dist = 0.f;
        k->prio = cand_prio(k);
        if (k->fx) continue; /* gameplay effects own their slots from start to end */
        k->enabled = (u8)(s_enable_fn(k->cell_id, k->ref_index) != 0);
        if (k->slots && (!k->enabled || k->dist > R * 1.15f)) {
            for (u32 s = 0; s < P.cfg.max_emitters; s++)
                if (P.slot[s].cand == (s32)i) free_slot(&P.slot[s]);
        }
        if (!k->slots && k->enabled && k->dist < R) order[n++] = i;
    }
    if (!n) return;
    qsort(order, n, sizeof *order, cand_cmp_dist);
    u32 act = 0;
    for (u32 o = 0; o < n && act < P.cfg.activate_per_frame; o++) {
        u32 ci = order[o];
        const OskPsysSet *set = &P.sets[P.cand[ci].set];
        u32 nfree = 0;
        for (u32 s = 0; s < P.cfg.max_emitters; s++) nfree += P.slot[s].cand < 0;
        while (nfree < set->emitter_count) { /* evict the least seen active candidate when it is clearly less seen */
            s32 far = -1;
            f32 fd = P.cand[ci].prio + 256.f;
            for (u32 s = 0; s < P.cfg.max_emitters; s++) {
                s32 c = P.slot[s].cand;
                if (c >= 0 && !P.cand[c].fx && P.cand[c].prio > fd) { fd = P.cand[c].prio; far = c; }
            }
            if (far < 0) break;
            for (u32 s = 0; s < P.cfg.max_emitters; s++)
                if (P.slot[s].cand == far) { free_slot(&P.slot[s]); nfree++; }
        }
        if (nfree < set->emitter_count && nfree < P.cfg.max_emitters) {
            osk_fid_note("budget", "particles.emitters_full"); /* the game has no emitter cap */
            if (nfree == 0u) break; /* order[] is sorted by ascending prio: no later candidate can evict either */
            continue;
        }
        activate(ci, P.frame * 0x27D4EB2Du + ci);
        act++;
    }
    if (act == P.cfg.activate_per_frame) P.rescan = 1; /* more to activate next frame */
}

/* ---------------------------------------------------------------- simulation */
static f32 ctl_time(const OskPsysEmitter *e, f32 clock) {
    f32 c = clock * (e->birth_freq > 0.f ? e->birth_freq : 1.f);
    f32 a = e->birth_start, b = e->birth_stop, len = b - a;
    if (!(len > 1e-4f)) return a;
    if (e->birth_cycle == 2) return c < len ? a + c : b;           /* clamp */
    f32 m = fmodf(c, e->birth_cycle == 1 ? 2.f * len : len);
    if (e->birth_cycle == 1 && m > len) m = 2.f * len - m;          /* reverse (ping-pong) */
    return a + m;
}

static f32 birth_rate(const OskPsysEmitter *e, f32 tc) {
    u32 n = e->birth_key_count;
    if (!n) return e->birth_rate;
    if (tc <= e->birth_keys[0][0]) return e->birth_keys[0][1];
    for (u32 i = 1; i < n; i++)
        if (tc <= e->birth_keys[i][0]) {
            f32 t0 = e->birth_keys[i - 1][0], t1 = e->birth_keys[i][0];
            f32 f = t1 > t0 ? (tc - t0) / (t1 - t0) : 1.f;
            return e->birth_keys[i - 1][1] + (e->birth_keys[i][1] - e->birth_keys[i - 1][1]) * f;
        }
    return e->birth_keys[n - 1][1];
}

static int emitting(const OskPsysEmitter *e, f32 tc) {
    if (!(e->flags & OSK_PSYS_F_VIS_KEYS) || !e->vis_key_count) return 1;
    f32 v = e->vis_keys[0][1];
    for (u32 i = 0; i < e->vis_key_count; i++)
        if (e->vis_keys[i][0] <= tc) v = e->vis_keys[i][1];
    return v > 0.5f;
}

static void spawn(Slot *s, const OskPsysEmitter *e, Particle *q) {
    u32 *r = &s->rng;
    s8 normal[4] = {0, 0, 0, 0};
    f32 lp[3] = {0.f, 0.f, 0.f};
    switch (e->shape) {
    case OSK_PSYS_SHAPE_BOX:
        for (int k = 0; k < 3; k++) lp[k] = (rnd(r) - 0.5f) * e->dims[k];
        break;
    case OSK_PSYS_SHAPE_SPHERE: {
        const f32 dn = 6.2831853f * rnd(r), a = 6.2831853f * rnd(r), rr = e->dims[0] * rnd(r), xy = sinf(dn);
        lp[0] = xy * cosf(a) * rr;
        lp[1] = xy * sinf(a) * rr;
        lp[2] = cosf(dn) * rr;
        break;
    }
    case OSK_PSYS_SHAPE_CYLINDER: {
        f32 a = 6.2831853f * rnd(r), rr = e->dims[0] * rnd(r);
        lp[0] = cosf(a) * rr;
        lp[1] = sinf(a) * rr;
        lp[2] = (rnd(r) - 0.5f) * e->dims[1];
        break;
    }
    default: break;
    }
    if (e->shape == OSK_PSYS_SHAPE_MESH && e->point_count) {
        const f32 *pt = P.points + 4u * (e->point_first + rng_u32(r) % e->point_count);
        m34_point(s->W, pt, q->p);
        if (e->flags & OSK_PSYS_F_NORMALS) memcpy(normal, &pt[3], sizeof normal);
    } else {
        m34_point(s->E, lp, q->p);
    }
    /* direction: declination from local +Z, planar angle around Z from +X */
    f32 dec = e->decl + e->decl_var * (2.f * rnd(r) - 1.f);
    f32 pla = e->planar + e->planar_var * (2.f * rnd(r) - 1.f);
    f32 sd = sinf(dec), ld[3] = {sd * cosf(pla), sd * sinf(pla), cosf(dec)}, wd[3];
    if (normal[0] || normal[1] || normal[2]) {
        for (int k = 0; k < 3; k++) ld[k] = normal[k];
        m34_dir(s->W, ld, wd);
    } else {
        m34_dir(s->E, ld, wd);
    }
    f32 l2 = wd[0] * wd[0] + wd[1] * wd[1] + wd[2] * wd[2];
    f32 sp = (e->speed + e->speed_var * (rnd(r) - 0.5f)) * s->scale;
    f32 inv = l2 > 1e-12f ? sp / sqrtf(l2) : 0.f;
    for (int k = 0; k < 3; k++) q->v[k] = wd[k] * inv;
    q->age = 0.f;
    q->life = e->life + e->life_var * (rnd(r) - 0.5f);
    if (q->life < 0.05f) q->life = 0.05f;
    q->size = (e->radius + e->radius_var * (2.f * rnd(r) - 1.f)) * s->scale;
    if (q->size < 0.f) q->size = 0.f;
    q->rot = q->rspd = 0.f;
    if (e->flags & OSK_PSYS_F_ROTATION) {
        q->rot = e->rot_angle + e->rot_angle_var * (2.f * rnd(r) - 1.f);
        q->rspd = e->rot_speed + e->rot_speed_var * (2.f * rnd(r) - 1.f);
        if ((e->flags & OSK_PSYS_F_ROT_RANDOM_SIGN) && (rng_u32(r) & 1u)) q->rspd = -q->rspd;
    }
    q->frame = 0;
    if (e->uv_count) {
        if (e->flags & OSK_PSYS_F_SUBTEX) {
            f32 f = e->subtex[0] + e->subtex[1] * rnd(r);
            q->frame = (u16)clampf(f, 0.f, (f32)(e->uv_count - 1));
        } else {
            q->frame = (u16)(rng_u32(r) % e->uv_count);
        }
    }
}

static void color_at(const OskPsysEmitter *e, f32 t, f32 c[4]) {
    if (!(e->flags & OSK_PSYS_F_SIMPLE_COLOR)) {
        memcpy(c, e->color0, 16);
        return;
    }
    const f32 *k = e->color_t;
    const f32(*C)[4] = e->colors;
    int a = 0, b = 0;
    f32 f = 0.f;
    if (t <= k[0]) a = b = 0;
    else if (t < k[1]) { a = 0; b = 1; f = (t - k[0]) / (k[1] - k[0]); }
    else if (t <= k[2]) a = b = 1;
    else if (t < k[3]) { a = 1; b = 2; f = (t - k[2]) / (k[3] - k[2]); }
    else a = b = 2;
    for (int i = 0; i < 3; i++) c[i] = C[a][i] + (C[b][i] - C[a][i]) * f;
    /* the alpha has its own times: colour 1's alpha to colour 2's until fade_in, colour 2's until fade_out, then to colour
     * 3's. INFERRED from the shipped data: nearly every emitter's alphas are (0, X, 0) with colour times that would peak
     * at 1 % of the life, which leaves a fade_in of 0.2 nothing to fade. (Colour times times the fades, as before, faded
     * twice: Whiterun's brazier flames were drawn almost invisible.) */
    a = b = 1;
    f = 0.f;
    if (t < e->fade_in) { a = 0; f = t / e->fade_in; }
    else if (t > e->fade_out && e->fade_out < 1.f) { b = 2; f = (t - e->fade_out) / (1.f - e->fade_out); }
    c[3] = C[a][3] + (C[b][3] - C[a][3]) * f;
}

static f32 scale_at(const OskPsysEmitter *e, f32 t) {
    u32 n = e->scale_count;
    if (!n) return 1.f;
    if (n == 1) return e->scale[0];
    f32 x = clampf(t, 0.f, 1.f) * (f32)(n - 1);
    u32 i = (u32)x;
    if (i >= n - 1) return e->scale[n - 1];
    return e->scale[i] + (e->scale[i + 1] - e->scale[i]) * (x - (f32)i);
}

static inline u8 to_u8(f32 v) { return (u8)(clampf(v, 0.f, 1.f) * 255.f + 0.5f); }

/* A strip's trail in place of the particle's own quad: a ribbon of square tiles along the way it came, each as wide and
 * coloured as the particle was there. `head` has what does not change. Returns the new count. */
static u32 ribbon(const Slot *s, const OskPsysEmitter *e, u32 i, Inst head, u32 ni) {
    const Particle *q = &s->pt[i];
    const int over = q->age >= q->life;
    const f32 now = over ? q->life : q->age, oldest = q->age - s->trail_life;
    const f32 tail = oldest > 0.f ? oldest : 0.f, most = now < s->trail_life ? now : s->trail_life;
    if (now <= tail || most < 1e-3f) return ni;
    const f32 u = (f32)head.uv[0], w = (f32)head.uv[2] - u;
    f32 ta = now, tb = now - (over ? 0.f : s->trail_t), at = -1.f;
    const f32 *a = q->p;
    f32 cut[3];
    for (u32 t = 0; t < TRAIL && ta > tail + 1e-4f; t++, tb -= s->trail_step) {
        const f32 *b = s->trail[i][t];
        if (ta - tb < 1e-5f) { a = b; continue; }
        if (tb < tail) { /* the last point goes away little by little */
            const f32 k = (ta - tail) / (ta - tb);
            for (int c = 0; c < 3; c++) cut[c] = a[c] + (b[c] - a[c]) * k;
            b = cut, tb = tail;
        }
        const f32 d[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]}, len = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
        const f32 x = -(d[0] * P.right[0] + d[1] * P.right[1] + d[2] * P.right[2]), y = -(d[0] * P.up[0] + d[1] * P.up[1] + d[2] * P.up[2]), xy = sqrtf(x * x + y * y);
        if (at < 0.f) at = 0.5f * q->size * scale_at(e, ta / q->life) * s->lod_size;
        while (at < len && ni < TRAIL_TILES) {
            const f32 k = at / len, age = ta + (tb - ta) * k;
            const f32 half = 0.5f * q->size * scale_at(e, age / q->life) * s->lod_size, next = half > 1.f ? half : 1.f;
            f32 c[4];
            color_at(e, age / q->life, c);
            c[3] *= 1.27f * s->light * (MENU ? P.menu_alpha : 1.f); /* the game's two crossed bands, seen from anywhere */
            if (c[3] > 0.004f && half > 0.f && xy > 1e-4f) {
                Inst *o = &s->inst[ni++];
                *o = head;
                o->half = 2.f * half; /* and a turn of half the length: no fade at its edges (osk_billboard_fade) */
                for (int m = 0; m < 3; m++) o->pos[m] = a[m] + d[m] * k, o->col[m] = to_u8(c[m]);
                o->col[3] = to_u8(c[3]);
                o->rot[0] = (s16)(x / xy * 16383.f), o->rot[1] = (s16)(y / xy * 16383.f);
                const f32 mid = (age - tail) / most, du = half * (ta - tb) / (len * most);
                o->uv[0] = (u16)(u + w * clampf(mid - du, 0.f, 1.f));
                o->uv[2] = (u16)(u + w * clampf(mid + du, 0.f, 1.f));
            }
            at += 2.f * next;
        }
        at -= len;
        if (at < 0.f) at = 0.f;
        a = b, ta = tb;
    }
    return ni;
}

/* Frustum plane extraction (once per frame) and sphere test against clip planes of view_proj. */
static int extract_frustum(const f32 *vp, f32 out[5][4]) {
    static const int pl[5][2] = {{0, 1}, {0, -1}, {1, 1}, {1, -1}, {2, 0}};
    int n = 0;
    for (int i = 0; i < 5; i++) {
        f32 p[4];
        const f32 *w = &vp[12], *a = &vp[pl[i][0] * 4];
        if (pl[i][1] == 0) memcpy(p, a, 16); /* near: z >= 0 */
        else
            for (int k = 0; k < 4; k++) p[k] = w[k] + (f32)pl[i][1] * a[k];
        f32 l = sqrtf(p[0] * p[0] + p[1] * p[1] + p[2] * p[2]);
        if (l < 1e-12f) continue;
        f32 inv = 1.f / l;
        for (int k = 0; k < 4; k++) out[n][k] = p[k] * inv;
        n++;
    }
    return n;
}

static inline int sphere_in_frustum(const f32 (*frust)[4], int nplanes, const f32 c[3], f32 r) {
    for (int i = 0; i < nplanes; i++) {
        const f32 *p = frust[i];
        if (p[0] * c[0] + p[1] * c[1] + p[2] * c[2] + p[3] < -r) return 0;
    }
    return 1;
}

/* One emitter step: births (up to s->allow), forces, deaths; with build: draw instances + bounds + fill estimate. */
static void sim_slot(Slot *s, f32 dt, int build, const f32 cam[3], f32 proj_scale, const f32 (*frust)[4], int nplanes) {
    const OskPsysEmitter *e = &P.em[s->emitter];
    s->births = s->deaths = 0;
    s->clock += dt;
    f32 tc = ctl_time(e, s->clock);
    /* Sustained gameplay FX (duration <= 0, e.g. dragon breath, Flames stream) stay active until osk_particles_fx_stop():
     * NIF emitters authored with birth_cycle=CLAMP and EmitActive turning off at ~1.6s must hold in their active window
     * while the stream is still live so breath particles do not stop spawning mid-stream. */
    if (s->fx && !s->stopped && s->cand >= 0 && P.cand[s->cand].fx_left <= 0.f && e->birth_cycle == 2 &&
        (e->flags & OSK_PSYS_F_VIS_KEYS) && e->vis_key_count >= 2 && e->vis_keys[0][1] > 0.5f && !emitting(e, tc)) {
        f32 active_end = e->vis_keys[1][0] - 0.01f;
        if (active_end < e->birth_start) active_end = e->birth_start;
        tc = active_end;
    }
    if (!s->stopped && (s->rate >= 0.f || emitting(e, tc))) {
        s->accum += (s->rate >= 0.f ? s->rate : birth_rate(e, tc)) * s->rate_scale * s->lod_emit * (s->additive ? 1.f : P.cfg.birth_scale) * dt; /* flames keep their rate: few particles, a lower one flickers */
        u32 nb = (u32)s->accum;
        s->accum -= (f32)nb;
        if (nb > s->allow) nb = s->allow;
        if (nb > s->cap - s->n) nb = s->cap - s->n;
        for (u32 i = 0; i < nb; i++) {
            Particle *q = &s->pt[s->n++];
            spawn(s, e, q);
            q->id = (u16)(s->serial++ * 0x9E37u); /* golden ratio */
            /* spread the births over the step */
            f32 back = dt * rnd(&s->rng);
            q->age = back;
            for (int k = 0; k < 3; k++) q->p[k] += q->v[k] * back;
            for (u32 t = 0; s->trail && t < TRAIL; t++) memcpy(s->trail[s->n - 1][t], q->p, sizeof q->p);
        }
        s->births = nb;
    }
    /* NiPSysDragModifier percentage per frame at a 30 Hz reference [INF] (osk/particles.h) */
    const f32 drag = e->drag > 0.f ? (e->drag < 0.99f ? powf(1.f - e->drag, 30.f * dt) : 0.f) : 1.f;
    /* a push at random each frame adds up with the root of their number: as at 60 fps */
    const f32 turb = e->turbulence * s->scale * (P.exact && dt > 1e-4f ? sqrtf((1.f / 60.f) / dt) : 1.f);
    /* a fire the player stands at is not cut down; a gameplay effect in the first-person hand (40 units from the eye) gets
     * a generous cap so billowing spell streams (Flames, Frostbite) stay rich without filling the whole screen */
    const f32 cap_px = s->additive && !s->fx ? 2.f * P.cfg.max_px : (s->fx ? 1.45f * P.cfg.max_px : P.cfg.max_px);
    f32 mn[3] = {1e30f, 1e30f, 1e30f}, mx[3] = {-1e30f, -1e30f, -1e30f}, maxh = 0.f, px = 0.f;
    const f32 screen = P.cfg.viewport_h * P.cfg.viewport_h * (960.f / 544.f);
    u32 ni = 0, seen = 0;
    /* fill budget (the last frame's decision): only `keep` of a blended material's particles is drawn, each one denser */
    const MatMesh *mm = &P.mm[e->material];
    const f32 keep = s->additive || s->fx || P.cfg.fill_budget_px <= 0.f ? 1.f : (mm->budget_frame + 1 == P.frame ? mm->scale : 0.f);
    int step = 0;
    if (s->trail) {
        s->trail_t += dt;
        if ((step = s->trail_t >= s->trail_step - 1e-3f)) s->trail_t = 0.f;
        /* the slab is allocated once per frame on the main thread (osk_particles_frame), menu model included */
        if (build && !s->inst) build = 0, s->ninst = 0;
    }
    const int has_subtex = (e->flags & OSK_PSYS_F_SUBTEX) && e->uv_count;
    u32 st_first = 0, st_last = 0, st_nf = 1;
    f32 st_fc = 1.f;
    if (has_subtex) {
        st_first = (u32)clampf(e->subtex[0], 0.f, (f32)(e->uv_count - 1));
        st_last = e->subtex[2] > e->subtex[0] ? (u32)clampf(e->subtex[2], 0.f, (f32)(e->uv_count - 1)) : (u32)e->uv_count - 1u;
        st_nf = st_last >= st_first ? st_last - st_first + 1 : 1;
        st_fc = e->subtex[3] > 0.f ? e->subtex[3] : (f32)st_nf;
    }
    for (u32 i = 0; i < s->n;) {
        Particle *q = &s->pt[i];
        q->age += dt;
        if (q->age >= q->life && s->trail && q->age < q->life + s->trail_life) { /* over; its trail follows */
            if (build && s->light > 0.004f) goto draw;
            i++;
            continue;
        }
        if (q->age >= q->life) {
            *q = s->pt[--s->n];
            if (s->trail && i != s->n) memcpy(s->trail[i], s->trail[s->n], sizeof s->trail[i]);
            s->deaths++;
            continue;
        }
        f32 a[3] = {s->grav[0], s->grav[1], s->grav[2]};
        if (s->nf) forces_push(s, dt, q->p, q->v);
        if (turb != 0.f)
            for (int c = 0; c < 3; c++) a[c] += (2.f * rnd(&s->rng) - 1.f) * turb;
        for (int c = 0; c < 3; c++) {
            q->v[c] = (q->v[c] + a[c] * dt) * drag;
            q->p[c] += q->v[c] * dt;
        }
        q->rot += q->rspd * dt;
        if (step) {
            memmove(s->trail[i][1], s->trail[i][0], sizeof s->trail[i] - sizeof s->trail[i][0]);
            memcpy(s->trail[i][0], q->p, sizeof q->p);
        }
    draw:
        if (build && s->light > 0.004f) {
            const f32 t = clampf(q->age / q->life, 0.f, 1.f);
            f32 half = q->size * scale_at(e, t) * s->lod_size;
            for (int k = 0; k < 3; k++) {
                if (q->p[k] < mn[k]) mn[k] = q->p[k];
                if (q->p[k] > mx[k]) mx[k] = q->p[k];
            }
            if (half > maxh) maxh = half;
            /* Per-particle frustum & near-plane culling (skip off-screen/behind-camera sprites when close to large fires;
             * ribbons keep their head because trail segments may extend into view). */
            if (!s->trail && nplanes && !sphere_in_frustum(frust, nplanes, q->p, half * 1.42f)) {
                i++;
                continue;
            }
            /* a ribbon slab holds TRAIL_TILES instances: once full, keep simulating but stop writing */
            if (s->trail && ni >= TRAIL_TILES) {
                i++;
                continue;
            }
            Inst *o = &s->inst[ni];
            f32 d[3] = {q->p[0] - cam[0], q->p[1] - cam[1], q->p[2] - cam[2]};
            f32 dist = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
            f32 hp = dist > 1.f ? half * proj_scale / dist : cap_px;
            if (hp > cap_px) { half *= cap_px / hp; hp = cap_px; }
            f32 area = 4.f * hp * hp;
            px += area < screen ? area : screen;
            f32 c[4];
            color_at(e, t, c);
            c[3] *= s->light;
            if (MENU) c[3] *= P.menu_alpha;
            if (s->trail) c[3] = 1.f, half = half > 1.f ? half : 1.f; /* (each tile has its own) */
            if (c[3] > 0.004f && half > 0.f) seen++;
            f32 show = 1.f;
            if (keep < 1.f) {
                const f32 u = (f32)q->id * (1.f / 65536.f);
                show = u < keep ? clampf((keep - u) / (0.2f * keep), 0.f, 1.f) : 0.f;
                if (show > 0.f) {
                    f32 exp_k = keep > 0.74f ? 1.f / keep : 1.35f; /* never boost mist/smoke alpha >1.35x (prevents opaque grey quads!) */
                    c[3] = show * (1.f - powf(1.f - clampf(c[3], 0.f, 1.f), exp_k));
                }
            }
            if (c[3] > 0.004f && half > 0.f && show > 0.f) {
                memcpy(o->pos, q->p, sizeof o->pos);
                o->half = half;
                o->col[0] = to_u8(c[0]);
                o->col[1] = to_u8(c[1]);
                o->col[2] = to_u8(c[2]);
                o->col[3] = to_u8(c[3]);
                if (q->rot == 0.f) {
                    o->rot[0] = 32767;
                    o->rot[1] = 0;
                } else {
                    o->rot[0] = (s16)(cosf(q->rot) * 32767.f);
                    o->rot[1] = (s16)(sinf(q->rot) * 32767.f);
                }
                u32 fr = q->frame;
                if (has_subtex) {
                    fr = q->frame + (u32)(t * st_fc);
                    if (fr > st_last) fr = e->flags & OSK_PSYS_F_HOLD_LAST ? st_last : st_first + (fr - st_first) % st_nf;
                }
                if (e->uv_count) {
                    /* stored as in the NIF: u offset, u size, v offset, v size (read as corners it drew a zero-width slice of
                     * the atlas stretched over the quad: square fire) */
                    const u16 *r = P.uvs + 4u * (e->uv_first + (fr < e->uv_count ? fr : 0u));
                    const u32 u1 = (u32)r[0] + r[1], v1 = (u32)r[2] + r[3];
                    o->uv[0] = r[0];
                    o->uv[1] = r[2];
                    o->uv[2] = (u16)(u1 < 65535u ? u1 : 65535u);
                    o->uv[3] = (u16)(v1 < 65535u ? v1 : 65535u);
                } else {
                    o->uv[0] = o->uv[1] = 0;
                    o->uv[2] = o->uv[3] = 65535;
                }
                if (s->trail) ni = ribbon(s, e, i, *o, ni);
                else ni++;
            }
        }
        i++;
    }
    if (build) {
        s->ninst = ni;
        s->nseen = seen;
        s->est_px = px;
        if (s->n) {
            f32 ext[3];
            for (int k = 0; k < 3; k++) {
                s->center[k] = 0.5f * (mn[k] + mx[k]);
                ext[k] = 0.5f * (mx[k] - mn[k]);
            }
            s->bound = sqrtf(ext[0] * ext[0] + ext[1] * ext[1] + ext[2] * ext[2]) + maxh * 1.42f;
        }
    }
}

typedef struct SimCtx {
    u32 *list;
    f32 dt, cam[3], proj_scale;
    f32 frust[5][4];
    int nplanes;
} SimCtx;

static void sim_range(void *vctx, u32 begin, u32 end) {
    SimCtx *c = (SimCtx *)vctx;
    for (u32 i = begin; i < end; i++)
        sim_slot(&P.slot[c->list[i]], c->dt, 1, c->cam, c->proj_scale, c->frust, c->nplanes);
}

/* ---------------------------------------------------------------- draw batching */
static int s_idle, s_want; /* T-RTIDLE */
static OskGpuMesh material_mesh(u32 mi) {
    MatMesh *m = &P.mm[mi];
    m->last_frame = P.frame;
    if (!m->res) {
        if (g_osk_render_sync && !s_idle) { /* T-RTIDLE: made in osk_particles_idle, drawn from the next frame */
            m->want = 1;
            s_want = 1;
            return 0;
        }
        /* 3x3 billboard grid (9 verts, 8 tris) so particle_v/particle2_v can smoothly feather all 4 square corners
         * to 0% alpha while keeping the cloud/flame center 100% -> zero visible rectangular quad corners! */
        OskSynthLayout l = osk_synth_layout(1, 1, 9, 24);
        u8 *buf = (u8 *)osk_frame_alloc(l.size, 16);
        if (!buf) return 0;
        memset(buf, 0, l.size);
        OskMeshHeader *h = (OskMeshHeader *)buf;
        osk_synth_header(h, &l, OSK_SYNTH_PARTICLE, 1, 1, 9, 24);
        for (int k = 0; k < 3; k++) {
            h->bounds_min[k] = -1.f;
            h->bounds_max[k] = 1.f;
            h->pos_scale[k] = 1.f;
        }
        h->sphere[3] = 1.5f;
        OskSubmesh *sm = (OskSubmesh *)(buf + l.submesh_offset);
        sm->vertex_count = 9;
        sm->index_count = 24;
        sm->sphere[3] = 1.5f;
        OskMaterial *mt = (OskMaterial *)(buf + l.material_offset);
        *mt = P.mats[mi];
        mt->flags |= OSK_MAT_EFFECT;
        mt->shader_class = OSK_SHADER_EFFECT;
        OskSynthVert *v = (OskSynthVert *)(buf + l.vertex_offset);
        static const s16 gx[3] = {-1, 0, 1}, gy[3] = {-1, 0, 1};
        for (int row = 0; row < 3; row++) {
            for (int col = 0; col < 3; col++) {
                int idx = row * 3 + col;
                v[idx].pos[0] = gx[col];
                v[idx].pos[1] = gy[row];
                v[idx].nrm[2] = 127;
                v[idx].col[0] = v[idx].col[1] = v[idx].col[2] = v[idx].col[3] = 255;
            }
        }
        static const u16 ix[24] = {
            0, 1, 4, 0, 4, 3,   1, 2, 5, 1, 5, 4,
            3, 4, 7, 3, 7, 6,   4, 5, 8, 4, 8, 7,
        };
        memcpy(buf + l.index_offset, ix, sizeof ix);
        u64 key = osk_synth_key(OSK_ASSET_MESH, MENU ? OSK_FOURCC('P', 'S', 'Y', 'M') : OSK_FOURCC('P', 'S', 'Y', 'S'), mi, P.gen);
        m->res = osk_res_mesh_from_memory(key, buf, l.size, 1000.f);
        if (!m->res) return 0;
        P.st.meshes++;
    }
    osk_res_touch(m->res, 1000.f);
    return osk_res_mesh_gpu(m->res);
}

#define ADDITIVE_BUDGET 2.4f /* additive materials' fill budget, x the configured one (caps Alduin firestorm overdraw) */

typedef struct Batch {
    u32 material, band;
    u32 first, count; /* into the slot list sorted by (material, band) */
    u32 ninst;
    f32 dist_min, dist_sum, est_px;
    u8 additive, fx;
} Batch;
/* issue #4: what gameplay effects (dragon breath, impacts, blood) may fill, past the ambient budget: they last seconds, the
 * game draws them whole, and a breath sprite near the camera alone is ~35k px (m3's ambient budget is 11.5k). ~120k px is
 * m1.s whole budget (~0.7-1.6 ms PREDICTED, BENCHMARK_RESULTS T-PARTICLES); 200k lets a spell in the hand and a breath show
 * together (their sprites keep the plain 96 px cap); beyond it they shrink, never thin out. */
#define FX_BUDGET 350000.f

static int slot_key_cmp(const void *a, const void *b) {
    const Slot *x = &P.slot[*(const u32 *)a], *y = &P.slot[*(const u32 *)b];
    if (x->fx != y->fx) return x->fx < y->fx ? -1 : 1; /* gameplay effects last, in batches of their own */
    u32 mx = P.em[x->emitter].material, my = P.em[y->emitter].material;
    if (mx != my) return mx < my ? -1 : 1;
    u32 bx = (u32)(x->dist * (1.f / 1024.f)), by = (u32)(y->dist * (1.f / 1024.f));
    if (bx != by) return bx < by ? -1 : 1;
    return 0;
}
/* Fill budget, one decision per material and smoothed over time (a decision per frame and batch made flames and smoke jump
 * between sizes as particles were born and died). */
typedef struct MatCost {
    u32 material, first, count; /* batches */
    f32 est;
    u8 additive;
} MatCost;
static int mat_cost_cmp(const void *a, const void *b) { /* fire and embers first, then the cheapest */
    const MatCost *x = (const MatCost *)a, *y = (const MatCost *)b;
    if (x->additive != y->additive) return x->additive ? -1 : 1;
    f32 cx = P.mm[x->material].cost, cy = P.mm[y->material].cost;
    return cx < cy ? -1 : (cx > cy ? 1 : 0);
}

typedef struct DepthKey {
    f32 d;
    u32 i;
} DepthKey;
static int depth_cmp(const void *a, const void *b) {
    f32 x = ((const DepthKey *)a)->d, y = ((const DepthKey *)b)->d;
    return x > y ? -1 : (x < y ? 1 : 0); /* far first */
}

static u64 sort_key(f32 dist, const OskFrameView *v) {
    f32 range = v->z_far > v->z_near ? v->z_far - v->z_near : 1.f;
    f32 t = clampf((dist - v->z_near) / range, 0.f, 1.f);
    u32 d = 0xFFFFFFu - (u32)(t * 16777215.f); /* back to front */
    return ((u64)OSK_PASS_TRANSLUCENT << OSK_SORT_PASS_SHIFT) | (u64)d;
}

/* releases material meshes unused for 300 frames */
static void release_unused(void) {
    if (P.frame & 31u) return;
    for (u32 i = 0; i < P.h->material_count; i++)
        if (P.mm[i].res && P.frame - P.mm[i].last_frame > 300u) {
            osk_res_release(P.mm[i].res);
            P.mm[i].res = 0;
            P.st.meshes--;
        }
}

/* T-RTIDLE: the GPU side (material meshes made and freed) after the frame's osk_render_sync */
static void idle(void) {
    if (!P.ok || !P.h || !g_osk_render_sync) return;
    release_unused();
    if (!s_want) return;
    s_idle = 1;
    for (u32 i = 0; i < P.h->material_count; i++)
        if (P.mm[i].want) {
            const u32 seen = P.mm[i].last_frame;
            P.mm[i].want = 0;
            material_mesh(i);
            P.mm[i].last_frame = seen;
        }
    s_idle = 0;
}
void osk_particles_idle(void) {
    for (int i = 0; i < 2; i++) {
        s_p = &s_state[i];
        idle();
    }
    s_want = 0;
    s_p = s_state;
}

/* ---------------------------------------------------------------- gameplay effects (issue #4) */
static void remove_cand(u32 i) {
    for (u32 k = 0; k < P.cfg.max_emitters; k++)
        if (P.slot[k].cand == (s32)i) free_slot(&P.slot[k]);
    if (P.cand[i].fx && P.fx_count) P.fx_count--;
    u32 last = --P.ncand;
    if (i != last) {
        P.cand[i] = P.cand[last];
        for (u32 k = 0; k < P.cfg.max_emitters; k++)
            if (P.slot[k].cand == (s32)last) P.slot[k].cand = (s32)i;
    }
}
static s32 fx_find(OskFxId id) {
    if (!id) return -1;
    for (u32 i = 0; i < P.ncand; i++)
        if (P.cand[i].fx && P.cand[i].fx_id == id) return (s32)i;
    return -1;
}
static void fx_stop_cand(Cand *k) {
    k->fx_stop = 1;
    for (u32 s = 0; s < P.cfg.max_emitters; s++)
        if (P.slot[s].cand == (s32)(k - P.cand)) P.slot[s].stopped = 1;
}
static void fx_update(f32 dt) {
    /* no gameplay effect alive (the usual case): skip the walk over every candidate x emitter slot */
    if (!P.fx_count) return;
    for (u32 i = 0; i < P.ncand;) {
        Cand *k = &P.cand[i];
        if (!k->fx) { i++; continue; }
        if (!k->fx_stop && k->fx_left > 0.f && (k->fx_left -= dt) <= 0.f) fx_stop_cand(k);
        u32 live = 0;
        for (u32 s = 0; s < P.cfg.max_emitters; s++)
            if (P.slot[s].cand == (s32)i) live += P.slot[s].n;
        if ((k->fx_stop && !live) || !k->slots) { remove_cand(i); continue; } /* done, or it got no slot at all */
        i++;
    }
}
static int set_find(u64 key) {
    u32 lo = 0, hi = P.h ? P.h->set_count : 0;
    while (lo < hi) {
        u32 mid = (lo + hi) / 2;
        if (P.sets[mid].mesh_key < key) lo = mid + 1;
        else hi = mid;
    }
    return P.h && lo < P.h->set_count && P.sets[lo].mesh_key == key ? (int)lo : -1;
}
int osk_particles_fx_has(u64 mesh_key) { return P.ok && s_p == s_state && set_find(mesh_key) >= 0; }

OskFxId osk_particles_fx_start(u64 mesh_key, const f32 world[12], f32 duration) {
    State *saved = s_p;
    s_p = s_state;
    OskFxId id = 0;
    int si = P.ok && P.enabled && world ? set_find(mesh_key) : -1;
    if (si >= 0 && P.ncand < P.cfg.max_candidates) {
        const OskPsysSet *set = &P.sets[si];
        u32 nfree = 0;
        for (u32 s = 0; s < P.cfg.max_emitters; s++) nfree += P.slot[s].cand < 0;
        while (nfree < set->emitter_count) { /* a gameplay effect is seen now: take the least seen ambient emitters' slots */
            s32 far = -1;
            f32 fd = -1.f;
            for (u32 s = 0; s < P.cfg.max_emitters; s++) {
                s32 c = P.slot[s].cand;
                if (c >= 0 && !P.cand[c].fx && P.cand[c].prio > fd) { fd = P.cand[c].prio; far = c; }
            }
            if (far < 0) break;
            for (u32 s = 0; s < P.cfg.max_emitters; s++)
                if (P.slot[s].cand == far) { free_slot(&P.slot[s]); nfree++; }
            P.rescan = 1;
        }
        static u32 s_fx_serial;
        Cand *k = &P.cand[P.ncand++];
        memset(k, 0, sizeof *k);
        k->cell_id = FX_CELL;
        k->fx = 1;
        P.fx_count++;
        k->fx_id = id = ++s_fx_serial ? s_fx_serial : ++s_fx_serial;
        k->ref_index = id;
        k->form_id = id;
        k->set = (u32)si;
        k->fx_left = duration;
        memcpy(k->world, world, sizeof k->world);
        k->scale = sqrtf(world[0] * world[0] + world[4] * world[4] + world[8] * world[8]);
        m34_point(world, set->sphere, k->center);
        k->radius = set->sphere[3] * k->scale;
        k->enabled = 1;
        activate(P.ncand - 1, P.frame * 0x27D4EB2Du + id * 0x9E3779B1u);
        if (!P.cand[P.ncand - 1].slots) { /* nothing it could emit */
            P.ncand--;
            if (P.fx_count) P.fx_count--;
            id = 0;
        }
    }
    s_p = saved;
    return id;
}

void osk_particles_fx_move(OskFxId id, const f32 world[12]) {
    State *saved = s_p;
    s_p = s_state;
    s32 ci = world ? fx_find(id) : -1;
    if (ci >= 0) {
        Cand *k = &P.cand[ci];
        memcpy(k->world, world, sizeof k->world);
        f32 sc = sqrtf(world[0] * world[0] + world[4] * world[4] + world[8] * world[8]);
        if (sc > 1e-4f) k->scale = sc;
        const OskPsysSet *set = &P.sets[k->set];
        m34_point(world, set->sphere, k->center);
        for (u32 i = 0; i < P.cfg.max_emitters; i++) {
            Slot *s = &P.slot[i];
            if (s->cand != ci) continue;
            const OskPsysEmitter *e = &P.em[s->emitter];
            memcpy(s->W, world, sizeof s->W);
            if (sc > 1e-4f) s->scale = sc;
            m34_mul(s->E, s->W, e->xform);
            forces_place(s);
        }
    }
    s_p = saved;
}

void osk_particles_fx_stop(OskFxId id) {
    State *saved = s_p;
    s_p = s_state;
    s32 ci = fx_find(id);
    if (ci >= 0) fx_stop_cand(&P.cand[ci]);
    s_p = saved;
}

int osk_particles_fx_alive(OskFxId id) {
    State *saved = s_p;
    s_p = s_state;
    int r = fx_find(id) >= 0;
    s_p = saved;
    return r;
}

u32 osk_particles_frame(f32 dt, const OskFrameView *v, OskDrawList *out) {
    P.st.live = P.st.drawn = P.st.draws = P.st.dropped_budget = P.st.shrunk = P.st.visible = P.st.births = P.st.deaths = 0;
    P.st.est_px = 0.f;
    P.st.sim_us = P.st.build_us = 0;
    P.st.par = 0;
    if (!P.ok || !P.enabled || !v || !out) {
        P.st.active = 0;
        return 0;
    }
    P.frame++;
    if (dt > 0.1f) dt = 0.1f;
    if (dt < 0.f) dt = 0.f;
    u64 t0 = osk_time_us();
    if (!MENU) fx_update(dt);
    if (!MENU && (P.rescan || (P.frame % P.cfg.scan_frames) == 0)) {
        P.rescan = 0;
        scan(v->cam_pos);
    }
    /* active slots, nearest first (birth allowance against the global live cap) */
    u32 *list = (u32 *)osk_frame_alloc(P.cfg.max_emitters * sizeof(u32), 4);
    if (!list) return 0;
    u32 n = 0;
    for (u32 i = 0; i < P.cfg.max_emitters; i++) {
        Slot *s = &P.slot[i];
        if (s->cand < 0) continue;
        const Cand *k = &P.cand[s->cand];
        f32 d[3] = {s->E[3] - v->cam_pos[0], s->E[7] - v->cam_pos[1], s->E[11] - v->cam_pos[2]};
        s->dist = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]); /* emitter origin (LOD, batching, budget order) */
        (void)k;
        const OskPsysEmitter *e = &P.em[s->emitter];
        clip_follow(s, 0);
        s->lod_emit = s->lod_size = 1.f;
        if ((e->flags & OSK_PSYS_F_LOD) && P.cfg.lod_distance > 0.f) {
            f32 x = s->dist / P.cfg.lod_distance;
            f32 t = e->lod[1] > e->lod[0] ? clampf((x - e->lod[0]) / (e->lod[1] - e->lod[0]), 0.f, 1.f) : (x >= e->lod[0] ? 1.f : 0.f);
            s->lod_emit = 1.f + (e->lod[2] - 1.f) * t;
            s->lod_size = 1.f + (e->lod[3] - 1.f) * t;
        }
        list[n++] = i;
    }
    P.st.active = n;
    /* gameplay/spell FX first, then nearest ambient emitters, for the birth allowance */
    for (u32 i = 1; i < n; i++) { /* insertion sort (n <= max_emitters) */
        u32 x = list[i], j = i;
        const Slot *sx = &P.slot[x];
        while (j) {
            const Slot *sp = &P.slot[list[j - 1]];
            if (sp->fx > sx->fx || (sp->fx == sx->fx && sp->dist <= sx->dist)) break;
            list[j] = list[j - 1];
            j--;
        }
        list[j] = x;
    }
    u32 live = 0;
    for (u32 i = 0; i < n; i++) live += P.slot[list[i]].n;
    u32 room = P.cfg.max_particles > live ? P.cfg.max_particles - live : 0;
    for (u32 i = 0; i < n; i++) {
        Slot *s = &P.slot[list[i]];
        const OskPsysEmitter *e = &P.em[s->emitter];
        u32 cap_left = s->cap > s->n ? s->cap - s->n : 0u;
        /* Reserve only what this emitter can realistically birth this frame (plus small slack) so ambient emitters
         * holding 64-slot capacities do not falsely exhaust `room` and starve spell FX with allow = 0. */
        u32 want = (u32)(e->birth_rate * s->rate_scale * dt * 2.f) + 4u;
        if (want > cap_left) want = cap_left;
        u32 a = want;
        if (a > room) a = room, osk_fid_note("budget", "particles.pool_full"); /* the game has no shared cap */
        s->allow = a;
        room -= a;
    }
    memcpy(P.right, v->view, sizeof P.right);
    memcpy(P.up, v->view + 4, sizeof P.up);
    /* Pre-allocate ribbon instance slabs on the main thread before parallel simulation (thread-safe!). */
    for (u32 i = 0; i < n; i++) {
        Slot *s = &P.slot[list[i]];
        if (s->trail) s->inst = (Inst *)osk_frame_alloc(TRAIL_TILES * sizeof(Inst), 16);
    }
    SimCtx ctx;
    ctx.list = list;
    ctx.dt = dt;
    memcpy(ctx.cam, v->cam_pos, sizeof ctx.cam);
    ctx.proj_scale = 0.5f * P.cfg.viewport_h / tanf((v->fov_y > 0.1f ? v->fov_y : 1.13f) * 0.5f);
    ctx.nplanes = extract_frustum(v->view_proj, ctx.frust);
    if (P.cfg.par_min && n >= P.cfg.par_min && osk_jobs_worker_count()) {
        osk_jobs_par_for(sim_range, &ctx, n, 4, osk_jobs_worker_count());
        P.st.par = 1;
    } else {
        sim_range(&ctx, 0, n);
    }
    u32 nvis = 0;
    live = 0;
    for (u32 i = 0; i < n; i++) {
        Slot *s = &P.slot[list[i]];
        live += s->n;
        P.st.births += s->births;
        P.st.deaths += s->deaths;
        s->visible = (u8)(s->nseen && sphere_in_frustum(ctx.frust, ctx.nplanes, s->center, s->bound) &&
                          (!v->interior || !s_room_test || s_room_test(s->center, s->bound)));
        if (s->visible) list[nvis++] = list[i];
    }
    P.live = live;
    P.st.live = live;
    P.st.visible = nvis;
    u64 t1 = osk_time_us();
    P.st.sim_us = (u32)(t1 - t0);
    /* batches of (material, depth band) */
    qsort(list, nvis, sizeof *list, slot_key_cmp);
    Batch *bt = (Batch *)osk_frame_alloc((nvis ? nvis : 1) * sizeof(Batch), 8);
    if (!bt) return 0;
    u32 nb = 0;
    for (u32 i = 0; i < nvis;) {
        u32 j = i + 1;
        while (j < nvis && slot_key_cmp(&list[i], &list[j]) == 0) j++;
        Batch *b = &bt[nb++];
        memset(b, 0, sizeof *b);
        const Slot *s0 = &P.slot[list[i]];
        b->material = P.em[s0->emitter].material;
        b->first = i;
        b->count = j - i;
        b->dist_min = 1e30f;
        b->additive = s0->additive;
        b->fx = s0->fx;
        for (u32 k = i; k < j; k++) {
            const Slot *s = &P.slot[list[k]];
            b->ninst += s->ninst;
            b->est_px += s->est_px;
            b->dist_sum += s->dist;
            if (s->dist < b->dist_min) b->dist_min = s->dist;
        }
        i = j;
    }
    const f32 budget = P.cfg.fill_budget_px;
    f32 fit[2] = {1.f, 1.f}; /* blended, additive */
    u32 nb0 = nb; /* the ambient batches; gameplay effects' after them (slot_key_cmp) */
    f32 fx_px = 0.f, fx_fit = 1.f;
    while (nb0 && bt[nb0 - 1].fx) fx_px += bt[--nb0].est_px;
    if (fx_px > FX_BUDGET) fx_fit = sqrtf(FX_BUDGET / fx_px);
    if (budget > 0.f && nb0) {
        MatCost *mc = (MatCost *)osk_frame_alloc(nb * sizeof(MatCost), 8);
        if (!mc) return 0;
        u32 nm = 0;
        const f32 k = dt < 0.5f ? dt * 2.f : 1.f;
        for (u32 i = 0; i < nb0;) { /* batches are sorted by material */
            MatCost *c = &mc[nm++];
            memset(c, 0, sizeof *c);
            c->material = bt[i].material;
            c->first = i;
            c->additive = bt[i].additive;
            for (; i < nb0 && bt[i].material == c->material; i++) c->est += bt[i].est_px;
            c->count = i - c->first;
            MatMesh *m = &P.mm[c->material];
            if (m->budget_frame + 1 != P.frame) m->cost = c->est, m->scale = -1.f;
            else m->cost += (c->est - m->cost) * k;
            m->budget_frame = P.frame;
        }
        qsort(mc, nm, sizeof *mc, mat_cost_cmp);
        f32 want[2] = {0.f, 0.f}, drawn[2] = {0.f, 0.f};
        for (u32 i = 0; i < nm; i++) {
            MatMesh *m = &P.mm[mc[i].material];
            /* additive materials (fires) have their own, larger share and never go */
            const int add = mc[i].additive != 0;
            f32 room = (add ? ADDITIVE_BUDGET * budget : budget) - want[add], t = 1.f;
            /* too much: fires get smaller quads; smoke and mist get fewer, denser particles */
            if (m->cost > room) {
                if (add) t = room >= 0.2f * m->cost ? sqrtf(room / m->cost) : 0.45f;
                else t = room >= 0.03f * m->cost ? room / m->cost : 0.f;
            }
            want[add] += m->cost * (add ? t * t : t);
            if (m->scale < 0.f) m->scale = t;
            else if (m->scale < t) m->scale = m->scale + k < t ? m->scale + k : t;
            else m->scale = m->scale - k > t ? m->scale - k : t;
            drawn[add] += mc[i].est * (add ? m->scale * m->scale : m->scale);
        }
        if (drawn[0] > budget) fit[0] = sqrtf(budget / drawn[0]);
    }
    u32 added = 0;
    f32 px = 0.f;
    for (u32 bi = 0; bi < nb; bi++) {
        Batch *b = &bt[bi];
        f32 shrink = 1.f;
        if (b->fx) shrink = fx_fit;
        else if (budget > 0.f) {
            const f32 scale = P.mm[b->material].scale;
            shrink = fit[b->additive != 0] * (b->additive ? scale : 1.f);
            if (scale < (b->additive ? 0.05f : 0.01f)) { P.st.dropped_budget++; continue; }
            b->est_px *= shrink * shrink * (b->additive ? 1.f : scale);
            if (shrink < 1.f || scale < 1.f) P.st.shrunk++;
        }
        if (!b->ninst) continue; /* first frame of a thinned material */
        if (out->count >= out->capacity) { P.st.dropped_budget++; continue; }
        OskGpuMesh g = material_mesh(b->material);
        if (!g) continue;
        Inst *inst = (Inst *)osk_frame_alloc((size_t)b->ninst * sizeof(Inst), 16);
        OskParticleDraw *pd = (OskParticleDraw *)osk_frame_alloc(sizeof *pd, 8);
        if (!inst || !pd) break;
        u32 m = 0;
        if (b->additive) {
            for (u32 k = b->first; k < b->first + b->count; k++) {
                const Slot *s = &P.slot[list[k]];
                memcpy(inst + m, s->inst, (size_t)s->ninst * sizeof(Inst));
                m += s->ninst;
            }
        } else { /* alpha blend: back to front per particle */
            DepthKey *dk = (DepthKey *)osk_frame_alloc((size_t)b->ninst * sizeof(DepthKey), 8);
            const Inst **src = (const Inst **)osk_frame_alloc((size_t)b->ninst * sizeof(Inst *), 8);
            if (!dk || !src) break;
            for (u32 k = b->first; k < b->first + b->count; k++) {
                const Slot *s = &P.slot[list[k]];
                for (u32 q = 0; q < s->ninst; q++) {
                    const f32 *p = s->inst[q].pos;
                    f32 d[3] = {p[0] - v->cam_pos[0], p[1] - v->cam_pos[1], p[2] - v->cam_pos[2]};
                    dk[m].d = d[0] * d[0] + d[1] * d[1] + d[2] * d[2];
                    dk[m].i = m;
                    src[m++] = &s->inst[q];
                }
            }
            if (m > 1u) qsort(dk, m, sizeof *dk, depth_cmp);
            for (u32 q = 0; q < m; q++) inst[q] = *src[dk[q].i];
        }
        if (shrink < 1.f)
            for (u32 q = 0; q < m; q++) inst[q].half *= shrink;
        pd->inst = inst;
        pd->count = m;
        { /* the batch's bounds: box centre, then the farthest particle's reach */
            f32 lo[3] = {1e30f, 1e30f, 1e30f}, hi[3] = {-1e30f, -1e30f, -1e30f}, r2 = 0.f, hmax = 0.f;
            for (u32 q = 0; q < m; q++)
                for (int a = 0; a < 3; a++) {
                    if (inst[q].pos[a] < lo[a]) lo[a] = inst[q].pos[a];
                    if (inst[q].pos[a] > hi[a]) hi[a] = inst[q].pos[a];
                }
            for (int a = 0; a < 3; a++) pd->sphere[a] = m ? 0.5f * (lo[a] + hi[a]) : 0.f;
            for (u32 q = 0; q < m; q++) {
                const f32 dx = inst[q].pos[0] - pd->sphere[0], dy = inst[q].pos[1] - pd->sphere[1], dz = inst[q].pos[2] - pd->sphere[2];
                const f32 d2 = dx * dx + dy * dy + dz * dz;
                if (d2 > r2) r2 = d2;
                if (inst[q].half > hmax) hmax = inst[q].half;
            }
            pd->sphere[3] = m ? sqrtf(r2) + 1.4143f * hmax : 0.f;
        }
        OskDrawItem *it = &out->items[out->count++];
        memset(it, 0, sizeof *it);
        it->sort_key = sort_key(b->dist_sum / (f32)b->count, v);
        it->mesh = g;
        it->submesh = 0;
        it->pass = OSK_PASS_TRANSLUCENT;
        it->world = NULL;
        it->particles = pd;
        added++;
        px += b->est_px;
        P.st.drawn += m;
    }
    P.st.draws = added;
    P.st.est_px = px;
    P.st.budget_px = budget;
    if (!g_osk_render_sync) release_unused();
    P.st.candidates = P.ncand;
    P.st.build_us = (u32)(osk_time_us() - t1);
    return added;
}

/* ---------------------------------------------------------------- the menu's model */
OskResult osk_particles_menu_init(const void *payload, u32 size) {
    OskParticlesConfig c;
    osk_particles_default_config(&c);
    c.max_emitters = 8;
    c.max_per_emitter = 96;
    c.max_particles = 8 * 96;
    c.max_candidates = 1;
    c.lod_distance = 0;
    c.max_px = 1e4f;
    c.par_min = 0;
    s_p = &s_state[1];
    const OskResult r = osk_particles_init(&c, payload, size);
    s_p = s_state;
    return r;
}

void osk_particles_menu_shutdown(void) {
    s_p = &s_state[1];
    osk_particles_shutdown();
    s_p = s_state;
}

u32 osk_particles_menu_frame(u64 mesh_key, const f32 world[12], f32 prewarm_s, f32 alpha, f32 dt, const OskFrameView *v, OskDrawList *out) {
    s_p = &s_state[1];
    u32 n = 0;
    P.menu_alpha = alpha; /* the menu fades its model every frame, not only when the model changes */
    if (P.ok && mesh_key != P.menu_key) {
        for (u32 i = 0; i < P.cfg.max_emitters; i++)
            if (P.slot[i].cand >= 0) free_slot(&P.slot[i]);
        P.menu_key = mesh_key;
        P.ncand = P.trail_used = P.fx_count = 0;
        for (u32 i = 0; mesh_key && i < P.h->set_count; i++) {
            if (P.sets[i].mesh_key != mesh_key) continue;
            Cand *k = &P.cand[0];
            P.ncand = 1;
            memset(k, 0, sizeof *k);
            k->set = i;
            memcpy(k->world, world, sizeof k->world);
            k->scale = sqrtf(world[0] * world[0] + world[4] * world[4] + world[8] * world[8]);
            m34_point(world, P.sets[i].sphere, k->center);
            k->radius = P.sets[i].sphere[3] * k->scale;
            P.cfg.prewarm_s = prewarm_s;
            activate(0, P.st.activations + 1);
        }
    }
    if (P.ok && P.ncand) n = osk_particles_frame(dt, v, out);
    s_p = s_state;
    return n;
}

const OskParticlesStats *osk_particles_stats(void) { return &P.st; }

void osk_particles_log_slots(void) {
    if (!P.ok) return;
    for (u32 i = 0; i < P.cfg.max_emitters; i++) {
        const Slot *s = &P.slot[i];
        if (s->cand < 0) continue;
        const OskPsysEmitter *e = &P.em[s->emitter];
        OSK_LOGI("particles: slot %2u ref %08x emitter %4u mat %3u dist %6.0f live %3u/%3u drawn %3u vis %u px %7.0f lod %.2f/%.2f "
                 "rate %.1f x%.2f at %.0f %.0f %.0f, light %.2f forces %u%s", i, (unsigned)P.cand[s->cand].form_id, (unsigned)s->emitter,
                 (unsigned)e->material, (double)s->dist, s->n, s->cap, s->ninst, (unsigned)s->visible, (double)s->est_px,
                 (double)s->lod_emit, (double)s->lod_size, (double)e->birth_rate, (double)s->rate_scale, (double)s->E[3],
                 (double)s->E[7], (double)s->E[11], (double)s->light, s->nf, s->trail ? " trail" : "");
        if (s->visible) {
            char a[64], b[64];
            const char *base = osk_res_mesh_texture_note(P.mm[e->material].res, 0, 0, a, sizeof a), *pal = osk_res_mesh_texture_note(P.mm[e->material].res, 0, 3, b, sizeof b);
            OSK_LOGI("particles:   base %s, palette %s", base ? base : "none", pal ? pal : "none");
        }
    }
}
