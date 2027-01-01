/* T-PARTICLES runtime: see particles.h (design) and osk/particles.h (data + simulation rules). */
#include "fx/particles.h"
#include "fx/particles_quad.h"
#include "fx/body_emit.h"
#include "fx/ptc_budget.h"

#include <math.h>
#include <stdio.h>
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
#include "gfx/gfx_screen.h"
#include "world/synth_mesh.h"
#include "world/world.h"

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
    u8 loose;          /* all it has are those osk_particles_flames_only leaves out */
    u32 fx_id;
    f32 fx_left;       /* seconds until the births stop (<= 0 with fx_stop 0: until osk_particles_fx_stop) */
    u32 clip;          /* osk_particles_fx_clip: the clip it is in (0: its model's own) and for how long */
    f32 clip_t;
} Cand;
#define FX_CELL 0xFFFFFFFEu /* Cand.cell_id of gameplay effects */

enum { TRAIL = 32, TRAIL_PARTS = 64, TRAIL_SLOTS = 4, FORCES = 8 };
enum { BIGS = 8, BIG = 256 }; /* gameplay effects' swarms (a master spell's 300 sparks): that many emitters may have that many particles */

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
    u32 drive, ndrive; /* OskPsysDrive: likewise */
    f32 own[OSK_PSYS_DRIVE_FORCE + FORCES]; /* by OSK_PSYS_DRIVE_*: the record's, or what a clip has put there */
    s16 ball;          /* OSK_PSYS_BALL: the number of the ball it rides on, -1: none */
    f32 ride[3];       /* how far that is from where the model has it (world) */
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
    f32 est_px, band_px; /* band_px: a strip's ribbons, only for the log */
    u16 glow;          /* 1 + the curve of its placement's external emittance (osk/emittance.h), 0 = none */
    u8 visible, additive;
    u8 fire; /* additive or a flame of the game's (is_flame): never thinned out like smoke */
    u8 stopped;        /* issue #4: no more births (a stopped gameplay effect) */
    f32 last;          /* ... but for so much of this frame its time still ran (one of 0.1 s may be over in a single slow one) */
    u8 fx;             /* issue #4: a gameplay effect's emitter: its own fill share (FX_BUDGET), never thinned */
    Particle *pt;
    Inst *inst;
    f32 (*trail)[TRAIL][3]; /* strips (gameplay & menu): each particle's way, newest first */
    f32 (*trail_lie)[TRAIL][6]; /* how the ribbon lies at each of those points but the newest: its way there, across it (strip_turn) */
    u32 trail_n; /* how many points it needs */
    f32 trail_t, trail_step, trail_life; /* seconds towards the next point; between two; that one stays */
    f32 trail_ago[TRAIL]; /* how long ago each was */
    struct Ribbons *rib; /* what of them is drawn this frame (frame memory) */
    s8 trail_idx; /* 0..TRAIL_SLOTS-1 when owning a trail slot, -1 none */
    u8 veil;      /* hangs before the camera (osk_particles_fx_veil) */
    u8 big;       /* 1 + the BIGS place its particles are in, 0 = its own */
} Slot;

typedef struct MatMesh {
    OskResMesh res;
    u32 last_frame;
    u8 want; /* T-RTIDLE: make it in osk_particles_idle */
    f32 cost, scale;  /* fill budget: smoothed estimated pixels; current quad scale (fires) or drawn share of the
                       * particles (blended); 0 = left out */
    u32 budget_frame; /* P.frame of both; not last frame = start over */
    f32 fx_keep;      /* gameplay effects' additive sprites that fill too much: this part of them, brighter ... */
    u32 fx_frame;     /* ... decided in this frame, for the next */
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
    const OskPsysDrive *drives;
    int exact;               /* OSK_PSYS_HF_EXACT */
    Cand *cand;
    u32 ncand;
    u32 fx_count; /* candidates with fx = 1 (gameplay effects): fx_update has nothing to do while 0 */
    Slot *slot;
    Particle *pool;
    Inst *ipool;
    Particle *big;           /* BIGS x BIG, NULL: none (menus) */
    Inst *ibig;
    u32 big_used;            /* bits */
    MatMesh *mm;
    u32 frame, gen, live;
    int rescan;
    OskParticlesStats st;
    u64 menu_key; /* the menu's: the model shown */
    f32 (*trail)[TRAIL][3];
    f32 (*trail_lie)[TRAIL][6];
    u32 trail_used; /* bitmask of allocated trail slots (recycled in free_slot) */
    f32 menu_alpha; f32 fx_px; /* what gameplay effects want to fill, falling slowly */
    f32 right[3], up[3], ahead[3], eye[3], scale; /* the camera's; scale: pixels a unit takes at the distance 1 */
    f32 veil_keep; /* the part of the veils' sheets that is drawn (VEIL_ROOM) */
    f32 rib_less; /* how much narrower than theirs the strips' ribbons are (RIBBON_ROOM) */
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
        const OskPsysDrive *d = (const OskPsysDrive *)(b + m->drive_offset);
        if (m->drive_count && (m->drive_offset & 15u || (u64)m->drive_offset + (u64)m->drive_count * sizeof *d > size)) return "drives: out of range";
        for (u32 i = 0; i < m->drive_count; i++)
            if ((i && d[i].emitter < d[i - 1].emitter) || !d[i].key_count || (u64)d[i].key_first + d[i].key_count > m->key_count) return "drives";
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
    P.veil_keep = 1.f;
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
        P.drives = (const OskPsysDrive *)(P.pl + P.more->drive_offset);
    }
    const u32 ne = P.cfg.max_emitters, np = ne * P.cfg.max_per_emitter;
    P.cand = (Cand *)calloc(P.cfg.max_candidates, sizeof(Cand));
    P.slot = (Slot *)calloc(ne, sizeof(Slot));
    P.pool = (Particle *)malloc((size_t)np * sizeof(Particle));
    P.ipool = (Inst *)malloc((size_t)np * sizeof(Inst));
    P.big = MENU ? NULL : (Particle *)malloc(BIGS * BIG * sizeof(Particle));
    P.ibig = P.big ? (Inst *)malloc(BIGS * BIG * sizeof(Inst)) : NULL;
    P.mm = (MatMesh *)calloc(2u * P.h->material_count + 1u, sizeof(MatMesh)); /* the quads', then the ribbons' */
    P.trail = malloc(TRAIL_SLOTS * TRAIL_PARTS * sizeof *P.trail);
    P.trail_lie = malloc(TRAIL_SLOTS * TRAIL_PARTS * sizeof *P.trail_lie);
    if (!P.cand || !P.slot || !P.pool || !P.ipool || !P.mm || !P.trail || !P.trail_lie) {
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
        for (u32 i = 0; i < 2u * P.h->material_count; i++)
            if (P.mm[i].res) osk_res_release(P.mm[i].res);
    free(P.cand);
    free(P.slot);
    free(P.pool);
    free(P.ipool);
    free(P.big);
    free(P.ibig);
    free(P.mm);
    free(P.trail);
    free(P.trail_lie);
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

static int s_flames_only;
/* Is this one of those osk_particles_flames_only leaves out? By its texture, since the game has some of them on fires and
 * waterfalls alike. */
static int is_loose(const OskPsysSet *set, const OskPsysEmitter *e) {
    static const char *const path[] = { /* textures/effects/ .dds */
        "smokeparticles01", "fxsmokesoftsub", "fxsmokepuffanim04", "fxsteamthinanim", "fxsteamthickanim", "fxsplash01sub",
        "fxsplash02sub_whiteralpha", "fxfluidsub01", "fxfluidtile_sub", "fluidsubsplatfilm", "fluiddrops", "fluiddrops02",
        "fxsnowsub", "fxsparkfieldgreysmall", "fxglowysparksmoving", "torchembers01", "fxspark", "iceshards01", "fxsawdust01",
        "fxpinedroppingssm", "fxfireanim04loop",
    };
    static u64 keys[OSK_ARRAY_COUNT(path)];
    if (set->flags & OSK_PSYS_SETF_EVENT) return 0; /* part of what happens */
    if (!keys[0])
        for (u32 i = 0; i < OSK_ARRAY_COUNT(path); i++) {
            char name[64];
            snprintf(name, sizeof name, "textures/effects/%s.dds", path[i]);
            keys[i] = osk_path_key(name);
        }
    const OskMaterial *m = &P.mats[e->material];
    for (u32 i = 0; i < OSK_ARRAY_COUNT(path); i++)
        if (m->diffuse_key == keys[i]) return i + 1u < OSK_ARRAY_COUNT(path) || m->blend_dst != 0; /* the last: foam, but added to the picture it is fire */
    return 0;
}
void osk_particles_flames_only(int on) {
    on = on != 0;
    if (on == s_flames_only) return;
    s_flames_only = on;
    if (!P.ok) return;
    for (u32 i = 0; i < P.cfg.max_emitters; i++) { /* the rest is started anew, with or without them */
        Slot *s = &P.slot[i];
        if (s->cand >= 0 && !P.cand[s->cand].fx && !(P.sets[P.cand[s->cand].set].flags & OSK_PSYS_SETF_EVENT)) free_slot(s);
    }
    P.rescan = 1;
}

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
    if (s->big) P.big_used &= ~(1u << (s->big - 1u));
    s->big = 0;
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
        m34_point(ref->world, OSK_F4(s->sphere), k->center);
        k->radius = s->sphere[3] * k->scale;
        k->dist = 1e30f;
        k->enabled = 1;
        k->loose = 1;
        for (u32 e = 0; e < s->emitter_count && k->loose; e++) k->loose = (u8)is_loose(s, &P.em[s->emitter_first + e]);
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
        const u32 mid = (lo + hi) >> 1, x = osk_le32_at(table, (size_t)mid * stride);
        if (x < e) lo = mid + 1;
        else hi = mid;
    }
    return lo;
}

/* The model's place as the emitter has it: what hangs upright does so whichever way the model is held, and what is carried about
 * looks at the camera too. */
static void stands(u32 emitter, int carried, const f32 world[12], f32 out[12]) {
    memcpy(out, world, sizeof(f32[12]));
    if (!P.more) return;
    for (u32 i = more_first(P.force, P.more->force_count, sizeof *P.force, emitter); i < P.more->force_count && P.force[i].emitter == emitter; i++) {
        const OskPsysForce *g = &P.force[i];
        if (g->kind != OSK_PSYS_UPRIGHT) continue;
        const f32 front[3] = {g->strength, g->decay, g->falloff};
        f32 at[3], y[3];
        m34_point(world, OSK_F3(g->center), at);
        m34_dir(world, front, y);
        if (carried) y[0] = P.eye[0] - at[0], y[1] = P.eye[1] - at[1];
        f32 l = sqrtf(y[0] * y[0] + y[1] * y[1]);
        if (!(l > 1e-3f)) y[0] = 0.f, y[1] = l = 1.f;
        y[0] /= l, y[1] /= l;
        const f32 s = sqrtf(world[0] * world[0] + world[4] * world[4] + world[8] * world[8]), *z = OSK_F3(g->axis);
        const f32 x[3] = {front[1] * z[2] - front[2] * z[1], front[2] * z[0] - front[0] * z[2], front[0] * z[1] - front[1] * z[0]};
        for (int k = 0; k < 3; k++) { /* x (= y x up), y, up times what x, front and axis are in the model */
            out[k] = s * (y[1] * x[k] + y[0] * front[k]);
            out[4 + k] = s * (-y[0] * x[k] + y[1] * front[k]);
            out[8 + k] = s * z[k];
        }
        for (int r = 0; r < 3; r++) out[r * 4 + 3] = at[r] - (out[r * 4] * g->center[0] + out[r * 4 + 1] * g->center[1] + out[r * 4 + 2] * g->center[2]);
        return;
    }
}

/* What a clip does to the emitter's place (OSK_PSYS_DRIVE_X.., _TURN), then where its model stands. */
static void clip_place(const Slot *s, f32 out[12]) {
    const f32 *t = &s->own[OSK_PSYS_DRIVE_TURN], *x = &s->own[OSK_PSYS_DRIVE_X];
    const f32 by[12] = {t[0], t[1], t[2], x[0], t[3], t[4], t[5], x[1], t[6], t[7], t[8], x[2]};
    m34_mul(out, s->W, by);
}
/* The emitter and its forces where its model stands now (s->W). */
static void emitter_place(Slot *s) {
    const OskPsysEmitter *e = &P.em[s->emitter];
    f32 at[12];
    if (s->ndrive) clip_place(s, at);
    m34_mul(s->E, s->ndrive ? at : s->W, OSK_F12(e->xform));
    for (int k = 0; k < 3; k++) s->E[k * 4 + 3] += s->ride[k];
    const int world = (e->flags & OSK_PSYS_F_GRAVITY_WORLD) != 0;
    if (world) osk_le32_copy(s->grav, e->gravity, sizeof s->grav);
    else m34_dir(s->W, OSK_F3(e->gravity), s->grav);
    s->nf = 0;
    if (e->flags & OSK_PSYS_F_SPHERICAL_GRAVITY && e->gravity_sph != 0.f) { /* 1.0 */
        Force *f = &s->f[s->nf++];
        memset(f, 0, sizeof *f);
        f->kind = OSK_PSYS_GRAVITY_POINT, f->k = e->gravity_sph * s->scale;
        if (world) osk_le32_copy(f->c, e->gravity_center, sizeof f->c);
        else m34_point(s->W, OSK_F3(e->gravity_center), f->c);
    }
    if (!P.more) return;
    const u32 first = more_first(P.force, P.more->force_count, sizeof *P.force, s->emitter);
    for (u32 i = first; i < P.more->force_count && P.force[i].emitter == s->emitter; i++) {
        const OskPsysForce *g = &P.force[i];
        if (g->kind == OSK_PSYS_TRAIL || g->kind == OSK_PSYS_UPRIGHT || g->kind == OSK_PSYS_BALL || s->nf == FORCES) continue;
        const f32 k = i - first < FORCES ? s->own[OSK_PSYS_DRIVE_FORCE + (i - first)] : g->strength;
        if (k == 0.f) continue; /* switched off */
        Force *f = &s->f[s->nf++];
        m34_point(s->W, OSK_F3(g->center), f->c);
        for (int k = 0; k < 3; k++) f->c[k] += s->ride[k];
        m34_dir(s->W, OSK_F3(g->axis), f->a);
        const f32 l = sqrtf(f->a[0] * f->a[0] + f->a[1] * f->a[1] + f->a[2] * f->a[2]);
        for (int k = 0; k < 3; k++) f->a[k] = l > 1e-6f ? f->a[k] / l : 0.f;
        const int fades = g->kind == OSK_PSYS_GRAVITY || g->kind == OSK_PSYS_GRAVITY_POINT;
        f->k = g->kind == OSK_PSYS_DRAG ? k : k * s->scale;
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
static int clip_follow(Slot *s, int first) {
    const Cand *k = &P.cand[s->cand];
    int moved = 0; /* 1: where it stands or how its forces pull has changed */
    if (first) s->light = 1.f, s->rate = -1.f;
    if (!s->nclip) return 0;
    u32 name = OSK_PSYS_CLIP_OWN;
    f32 t = s->clock;
    if (k->clip) name = k->clip, t = k->clip_t;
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
            for (u32 j = s->drive; j < s->drive + s->ndrive; j++) {
                const OskPsysDrive *d = &P.drives[j];
                if (d->name != c->name || d->what >= OSK_PSYS_DRIVE_FORCE + FORCES) continue;
                const f32 v = key_at((const f32(*)[2])(const void *)(P.keys + 2u * d->key_first), d->key_count, c->start + at);
                moved |= d->what >= OSK_PSYS_DRIVE_X && v != s->own[d->what];
                s->own[d->what] = v;
            }
        }
    return moved;
}
/* The most particles a gameplay effect's emitter has at once, as in the game: by the busiest of its clips. */
static f32 swarm(const Slot *s, const OskPsysEmitter *e) {
    const f32 life = lifetime_mean(e);
    f32 most = 0.f;
    int keyed = 0;
    for (u32 i = 0; i < s->nclip; i++) {
        const OskPsysClip *c = &P.clips[s->clip + i];
        if (!c->rate_count) continue;
        keyed = 1;
        enum { N = 48 };
        const f32(*key)[2] = (const f32(*)[2])(const void *)(P.keys + 2u * (c->key_first + c->alpha_count));
        const f32 step = (c->stop - c->start) / (f32)N;
        if (step < 1e-4f) { most = fmaxf(most, key[c->rate_count - 1u][1] * life); continue; }
        f32 born[N + 1], sum = 0.f;
        born[0] = 0.f;
        for (u32 q = 0; q < N; q++) born[q + 1] = (sum += key_at(key, c->rate_count, c->start + ((f32)q + 0.5f) * step) * step / c->frequency);
        const u32 back = (u32)fminf(life * c->frequency / step, (f32)N);
        for (u32 q = 1; q <= N; q++) most = fmaxf(most, born[q] - born[q > back ? q - back : 0u]);
        if (c->cycle != 2 && back >= N) most = fmaxf(most, sum / ((c->stop - c->start) / c->frequency) * life);
    }
    if (!keyed) most = e->birth_rate * life;
    return e->max_particles && most > (f32)e->max_particles ? (f32)e->max_particles : most;
}
/* The record's own of what a clip can drive. */
static void own_reset(Slot *s) {
    const OskPsysEmitter *e = &P.em[s->emitter];
    memset(s->own, 0, sizeof s->own);
    s->own[OSK_PSYS_DRIVE_TURN] = s->own[OSK_PSYS_DRIVE_TURN + 4] = s->own[OSK_PSYS_DRIVE_TURN + 8] = 1.f;
    s->own[OSK_PSYS_DRIVE_SPEED] = e->speed, s->own[OSK_PSYS_DRIVE_RADIUS] = e->radius, s->own[OSK_PSYS_DRIVE_LIFE] = e->life;
    if (!P.more) return;
    for (u32 i = more_first(P.force, P.more->force_count, sizeof *P.force, s->emitter), n = 0; n < FORCES && i < P.more->force_count && P.force[i].emitter == s->emitter; i++, n++)
        s->own[OSK_PSYS_DRIVE_FORCE + n] = P.force[i].strength;
}

/* Torches', campfires' and braziers' flames are partly blended like smoke; the fire palette they take their colours from
 * tells them apart (gradsteamthick_grayfire is a smoke's). Lit by the weather: never a flame. */
static int is_flame(const OskMaterial *m) {
    static const char *const name[] = {
        "gradflame01", "gradflamethin01", "gradflameench", "gradflamesovn", "gradblueflame01", "gradpurpleflame01", "gradfireexplosion",
        "gradfireatronach", "gradfirecloak01", "gradfirecloak02", "gradfiredrauger", "gradfirestream02", "gradfirestream03",
        "gradfirestream04", "gradbluefirestream04", "graddwarvenfiregreenblue", "gradportalfire",
    };
    static u64 key[sizeof name / sizeof *name];
    if (!key[0])
        for (u32 i = sizeof name / sizeof *name; i-- > 0;) {
            char path[96];
            snprintf(path, sizeof path, "textures/effects/gradients/%s.dds", name[i]);
            key[i] = osk_path_key(path);
        }
    if (!(m->flags & OSK_MAT_ALPHA_BLEND) || !(m->flags & OSK_MAT_PALETTE_COLOR) || (m->flags & OSK_MAT_EFFECT_LIT)) return 0;
    for (u32 i = 0; i < sizeof name / sizeof *name; i++)
        if (key[i] == m->env_mask_key) return 1;
    return 0;
}

static void activate(u32 ci, u32 rng_seed) {
    Cand *k = &P.cand[ci];
    const OskPsysSet *set = &P.sets[k->set];
    for (u32 j = 0; j < set->emitter_count; j++) {
        const OskPsysEmitter *e = &P.em[set->emitter_first + j];
        const u32 cl = P.more ? more_first(P.clips, P.more->clip_count, sizeof *P.clips, set->emitter_first + j) : 0u;
        const int started = P.more && cl < P.more->clip_count && P.clips[cl].emitter == set->emitter_first + j && P.clips[cl].name == OSK_PSYS_CLIP_REST && (P.clips[cl].rate_count || !(e->flags & OSK_PSYS_F_BURST));
        if (!k->fx && !started && ((e->flags & OSK_PSYS_F_BURST) || (!MENU && set->flags & OSK_PSYS_SETF_EVENT))) continue; /* one-shot effects need their gameplay trigger */
        if (s_flames_only && !k->fx && !MENU && is_loose(set, e)) continue;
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
        s->trail_idx = -1, s->ball = -1;
        s->pt = P.pool + (size_t)(s - P.slot) * P.cfg.max_per_emitter;
        s->inst = P.ipool + (size_t)(s - P.slot) * P.cfg.max_per_emitter;
        s->cand = (s32)ci;
        s->fx = k->fx;
        s->emitter = set->emitter_first + j;
        stands(s->emitter, k->fx, k->world, s->W);
        s->scale = k->scale;
        own_reset(s);
        if (P.more && P.more->clip_count) {
            s->clip = cl;
            while (s->clip + s->nclip < P.more->clip_count && P.clips[s->clip + s->nclip].emitter == s->emitter) s->nclip++;
            s->drive = P.more->drive_count ? more_first(P.drives, P.more->drive_count, sizeof *P.drives, s->emitter) : 0u;
            while (s->drive + s->ndrive < P.more->drive_count && P.drives[s->drive + s->ndrive].emitter == s->emitter) s->ndrive++;
        }
        for (u32 i = P.more && k->fx ? more_first(P.force, P.more->force_count, sizeof *P.force, s->emitter) : 0xffffffffu; P.more && i < P.more->force_count && P.force[i].emitter == s->emitter; i++)
            if (P.force[i].kind == OSK_PSYS_BALL) s->ball = P.force[i].fade;
        clip_follow(s, 1);
        emitter_place(s);
        const s32 glow = k->fx ? -1 : osk_world_emit_curve_index(k->form_id);
        s->glow = (u16)(glow + 1);
        s->rng = (rng_seed ^ (k->form_id * 0x9E3779B1u) ^ (j * 0x85EBCA6Bu)) | 1u;
        /* density cap: steady state rate x life <= 90 % of the slab (fewer, not missing, particles) */
        f32 need = k->fx ? swarm(s, e) : e->birth_rate * lifetime_mean(e);
        u32 cap = e->max_particles ? e->max_particles : P.cfg.max_per_emitter;
        for (u32 i = 0; k->fx && P.ibig && !s->big && need > 0.9f * (f32)P.cfg.max_per_emitter && !(e->flags & OSK_PSYS_F_STRIP) && i < BIGS; i++) {
            if (P.big_used & (1u << i)) continue;
            P.big_used |= 1u << i, s->big = (u8)(i + 1u);
            s->pt = P.big + BIG * i, s->inst = P.ibig + BIG * i;
        }
        if (s->big) cap = cap < BIG ? cap : BIG;
        else if (cap > P.cfg.max_per_emitter) cap = P.cfg.max_per_emitter;
        if (cap < 4) cap = 4;
        if ((e->flags & OSK_PSYS_F_STRIP) && P.trail) {
            for (int ts = 0; ts < TRAIL_SLOTS; ts++) {
                if (!(P.trail_used & (1u << ts))) {
                    P.trail_used |= (1u << ts);
                    s->trail_idx = (s8)ts;
                    s->trail = P.trail + TRAIL_PARTS * (u32)ts;
                    s->trail_lie = P.trail_lie + TRAIL_PARTS * (u32)ts;
                    if (cap > TRAIL_PARTS) cap = TRAIL_PARTS;
                    s->trail_life = 17.f / 60.f; /* (most of them; files of 1.0 don't say) */
                    if (P.more)
                        for (u32 i = more_first(P.force, P.more->force_count, sizeof *P.force, s->emitter); i < P.more->force_count && P.force[i].emitter == s->emitter; i++)
                            if (P.force[i].kind == OSK_PSYS_TRAIL && P.force[i].points > 1) s->trail_life = (f32)P.force[i].points / 60.f;
                    s->trail_step = s->trail_life / (f32)(TRAIL - 1);
                    if (s->trail_step < 1.f / 60.f) s->trail_step = 1.f / 60.f;
                    s->trail_n = (u32)(s->trail_life / s->trail_step) + 3u;
                    if (s->trail_n > TRAIL) s->trail_n = TRAIL;
                    break;
                }
            }
        }
        s->cap = cap;
        if (s->trail) need = 0.f; /* (a strip has as many as in the game) */
        s->rate_scale = need > 0.9f * (f32)cap ? 0.9f * (f32)cap / need : 1.f;
        s->lod_emit = s->lod_size = 1.f;
        s->dist = k->dist_c;
        const OskMaterial *m = &P.mats[e->material];
        s->additive = (m->flags & OSK_MAT_ALPHA_BLEND) && m->blend_dst == 0;
        s->fire = s->additive || is_flame(m);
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
        if (!k->slots && k->enabled && k->dist < R && !(s_flames_only && k->loose)) order[n++] = i;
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
        f32 at[12];
        if (s->ndrive) clip_place(s, at);
        m34_point(s->ndrive ? at : s->W, pt, q->p);
        for (int k = 0; k < 3; k++) q->p[k] += s->ride[k];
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
    f32 sp = (s->own[OSK_PSYS_DRIVE_SPEED] + e->speed_var * (rnd(r) - 0.5f)) * s->scale;
    f32 inv = l2 > 1e-12f ? sp / sqrtf(l2) : 0.f;
    for (int k = 0; k < 3; k++) q->v[k] = wd[k] * inv;
    q->age = 0.f;
    q->life = s->own[OSK_PSYS_DRIVE_LIFE] + e->life_var * (rnd(r) - 0.5f);
    if (q->life < 0.05f) q->life = 0.05f;
    q->size = (s->own[OSK_PSYS_DRIVE_RADIUS] + e->radius_var * (2.f * rnd(r) - 1.f)) * s->scale;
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
        osk_le32_copy(c, e->color0, 16);
        return;
    }
    f32 k[4], C[3][4];
    osk_le32_copy(k, e->color_t, sizeof k), osk_le32_copy(C, e->colors, sizeof C);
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

/* A strip's trail in place of the particle's own quad, as the game builds it: two bands along the way it came, crossed at right
 * angles (the first begins as flat as its way lets it, and turns with it: strip_turn), each as wide and coloured at every point as the particle was there. A
 * material with Use_Falloff shows a band only where it faces the camera (effect_v), so of a ribbon that flies around the head
 * just the upright one is to be seen, and nothing of one that comes straight at it. Real triangles, for the slot's own item. */
enum { RIBBON_PARTS = 8, RIBBON_VERTS = 2048, RIBBON_IDX = 6144 }; /* parts: of the curve between two points, at most */
struct Ribbons {
    f32 world[12]; /* out of the 16 bits: a box around all of them */
    u32 nv, ni;
    f32 px; /* what they cover of the picture, about (for the log) */
    OskSynthVert v[RIBBON_VERTS];
    u16 i[RIBBON_IDX];
};
/* What all strips together may cover (pixels, about 1.5 ms): the streams of light out of a dead dragon would be 2 million. Beyond
 * it every ribbon gets narrower, down to a part of its width. */
#define RIBBON_ROOM 800000.f
#define RIBBON_NARROWEST 0.35f
static f32 s_fx_share = 1.f; /* 0.25 .. 1: less where frames come late (osk_particles_set_fx_share) */
static f32 cross_unit(const f32 a[3], const f32 b[3], f32 o[3]) {
    for (int c = 0; c < 3; c++) o[c] = a[(c + 1) % 3] * b[(c + 2) % 3] - a[(c + 2) % 3] * b[(c + 1) % 3];
    const f32 l = sqrtf(o[0] * o[0] + o[1] * o[1] + o[2] * o[2]);
    for (int c = 0; c < 3; c++) o[c] = l > 1e-9f ? o[c] / l : 0.f;
    return l;
}
/* How a ribbon lies (its way, across it) at the next of its points, from where the way goes on by `step`: halfway to the new way,
 * by the smallest turn there is (TESV.exe 0xab6f30). Each point for itself instead, the bits of one that hardly moves lie all
 * ways and add up to a star. */
static void strip_turn(f32 F[6], const f32 to[3], const f32 from[3]) {
    static const f32 lies[3] = {0.f, 0.1f, 1.f};
    f32 d[3] = {to[0] - from[0], to[1] - from[1], to[2] - from[2]};
    const f32 l = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    if (l < 1e-4f) return;
    if (F[0] == 0.f && F[1] == 0.f && F[2] == 0.f) {
        for (int c = 0; c < 3; c++) F[c] = d[c] / l;
        cross_unit(F, lies, F + 3);
        return;
    }
    for (int c = 0; c < 3; c++) d[c] = F[c] + d[c] / l;
    const f32 half = d[0] * d[0] + d[1] * d[1] + d[2] * d[2];
    if (half < 1e-6f) return; /* straight back */
    const f32 il = 1.f / sqrtf(half);
    f32 along = 0.f, both = 1.f;
    for (int c = 0; c < 3; c++) d[c] *= il, along += d[c] * F[3 + c], both += d[c] * F[c];
    for (int c = 0; c < 3; c++) F[3 + c] -= along / both * (F[c] + d[c]), F[c] = d[c];
    const f32 sl = sqrtf(F[3] * F[3] + F[4] * F[4] + F[5] * F[5]);
    for (int c = 3; c < 6 && sl > 1e-6f; c++) F[c] /= sl;
}
/* How much of the line from a to b (pixels from the middle) lies in the picture. */
static f32 in_picture(const f32 a[2], const f32 b[2]) {
    const f32 lim[2] = {272.f * OSK_SCREEN_ASPECT, 272.f}, d[2] = {b[0] - a[0], b[1] - a[1]};
    f32 t0 = 0.f, t1 = 1.f;
    for (int c = 0; c < 2; c++) {
        if (fabsf(d[c]) < 1e-3f) { if (fabsf(a[c]) > lim[c]) return 0.f; continue; }
        const f32 u = (-lim[c] - a[c]) / d[c], v = (lim[c] - a[c]) / d[c];
        t0 = fmaxf(t0, u < v ? u : v), t1 = fminf(t1, u < v ? v : u);
    }
    return t1 > t0 ? (t1 - t0) * sqrtf(d[0] * d[0] + d[1] * d[1]) : 0.f;
}
static inline int sphere_in_frustum(const f32 (*frust)[4], int nplanes, const f32 c[3], f32 r);
static void ribbon(Slot *s, const OskPsysEmitter *e, u32 i) {
    struct Ribbons *r = s->rib;
    const Particle *q = &s->pt[i];
    const int over = q->age >= q->life;
    const u32 kept = s->trail_n;
    const f32 now = over ? q->life : q->age, oldest = q->age - s->trail_life;
    const f32 tail = oldest > 0.f ? oldest : 0.f, most = now < s->trail_life ? now : s->trail_life;
    if (now <= tail || most < 1e-3f) return;
    f32 pt[TRAIL + 1][3], at[TRAIL + 1]; /* the points, newest first, and how old it was there */
    f32 fr[TRAIL + 1][6]; /* how it lies at these */
    f32 (*lie)[6] = s->trail_lie[i];
    memcpy(lie[0], lie[1], sizeof lie[0]), strip_turn(lie[0], q->p, s->trail[i][0]);
    u32 n = 1, joined = 0;
    memcpy(pt[0], q->p, sizeof pt[0]), at[0] = now, memcpy(fr[0], lie[0], sizeof fr[0]);
    for (u32 t = 0; t < kept && at[n - 1] > tail + 1e-4f; t++) {
        const f32 tb = q->age - s->trail_ago[t], *b = s->trail[i][t], *a = pt[n - 1];
        if (tb > now) continue; /* it was over by then, and stood still */
        if (fabsf(b[0] - a[0]) + fabsf(b[1] - a[1]) + fabsf(b[2] - a[2]) < 1e-3f) {
            if (n > 1 && tb <= 0.f) break; /* before it was born */
            continue;
        }
        if (n > 1 && joined < 3u) { /* nearly straight on (4 degrees): the curve finds its way without the point between */
            const f32 *o = pt[n - 2];
            f32 on = 0.f, l0 = 0.f, l1 = 0.f;
            for (int c = 0; c < 3; c++) {
                const f32 u = a[c] - o[c], v = b[c] - a[c];
                on += u * v, l0 += u * u, l1 += v * v;
            }
            if (on > 0.f && on * on > 0.9952f * l0 * l1) n--, joined++;
            else joined = 0;
        } else joined = 0;
        memcpy(pt[n], b, sizeof pt[0]), memcpy(fr[n], lie[t], sizeof fr[0]);
        if (at[n - 1] - tb < 1e-3f) { memcpy(pt[n - 1], pt[n], sizeof pt[0]), memcpy(fr[n - 1], fr[n], sizeof fr[0]); continue; }
        at[n] = tb;
        if (tb < tail) { /* the last point goes away little by little */
            const f32 k = (at[n - 1] - tail) / (at[n - 1] - tb);
            for (int c = 0; c < 3; c++) pt[n][c] = pt[n - 1][c] + (pt[n][c] - pt[n - 1][c]) * k;
            for (int c = 0; c < 6; c++) fr[n][c] = fr[n - 1][c] + (fr[n][c] - fr[n - 1][c]) * k;
            at[n] = tail;
        }
        n++;
    }
    const f32 nearest = MENU ? 4.f : 15.f; /* the game's near plane (fNearDistance) */
    f32 cv[TRAIL * RIBBON_PARTS + 1][4], cl[TRAIL * RIBBON_PARTS + 1][6]; /* the curve through them, and its ages; how it lies */
    u32 nc = 1;
    memcpy(cv[0], pt[0], sizeof pt[0]), cv[0][3] = at[0], memcpy(cl[0], fr[0], sizeof cl[0]);
    for (u32 g = 0; g + 1 < n; g++) {
        const f32 *a = pt[g], *b = pt[g + 1], dt = at[g] - at[g + 1];
        const f32 ka = g ? dt / (at[g - 1] - at[g + 1]) : 1.f, kb = g + 2 < n ? dt / (at[g] - at[g + 2]) : 1.f;
        f32 ma[3], mb[3], turn = 0.f, la = 0.f, lb = 0.f; /* its way at both ends */
        for (int c = 0; c < 3; c++) {
            ma[c] = ka * (g ? b[c] - pt[g - 1][c] : b[c] - a[c]), mb[c] = kb * (g + 2 < n ? pt[g + 2][c] - a[c] : b[c] - a[c]);
            turn += ma[c] * mb[c], la += ma[c] * ma[c], lb += mb[c] * mb[c];
        }
        const f32 bend = 1.f - turn / sqrtf(la * lb + 1e-12f); /* (1 - cos) */
        const f32 want = 1.f + 12.f * sqrtf(bend > 0.f ? bend : 0.f);
        const u32 parts = want < (f32)RIBBON_PARTS ? (u32)want : RIBBON_PARTS;
        for (u32 j = 1; j <= parts; j++, nc++) {
            const f32 k = (f32)j / (f32)parts, k2 = k * k, k3 = k2 * k;
            for (int c = 0; c < 3; c++)
                cv[nc][c] = (2.f * k3 - 3.f * k2 + 1.f) * a[c] + (k3 - 2.f * k2 + k) * ma[c] + (3.f * k2 - 2.f * k3) * b[c] + (k3 - k2) * mb[c];
            cv[nc][3] = at[g] - dt * k;
            for (int c = 0; c < 6; c++) cl[nc][c] = fr[g][c] + (fr[g + 1][c] - fr[g][c]) * k;
        }
    }
    if (nc > (RIBBON_VERTS - r->nv) / 4u) nc = (RIBBON_VERTS - r->nv) / 4u;
    if (nc < 2) return;
    u16 rect[4] = {0, 0, 65535, 65535};
    if (e->uv_count) {
        const u16 *t = P.uvs + 4u * (e->uv_first + (q->frame < e->uv_count ? q->frame : 0u));
        const u32 u1 = (u32)t[0] + t[1], v1 = (u32)t[2] + t[3];
        rect[0] = t[0], rect[1] = t[2], rect[2] = (u16)(u1 < 65535u ? u1 : 65535u), rect[3] = (u16)(v1 < 65535u ? v1 : 65535u);
    }
    const u16 top = osk_f32_to_f16((f32)rect[1] / 65535.f), bottom = osk_f32_to_f16((f32)rect[3] / 65535.f);
    const f32 org[3] = {r->world[3], r->world[7], r->world[11]}, inv = 1.f / r->world[0];
    /* how much of a band there is by how it faces the eye (effect_v's falloff, over |N.V|) */
    const OskMaterial *mt = &P.mats[e->material];
    const int falls = (mt->flags & OSK_MAT_EFFECT_FALLOFF) != 0;
    const f32 fd = mt->specular[0] - mt->specular[1], fx = fd > 1e-4f || fd < -1e-4f ? 1.f / fd : 1e4f, fy = fd > 1e-4f || fd < -1e-4f ? -mt->specular[1] / fd : -mt->specular[0] * 1e4f;
    int shown[2] = {0, 0}; /* the point before is to be seen, of either band */
    f32 last_at[2] = {0.f, 0.f}, last_wide = 0.f, last_z = 0.f;
    for (u32 j = 0; j < nc; j++) {
        const f32 *M = cv[j];
        f32 side[2][3], c[4];
        cross_unit(cl[j] + 3, cl[j], side[1]), cross_unit(cl[j], side[1], side[0]);
        const f32 t = M[3] / q->life, half = 0.5f * q->size * scale_at(e, t) * s->lod_size * (1.f - P.rib_less);
        color_at(e, t, c);
        const f32 z = (M[0] - P.eye[0]) * P.ahead[0] + (M[1] - P.eye[1]) * P.ahead[1] + (M[2] - P.eye[2]) * P.ahead[2];
        c[3] *= s->light * (MENU ? P.menu_alpha : 1.f) * clampf((z - nearest) / nearest, 0.f, 1.f); /* (no edge where the near plane cuts it) */
        const f32 e0[3] = {M[0] - P.eye[0], M[1] - P.eye[1], M[2] - P.eye[2]}, far = sqrtf(e0[0] * e0[0] + e0[1] * e0[1] + e0[2] * e0[2]) + 1e-3f;
        const f32 zz = z > nearest ? z : nearest, at2[2] = {P.scale * (e0[0] * P.right[0] + e0[1] * P.right[1] + e0[2] * P.right[2]) / zz, P.scale * (e0[0] * P.up[0] + e0[1] * P.up[1] + e0[2] * P.up[2]) / zz};
        const f32 wide = 2.f * P.scale * half / zz;
        const u16 u = osk_f32_to_f16(((f32)rect[0] + (f32)(rect[2] - rect[0]) * clampf((M[3] - tail) / most, 0.f, 1.f)) / 65535.f);
        const u8 rgba[4] = {to_u8(c[0]), to_u8(c[1]), to_u8(c[2]), to_u8(c[3])};
        for (int band = 0; band < 2; band++) {
            const u32 at0 = r->nv + 2u * (u32)band;
            f32 a = c[3];
            if (falls) {
                const f32 *N = side[!band], fs = clampf(fabsf(N[0] * e0[0] + N[1] * e0[1] + N[2] * e0[2]) / far * fx + fy, 0.f, 1.f);
                a *= mt->specular[3] + (mt->specular[2] - mt->specular[3]) * fs * fs * (3.f - 2.f * fs);
            }
            const int seen = a > 0.006f && half > 0.f; /* (a band that shows nothing would cost as much as any) */
            OskSynthVert *o = &r->v[at0];
            for (int m = 0; m < 3; m++) {
                const f32 off = half * side[band][m];
                o[0].pos[m] = osk_synth_q16(M[m] + off, org[m], inv), o[1].pos[m] = osk_synth_q16(M[m] - off, org[m], inv);
                o[0].nrm[m] = o[1].nrm[m] = (s8)(side[!band][m] * 127.f);
            }
            memcpy(o[0].col, rgba, sizeof rgba), memcpy(o[1].col, rgba, sizeof rgba);
            o[0].pos[3] = o[1].pos[3] = 0, o[0].nrm[3] = o[1].nrm[3] = 0;
            o[0].uv[0] = o[1].uv[0] = u, o[0].uv[1] = top, o[1].uv[1] = bottom;
            if (j && (seen || shown[band]) && r->ni + 6u <= RIBBON_IDX) {
                if (z > nearest && last_z > nearest) r->px += in_picture(last_at, at2) * 0.5f * (wide + last_wide);
                const u16 v = (u16)at0, w = (u16)(v - 4u), six[6] = {w, (u16)(w + 1), v, v, (u16)(w + 1), (u16)(v + 1)};
                memcpy(r->i + r->ni, six, sizeof six);
                r->ni += 6u;
            }
            shown[band] = seen;
        }
        r->nv += 4u;
        last_at[0] = at2[0], last_at[1] = at2[1], last_wide = wide, last_z = z;
    }
}
static void trail_push(Slot *s, u32 i) {
    f32 (*way)[3] = s->trail[i], (*lie)[6] = s->trail_lie[i];
    memmove(way[1], way[0], (s->trail_n - 1u) * sizeof way[0]);
    memmove(lie[2], lie[1], (s->trail_n - 2u) * sizeof lie[0]); /* (what is behind does not turn any more) */
    memcpy(way[0], s->pt[i].p, sizeof way[0]);
    strip_turn(lie[1], way[0], way[1]);
}
/* All of a slot's, once its particles have moved. Its bounds come with them. */
static void ribbons(Slot *s, const OskPsysEmitter *e, const f32 (*frust)[4], int nplanes) {
    struct Ribbons *r = s->rib;
    f32 mn[3] = {1e30f, 1e30f, 1e30f}, mx[3] = {-1e30f, -1e30f, -1e30f}, wide = 0.f, reach = 1.f;
    r->nv = r->ni = 0, r->px = 0.f;
    if (!s->n) return;
    f32 widest = 0.f;
    u8 there[TRAIL_PARTS]; /* somewhere in the picture */
    for (int k = 0; k <= 8; k++) widest = fmaxf(widest, 0.5f * scale_at(e, (f32)k * 0.125f) * s->lod_size);
    for (u32 i = 0; i < s->n; i++) {
        const Particle *q = &s->pt[i];
        f32 lo[3], hi[3], mid[3], r2 = 0.f;
        memcpy(lo, q->p, sizeof lo), memcpy(hi, q->p, sizeof hi);
        for (u32 t = 0; t < s->trail_n; t++)
            for (int c = 0; c < 3; c++) {
                const f32 p = s->trail[i][t][c];
                if (p < lo[c]) lo[c] = p;
                else if (p > hi[c]) hi[c] = p;
            }
        const f32 h = q->size * widest;
        if (h > wide) wide = h;
        for (int c = 0; c < 3; c++) {
            mid[c] = 0.5f * (lo[c] + hi[c]), r2 += (hi[c] - lo[c]) * (hi[c] - lo[c]);
            if (lo[c] < mn[c]) mn[c] = lo[c];
            if (hi[c] > mx[c]) mx[c] = hi[c];
        }
        there[i] = (u8)sphere_in_frustum(frust, nplanes, mid, 0.6f * sqrtf(r2) + 1.42f * h);
    }
    memset(r->world, 0, sizeof r->world);
    f32 d2 = 0.f;
    for (int c = 0; c < 3; c++) {
        const f32 h = 0.5f * (mx[c] - mn[c]);
        s->center[c] = r->world[4 * c + 3] = 0.5f * (mn[c] + mx[c]);
        d2 += h * h;
        if (h > reach) reach = h;
    }
    s->bound = 1.1f * sqrtf(d2) + 1.42f * wide;
    r->world[0] = r->world[5] = r->world[10] = (1.2f * reach + 1.42f * wide) / 32767.f; /* (the curve goes a little past its points) */
    for (u32 i = 0; i < s->n && s->light > 0.004f; i++) if (there[i]) ribbon(s, e, i);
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
#define GRAND_HALF 48.f /* units: from this half size on a blended effect's sprites may grow past the usual cap */
/* The pixels of a large sprite that lie on the screen (upright; its middle stands for its depth). */
static f32 on_screen(const f32 p[3], f32 half, f32 proj_scale) {
    const f32 d[3] = {p[0] - P.eye[0], p[1] - P.eye[1], p[2] - P.eye[2]};
    f32 z = d[0] * P.ahead[0] + d[1] * P.ahead[1] + d[2] * P.ahead[2];
    if (z < 0.f) z = -z; /* (which way the axis points does not matter: the caller culls) */
    if (z < 8.f) z = 8.f;
    const f32 k = proj_scale / z, x = (d[0] * P.right[0] + d[1] * P.right[1] + d[2] * P.right[2]) * k,
              y = (d[0] * P.up[0] + d[1] * P.up[1] + d[2] * P.up[2]) * k, h = half * k, hh = 0.5f * P.cfg.viewport_h, hw = hh * OSK_SCREEN_ASPECT;
    const f32 w = fminf(x + h, hw) - fmaxf(x - h, -hw), v = fminf(y + h, hh) - fmaxf(y - h, -hh);
    return w > 0.f && v > 0.f ? w * v : 0.f;
}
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
    const f32 births = s->stopped ? s->last : dt;
    s->last = 0.f;
    if (births > 0.f && (s->rate >= 0.f || emitting(e, tc))) {
        s->accum += (s->rate >= 0.f ? s->rate : birth_rate(e, tc)) * s->rate_scale * s->lod_emit * (s->fire ? 1.f : P.cfg.birth_scale) * births; /* flames keep their rate: few particles, a lower one flickers */
        u32 nb = (u32)s->accum;
        s->accum -= (f32)nb;
        if (nb > s->allow) nb = s->allow;
        if (nb > s->cap - s->n) nb = s->cap - s->n;
        for (u32 i = 0; i < nb; i++) {
            Particle *q = &s->pt[s->n++];
            spawn(s, e, q);
            q->id = (u16)(s->serial++ * 0x9E37u); /* golden ratio */
            /* spread the births over the step */
            f32 back = dt - births * rnd(&s->rng);
            q->age = back;
            for (int k = 0; k < 3; k++) q->p[k] += q->v[k] * back;
            for (u32 t = 0; s->trail && t < TRAIL; t++) memcpy(s->trail[s->n - 1][t], q->p, sizeof q->p);
            if (s->trail) memset(s->trail_lie[s->n - 1], 0, sizeof s->trail_lie[0]);
        }
        s->births = nb;
    }
    /* NiPSysDragModifier percentage per frame at a 30 Hz reference [INF] (osk/particles.h) */
    const f32 drag = e->drag > 0.f ? (e->drag < 0.99f ? powf(1.f - e->drag, 30.f * dt) : 0.f) : 1.f;
    /* a push at random each frame adds up with the root of their number: as at 60 fps */
    const f32 turb = e->turbulence * s->scale * (P.exact && dt > 1e-4f ? sqrtf((1.f / 60.f) / dt) : 1.f);
    /* a fire the player stands at is not cut down; a gameplay effect in the first-person hand (40 units from the eye) gets
     * a generous cap so billowing spell streams (Flames, Frostbite) stay rich without filling the whole screen */
    const f32 cap_px = s->fire && !s->fx ? 2.f * P.cfg.max_px : (s->fx ? 2.5f * P.cfg.max_px : P.cfg.max_px);
    const int grand = s->fx && !s->additive; /* a fireball's flames, 150 units across, may fill the screen */
    f32 mn[3] = {1e30f, 1e30f, 1e30f}, mx[3] = {-1e30f, -1e30f, -1e30f}, maxh = 0.f, px = 0.f;
    const f32 screen = P.cfg.viewport_h * P.cfg.viewport_h * OSK_SCREEN_ASPECT;
    u32 ni = 0, seen = 0;
    /* fill budget (the last frame's decision): only `keep` of a blended material's particles is drawn, each one denser */
    const MatMesh *mm = &P.mm[e->material];
    const int by_palette = (P.mats[e->material].flags & OSK_MAT_PALETTE_COLOR) != 0;
    const f32 fewer = s->fx && s->additive && !s->trail && mm->fx_frame && mm->fx_frame + 1 == P.frame ? mm->fx_keep : 1.f;
    const f32 keep = s->veil ? P.veil_keep : fewer < 1.f ? fewer : s->fire || s->fx || P.cfg.fill_budget_px <= 0.f ? 1.f : (mm->budget_frame + 1 == P.frame ? mm->scale : 0.f);
    int step = 0;
    if (s->trail) {
        s->trail_t += dt;
        for (u32 t = 0; t < TRAIL; t++) s->trail_ago[t] += dt;
        if ((step = s->trail_t >= s->trail_step - 0.5f * dt)) {
            s->trail_t -= s->trail_step;
            if (s->trail_t > s->trail_step) s->trail_t = 0.f; /* (a slow frame) */
            memmove(s->trail_ago + 1, s->trail_ago, sizeof s->trail_ago - sizeof s->trail_ago[0]);
            s->trail_ago[0] = 0.f;
        }
        /* the memory is taken once per frame on the main thread (osk_particles_frame), menu model included */
        if (build && !s->rib) build = 0, s->ninst = 0;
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
            if (step) trail_push(s, i);
            i++;
            continue;
        }
        if (q->age >= q->life) {
            *q = s->pt[--s->n];
            if (s->trail && i != s->n) memcpy(s->trail[i], s->trail[s->n], sizeof s->trail[i]), memcpy(s->trail_lie[i], s->trail_lie[s->n], sizeof s->trail_lie[i]);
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
        if (step) trail_push(s, i);
        if (build && !s->trail && s->light > 0.004f) {
            const f32 t = clampf(q->age / q->life, 0.f, 1.f);
            f32 half = q->size * scale_at(e, t) * s->lod_size;
            for (int k = 0; k < 3; k++) {
                if (q->p[k] < mn[k]) mn[k] = q->p[k];
                if (q->p[k] > mx[k]) mx[k] = q->p[k];
            }
            if (half > maxh) maxh = half;
            /* Per-particle frustum & near-plane culling (skip off-screen/behind-camera sprites when close to large fires) */
            if (nplanes && !sphere_in_frustum(frust, nplanes, q->p, half * 1.42f)) {
                i++;
                continue;
            }
            Inst *o = &s->inst[ni];
            f32 d[3] = {q->p[0] - cam[0], q->p[1] - cam[1], q->p[2] - cam[2]};
            f32 dist = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
            const f32 cap = grand && half > GRAND_HALF ? cap_px * fminf(half / GRAND_HALF, 3.f) : cap_px;
            f32 hp = dist > 1.f ? half * proj_scale / dist : cap;
            if (hp > cap) { half *= cap / hp; hp = cap; }
            f32 area = 4.f * hp * hp;
            if (s->fx && hp > P.cfg.max_px) area = on_screen(q->p, half, proj_scale);
            px += area < screen ? area : screen;
            f32 c[4];
            color_at(e, t, c);
            c[3] *= s->light;
            if (MENU) c[3] *= P.menu_alpha;
            if (c[3] > 0.004f && half > 0.f) seen++;
            f32 show = 1.f;
            if (keep < 1.f) {
                const f32 u = (f32)q->id * (1.f / 65536.f);
                show = u < keep ? clampf((keep - u) / (0.2f * keep), 0.f, 1.f) : 0.f;
                if (show > 0.f && s->additive) { /* the light of those left out, as far as a colour goes (a palette's row is none) */
                    const f32 most = fmaxf(c[0], fmaxf(c[1], c[2])), g = by_palette ? 1.f : fminf(1.f / keep, 1.f / fmaxf(most, 1.f / 255.f));
                    if (g > 1.f) c[0] *= g, c[1] *= g, c[2] *= g;
                    c[3] *= show;
                } else if (show > 0.f) { /* (a hundred faint sheets before the camera: a few of them as thick together) */
                    f32 exp_k = s->veil ? 1.f / keep : keep > 0.74f ? 1.f / keep : 1.35f; /* never boost mist/smoke alpha >1.35x (prevents opaque grey quads!) */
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
                ni++;
            }
        }
        i++;
    }
    if (build && s->trail) {
        ribbons(s, e, frust, nplanes);
        s->ninst = s->nseen = s->rib->ni / 6u, s->est_px = 0.f, s->band_px = s->rib->px;
    } else if (build) {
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
/* ribbon: drawn from memory (OskParticleDraw.verts), the mesh is just a material */
static OskResMesh quad_mesh(const OskMaterial *mat, int ribbon, u64 key) {
    const f32 reach = ribbon ? 32767.f : 1.f;
    OskSynthLayout l = osk_synth_layout(1, 1, 4, 6);
    u8 *buf = (u8 *)osk_frame_alloc(l.size, 16);
    if (!buf) return 0;
    memset(buf, 0, l.size);
    OskMeshHeader *h = (OskMeshHeader *)buf;
    osk_synth_header(h, &l, ribbon ? OSK_SYNTH_RIBBON : OSK_SYNTH_PARTICLE, 1, 1, 4, 6);
    for (int k = 0; k < 3; k++) {
        h->bounds_min[k] = -reach;
        h->bounds_max[k] = reach;
        h->pos_scale[k] = 1.f;
    }
    h->sphere[3] = 1.5f * reach;
    OskSubmesh *sm = (OskSubmesh *)(buf + l.submesh_offset);
    sm->vertex_count = 4;
    sm->index_count = 6;
    sm->sphere[3] = 1.5f * reach;
    OskMaterial *mt = (OskMaterial *)(buf + l.material_offset);
    *mt = *mat;
    mt->flags |= OSK_MAT_EFFECT | (ribbon ? OSK_MAT_TWO_SIDED : 0u);
    mt->shader_class = OSK_SHADER_EFFECT;
    OskSynthVert *v = (OskSynthVert *)(buf + l.vertex_offset);
    for (int k = 0; k < 4; k++) {
        v[k].pos[0] = k & 1 ? 1 : -1;
        v[k].pos[1] = k & 2 ? 1 : -1;
        v[k].nrm[2] = 127;
        v[k].col[0] = v[k].col[1] = v[k].col[2] = v[k].col[3] = 255;
    }
    static const u16 ix[6] = {0, 1, 3, 0, 3, 2};
    memcpy(buf + l.index_offset, ix, sizeof ix);
    return osk_res_mesh_from_memory(key, buf, l.size, 1000.f);
}
OskResMesh osk_particles_quad(const OskMaterial *m, u64 key) { return quad_mesh(m, 0, key); }
static OskGpuMesh material_mesh(u32 mi) {
    MatMesh *m = &P.mm[mi];
    m->last_frame = P.frame;
    if (!m->res) {
        if (g_osk_render_sync && !s_idle) { /* T-RTIDLE: made in osk_particles_idle, drawn from the next frame */
            m->want = 1;
            s_want = 1;
            return 0;
        }
        const int ribbon = mi >= P.h->material_count;
        u64 key = osk_synth_key(OSK_ASSET_MESH, MENU ? OSK_FOURCC('P', 'S', 'Y', 'M') : OSK_FOURCC('P', 'S', 'Y', 'S'), mi, P.gen);
        m->res = quad_mesh(&P.mats[ribbon ? mi - P.h->material_count : mi], ribbon, key);
        if (!m->res) return 0;
        P.st.meshes++;
    }
    osk_res_touch(m->res, 1000.f);
    return osk_res_mesh_gpu(m->res);
}

#define FIRE_BUDGET 2.4f /* fires' (additive materials' and flames') fill budget, x the configured one (caps Alduin firestorm overdraw) */

typedef struct Batch {
    u32 material, band;
    u32 first, count; /* into the slot list sorted by (material, band) */
    u32 ninst;
    f32 dist_min, dist_sum, est_px;
    f32 share; /* fx, when they fill too much: how much of est_px it may (fx_shares) */
    u8 additive, fire, fx, veil;
    u16 glow; /* Slot.glow */
    u8 whole; /* ribbons: pieces that join, so never made smaller */
} Batch;
/* issue #4: what gameplay effects (dragon breath, impacts, blood) may fill, past the ambient budget: they last seconds and the
 * game draws them whole. Beyond it additive sprites get smaller; of blended ones (a fireball's flames) those the
 * others hide the most are left out (fx_front). The app moves the budget with the GPU's headroom. */
static f32 s_fx_budget = OSK_FX_BUDGET;
/* What all veils together may cover (pixels): five screens where the GPU has the time, one and a half where frames come late. */
#define VEIL_ROOM 2600000.f
#define VEIL_ROOM_LEAST 700000.f
#define VEIL_LEAST 0.06f
#define VEIL_SETTLE 12u /* frames until a smaller room shows in the time frames take */
static OskPtcBudget s_veil_room;
static f32 s_veil_px; /* what they'd cover, all drawn */
static u32 s_veil_wait;
void osk_particles_veil_late(s32 us) {
    if (s_veil_room.cap <= 0.f) osk_ptc_budget_init(&s_veil_room, VEIL_ROOM_LEAST, VEIL_ROOM), s_veil_room.px = VEIL_ROOM * 0.5f;
    if (s_veil_px < 100000.f) return; /* (late for another reason) */
    if (s_veil_wait) { s_veil_wait--; if (us > OSK_PTC_LATE_US) return; }
    else if (us > OSK_PTC_LATE_US) s_veil_wait = VEIL_SETTLE;
    osk_ptc_budget_update(&s_veil_room, us);
}
void osk_particles_set_fx_budget(f32 px) { s_fx_budget = px; }
void osk_particles_set_fx_share(f32 k) { s_fx_share = k; }
f32 osk_particles_fx_px(void) { return P.fx_px; }

static int slot_key_cmp(const void *a, const void *b) {
    const Slot *x = &P.slot[*(const u32 *)a], *y = &P.slot[*(const u32 *)b];
    if (x->fx != y->fx) return x->fx < y->fx ? -1 : 1; /* gameplay effects last, in batches of their own */
    if (x->veil != y->veil) return x->veil > y->veil ? -1 : 1;
    u32 mx = P.em[x->emitter].material, my = P.em[y->emitter].material;
    if (mx != my) return mx < my ? -1 : 1;
    u32 bx = (u32)(x->dist * (1.f / 1024.f)), by = (u32)(y->dist * (1.f / 1024.f));
    if (bx != by) return bx < by ? -1 : 1;
    if (x->glow != y->glow) return x->glow < y->glow ? -1 : 1;
    return 0;
}
/* Fill budget, one decision per material and smoothed over time (a decision per frame and batch made flames and smoke jump
 * between sizes as particles were born and died). */
typedef struct MatCost {
    u32 material, first, count; /* batches */
    f32 est;
    u8 fire;
} MatCost;
static int mat_cost_cmp(const void *a, const void *b) { /* fire and embers first, then the cheapest */
    const MatCost *x = (const MatCost *)a, *y = (const MatCost *)b;
    if (x->fire != y->fire) return x->fire ? -1 : 1;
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

/* Of a blended effect's sprites, back to front in `inst`, keeps those of which the most is to be seen, up to `room` pixels:
 * the nearest few hide the rest of a fireball's 72 flames, which would each fill the screen. A coarse picture of what still
 * shows through is filled from the front; a sprite is taken for a disc of half its opacity. Returns how many are left. */
#define FRONT_W 32 /* the most: 20 of them are a 16:9 screen */
#define FRONT_H 12
#define FRONT_MAX 512u
static u32 fx_front(Inst *inst, u32 n, f32 room) {
    f32 thru[FRONT_H][FRONT_W], seen[FRONT_MAX], area[FRONT_MAX];
    const f32 w = 20.f * OSK_PART_Y / OSK_PART_X;
    const int wide = w > (f32)FRONT_W ? FRONT_W : (int)(w + 0.5f);
    if (n > FRONT_MAX) memmove(inst, inst + (n - FRONT_MAX), FRONT_MAX * sizeof *inst), n = FRONT_MAX;
    for (u32 y = 0; y < FRONT_H; y++)
        for (u32 x = 0; x < FRONT_W; x++) thru[y][x] = 1.f;
    const f32 cell = P.cfg.viewport_h / (f32)FRONT_H, px = cell * P.cfg.viewport_h * OSK_SCREEN_ASPECT / w, inv = 1.f / cell;
    f32 best = 0.f, all = 0.f;
    for (u32 i = n; i-- > 0;) {
        const Inst *o = &inst[i];
        const f32 d[3] = {o->pos[0] - P.eye[0], o->pos[1] - P.eye[1], o->pos[2] - P.eye[2]};
        const f32 dist = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]), k = P.scale / (dist > 8.f ? dist : 8.f) * inv;
        const f32 x = 0.5f * (f32)wide + (d[0] * P.right[0] + d[1] * P.right[1] + d[2] * P.right[2]) * k,
                  y = 0.5f * FRONT_H + (d[0] * P.up[0] + d[1] * P.up[1] + d[2] * P.up[2]) * k, h = o->half * k > 0.5f ? o->half * k : 0.5f;
        const f32 a = 0.5f * (f32)o->col[3] * (1.f / 255.f);
        int x0 = (int)(x - h), x1 = (int)(x + h) + 1, y0 = (int)(y - h), y1 = (int)(y + h) + 1;
        x0 = x0 < 0 ? 0 : x0, y0 = y0 < 0 ? 0 : y0, x1 = x1 > wide ? wide : x1, y1 = y1 > FRONT_H ? FRONT_H : y1;
        f32 sum = 0.f;
        u32 cells = 0;
        for (int cy = y0; cy < y1; cy++)
            for (int cx = x0; cx < x1; cx++) {
                const f32 dx = (f32)cx + 0.5f - x, dy = (f32)cy + 0.5f - y;
                cells++;
                if (dx * dx + dy * dy > h * h) continue;
                sum += thru[cy][cx] * a;
                thru[cy][cx] *= 1.f - a;
            }
        area[i] = (f32)cells * px;
        if (4.f * o->half * o->half * k * k * cell * cell < area[i]) area[i] = 4.f * o->half * o->half * k * k * cell * cell;
        seen[i] = cells ? sum / sqrtf((f32)cells) : 0.f; /* between what it shows and that for each pixel: a few large ones before many small ones */
        all += area[i];
        if (seen[i] > best) best = seen[i];
    }
    if (all <= room) return n;
    f32 lo = 0.f, hi = best; /* the least worth that still fits */
    for (int step = 0; step < 10; step++) {
        const f32 mid = 0.5f * (lo + hi);
        f32 sum = 0.f;
        for (u32 i = 0; i < n; i++) if (seen[i] >= mid) sum += area[i];
        if (sum > room) lo = mid;
        else hi = mid;
    }
    u32 m = 0;
    for (u32 i = 0; i < n; i++) {
        if (seen[i] < hi) continue;
        inst[m] = inst[i];
        const f32 k = hi > 0.f ? (seen[i] / hi - 1.f) * 4.f : 1.f; /* those about to go fade */
        if (k < 1.f) inst[m].col[3] = (u8)((f32)inst[m].col[3] * (0.3f + 0.7f * k));
        m++;
    }
    return m;
}

/* Shares `room` pixels out among the effects' batches, which want more: so many to each, by how solid they are (the opacity
 * squared), and what one does not need goes to the others. A swarm of sparks, which is next to nothing, is whole beside the mist
 * it flies through, and a frost breath's faint mist gives way before its ice crystals do. */
static int fx_shares(Batch *b, u32 n, const u32 *list, f32 room) {
    f32 *w = (f32 *)osk_frame_alloc((n ? n : 1) * sizeof(f32), 4), *px = (f32 *)osk_frame_alloc((n ? n : 1) * sizeof(f32), 4);
    if (!w || !px) return 0;
    for (u32 i = 0; i < n; i++) {
        f32 a = 0.f, area = 1e-6f;
        for (u32 k = b[i].first; k < b[i].first + b[i].count; k++) {
            const Slot *s = &P.slot[list[k]];
            for (u32 q = 0; q < s->ninst && s->inst; q++) {
                const f32 h = s->inst[q].half * s->inst[q].half;
                a += h * (f32)s->inst[q].col[3], area += h;
            }
        }
        a = clampf(a / (area * 255.f), 0.15f, 1.f);
        w[i] = b[i].whole ? 1e6f : a * a, px[i] = b[i].est_px;
    }
    f32 k = 0.f; /* pixels to one that is all solid */
    for (u32 step = 0; step < 8u; step++) { /* the ones that have all they want leave the rest to the others */
        f32 left = room, want = 0.f;
        for (u32 i = 0; i < n; i++) {
            if (k * w[i] >= px[i]) left -= px[i];
            else want += w[i];
        }
        if (want <= 0.f) break;
        const f32 next = left > 0.f ? left / want : 0.f;
        if (next <= k * 1.001f) break;
        k = next;
    }
    for (u32 i = 0; i < n; i++) b[i].share = clampf(k * w[i] / (px[i] + 1.f), 0.02f, 1.f);
    return 1;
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
    for (u32 i = 0; i < 2u * P.h->material_count; i++)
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
    for (u32 i = 0; i < 2u * P.h->material_count; i++)
        if (P.mm[i].want) {
            const u32 seen = P.mm[i].last_frame;
            P.mm[i].want = 0;
            material_mesh(i);
            P.mm[i].last_frame = seen;
        }
    s_idle = 0;
}
void osk_particles_idle(void) {
    osk_body_emit_idle();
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
        const f32 left = k->fx_left;
        if (!k->fx_stop && left > 0.f && (k->fx_left -= dt) <= 0.f) {
            fx_stop_cand(k);
            for (u32 s = 0; s < P.cfg.max_emitters; s++)
                if (P.slot[s].cand == (s32)i) P.slot[s].last = left;
            i++;
            continue;
        }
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
f32 osk_particles_fx_clip_takes(u64 mesh_key, u32 clip) {
    const int si = P.ok && s_p == s_state ? set_find(mesh_key) : -1;
    for (u32 j = 0; si >= 0 && P.more && j < P.sets[si].emitter_count; j++) {
        const u32 e = P.sets[si].emitter_first + j;
        for (u32 i = more_first(P.clips, P.more->clip_count, sizeof *P.clips, e); i < P.more->clip_count && P.clips[i].emitter == e; i++)
            if (P.clips[i].name == clip) return (P.clips[i].stop - P.clips[i].start) / (P.clips[i].frequency > 0.f ? P.clips[i].frequency : 1.f);
    }
    return -1.f;
}
int osk_particles_fx_has_clip(u64 mesh_key, u32 clip) { return osk_particles_fx_clip_takes(mesh_key, clip) >= 0.f; }
f32 osk_particles_fx_lasts(u64 mesh_key) {
    const int si = P.ok && s_p == s_state ? set_find(mesh_key) : -1;
    return si < 0 ? 0.f : (f32)(P.sets[si].flags >> OSK_PSYS_SET_LASTS_SHIFT) * 0.1f;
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
        m34_point(world, OSK_F4(set->sphere), k->center);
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

/* Particles that live in their model's space go where it goes: from s->W to `to`. */
static void carry(Slot *s, const f32 to[12]) {
    const f32 *W = s->W, s2 = W[0] * W[0] + W[4] * W[4] + W[8] * W[8];
    if (!s->n || !(s2 > 1e-8f) || !memcmp(W, to, sizeof s->W)) return;
    f32 D[12]; /* to * W^-1 */
    for (int r = 0; r < 3; r++) {
        for (int c = 0; c < 3; c++) D[r * 4 + c] = (to[r * 4] * W[c * 4] + to[r * 4 + 1] * W[c * 4 + 1] + to[r * 4 + 2] * W[c * 4 + 2]) / s2;
        D[r * 4 + 3] = to[r * 4 + 3] - (D[r * 4] * W[3] + D[r * 4 + 1] * W[7] + D[r * 4 + 2] * W[11]);
    }
    for (u32 i = 0; i < s->n; i++) {
        f32 p[3], v[3];
        m34_point(D, s->pt[i].p, p), m34_dir(D, s->pt[i].v, v);
        memcpy(s->pt[i].p, p, sizeof p), memcpy(s->pt[i].v, v, sizeof v);
    }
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
        m34_point(world, OSK_F4(set->sphere), k->center);
        for (u32 i = 0; i < P.cfg.max_emitters; i++) {
            Slot *s = &P.slot[i];
            if (s->cand != ci) continue;
            f32 to[12];
            stands(s->emitter, 1, world, to);
            if (!(P.em[s->emitter].flags & OSK_PSYS_F_WORLD_SPACE)) carry(s, to);
            memcpy(s->W, to, sizeof s->W);
            if (sc > 1e-4f) s->scale = sc;
            emitter_place(s);
        }
    }
    s_p = saved;
}

void osk_particles_fx_veil(OskFxId id) {
    const s32 ci = s_p == s_state ? fx_find(id) : -1;
    for (u32 i = 0; ci >= 0 && i < P.cfg.max_emitters; i++) if (P.slot[i].cand == ci) P.slot[i].veil = 1;
}

void osk_particles_fx_clip(OskFxId id, u32 clip, f32 seconds) {
    State *saved = s_p;
    s_p = s_state;
    const s32 ci = fx_find(id);
    if (ci >= 0) P.cand[ci].clip = clip, P.cand[ci].clip_t = seconds;
    s_p = saved;
}

u32 osk_particles_fx_balls(u64 mesh_key, OskFxBall *out, u32 max) {
    State *saved = s_p;
    s_p = s_state;
    u32 n = 0;
    const int si = P.ok && P.enabled && P.more ? set_find(mesh_key) : -1;
    if (si >= 0) {
        const OskPsysSet *set = &P.sets[si];
        const u32 end = set->emitter_first + set->emitter_count;
        for (u32 i = more_first(P.force, P.more->force_count, sizeof *P.force, set->emitter_first); i < P.more->force_count && P.force[i].emitter < end && n < max; i++) {
            const OskPsysForce *g = &P.force[i];
            u32 k = 0;
            while (k < n && out[k].number != g->fade) k++;
            if (g->kind != OSK_PSYS_BALL || k < n) continue;
            OskFxBall *b = &out[n++];
            b->number = g->fade, b->radius = g->strength, b->mass = g->decay, b->restitution = g->falloff;
            b->friction = g->axis[0], b->lin_damp = g->axis[1], b->ang_damp = g->axis[2];
            osk_le32_copy(b->at, g->center, sizeof b->at);
        }
    }
    s_p = saved;
    return n;
}
void osk_particles_fx_ball(OskFxId id, u32 number, const f32 off[3]) {
    State *saved = s_p;
    s_p = s_state;
    const s32 ci = fx_find(id);
    for (u32 i = 0; ci >= 0 && i < P.cfg.max_emitters; i++) {
        Slot *s = &P.slot[i];
        if (s->cand != ci || s->ball != (s16)number) continue;
        if (!(P.em[s->emitter].flags & (OSK_PSYS_F_WORLD_SPACE | OSK_PSYS_F_ADDON))) /* (those of an add-on stay where they came out) */
            for (u32 j = 0; j < s->n; j++)
                for (int k = 0; k < 3; k++) s->pt[j].p[k] += off[k] - s->ride[k];
        memcpy(s->ride, off, sizeof s->ride);
        emitter_place(s);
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

/* max_effects is for this one, not max_particles. */
static int own_room(const Slot *s) { return P.cfg.max_effects && (s->fx || s->trail || P.sets[P.cand[s->cand].set].flags & OSK_PSYS_SETF_EVENT); }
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
        if (clip_follow(s, 0)) emitter_place(s);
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
    u32 live = 0, own = 0;
    for (u32 i = 0; i < n; i++) *(own_room(&P.slot[list[i]]) ? &own : &live) += P.slot[list[i]].n;
    u32 room = P.cfg.max_particles > live ? P.cfg.max_particles - live : 0, room_own = P.cfg.max_effects > own ? P.cfg.max_effects - own : 0;
    for (u32 i = 0; i < n; i++) {
        Slot *s = &P.slot[list[i]];
        const OskPsysEmitter *e = &P.em[s->emitter];
        u32 cap_left = s->cap > s->n ? s->cap - s->n : 0u;
        /* Reserve only what this emitter can realistically birth this frame (plus small slack) so ambient emitters
         * holding 64-slot capacities do not falsely exhaust `room` and starve spell FX with allow = 0. */
        u32 want = (u32)((s->rate > e->birth_rate ? s->rate : e->birth_rate) * s->rate_scale * dt * 2.f) + 4u;
        if (want > cap_left) want = cap_left;
        u32 a = want, *left = own_room(s) ? &room_own : &room;
        if (a > *left) a = *left, osk_fid_note("budget", "particles.pool_full"); /* the game has no shared cap */
        s->allow = a;
        *left -= a;
    }
    memcpy(P.right, v->view, sizeof P.right);
    memcpy(P.up, v->view + 4, sizeof P.up);
    memcpy(P.eye, v->cam_pos, sizeof P.eye);
    for (int k = 0; k < 3; k++) P.ahead[k] = P.up[(k + 1) % 3] * P.right[(k + 2) % 3] - P.up[(k + 2) % 3] * P.right[(k + 1) % 3];
    /* The ribbons' memory, on the main thread before the parallel simulation. */
    u32 strips = 0;
    for (u32 i = 0; i < n; i++) {
        Slot *s = &P.slot[list[i]];
        if (s->trail) strips++, s->rib = (struct Ribbons *)osk_frame_alloc(sizeof(struct Ribbons), 16);
    }
    SimCtx ctx;
    ctx.list = list;
    ctx.dt = dt;
    memcpy(ctx.cam, v->cam_pos, sizeof ctx.cam);
    P.scale = ctx.proj_scale = 0.5f * P.cfg.viewport_h / tanf((v->fov_y > 0.1f ? v->fov_y : 1.13f) * 0.5f);
    ctx.nplanes = extract_frustum(v->view_proj, ctx.frust);
    if (P.cfg.par_min && (n >= P.cfg.par_min || strips > 1) && osk_jobs_worker_count()) {
        osk_jobs_par_for(sim_range, &ctx, n, strips > 1 ? 1 : 4, /* (one with strips is as much as all others) */ osk_jobs_worker_count());
        P.st.par = 1;
    } else {
        sim_range(&ctx, 0, n);
    }
    { /* the ribbons' width in the next frame */
        f32 px = 0.f;
        for (u32 i = 0; i < n; i++) if (P.slot[list[i]].trail && P.slot[list[i]].visible) px += P.slot[list[i]].band_px;
        px /= 1.f - P.rib_less;
        const f32 rib_room = RIBBON_ROOM * (0.4f + 0.6f * s_fx_share);
        const f32 fit = px > rib_room ? fmaxf(rib_room / px, RIBBON_NARROWEST) : 1.f, want = 1.f - fit, k = want > P.rib_less ? 10.f : 4.f;
        P.rib_less += (want - P.rib_less) * fminf(dt * k, 1.f);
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
        b->additive = s0->additive, b->fire = s0->fire;
        b->fx = s0->fx, b->veil = s0->veil;
        b->glow = s0->glow;
        for (u32 k = i; k < j; k++) {
            const Slot *s = &P.slot[list[k]];
            b->ninst += s->ninst;
            b->est_px += s->est_px;
            if (s->trail) b->whole = 1;
            b->dist_sum += s->dist;
            if (s->dist < b->dist_min) b->dist_min = s->dist;
        }
        i = j;
    }
    const f32 budget = P.cfg.fill_budget_px;
    f32 fit[2] = {1.f, 1.f}; /* smoke and the like, fire */
    u32 nb0 = nb; /* the ambient batches; gameplay effects' after them (slot_key_cmp) */
    f32 fx_px = 0.f, veil_px = 0.f;
    int fx_fit = 0; /* too much: each batch has its share */
    u32 nfx = 0;
    while (nb0 && bt[nb0 - 1].fx) {
        const Batch *b = &bt[--nb0];
        if (b->veil) veil_px += b->est_px;
        else fx_px += b->est_px, nfx++;
    }
    { /* what hangs before the camera has room of its own: fewer, thicker sheets from the next frame on */
        s_veil_px = veil_px;
        const f32 room = s_veil_room.cap > 0.f ? s_veil_room.px : VEIL_ROOM, to = veil_px > room ? fmaxf(room / veil_px, VEIL_LEAST) : 1.f;
        P.veil_keep += (to - P.veil_keep) * (P.veil_keep > to ? 0.25f : fminf(1.f, dt * 0.5f));
    }
    P.fx_px = fx_px > P.fx_px * 0.75f ? fx_px : P.fx_px * 0.75f;
    if (fx_px > s_fx_budget * s_fx_share) fx_fit = fx_shares(bt + (nb - nfx), nfx, list, s_fx_budget * s_fx_share); /* (the veils stand before them) */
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
            c->fire = bt[i].fire;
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
            /* fires have their own, larger share and never go */
            const int add = mc[i].fire != 0;
            f32 room = (add ? FIRE_BUDGET * budget : budget) - want[add], t = 1.f;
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
    u32 added = 0, fewer_of = 0;
    f32 px = 0.f, fewer_now = 1.f, fewer_next = 1.f;
    for (u32 bi = 0; bi < nb; bi++) {
        Batch *b = &bt[bi];
        f32 shrink = 1.f;
        if (b->whole) shrink = 1.f;
        else if (b->veil) b->est_px *= P.veil_keep;
        else if (b->fx) {
            if (fx_fit) {
                shrink = 1.f; /* (blended: fx_front) */
                if (b->additive) { /* half of it by smaller ones, half by fewer (sim_slot, from the next frame on) */
                    MatMesh *m = &P.mm[b->material];
                    const f32 now = m->fx_frame && m->fx_frame + 1 == P.frame ? m->fx_keep : fewer_of == b->material + 1u ? fewer_now : 1.f;
                    if (fewer_of != b->material + 1u) fewer_of = b->material + 1u, fewer_now = now, fewer_next = 1.f;
                    shrink = sqrtf(fminf(1.f, b->share / fewer_now));
                    fewer_next = fminf(fewer_next, sqrtf(b->share));
                    m->fx_keep = fewer_now + (fewer_next - fewer_now) * 0.2f, m->fx_frame = P.frame;
                }
                b->est_px *= b->share;
            }
        }
        else if (budget > 0.f) {
            const f32 scale = P.mm[b->material].scale;
            shrink = fit[b->fire != 0] * (b->fire ? scale : 1.f);
            if (scale < (b->fire ? 0.05f : 0.01f)) { P.st.dropped_budget++; continue; }
            b->est_px *= shrink * shrink * (b->fire ? 1.f : scale);
            if (shrink < 1.f || scale < 1.f) P.st.shrunk++;
        }
        if (!b->ninst) continue; /* first frame of a thinned material */
        if (out->count >= out->capacity) { P.st.dropped_budget++; continue; }
        OskGpuMesh g = material_mesh(b->material + (b->whole ? P.h->material_count : 0u));
        if (!g) continue;
        if (b->whole) { /* each slot's has its own place */
            for (u32 k = b->first; k < b->first + b->count && out->count < out->capacity; k++) {
                const Slot *s = &P.slot[list[k]];
                if (!s->trail || !s->rib || !s->rib->ni) continue;
                OskParticleDraw *pd = (OskParticleDraw *)osk_frame_alloc(sizeof *pd, 8);
                if (!pd) break;
                memset(pd, 0, sizeof *pd);
                pd->verts = s->rib->v, pd->nverts = s->rib->nv, pd->idx = s->rib->i, pd->nidx = s->rib->ni;
                memcpy(pd->sphere, s->center, sizeof s->center), pd->sphere[3] = s->bound;
                OskDrawItem *it = &out->items[out->count++];
                memset(it, 0, sizeof *it);
                it->sort_key = sort_key(s->dist, v);
                it->mesh = g;
                it->pass = OSK_PASS_TRANSLUCENT;
                it->world = s->rib->world;
                it->particles = pd;
                added++;
                P.st.drawn += s->ninst;
            }
            continue;
        }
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
            if (b->fx && !b->veil && fx_fit && b->share < 1.f) m = fx_front(inst, m, b->est_px);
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
        if (b->additive && b->fx && !b->veil && fx_fit && b->share < 0.95f && (P.mats[b->material].flags & OSK_MAT_PALETTE_COLOR)) { /* the light of those left out */
            f32 *w = (f32 *)osk_frame_alloc(12 * sizeof(f32), 16);
            if (w) memset(w, 0, 12 * sizeof(f32)), w[0] = fminf(1.f / b->share, 4.f), w[5] = w[10] = 1.f, it->world = w;
        }
        it->particles = pd;
        const u8 *glow = b->glow ? osk_world_emit_curve_color(b->glow - 1u) : NULL;
        if (glow) memcpy(it->tint, glow, 4);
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
            m34_point(world, OSK_F4(P.sets[i].sphere), k->center);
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
                 (unsigned)e->material, (double)s->dist, s->n, s->cap, s->ninst, (unsigned)s->visible, (double)(s->trail ? s->band_px : s->est_px),
                 (double)s->lod_emit, (double)s->lod_size, (double)e->birth_rate, (double)s->rate_scale, (double)s->E[3],
                 (double)s->E[7], (double)s->E[11], (double)s->light, s->nf, s->trail ? " trail" : "");
        if (s->visible) {
            char a[64], b[64];
            const char *base = osk_res_mesh_texture_note(P.mm[e->material].res, 0, 0, a, sizeof a), *pal = osk_res_mesh_texture_note(P.mm[e->material].res, 0, 3, b, sizeof b);
            OSK_LOGI("particles:   base %s, palette %s", base ? base : "none", pal ? pal : "none");
        }
    }
}
