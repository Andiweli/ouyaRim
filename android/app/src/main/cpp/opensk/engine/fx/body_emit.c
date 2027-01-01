#include "fx/body_emit.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include <osk/efsh_bake.h>
#include <osk/hash.h>
#include <osk/mesh.h>
#include <osk/pak.h>

#include "asset/pak.h"
#include "asset/resource.h"
#include "core/frame.h"
#include "core/log.h"
#include "core/profile.h"
#include "fx/body_fx.h"
#include "fx/particles_quad.h"
#include "fx/ptc_budget.h"
#include "gfx/gfx_screen.h"

typedef struct { f32 pos[3], half; u8 col[4]; s16 rot[2]; u16 uv[4]; } Inst; /* 32 B, common/draw.h OskParticleDraw */
OSK_STATIC_ASSERT(sizeof(Inst) == 32, "particle instance");

typedef struct Emitter {
    u32 id, ref, on;      /* id 0 = free; on: OSK_LAYER_*, for the point function */
    const OskRecEfsh *e;
    f32 t, n, rest;       /* seconds; how many are wanted alive */
    u32 live, mesh;       /* mesh: 1 + index into S.mesh */
    f32 px, keep, size; /* what all of it would cover; how many of it are drawn, how big */
    f32 share, drawn;     /* what it may cover, what it does */
    u32 shown;            /* how many are drawn */
    f32 part;             /* of its number, by how far away it is (OSK_EMIT_FEW_FROM) */
    u8 ending;
} Emitter;
typedef struct Quad { const OskRecEfsh *e; OskResMesh res; u32 used, want; const OskEfshSquares *baked; } Quad; /* baked: osk/efsh_bake.h */

static struct {
    OskEmitPointFn point;
    OskEmitPart *p;       /* [OSK_EMIT_PARTICLES] */
    u32 top;              /* none in use from here on */
    Emitter em[OSK_EMIT_MAX];
    Quad mesh[OSK_EMIT_MAX];
    u32 serial, running, frame, gen, rng;
    int idle, looked;
    OskEfshSquares *squares; /* every baked picture */
    u32 square_n;
    OskPtcBudget room;    /* the share of OSK_EMIT_FILL there is (px) */
} S;

static u32 next(u32 *s) {
    u32 x = *s ? *s : 0x9E3779B9u;
    x ^= x << 13, x ^= x >> 17, x ^= x << 5;
    return *s = x;
}
static f32 rnd(u32 *s) { return (f32)(next(s) >> 8) * (1.f / 16777216.f); }
static f32 both(u32 *s) { return rnd(s) * 2.f - 1.f; }
static f32 to(f32 a, f32 b, f32 k) { return a + (b - a) * (k < 0.f ? 0.f : k > 1.f ? 1.f : k); }

/* ---- the rules ---- */
u32 osk_emit_births(const OskRecEfshData *d, f32 n, f32 dt, f32 *rest) {
    if (n <= 0.f || d->lifetime <= 0.f) return 0;
    *rest += n * dt / d->lifetime;
    const u32 b = (u32)*rest;
    *rest -= (f32)b;
    return b;
}
void osk_emit_born(const OskRecEfshData *d, const f32 at[3], const f32 out[3], u32 *rng, OskEmitPart *p) {
    const u8 owner = p->owner;
    memset(p, 0, sizeof *p);
    p->owner = owner, p->shown = 1.f;
    const f32 off = d->birth_offset + d->birth_offset_range * both(rng);
    for (int k = 0; k < 3; k++) p->from[k] = at[k] + out[k] * off, p->out[k] = out[k];
    p->pace = 1.f + (d->lifetime > 0.f ? d->lifetime_var / d->lifetime : 0.f) * both(rng);
    if (p->pace < 0.05f) p->pace = 0.05f;
    p->speed = d->speed_normal + d->speed_normal_var * both(rng);
    p->turn = (d->rotation + d->rotation_var * both(rng)) * 0.01745329f;
    p->spin = (d->rotation_speed + d->rotation_speed_var * both(rng)) * 0.01745329f;
    const u32 n = osk_efsh_grid(d);
    if (d->flags & OSK_EFSH_F_PARTICLE_ANIMATED) {
        const u32 last = d->anim_end_frame && d->anim_end_frame < n ? d->anim_end_frame : n - 1u;
        const u32 f0 = d->anim_start_frame + (d->anim_start_frame_var ? next(rng) % (d->anim_start_frame_var + 1u) : 0u);
        const u32 lo = d->anim_loop_start + (d->anim_loop_start_var ? next(rng) % (d->anim_loop_start_var + 1u) : 0u);
        p->frame0 = (u16)(f0 <= last ? f0 : last), p->loop = (u8)(lo <= last ? lo : last);
        p->frames = (u16)((d->anim_frame_count + (d->anim_frame_count_var ? next(rng) % (d->anim_frame_count_var + 1u) : 0u)) & 0xFFFFu);
    } else p->frame0 = (u16)(next(rng) % n);
}
f32 osk_emit_share(const f32 *want, u32 n, f32 all) {
    f32 sum = 0.f, share = 0.f;
    for (u32 i = 0; i < n; i++) sum += want[i], share = want[i] > share ? want[i] : share;
    if (sum <= all) return share;
    share = all / (f32)n;
    for (u32 pass = 0; pass < n; pass++) {
        f32 left = all;
        u32 big = 0;
        for (u32 i = 0; i < n; i++) if (want[i] > share) big++; else left -= want[i];
        if (!big || left / (f32)big <= share * 1.0001f) break;
        share = left / (f32)big;
    }
    return share;
}
/* What covers far more than there is room for is drawn smaller as well: a handful of a dragon's huge flames would leave most of it
 * bare, four times as many of half the size go all over it. */
f32 osk_emit_smaller(f32 want, f32 share) {
    const f32 over = share > 1.f ? (want / share - 1.f) * 0.125f : 0.f;
    return over <= 0.f ? 1.f : over >= 1.f ? OSK_EMIT_SMALLEST : 1.f - (1.f - OSK_EMIT_SMALLEST) * over;
}
void osk_emit_fit(f32 part, f32 *keep, f32 *size) {
    const f32 s = sqrtf(sqrtf(part)); /* half of it by the number, half by the area */
    *size = s > 0.6f ? s : 0.6f;
    *keep = part / (*size * *size);
}
int osk_emit_covered(u8 *hid, f32 x, f32 y, f32 r, f32 opaque, f32 layers) {
    r *= 0.55f; /* a flame does not fill its square */
    int x0 = (int)floorf((x - r) * (1.f / 16.f)), x1 = (int)floorf((x + r) * (1.f / 16.f)), y0 = (int)floorf((y - r) * (1.f / 16.f)),
        y1 = (int)floorf((y + r) * (1.f / 16.f));
    x0 = x0 < 0 ? 0 : x0, y0 = y0 < 0 ? 0 : y0, x1 = x1 > 59 ? 59 : x1, y1 = y1 > 33 ? 33 : y1;
    if (x0 > x1 || y0 > y1) return 1;
    if (r < 8.f) return 0; /* scales, sparks */
    u32 sum = 0;
    for (int j = y0; j <= y1; j++) for (int i = x0; i <= x1; i++) sum += hid[j * 60 + i];
    if ((f32)sum >= 6.f * layers * (f32)((x1 - x0 + 1) * (y1 - y0 + 1))) return 1;
    const u32 more = (u32)(6.f * opaque + 0.5f);
    for (int j = y0; j <= y1; j++) for (int i = x0; i <= x1; i++) hid[j * 60 + i] = (u8)(hid[j * 60 + i] + more < 255u ? hid[j * 60 + i] + more : 255u);
    return 0;
}
f32 osk_emit_shown(f32 k, int gone, f32 dt) {
    k += gone ? dt * -5.f : dt * 5.f; /* steadily: what only comes near to nothing is still drawn */
    return k < 0.f ? 0.f : k > 1.f ? 1.f : k;
}
int osk_emit_look(const OskRecEfshData *d, const OskEmitPart *p, OskEmitLook *l) {
    const f32 T = p->age * p->pace, x = d->lifetime > 0.f ? T / d->lifetime : 1.f;
    if (x >= 1.f) return 0;
    for (int k = 0; k < 3; k++)
        l->pos[k] = p->from[k] + (d->velocity[k] + p->out[k] * p->speed) * T + 0.5f * (p->out[k] * d->accel_normal + d->accel[k]) * T * T;
    const f32 ts[2] = {d->scale_key1_time, d->scale_key2_time};
    l->half = ts[1] > ts[0] ? to(d->scale_key1, d->scale_key2, (x - ts[0]) / (ts[1] - ts[0])) : x < ts[0] ? d->scale_key1 : d->scale_key2;
    l->turn = p->turn + p->spin * p->age;
    l->x = x;
    osk_efsh_rgba(d, x, l->rgba);
    l->frame = osk_efsh_frame(d, p->frame0, p->frames, p->loop, x);
    return 1;
}

/* ---- who gives off what ---- */
void osk_body_emit_set_point_fn(OskEmitPointFn fn) { S.point = fn; }
int osk_body_emit_has(const OskRecEfsh *e) {
    return e && !(e->d.flags & OSK_EFSH_F_NO_PARTICLES) && e->texture_key[OSK_EFSH_TEX_PARTICLE] && e->d.lifetime > 0.f &&
           (e->d.birth_full_count > 0.f || e->d.birth_persistent_count > 0.f);
}
static Emitter *find(u32 id) {
    for (u32 i = 0; id && i < OSK_EMIT_MAX; i++) if (S.em[i].id == id) return &S.em[i];
    return NULL;
}
static int adds_light(const OskRecEfshData *d) { return d->particle_dst_blend == 2u || d->particle_dst_blend == 8u; } /* ONE, INVDESTALPHA */
static int through(const OskRecEfshData *d) { return d->particle_z_func == 8u && adds_light(d); } /* D3DCMP_ALWAYS, and it only adds light */
static void run(Emitter *m, f32 dt) { /* what is born and what dies in one step */
    const OskRecEfshData *d = &m->e->d;
    m->t += dt;
    m->n = osk_body_fx_alpha(m->n, dt, m->t, m->ending, d->birth_ramp_up, d->birth_full, d->birth_ramp_down, d->birth_full_count, d->birth_persistent_count);
    u32 b = osk_emit_births(d, m->n * m->part, dt, &m->rest);
    for (u32 i = 0; b && i < OSK_EMIT_PARTICLES; i++) {
        OskEmitPart *p = &S.p[i];
        if (p->owner) continue;
        f32 at[3], out[3];
        if (!S.point || !S.point(m->ref, m->on, &S.rng, at, out)) break;
        osk_emit_born(d, at, out, &S.rng, p);
        p->owner = (u8)(m - S.em + 1);
        p->age = dt * rnd(&S.rng);
        m->live++, b--;
        if (i >= S.top) S.top = i + 1;
    }
}
static void ages(f32 dt) {
    u32 top = 0;
    for (u32 i = 0; i < S.top; i++) {
        OskEmitPart *p = &S.p[i];
        if (!p->owner) continue;
        Emitter *m = &S.em[p->owner - 1];
        p->age += dt;
        if (p->age * p->pace >= m->e->d.lifetime) p->owner = 0, m->live--;
        else top = i + 1;
    }
    S.top = top;
}
u32 osk_body_emit_start(u32 ref, u32 on, const OskRecEfsh *e, f32 ago) {
    if (!osk_body_emit_has(e)) return 0;
    if (!S.p && !(S.p = (OskEmitPart *)calloc(OSK_EMIT_PARTICLES, sizeof *S.p))) return 0;
    Emitter *m = NULL;
    for (u32 i = 0; i < OSK_EMIT_MAX && !m; i++) if (!S.em[i].id) m = &S.em[i];
    if (!m) return 0;
    memset(m, 0, sizeof *m);
    m->id = ++S.serial ? S.serial : ++S.serial, m->ref = ref, m->on = on, m->e = e, m->size = m->keep = m->part = 1.f;
    if (e->d.birth_ramp_up <= 0.f) m->n = e->d.birth_full_count;
    if (!S.running++) S.rng ^= ref * 2654435761u;
    if (ago > 0.f) { /* in the middle of it: those born in the last lifetime are in the air */
        const f32 life = e->d.lifetime < ago ? e->d.lifetime : ago;
        for (f32 t = ago - life > 60.f ? 60.f : ago - life; t > 0.f; t -= 0.1f)
            m->t += 0.1f, m->n = osk_body_fx_alpha(m->n, 0.1f, m->t, 0, e->d.birth_ramp_up, e->d.birth_full, e->d.birth_ramp_down, e->d.birth_full_count, e->d.birth_persistent_count);
        for (int k = 0; k < 8; k++) {
            for (u32 i = 0; i < S.top; i++) if (S.p[i].owner == m - S.em + 1) S.p[i].age += life / 8.f;
            run(m, life / 8.f);
        }
    }
    return m->id;
}
void osk_body_emit_stop(u32 id) {
    Emitter *m = find(id);
    if (m) m->ending = 1;
}
f32 osk_body_emit_room(void) { return S.running ? S.room.px : 1.f; }
void osk_body_emit_late(s32 us) { if (S.running && S.room.cap > 0.f) osk_ptc_budget_update(&S.room, us); }
u32 osk_body_emit_live(void) {
    u32 n = 0;
    for (u32 i = 0; i < OSK_EMIT_MAX; i++) if (S.em[i].id) n += S.em[i].live;
    return n;
}
void osk_body_emit_log(void) {
    for (u32 i = 0; i < OSK_EMIT_MAX; i++) {
        const Emitter *m = &S.em[i];
        if (m->id) OSK_LOGI("emit: on %08x for %5.2f s%s: %3.0f wanted, %3u alive, %3u drawn, %7.0f of %7.0f px, may %7.0f, keep %.2f, blend %u %u, half %.0f to %.0f, %.2f s", (unsigned)m->ref, (double)m->t,
                            m->ending ? " (ends)" : "", (double)m->n, m->live, m->shown, (double)m->drawn, (double)m->px, (double)m->share, (double)m->keep, m->e->d.particle_src_blend,
                            m->e->d.particle_dst_blend, (double)m->e->d.scale_key1, (double)m->e->d.scale_key2, (double)m->e->d.lifetime);
    }
}
void osk_body_emit_reset(void) {
    if (S.p) memset(S.p, 0, OSK_EMIT_PARTICLES * sizeof *S.p);
    memset(S.em, 0, sizeof S.em);
    S.top = S.running = 0;
}
void osk_body_emit_shutdown(void) {
    osk_body_emit_reset();
    for (u32 i = 0; i < OSK_EMIT_MAX; i++) if (S.mesh[i].res) osk_res_release(S.mesh[i].res);
    free(S.p);
    free(S.squares);
    S.p = NULL, S.squares = NULL, S.square_n = 0, S.looked = 0, S.gen++;
    memset(S.mesh, 0, sizeof S.mesh);
}

/* ---- drawing ---- */
static u8 ni_blend(u32 b) { /* D3DBLEND -> NiAlphaProperty; the game's picture has an alpha of 0: what goes by it (fire on somebody) adds up */
    static const u8 k[11] = {0, 1, 0, 2, 3, 6, 7, 1, 0, 4, 5};
    return b < 11u ? k[b] : 6u;
}
static void material(const OskRecEfsh *e, u64 baked, OskMaterial *m) {
    const OskRecEfshData *d = &e->d;
    memset(m, 0, sizeof *m);
    m->diffuse_key = e->texture_key[OSK_EFSH_TEX_PARTICLE];
    m->flags = OSK_MAT_EFFECT | OSK_MAT_ALPHA_BLEND | OSK_MAT_VERTEX_ALPHA | OSK_MAT_VERTEX_COLOR | OSK_MAT_SOFT_EFFECT;
    if (d->particle_z_func == 8u) m->flags |= OSK_MAT_NO_ZTEST; /* D3DCMP_ALWAYS: seen through everything */
    if (baked) m->diffuse_key = baked;
    else if (e->texture_key[OSK_EFSH_TEX_PARTICLE_PALETTE] && d->flags & (OSK_EFSH_F_PARTICLE_GRAY_COLOR | OSK_EFSH_F_PARTICLE_GRAY_ALPHA)) {
        m->env_mask_key = e->texture_key[OSK_EFSH_TEX_PARTICLE_PALETTE];
        if (d->flags & OSK_EFSH_F_PARTICLE_GRAY_COLOR) m->flags |= OSK_MAT_PALETTE_COLOR;
        if (d->flags & OSK_EFSH_F_PARTICLE_GRAY_ALPHA) m->flags |= OSK_MAT_PALETTE_ALPHA;
    }
    if (d->flags & OSK_EFSH_F_LIGHTING) m->flags |= OSK_MAT_EFFECT_LIT, m->effect_lighting = 255;
    m->shader_class = OSK_SHADER_EFFECT;
    m->blend_src = ni_blend(d->particle_src_blend), m->blend_dst = ni_blend(d->particle_dst_blend);
    m->uv_scale[0] = m->uv_scale[1] = 1.f;
    m->emissive[0] = m->emissive[1] = m->emissive[2] = 1.f;
    m->emissive[3] = e->data_size >= offsetof(OskRecEfshData, color_scale) + 4u && d->color_scale > 0.f ? d->color_scale : 1.f;
    if (baked) m->emissive[3] = 1.f; /* (it is in the picture) */
    m->alpha = 1.f;
}
static const OskEfshSquares *baked(const OskRecEfsh *e) {
    if (adds_light(&e->d)) return NULL; /* (drawn fewer and denser, as osk_efsh_bake_key has it) */
    if (!S.looked) {
        S.looked = 1;
        OskPak *pak = NULL;
        const OskPakEntry *t = osk_assets_find(osk_path_key(OSK_EFSH_BAKE_TABLE), &pak);
        if (t && t->size % sizeof *S.squares == 0 && (S.squares = (OskEfshSquares *)malloc(t->size))) {
            if (osk_pak_read_sync(pak, t, 0, S.squares, t->size) == (s64)t->size) S.square_n = t->size / sizeof *S.squares;
        }
    }
    const u64 key = S.square_n ? osk_efsh_bake_key(e) : 0;
    for (u32 i = 0; key && i < S.square_n; i++) if (S.squares[i].key == key) return osk_assets_find(key, NULL) ? &S.squares[i] : NULL;
    return NULL;
}
static Quad *quad(const OskRecEfsh *e) {
    Quad *q = NULL;
    for (u32 i = 0; i < OSK_EMIT_MAX; i++) {
        Quad *x = &S.mesh[i];
        if (x->e == e) { q = x; break; }
        if (!q || (q->e && (!x->e || x->used < q->used))) q = x;
    }
    if (q->e != e) {
        if (g_osk_render_sync && !S.idle && q->res) { q->want = 0; return 0; } /* (its old one goes first, in the idle part) */
        if (q->res) osk_res_release(q->res);
        memset(q, 0, sizeof *q);
        q->e = e;
        q->baked = baked(e);
    }
    q->used = S.frame;
    if (!q->res) {
        if (g_osk_render_sync && !S.idle) { q->want = 1; return 0; }
        OskMaterial m;
        material(e, q->baked ? q->baked->key : 0, &m);
        q->res = osk_particles_quad(&m, osk_synth_key(OSK_ASSET_MESH, OSK_FOURCC('E', 'F', 'S', 'P'), (u32)(q - S.mesh), S.gen++));
        q->want = 0;
        if (!q->res) return 0;
    }
    osk_res_touch(q->res, 1000.f);
    return q;
}
void osk_body_emit_idle(void) {
    if (!g_osk_render_sync || !S.p) return;
    S.idle = 1;
    for (u32 i = 0; i < OSK_EMIT_MAX; i++) {
        Quad *q = &S.mesh[i];
        if (q->want) quad(q->e);
        else if (q->res && S.frame - q->used > 300u) osk_res_release(q->res), memset(q, 0, sizeof *q);
    }
    S.idle = 0;
}

typedef struct { f32 d; u32 i; } Far;
static int farther(const void *a, const void *b) {
    const f32 x = ((const Far *)a)->d, y = ((const Far *)b)->d;
    return x > y ? -1 : x < y;
}
static u8 b255(f32 v) { return (u8)(v <= 0.f ? 0.f : v >= 1.f ? 255.f : v * 255.f + 0.5f); }

/* The pixels of a square, r to each side of x, y, that are in the picture. */
static f32 pixels(f32 x, f32 y, f32 r) {
    const f32 l = 480.f - 272.f * OSK_SCREEN_ASPECT, w = 960.f - l;
    const f32 x0 = x - r > l ? x - r : l, x1 = x + r < w ? x + r : w, y0 = y - r > 0.f ? y - r : 0.f, y1 = y + r < 544.f ? y + r : 544.f;
    return x1 > x0 && y1 > y0 ? (x1 - x0) * (y1 - y0) : 0.f;
}
static int draw(Emitter *m, f32 dt, const OskFrameView *v, OskDrawList *out) {
    const OskRecEfshData *d = &m->e->d;
    if (!m->live || out->count >= out->capacity) return 0;
    const Quad *Q = quad(m->e);
    const OskGpuMesh g = Q ? osk_res_mesh_gpu(Q->res) : 0;
    if (!g) return 0;
    Inst *raw = (Inst *)osk_frame_alloc(m->live * sizeof(Inst), 16), *in = (Inst *)osk_frame_alloc(m->live * sizeof(Inst), 16);
    Far *at = (Far *)osk_frame_alloc(m->live * sizeof(Far), 8);
    OskParticleDraw *pd = (OskParticleDraw *)osk_frame_alloc(sizeof *pd, 8);
    u32 *who = (u32 *)osk_frame_alloc(m->live * sizeof(u32), 4);
    f32(*on)[4] = (f32(*)[4])osk_frame_alloc(m->live * sizeof *on, 4); /* where it is in the picture, how big, and how much of it the eye's nearness leaves */
    if (!raw || !in || !at || !pd || !who || !on) return 0;
    const u32 nu = d->tex_count_u ? d->tex_count_u : 1u, nv = d->tex_count_v ? d->tex_count_v : 1u, own = (u32)(m - S.em + 1);
    const f32 scale = v->proj[5] * 272.f;
    f32 lo[3] = {1e30f, 1e30f, 1e30f}, hi[3] = {-1e30f, -1e30f, -1e30f}, big = 0.f;
    const f32 keep = m->keep > 0.02f ? m->keep : 0.02f, dense = keep < 1.f ? (keep > 0.25f ? 1.f / keep : 4.f) : 1.f;
    const int adds = adds_light(d);
    const f32 grow = m->part < 1.f ? 1.f / sqrtf(m->part) : 1.f;
    f32 px = 0.f;
    u32 n = 0;
    for (u32 i = 0; i < S.top && n < m->live; i++) {
        OskEmitLook l;
        if (S.p[i].owner != own || !osk_emit_look(d, &S.p[i], &l) || l.rgba[3] <= 0.003f || l.half <= 0.f) continue;
        const f32 x = l.pos[0] - v->cam_pos[0], y = l.pos[1] - v->cam_pos[1], z = l.pos[2] - v->cam_pos[2];
        const f32 ahead = -(v->view[8] * x + v->view[9] * y + v->view[10] * z);
        const f32 clear = ahead / l.half * 2.f - 0.5f; /* one the eye is in shows nothing and would cover it all */
        if (clear <= 0.f) continue;
        u32 f = l.frame, w = nu, h = nv;
        f32 part = 1.f; /* of the square, about its middle: the rest is empty */
        if (Q->baked) { /* the square of its age */
            const u32 age = (u32)(l.x * (f32)OSK_EFSH_BAKE_AGES);
            f = S.p[i].frame0 % OSK_EFSH_BAKE_VARIANTS * OSK_EFSH_BAKE_AGES + (age < OSK_EFSH_BAKE_AGES ? age : OSK_EFSH_BAKE_AGES - 1u), w = h = OSK_EFSH_BAKE_GRID;
            part = (f32)Q->baked->half[f] * (1.f / 255.f);
            if (part <= 0.f || Q->baked->cover[f] < 3u) continue;
            l.half *= part, l.rgba[3] = (f32)Q->baked->cover[f] * (1.f / 255.f);
        }
        const f32 k = scale / (ahead > 16.f ? ahead : 16.f), r = k * l.half;
        const f32 sx = 480.f + k * (v->view[0] * x + v->view[1] * y + v->view[2] * z), sy = 272.f - k * (v->view[4] * x + v->view[5] * y + v->view[6] * z);
        px += pixels(sx, sy, r);
        if (clear < 1.f) l.rgba[3] *= clear;
        l.half *= m->size * grow;
        if (adds && keep < 1.f) { /* only some of them, denser */
            const f32 rank = (f32)((i * 2654435761u) >> 16) * (1.f / 65536.f), w = (keep - rank) / (0.2f * keep);
            if (w <= 0.f) continue;
            l.rgba[3] *= dense;
            if (w < 1.f) l.rgba[3] *= w;
        }
        Inst *q = &raw[n];
        who[n] = i, on[n][0] = sx, on[n][1] = sy, on[n][2] = r * m->size, on[n][3] = clear < 1.f ? clear : 1.f;
        memcpy(q->pos, l.pos, 12), q->half = l.half;
        for (int c = 0; c < 4; c++) q->col[c] = b255(l.rgba[c]);
        q->rot[0] = (s16)(cosf(l.turn) * 32767.f), q->rot[1] = (s16)(sinf(l.turn) * 32767.f);
        const f32 fu = ((f32)(f % w) + 0.5f) / (f32)w, fv = ((f32)(f / w % h) + 0.5f) / (f32)h, du = 0.5f * part / (f32)w, dv = 0.5f * part / (f32)h;
        q->uv[0] = (u16)((fu - du) * 65535.f), q->uv[1] = (u16)((fv - dv) * 65535.f);
        q->uv[2] = (u16)((fu + du) * 65535.f), q->uv[3] = (u16)((fv + dv) * 65535.f);
        for (int c = 0; c < 3; c++) lo[c] = l.pos[c] < lo[c] ? l.pos[c] : lo[c], hi[c] = l.pos[c] > hi[c] ? l.pos[c] : hi[c];
        if (l.half > big) big = l.half;
        at[n].d = x * x + y * y + z * z, at[n].i = n;
        n++;
    }
    m->px = through(d) ? px / OSK_EMIT_SMALL : px;
    if (!n) return 0;
    if (adds) for (u32 i = 0; i < n; i++) in[i] = raw[i]; /* (what only adds needs no order) */
    else {
        qsort(at, n, sizeof *at, farther);
        u8 *hid = (u8 *)osk_frame_alloc(OSK_EMIT_HID, 4);
        if (!hid) return 0;
        memset(hid, 0, OSK_EMIT_HID);
        /* From the front: what lies behind opaque ones is left out, and when they cover too much, some of them all over, the more the
         * less there is to see of them for their size (the old ones of a dragon's fire are its biggest and hardly there). */
        f32 drawn = 0.f, sum = 1e-3f, big2 = 1e-3f;
        for (u32 k = 0; k < n; k++) { const f32 a = (f32)raw[k].col[3] * (1.f / 255.f); sum += a * a, big2 += on[k][2] * on[k][2]; }
        const f32 even = big2 / sum; /* so that an ordinary one's worth is about 1 */
        for (u32 k = n; k-- > 0;) {
            Inst *q = &raw[at[k].i];
            const f32 *o = on[at[k].i], a = (f32)q->col[3] * (1.f / 255.f), rank = (f32)((who[at[k].i] * 2654435761u) >> 16) * (1.f / 65536.f);
            OskEmitPart *p = &S.p[who[at[k].i]];
            const int full = drawn > 1.2f * m->share; /* no time to fade */
            const int gone = full || (keep < 1.f && rank >= keep * a * a * even / (o[2] * o[2] + 1.f)) || osk_emit_covered(hid, o[0], o[1], o[2], Q->baked ? a : a * 0.5f, OSK_EMIT_LAYERS);
            p->shown = full ? 0.f : p->age > 1.5f * dt ? osk_emit_shown(p->shown, gone, dt) : gone ? 0.f : 1.f; /* (a new one need not fade) */
            if (p->shown > 0.f) drawn += pixels(o[0], o[1], o[2]);
            else q->half = 0.f;
            if (Q->baked) q->col[0] = q->col[1] = q->col[2] = 255, q->col[3] = b255(p->shown * (on[at[k].i][3]));
            else q->col[3] = b255(a * p->shown);
        }
        u32 left = 0;
        for (u32 k = 0; k < n; k++) if (raw[at[k].i].half > 0.f) in[left++] = raw[at[k].i];
        m->drawn = drawn, m->shown = left;
        if (dt > 0.f) m->keep = drawn > m->share ? keep * (m->share / drawn > 0.9f ? m->share / drawn : 0.9f) : drawn < 0.9f * m->share && keep < 1.f ? keep + 0.01f : keep;
        if (!(n = left)) return 0;
    }
    memset(pd, 0, sizeof *pd);
    pd->inst = in, pd->count = n;
    f32 r2 = 0.f, c2 = 0.f;
    for (int c = 0; c < 3; c++) {
        pd->sphere[c] = 0.5f * (lo[c] + hi[c]);
        r2 += 0.25f * (hi[c] - lo[c]) * (hi[c] - lo[c]);
        c2 += (pd->sphere[c] - v->cam_pos[c]) * (pd->sphere[c] - v->cam_pos[c]);
    }
    pd->sphere[3] = sqrtf(r2) + 1.4143f * big;
    if (through(d)) {
        const f32 far = sqrtf(c2);
        m->part = far > OSK_EMIT_FEW_FROM ? fmaxf(OSK_EMIT_FEW_FROM / far, 0.1f) : 1.f;
    }
    OskDrawItem *it = &out->items[out->count++];
    memset(it, 0, sizeof *it);
    const f32 range = v->z_far > v->z_near ? v->z_far - v->z_near : 1.f;
    f32 t = (sqrtf(c2) - v->z_near) / range;
    t = t < 0.f ? 0.f : t > 1.f ? 1.f : t;
    it->sort_key = ((u64)OSK_PASS_TRANSLUCENT << OSK_SORT_PASS_SHIFT) | (0xFFFFFFu - (u32)(t * 16777215.f));
    it->mesh = g, it->pass = OSK_PASS_TRANSLUCENT, it->particles = pd;
    return 1;
}
u32 osk_body_emit_frame(f32 dt, const OskFrameView *v, OskDrawList *out) {
    S.frame++;
    out->through_first = out->count, out->through_count = 0;
    if (!S.running || S.room.cap <= 0.f) osk_ptc_budget_init(&S.room, OSK_EMIT_FILL_LEAST, 1.f), S.room.px = 1.f;
    if (!S.running) return 0;
    u32 draws = 0;
    { /* a share of the fill for each, by what it would have covered in the last frame: the small ones have all they want */
        for (int small = 0; small < 2; small++) { /* those of the small picture among themselves, whatever else there is to draw */
            f32 want[OSK_EMIT_MAX];
            for (u32 i = 0; i < OSK_EMIT_MAX; i++) want[i] = S.em[i].id && through(&S.em[i].e->d) == small ? S.em[i].px : 0.f;
            const f32 share = osk_emit_share(want, OSK_EMIT_MAX, OSK_EMIT_FILL * (small ? 1.f : S.room.px));
            for (u32 i = 0; i < OSK_EMIT_MAX; i++) {
                Emitter *m = &S.em[i];
                if (!m->id || through(&m->e->d) != small) continue;
                m->share = share;
                if (adds_light(&m->e->d)) osk_emit_fit(want[i] > share ? share / want[i] : 1.f, &m->keep, &m->size);
                else m->size = osk_emit_smaller(want[i], share);
            }
        }
    }
    ages(dt);
    for (u32 i = 0; i < OSK_EMIT_MAX; i++) {
        Emitter *m = &S.em[i];
        if (!m->id) continue;
        if (dt > 0.f) run(m, dt);
        if (m->ending && !m->live && m->n <= 0.f) m->id = 0, S.running--;
    }
    for (int pass = 0; pass < 2; pass++) { /* those seen through everything last, together */
        if (pass) out->through_first = out->count;
        for (u32 i = 0; i < OSK_EMIT_MAX; i++)
            if (S.em[i].id && through(&S.em[i].e->d) == pass) draws += (u32)draw(&S.em[i], dt, v, out);
    }
    out->through_count = out->count - out->through_first;
    return draws;
}
