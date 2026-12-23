/* Dynamic decals (blood splatters, scorch marks, frost patches): a fixed pool of OSK_GFX_MAX_DECALS oriented quads laid
 * on surfaces. Each frame the live ones within DECAL_RANGE are written camera-relative into one frame-ring vertex buffer
 * (s16 positions over +-DECAL_RANGE, the material block's POS_SCALE dequantises), grouped by texture: a handful of
 * alpha-blended draws (decal_v / decal_f), depth-biased onto the surface (GFX_ST_DECAL), no depth writes. Drawn by
 * osk_gfx_submit after the solid passes. CPU: <= 48 quads; GPU: their pixels only. */
#include <math.h>
#include <string.h>

#include "gfx_internal.h"
#include "shaders/embed_shaders.h"
#include "shaders/shader_abi.h"

#define DECAL_RANGE 4096.0f
#define DECAL_DRAWS 8u

typedef struct DecalVert { /* OSK_VF_STATIC, 20 B */
    s16 pos[4];
    s8 nrm[4];
    u16 uv[2];
    u8 col[4];
} DecalVert;

typedef struct Decal {
    OskGfxDecal d;
    f32 age;
    u32 seq;      /* 0 = free */
    f32 at[9][3]; /* its points on the surface */
} Decal;

static Decal s_pool[OSK_GFX_MAX_DECALS];
static u32 s_seq;
static int s_prog = -2;
static GfxSubDraw s_sub[DECAL_DRAWS];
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
            if (s_pool[i].seq && s_pool[i].d.texture == d->was) s_pool[i].d.texture = d->texture;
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
    f32 q = v * (32767.0f / DECAL_RANGE);
    return (s16)(q > 32767.f ? 32767 : q < -32767.f ? -32767 : (int)lrintf(q));
}
static s8 q8(f32 v) { return (s8)(v > 1.f ? 127 : v < -1.f ? -127 : (int)lrintf(v * 127.f)); }
static u8 u8n(f32 v) { return (u8)(v <= 0.f ? 0 : v >= 1.f ? 255 : (int)(v * 255.f + 0.5f)); }

u32 gfx_decal_draws(const OskFrameView *v, const GfxSubDraw **out) {
    *out = s_sub;
    if (v->local_map || v->world_map) return 0;
    u32 live = 0;
    for (u32 i = 0; i < OSK_GFX_MAX_DECALS; i++) live += s_pool[i].seq != 0;
    if (!live) return 0;
    if (s_prog == -2) {
        s_prog = -1;
        if (osk_shader_blob("decal_v", NULL) && osk_shader_blob("decal_f", NULL))
            s_prog = gfx_program_get("decal_v", "decal_f", GFX_VL_STATIC, GFX_BLEND_ALPHA); /* prewarmed (k_prewarm) */
        quad_indices(s_quad_ib);
        if (s_prog < 0) GFX_LOGE("decal: decal_v/decal_f unavailable, no decals");
    }
    if (s_prog < 0) return 0;
    /* index buffer: GPU memory made at init, else (no memory then) a frame-ring copy: the static array is CPU memory the
     * GPU may not read */
    u16 *ib = s_ib_mem.ptr ? (u16 *)s_ib_mem.ptr : (u16 *)gfx_frame_alloc(sizeof s_quad_ib, 16);
    DecalVert *vb = (DecalVert *)gfx_frame_alloc(live * 9u * (u32)sizeof(DecalVert), 16);
    OskShMaterial *mb = (OskShMaterial *)gfx_frame_alloc(3u * sizeof(OskShMaterial), 16);
    if (!ib || !vb || !mb) return 0;
    if (ib != s_ib_mem.ptr) memcpy(ib, s_quad_ib, sizeof s_quad_ib);
    memset(mb, 0, 3u * sizeof *mb);
    for (int k = 0; k < 3; k++) { /* [0] textured, [1] soft round (no texture), [2] textured, shines */
        for (int a = 0; a < 3; a++) mb[k].v[OSK_M_POS_SCALE][a] = DECAL_RANGE / 32767.0f;
        mb[k].v[OSK_M_POS_BIAS][3] = 1.0f;
        mb[k].v[OSK_M_EMIT][3] = 1.0f;
        mb[k].v[OSK_M_PARAMS][0] = k == 1 ? 1.0f : 0.0f;
        mb[k].v[OSK_M_PARAMS][1] = k == 2 ? 1.0f : 0.0f;
    }
    /* group by texture: up to DECAL_DRAWS different textures, the rest skipped this frame */
    OskGpuTexture tex[DECAL_DRAWS];
    u32 ntex = 0, nq = 0, ndraw = 0;
    u32 order[OSK_GFX_MAX_DECALS], nord = 0;
    for (u32 i = 0; i < OSK_GFX_MAX_DECALS; i++) {
        const Decal *o = &s_pool[i];
        if (!o->seq) continue;
        f32 rel[3];
        for (int a = 0; a < 3; a++) rel[a] = o->d.pos[a] - v->cam_pos[a];
        const f32 lim = DECAL_RANGE - (o->d.size[0] + o->d.size[1]);
        if (fabsf(rel[0]) > lim || fabsf(rel[1]) > lim || fabsf(rel[2]) > lim) continue;
        order[nord++] = i;
    }
    for (u32 pass = 0; pass < nord && ndraw < DECAL_DRAWS; pass++) {
        /* next texture not yet emitted */
        OskGpuTexture t = 0;
        int found = 0, glow = 0;
        for (u32 k = 0; k < nord && !found; k++) {
            const OskGpuTexture tk = s_pool[order[k]].d.texture;
            glow = s_pool[order[k]].d.glow; /* (a texture shines or not) */
            int seen = 0;
            for (u32 j = 0; j < ntex; j++) seen |= tex[j] == tk;
            if (!seen) t = tk, found = 1;
        }
        if (!found) break;
        tex[ntex++] = t;
        const u32 first = nq;
        for (u32 k = 0; k < nord; k++) {
            const Decal *o = &s_pool[order[k]];
            if (o->d.texture != t) continue;
            const f32 *n = o->d.normal;
            f32 fade = 1.f;
            if (o->d.life > 0.f) {
                const f32 left = o->d.life - o->age, q = o->d.life * 0.25f;
                if (left < q) fade = left / q;
            }
            const f32 q0[2] = {o->d.quarter ? 0.5f * (f32)((o->d.quarter - 1u) & 1u) : 0.f, o->d.quarter ? 0.5f * (f32)((o->d.quarter - 1u) >> 1) : 0.f},
                      part = o->d.quarter ? 0.25f : 0.5f;
            for (u32 c = 0; c < 9; c++) {
                DecalVert *dv = &vb[nq * 9u + c];
                for (int a = 0; a < 3; a++) {
                    dv->pos[a] = q16(o->at[c][a] - v->cam_pos[a]);
                    dv->nrm[a] = q8(n[a]);
                }
                dv->pos[3] = 0;
                dv->nrm[3] = 0;
                dv->uv[0] = kHalf[(u32)(4.f * (q0[0] + part * (f32)(c % 3u)))];
                dv->uv[1] = kHalf[(u32)(4.f * (q0[1] + part * (f32)(2u - c / 3u)))];
                for (int k2 = 0; k2 < 3; k2++) dv->col[k2] = u8n(o->d.color[k2]);
                dv->col[3] = u8n(o->d.color[3] * fade);
            }
            nq++;
        }
        GfxSubDraw *d = &s_sub[ndraw++];
        memset(d, 0, sizeof *d);
        d->vb = vb + first * 9u;
        d->ib = ib;
        d->index_count = (nq - first) * DECAL_IDX;
        d->vertex_count = (nq - first) * 9u;
        d->program = (s16)s_prog;
        d->program_pl = d->program_pal = -1;
        d->state = GFX_ST_NO_ZWRITE | GFX_ST_DECAL | GFX_ST_TWO_SIDED;
        d->diffuse = t;
        d->mat_ub = t ? &mb[glow ? 2 : 0] : &mb[1];
        d->mat_slot = GFX_MAT_SLOT_NONE;
        d->sphere[3] = -1.0f;
    }
    return ndraw;
}
