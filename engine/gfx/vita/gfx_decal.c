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
} Decal;

static Decal s_pool[OSK_GFX_MAX_DECALS];
static u32 s_seq;
static int s_prog = -2;
static GfxSubDraw s_sub[DECAL_DRAWS];
static u16 s_quad_ib[OSK_GFX_MAX_DECALS * 6];
static GfxMem s_ib_mem = {.node = GFX_NONE}; /* s_quad_ib in GPU memory, made once (gfx_decal_init) */

static void quad_indices(u16 *ib) {
    for (u32 i = 0; i < OSK_GFX_MAX_DECALS; i++) {
        const u16 b = (u16)(i * 4u);
        u16 *q = ib + i * 6u;
        q[0] = b, q[1] = (u16)(b + 1), q[2] = (u16)(b + 3), q[3] = b, q[4] = (u16)(b + 3), q[5] = (u16)(b + 2);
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
    if (!d || !(d->size > 0.01f)) return 0;
    const f32 nl = sqrtf(d->normal[0] * d->normal[0] + d->normal[1] * d->normal[1] + d->normal[2] * d->normal[2]);
    if (!(nl > 1e-3f)) return 0;
    u32 best = 0, oldest = 0xFFFFFFFFu;
    for (u32 i = 0; i < OSK_GFX_MAX_DECALS; i++) {
        if (!s_pool[i].seq) { best = i; break; }
        if (s_pool[i].seq < oldest) oldest = s_pool[i].seq, best = i;
    }
    Decal *o = &s_pool[best];
    o->d = *d;
    for (int a = 0; a < 3; a++) o->d.normal[a] /= nl;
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
    DecalVert *vb = (DecalVert *)gfx_frame_alloc(live * 4u * (u32)sizeof(DecalVert), 16);
    OskShMaterial *mb = (OskShMaterial *)gfx_frame_alloc(2u * sizeof(OskShMaterial), 16);
    if (!ib || !vb || !mb) return 0;
    if (ib != s_ib_mem.ptr) memcpy(ib, s_quad_ib, sizeof s_quad_ib);
    memset(mb, 0, 2u * sizeof *mb);
    for (int k = 0; k < 2; k++) { /* [0] textured, [1] soft round (no texture) */
        for (int a = 0; a < 3; a++) mb[k].v[OSK_M_POS_SCALE][a] = DECAL_RANGE / 32767.0f;
        mb[k].v[OSK_M_POS_BIAS][3] = 1.0f;
        mb[k].v[OSK_M_EMIT][3] = 1.0f;
        mb[k].v[OSK_M_PARAMS][0] = (f32)k;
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
        const f32 lim = DECAL_RANGE - o->d.size * 1.5f;
        if (fabsf(rel[0]) > lim || fabsf(rel[1]) > lim || fabsf(rel[2]) > lim) continue;
        order[nord++] = i;
    }
    for (u32 pass = 0; pass < nord && ndraw < DECAL_DRAWS; pass++) {
        /* next texture not yet emitted */
        OskGpuTexture t = 0;
        int found = 0;
        for (u32 k = 0; k < nord && !found; k++) {
            const OskGpuTexture tk = s_pool[order[k]].d.texture;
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
            /* tangent frame on the surface, rotated by angle */
            f32 ref[3] = {0.f, 0.f, 1.f};
            if (fabsf(n[2]) > 0.9f) ref[0] = 1.f, ref[2] = 0.f;
            f32 tu[3] = {ref[1] * n[2] - ref[2] * n[1], ref[2] * n[0] - ref[0] * n[2], ref[0] * n[1] - ref[1] * n[0]};
            const f32 tl = sqrtf(tu[0] * tu[0] + tu[1] * tu[1] + tu[2] * tu[2]);
            for (int a = 0; a < 3; a++) tu[a] /= tl;
            f32 tv[3] = {n[1] * tu[2] - n[2] * tu[1], n[2] * tu[0] - n[0] * tu[2], n[0] * tu[1] - n[1] * tu[0]};
            const f32 ca = cosf(o->d.angle), sa = sinf(o->d.angle);
            f32 ru[3], rv[3];
            for (int a = 0; a < 3; a++) {
                ru[a] = (tu[a] * ca + tv[a] * sa) * o->d.size;
                rv[a] = (tv[a] * ca - tu[a] * sa) * o->d.size;
            }
            f32 fade = 1.f;
            if (o->d.life > 0.f) {
                const f32 left = o->d.life - o->age, q = o->d.life * 0.25f;
                if (left < q) fade = left / q;
            }
            for (u32 c = 0; c < 4; c++) {
                const f32 su = (c & 1u) ? 1.f : -1.f, sv = (c & 2u) ? 1.f : -1.f;
                DecalVert *dv = &vb[nq * 4u + c];
                for (int a = 0; a < 3; a++) {
                    /* lifted off the surface by a hair as well as the depth bias */
                    const f32 p = o->d.pos[a] - v->cam_pos[a] + ru[a] * su + rv[a] * sv + n[a] * 0.4f;
                    dv->pos[a] = q16(p);
                    dv->nrm[a] = q8(n[a]);
                }
                dv->pos[3] = 0;
                dv->nrm[3] = 0;
                dv->uv[0] = (c & 1u) ? 0x3C00 : 0;
                dv->uv[1] = (c & 2u) ? 0 : 0x3C00;
                for (int k2 = 0; k2 < 3; k2++) dv->col[k2] = u8n(o->d.color[k2]);
                dv->col[3] = u8n(o->d.color[3] * fade);
            }
            nq++;
        }
        GfxSubDraw *d = &s_sub[ndraw++];
        memset(d, 0, sizeof *d);
        d->vb = vb + first * 4u;
        d->ib = ib;
        d->index_count = (nq - first) * 6u;
        d->vertex_count = (nq - first) * 4u;
        d->program = (s16)s_prog;
        d->program_pl = d->program_pal = -1;
        d->state = GFX_ST_NO_ZWRITE | GFX_ST_DECAL | GFX_ST_TWO_SIDED;
        d->diffuse = t;
        d->mat_ub = t ? &mb[0] : &mb[1];
        d->mat_slot = GFX_MAT_SLOT_NONE;
        d->sphere[3] = -1.0f;
    }
    return ndraw;
}
