/* Dynamic decals (blood splatters, scorch marks, frost patches): a fixed pool of OSK_GFX_MAX_DECALS oriented quads laid
 * on surfaces. Each frame the live ones within GFX_DECAL_RANGE are written camera-relative into one frame-ring vertex buffer
 * (s16 positions over +-GFX_DECAL_RANGE, the material block's POS_SCALE dequantises), grouped by their pictures and the lamps
 * that reach them: a handful of alpha-blended draws, depth-biased onto the surface (GFX_ST_DECAL), no depth writes. Drawn
 * by osk_gfx_submit after the solid passes. CPU: <= 48 quads; GPU: their pixels only.
 *
 * TESV.exe (0x5f1fd0) gives a mark the lighting shader of any other surface: its texture set's relief, a specular light of
 * the impact's own power (white, where the normal map's alpha says; none with TXST flag 1), and a glow picture at full
 * strength (what makes frost white and embers of a burn). So they draw with the lit family's programs, lamps per vertex.
 * One without a picture is a soft round splat (decal_v / decal_f). */
#include <math.h>
#include <string.h>

#include <osk/placed_marks.h>

#include "gfx_internal.h"
#include "shaders/embed_shaders.h"
#include "shaders/shader_abi.h"

#define DECAL_DRAWS 24u

typedef struct DecalVert { /* OSK_VF_STATIC_NM, 24 B */
    s16 pos[4];
    s8 nrm[4];
    u16 uv[2];
    u8 col[4];
    s8 tan[4];
} DecalVert;

typedef struct Decal {
    OskGfxDecal d;
    f32 age;
    u32 seq;      /* 0 = free */
    f32 at[9][3]; /* its points on the surface */
} Decal;

static Decal s_pool[OSK_GFX_MAX_DECALS];
static u32 s_seq;
/* [look][lamps][no shadows about]: looks: splat, picture, + relief, + relief and glow, + relief and shine, + all three */
enum { LOOKS = 6 };
static int s_prog[LOOKS][2][2];
static int s_prog_ready;
static GfxSubDraw s_sub[DECAL_DRAWS];
static u8 s_set[DECAL_DRAWS];
#define DECAL_IDX 24u /* 2 x 2 quads over 3 x 3 points */
static u16 s_quad_ib[OSK_GFX_MAX_DECALS * DECAL_IDX];
static GfxMem s_ib_mem = {.node = GFX_NONE}; /* s_quad_ib in GPU memory, made once (gfx_decal_init) */

static void quad_indices(u16 *ib) {
    for (u32 i = 0; i < OSK_GFX_MAX_DECALS; i++) {
        u16 *q = ib + i * DECAL_IDX;
        for (u32 c = 0; c < 4u; c++, q += 6) {
            const u16 b = (u16)(i * 9u + (c & 1u) + (c >> 1) * 3u);
            q[0] = b, q[1] = (u16)(b + 1), q[2] = (u16)(b + 4), q[3] = b, q[4] = (u16)(b + 4), q[5] = (u16)(b + 3);
        }
    }
}

/* osk_gfx_init (game thread): the static quad index buffer in GPU memory, so a frame with decals copies none into the
 * ring (pools change only off the render thread) */
void gfx_decal_init(void) {
    quad_indices(s_quad_ib);
    s_ib_mem.ptr = NULL; /* fresh pools (an earlier init's block went with them) */
    s_ib_mem.node = GFX_NONE;
    if (gfx_mem_alloc(sizeof s_quad_ib, 16, GFX_POOL_MAIN, &s_ib_mem) == 0) memcpy(s_ib_mem.ptr, s_quad_ib, sizeof s_quad_ib);
    else s_ib_mem.ptr = NULL;
}

u32 osk_gfx_decal_add(const OskGfxDecal *d) {
    if (!d) return 0;
    if (d->was) {
        for (u32 i = 0; i < OSK_GFX_MAX_DECALS; i++)
            if (s_pool[i].seq) {
                OskGpuTexture *t[3] = {&s_pool[i].d.texture, &s_pool[i].d.relief, &s_pool[i].d.glow};
                for (int k = 0; k < 3; k++) if (*t[k] == d->was) *t[k] = d->texture;
            }
        return 0;
    }
    for (u32 i = 0; d->id && i < OSK_GFX_MAX_DECALS; i++)
        if (s_pool[i].seq && s_pool[i].d.id == d->id) memset(&s_pool[i], 0, sizeof s_pool[i]);
    if (!(d->size[0] > 0.01f) || !(d->size[1] > 0.01f)) return 0;
    const f32 nl = sqrtf(d->normal[0] * d->normal[0] + d->normal[1] * d->normal[1] + d->normal[2] * d->normal[2]);
    if (!(nl > 1e-3f)) return 0;
    u32 best = 0, oldest = 0xFFFFFFFFu;
    for (u32 i = 0; i < OSK_GFX_MAX_DECALS; i++) {
        if (!s_pool[i].seq) { best = i; break; }
        if (!s_pool[i].d.id && s_pool[i].seq < oldest) oldest = s_pool[i].seq, best = i;
    }
    Decal *o = &s_pool[best];
    o->d = *d;
    for (int a = 0; a < 3; a++) o->d.normal[a] /= nl;
    f32 u[3], v[3];
    osk_gfx_decal_frame(o->d.normal, d->angle, u, v);
    for (int k = 0; k < 9; k++)
        for (int a = 0; a < 3; a++) /* lifted off the surface by a hair as well as the depth bias */
            o->at[k][a] = d->pos[a] + u[a] * d->size[0] * (f32)(k % 3 - 1) + v[a] * d->size[1] * (f32)(k / 3 - 1) + o->d.normal[a] * (d->lift[k] + 0.4f);
    o->age = 0.f;
    o->seq = ++s_seq;
    return best + 1u;
}

void osk_gfx_decal_clear(void) { memset(s_pool, 0, sizeof s_pool); }

u32 osk_gfx_decal_count(void) {
    u32 n = 0;
    for (u32 i = 0; i < OSK_GFX_MAX_DECALS; i++) n += s_pool[i].seq != 0;
    return n;
}

void osk_gfx_decal_update(f32 dt) {
    if (!(dt > 0.f) || dt > 1.f) return;
    for (u32 i = 0; i < OSK_GFX_MAX_DECALS; i++) {
        Decal *o = &s_pool[i];
        if (!o->seq) continue;
        o->age += dt;
        if (o->d.life > 0.f && o->age >= o->d.life) memset(o, 0, sizeof *o);
    }
}

static const u16 kHalf[5] = {0, 0x3400, 0x3800, 0x3A00, 0x3C00}; /* 0, 1/4 .. 1 as half floats */
static s16 q16(f32 v) {
    f32 q = v * (32767.0f / GFX_DECAL_RANGE);
    return (s16)(q > 32767.f ? 32767 : q < -32767.f ? -32767 : (int)lrintf(q));
}
static s8 q8(f32 v) { return (s8)(v > 1.f ? 127 : v < -1.f ? -127 : (int)lrintf(v * 127.f)); }
static u8 u8n(f32 v) { return (u8)(v <= 0.f ? 0 : v >= 1.f ? 255 : (int)(v * 255.f + 0.5f)); }

u32 gfx_decal_prewarm(void) {
    static const char *const vs[LOOKS][2] = {{"decal_v", NULL}, {"lit_v", "lit_pl4_v"}, {"litnm_v", "litnm_plv_v"}, {"litnm_v", "litnm_plv_v"},
                                             {"litnm_spec_v", "litnm_spec_plv_v"}, {"litnm_spec_v", "litnm_spec_plv_v"}};
    static const char *const fs[LOOKS] = {"decal_f", "lit_f", "litnm_f", "litnm_glow_f", "litnm_spec_f", "litnm_spec_glow_f"};
    u32 made = 0;
    for (int k = 0; k < LOOKS; k++)
        for (int l = 0; l < 2; l++) {
            int p = vs[k][l] && osk_shader_blob(vs[k][l], NULL) && osk_shader_blob(fs[k], NULL)
                        ? gfx_program_get(vs[k][l], fs[k], GFX_VL_STATIC_NM, GFX_BLEND_ALPHA) : -1;
            if (p < 0 && l) p = s_prog[k][0][0];
            else if (p < 0) GFX_LOGE("decal: %s/%s unavailable", vs[k][l], fs[k]);
            const int dark = p >= 0 && k ? gfx_program_nosh(p) : -1;
            s_prog[k][l][0] = p, s_prog[k][l][1] = dark >= 0 ? dark : p;
            made += (p >= 0) + (dark >= 0);
        }
    s_prog_ready = 1;
    return made;
}

/* Does the camera see any of a sphere about `rel` (from the eye)? */
static int in_view(const OskFrameView *v, const f32 at[3], f32 r) {
    const f32 *m = v->view_proj;
    for (int side = 0; side < 5; side++) { /* left, right, bottom, top, behind */
        f32 p[4];
        for (int k = 0; k < 4; k++) p[k] = m[12 + k] + (side == 4 ? 0.f : (side & 1 ? -1.f : 1.f) * m[(side >> 1) * 4 + k]);
        if (p[0] * at[0] + p[1] * at[1] + p[2] * at[2] + p[3] < -r * sqrtf(p[0] * p[0] + p[1] * p[1] + p[2] * p[2])) return 0;
    }
    return 1;
}
static DecalVert *shape_verts(DecalVert *o, const Decal *q, const OskFrameView *v, f32 fade) {
    const OskGfxDecal *d = &q->d;
    f32 u[3], w[3], at[3];
    osk_gfx_decal_frame(d->normal, d->angle, u, w);
    for (int a = 0; a < 3; a++) at[a] = (d->pos[a] - v->cam_pos[a] + d->normal[a] * 0.4f) * (32767.0f / GFX_DECAL_RANGE);
    const f32 k = OSK_MARK_VERT_SCALE * (32767.0f / GFX_DECAL_RANGE);
    DecalVert t = {.tan = {q8(u[0]), q8(u[1]), q8(u[2]), -127}, .col = {u8n(d->color[0]), u8n(d->color[1]), u8n(d->color[2]), u8n(d->color[3] * fade)}};
    for (u32 i = 0; i < d->verts; i++) {
        const OskMarkVert *s = &d->vert[i];
        for (int a = 0; a < 3; a++) t.pos[a] = (s16)lrintf(at[a] + (f32)s->pos[a] * k), t.nrm[a] = s->nrm[a];
        t.uv[0] = s->uv[0], t.uv[1] = s->uv[1];
        *o++ = t;
    }
    return o;
}

static int look_of(const OskGfxDecal *d) {
    if (!d->texture) return 0;
    if (!d->relief) return 1;
    return (d->gloss > 1.f ? 4 : 2) + (d->glow != 0);
}
static int alike(const OskGfxDecal *a, const OskGfxDecal *b) {
    return !a->vert == !b->vert && a->texture == b->texture && a->relief == b->relief && a->glow == b->glow && a->gloss == b->gloss;
}

u32 gfx_decal_draws(const OskFrameView *v, const GfxSubDraw **out, const u8 **sets) {
    *out = s_sub, *sets = s_set;
    if (v->local_map || v->world_map) return 0;
    u32 live = 0;
    for (u32 i = 0; i < OSK_GFX_MAX_DECALS; i++) live += s_pool[i].seq && !s_pool[i].d.vert;
    if (!live && !osk_gfx_decal_count()) return 0;
    if (!s_prog_ready) gfx_decal_prewarm(), quad_indices(s_quad_ib);
    /* index buffer: GPU memory made at init, else (no memory then) a frame-ring copy: the static array is CPU memory the
     * GPU may not read */
    u16 *ib = s_ib_mem.ptr ? (u16 *)s_ib_mem.ptr : (u16 *)gfx_frame_alloc(sizeof s_quad_ib, 16);
    DecalVert *vb = (DecalVert *)gfx_frame_alloc((live ? live : 1u) * 9u * (u32)sizeof(DecalVert), 16);
    if (!ib || !vb) return 0;
    if (ib != s_ib_mem.ptr) memcpy(ib, s_quad_ib, sizeof s_quad_ib);
    struct { u8 i, set, lamps, done; } o[OSK_GFX_MAX_DECALS];
    u32 nord = 0, nq = 0, ndraw = 0;
    for (u32 i = 0; i < OSK_GFX_MAX_DECALS; i++) {
        const Decal *q = &s_pool[i];
        if (!q->seq) continue;
        f32 rel[3];
        for (int a = 0; a < 3; a++) rel[a] = q->d.pos[a] - v->cam_pos[a];
        const f32 r = q->d.size[0] + q->d.size[1], lim = GFX_DECAL_RANGE - r;
        if (fabsf(rel[0]) > lim || fabsf(rel[1]) > lim || fabsf(rel[2]) > lim || !in_view(v, q->d.pos, r + 64.f)) continue; /* (64: how deep one reaches) */
        o[nord].i = (u8)i, o[nord].done = 0;
        o[nord].lamps = (u8)gfx_decal_lights(q->d.pos, r, &o[nord].set);
        nord++;
    }
    const int dark = !gfx_shadow_active();
    for (u32 lead = 0; lead < nord && ndraw < DECAL_DRAWS; lead++) {
        if (o[lead].done) continue;
        const OskGfxDecal *g = &s_pool[o[lead].i].d;
        const int look = look_of(g), prog = s_prog[look][o[lead].lamps][dark];
        OskShMaterial m, *mb = prog >= 0 ? (OskShMaterial *)gfx_frame_alloc(sizeof(OskShMaterial), 16) : NULL;
        if (!mb) continue;
        memset(&m, 0, sizeof m);
        for (int a = 0; a < 3; a++) {
            m.v[OSK_M_POS_SCALE][a] = GFX_DECAL_RANGE / 32767.0f;
            m.v[OSK_M_EMIT][a] = look && g->glow ? 1.0f : 0.0f;
            m.v[OSK_M_SPEC][a] = look >= 4 ? 1.0f : 0.0f;
        }
        m.v[OSK_M_POS_BIAS][3] = 1.0f;
        m.v[OSK_M_EMIT][3] = 1.0f;
        m.v[OSK_M_SPEC][3] = look >= 4 ? g->gloss : 1.0f;
        m.v[OSK_M_PARAMS][0] = look ? 0.0f : 1.0f; /* (decal_f: round) */
        m.v[OSK_M_UV][0] = m.v[OSK_M_UV][1] = 1.0f;
        memcpy(mb, &m, sizeof m);
        const u32 first = nq;
        DecalVert *svb = NULL, *se = NULL;
        u16 *sib = NULL;
        u32 snv = 0, sni = 0;
        if (g->vert) {
            for (u32 k = lead; k < nord; k++) {
                const OskGfxDecal *q = &s_pool[o[k].i].d;
                if (o[k].done || o[k].set != o[lead].set || o[k].lamps != o[lead].lamps || !alike(q, g) || snv + q->verts > 0xFFFFu) continue;
                o[k].done = 2, snv += q->verts, sni += q->indices;
            }
            svb = se = (DecalVert *)gfx_frame_alloc(snv * (u32)sizeof(DecalVert), 16), sib = (u16 *)gfx_frame_alloc(sni * 2u, 16);
            sni = 0;
            for (u32 k = lead; k < nord; k++) {
                if (o[k].done != 2) continue;
                o[k].done = 1;
                const Decal *q = &s_pool[o[k].i];
                if (!svb || !sib) continue;
                const u16 base = (u16)(se - svb);
                for (u32 i = 0; i < q->d.indices; i++) sib[sni++] = (u16)(base + q->d.index[i]);
                const f32 left = q->d.life - q->age;
                se = shape_verts(se, q, v, q->d.life > 0.f && left < 1.f ? left : 1.f);
            }
            if (!svb || !sib) continue;
        }
        for (u32 k = lead; !g->vert && k < nord; k++) {
            const Decal *q = &s_pool[o[k].i];
            if (o[k].done || o[k].set != o[lead].set || o[k].lamps != o[lead].lamps || !alike(&q->d, g)) continue;
            o[k].done = 1;
            const f32 *n = q->d.normal;
            f32 u[3], w[3];
            osk_gfx_decal_frame(n, q->d.angle, u, w);
            const f32 left = q->d.life - q->age, fade = q->d.life > 0.f && left < 1.f ? left : 1.f;
            const f32 q0[2] = {q->d.quarter ? 0.5f * (f32)((q->d.quarter - 1u) & 1u) : 0.f, q->d.quarter ? 0.5f * (f32)((q->d.quarter - 1u) >> 1) : 0.f},
                      part = q->d.quarter ? 0.25f : 0.5f;
            for (u32 c = 0; c < 9; c++) {
                DecalVert dv;
                for (int a = 0; a < 3; a++) {
                    dv.pos[a] = q16(q->at[c][a] - v->cam_pos[a]);
                    dv.nrm[a] = q8(n[a]);
                    dv.tan[a] = q8(u[a]);
                }
                dv.pos[3] = 0;
                dv.nrm[3] = 0;
                dv.tan[3] = -127; /* the picture's way down is against the other axis: n x u */
                dv.uv[0] = kHalf[(u32)(4.f * (q0[0] + part * (f32)(c % 3u)))];
                dv.uv[1] = kHalf[(u32)(4.f * (q0[1] + part * (f32)(2u - c / 3u)))];
                for (int k2 = 0; k2 < 3; k2++) dv.col[k2] = u8n(q->d.color[k2]);
                dv.col[3] = q->d.bare >> c & 1u ? 0 : u8n(q->d.color[3] * fade);
                vb[nq * 9u + c] = dv;
            }
            nq++;
        }
        s_set[ndraw] = o[lead].set;
        GfxSubDraw *d = &s_sub[ndraw++];
        memset(d, 0, sizeof *d);
        d->vb = svb ? svb : vb + first * 9u;
        d->ib = svb ? sib : ib;
        d->index_count = svb ? sni : (nq - first) * DECAL_IDX;
        d->vertex_count = svb ? snv : (nq - first) * 9u;
        d->program = (s16)prog;
        d->program_pl = d->program_pal = -1;
        d->state = GFX_ST_NO_ZWRITE | GFX_ST_DECAL | GFX_ST_TWO_SIDED;
        d->diffuse = g->texture;
        d->normal = g->relief;
        d->layer[0] = g->glow;
        d->mat_ub = mb;
        d->mat_slot = GFX_MAT_SLOT_NONE;
        d->sphere[3] = -1.0f;
    }
    return ndraw;
}
