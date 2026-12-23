/* engine/magic visuals: see magic_fx.h (Agent M1). */
#include "magic/magic_fx.h"

#include "core/frame.h"
#include "core/log.h"
#include "core/profile.h"

#include <math.h>
#include <string.h>

#define MAX_PARTICLES 192
#define MAX_CANDIDATES 256
#define MAX_BEAMS 256
#define FX_SMOKE_ID 254u

typedef struct Particle {
    f32 pos[3], vel[3];
    f32 age, life, size0, size1;
    u8 fx, dim, prio, live;
} Particle;

typedef struct Sprite {
    f32 pos[3];
    f32 size;            /* world radius */
    u8 fx, dim, prio, pad;
} Sprite;

typedef struct BeamSeg {
    f32 a[3], b[3];
    f32 half_w;          /* world half-width of ribbon */
    u8 kind, dim, pad[2]; /* kind: 0 shock core (white-lavender), 1 shock outer (violet), 2 heal golden ray */
} BeamSeg;

static struct {
    int ok;
    const OskGpuApi *gpu;
    OskMagicFxConfig cfg;
    OskGpuMesh mesh[OSK_MAGIC_FX_COUNT][2]; /* [family][0 full, 1 dim] */
    OskGpuMesh smoke_mesh[2];               /* alpha-blended billowing soot/ash smoke for dragon fire breath */
    OskGpuMesh bolt_mesh[3][2];             /* [kind][0 full, 1 dim]: tapered glowing ribbon for procedural lightning & rays */
    Particle part[MAX_PARTICLES];
    Sprite cand[MAX_CANDIDATES];
    u32 cand_n;
    BeamSeg beams[MAX_BEAMS];
    u32 beam_n;
    u32 rng;
    f32 t;
    OskMagicFxStats st;
} X;

/* core / rim colours (sRGB bytes; additive, so the rim alpha 0 fades the disc out) */
static const u8 kPal[OSK_MAGIC_FX_COUNT][2][4] = {
    {{0, 0, 0, 0}, {0, 0, 0, 0}},
    {{255, 205, 105, 255}, {255, 76, 10, 0}},    /* fire */
    {{220, 242, 255, 255}, {80, 170, 255, 0}},   /* frost */
    {{240, 232, 255, 255}, {125, 90, 255, 0}},   /* shock */
    {{255, 244, 196, 255}, {255, 192, 64, 0}},   /* heal */
    {{240, 248, 255, 255}, {140, 200, 255, 0}},  /* light */
    {{215, 225, 255, 150}, {150, 170, 220, 0}},  /* force (translucent wave) */
    {{210, 248, 255, 210}, {90, 200, 245, 0}},   /* ward (shimmering aqua-white) */
    {{210, 255, 225, 255}, {50, 220, 150, 0}},   /* alteration (emerald-mint, Oakflesh) */
    {{225, 170, 255, 255}, {110, 35, 215, 0}},   /* conjure (deep violet-magenta) */
    {{255, 200, 185, 255}, {235, 55, 45, 0}},    /* illusion (crimson-rose, Fury) */
    {{235, 190, 255, 255}, {140, 90, 255, 0}},   /* generic */
};

/* Ribbon palettes for procedural lightning & golden heal rays: [kind][0 core, 1 edge] */
static const u8 kBeamPal[3][2][4] = {
    {{255, 252, 255, 240}, {165, 145, 255, 0}},  /* 0: lightning white-blue crisp hot core */
    {{125, 95, 255, 165}, {65, 35, 215, 0}},     /* 1: lightning vivid electric blue-violet outer glow */
    {{255, 236, 155, 115}, {255, 185, 50, 0}},   /* 2: healing soft delicate golden light ray */
};

void osk_magic_fx_default_config(OskMagicFxConfig *c) {
    c->px_budget = 120000.f;
    c->max_sprite_px = 135.f;
    c->max_sprites = 96;
    c->viewport_h = 544.f;
}

static f32 frand(void) {
    X.rng = X.rng * 1664525u + 1013904223u;
    return (f32)(X.rng >> 8) / 16777216.f;
}

static u16 f32_to_half(f32 f) {
    u32 x;
    memcpy(&x, &f, 4);
    u32 s = (x >> 16) & 0x8000u, e = (x >> 23) & 0xFF, m = x & 0x7FFFFFu;
    if (e < 113) return (u16)s;
    if (e > 142) return (u16)(s | 0x7C00u);
    return (u16)(s | ((e - 112) << 10) | (m >> 13));
}

/* 9-vertex disc in the local XZ plane (normal +Y), radius 1. additive=1 -> SRC_ALPHA/ONE, 0 -> SRC_ALPHA/INV_SRC_ALPHA. */
static OskGpuMesh make_disc_ex(const u8 core[4], const u8 rim[4], f32 alpha, int additive) {
    const u32 nv = 9, ni = 24;
    const u32 sub_off = 112, mat_off = 160, vtx_off = 272, idx_off = 464, size = 512;
    void *cookie = NULL;
    u8 *p = (u8 *)X.gpu->mesh_alloc(X.gpu->user, size, &cookie);
    if (!p) return 0;
    memset(p, 0, size);
    OskMeshHeader *h = (OskMeshHeader *)p;
    h->magic = OSK_MESH_MAGIC;
    h->version = OSK_MESH_VERSION;
    h->vertex_format = OSK_VF_STATIC;
    h->vertex_count = nv;
    h->index_count = ni;
    h->submesh_count = 1;
    h->material_count = 1;
    h->vertex_stride = 20;
    for (int i = 0; i < 3; i++) {
        h->bounds_min[i] = -1.f, h->bounds_max[i] = 1.f;
        h->pos_scale[i] = 1.f / 32767.f, h->pos_bias[i] = 0.f;
    }
    h->sphere[3] = 1.f;
    h->submesh_offset = sub_off, h->material_offset = mat_off, h->vertex_offset = vtx_off, h->index_offset = idx_off;
    OskSubmesh *sm = (OskSubmesh *)(p + sub_off);
    sm->vertex_count = nv;
    sm->index_count = ni;
    sm->sphere[3] = 1.f;
    OskMaterial *mt = (OskMaterial *)(p + mat_off);
    mt->flags = OSK_MAT_EFFECT | OSK_MAT_ALPHA_BLEND | OSK_MAT_VERTEX_COLOR | OSK_MAT_VERTEX_ALPHA | OSK_MAT_NO_ZWRITE |
                OSK_MAT_TWO_SIDED;
    mt->shader_class = OSK_SHADER_EFFECT;
    mt->blend_src = 6; /* SRC_ALPHA */
    mt->blend_dst = additive ? 0 : 7; /* 0 = ONE (additive), 7 = INV_SRC_ALPHA (smoke) */
    mt->uv_scale[0] = mt->uv_scale[1] = 1.f;
    mt->emissive[0] = mt->emissive[1] = mt->emissive[2] = 1.f;
    mt->emissive[3] = 1.f;
    mt->alpha = alpha;
    u8 *v = p + vtx_off;
    for (u32 i = 0; i < nv; i++, v += 20) {
        f32 x = 0.f, z = 0.f;
        if (i) {
            f32 a = (f32)(i - 1) * (6.2831853f / 8.f);
            x = cosf(a), z = sinf(a);
        }
        s16 q[4] = {(s16)lrintf(x * 32767.f), 0, (s16)lrintf(z * 32767.f), 0};
        memcpy(v, q, 8);
        s8 n[4] = {0, 127, 0, 0};
        memcpy(v + 8, n, 4);
        u16 uv[2] = {f32_to_half(0.5f + 0.5f * x), f32_to_half(0.5f + 0.5f * z)};
        memcpy(v + 12, uv, 4);
        memcpy(v + 16, i ? rim : core, 4);
    }
    u16 *ix = (u16 *)(p + idx_off);
    for (u32 i = 0; i < 8; i++) {
        ix[i * 3 + 0] = 0;
        ix[i * 3 + 1] = (u16)(1 + i);
        ix[i * 3 + 2] = (u16)(1 + (i + 1) % 8);
    }
    OskMaterialTextures tex;
    memset(&tex, 0, sizeof tex);
    return X.gpu->mesh_create(X.gpu->user, cookie, &tex);
}

/* Glowing ribbon strip in the local XZ plane (normal +Y): X in [-1, 1] width (bright core at X=0, alpha 0 at edges),
 * Z in [0, 1] along the segment from A to B.
 * taper_ends == 0: 6-vertex uniform segment for chained jagged lightning arcs.
 * taper_ends == 1: 9-vertex soft feathered ray (soft root, full inner body, tapered zero-alpha tip — zero blunt edge). */
static OskGpuMesh make_ribbon_ex(const u8 core[4], const u8 edge[4], f32 alpha, int taper_ends) {
    const u32 nv = taper_ends ? 9u : 6u, ni = taper_ends ? 24u : 12u;
    const u32 sub_off = 112, mat_off = 160, vtx_off = 272;
    const u32 idx_off = (vtx_off + nv * 20u + 3u) & ~3u;
    const u32 size = (idx_off + ni * 2u + 15u) & ~15u;
    void *cookie = NULL;
    u8 *p = (u8 *)X.gpu->mesh_alloc(X.gpu->user, size, &cookie);
    if (!p) return 0;
    memset(p, 0, size);
    OskMeshHeader *h = (OskMeshHeader *)p;
    h->magic = OSK_MESH_MAGIC;
    h->version = OSK_MESH_VERSION;
    h->vertex_format = OSK_VF_STATIC;
    h->vertex_count = nv;
    h->index_count = ni;
    h->submesh_count = 1;
    h->material_count = 1;
    h->vertex_stride = 20;
    h->bounds_min[0] = -1.f, h->bounds_max[0] = 1.f;
    h->bounds_min[1] = -0.1f, h->bounds_max[1] = 0.1f;
    h->bounds_min[2] = 0.f, h->bounds_max[2] = 1.f;
    for (int i = 0; i < 3; i++) h->pos_scale[i] = 1.f / 32767.f, h->pos_bias[i] = 0.f;
    h->sphere[2] = 0.5f, h->sphere[3] = 1.2f;
    h->submesh_offset = sub_off, h->material_offset = mat_off, h->vertex_offset = vtx_off, h->index_offset = idx_off;
    OskSubmesh *sm = (OskSubmesh *)(p + sub_off);
    sm->vertex_count = nv;
    sm->index_count = ni;
    sm->sphere[2] = 0.5f, sm->sphere[3] = 1.2f;
    OskMaterial *mt = (OskMaterial *)(p + mat_off);
    mt->flags = OSK_MAT_EFFECT | OSK_MAT_ALPHA_BLEND | OSK_MAT_VERTEX_COLOR | OSK_MAT_VERTEX_ALPHA | OSK_MAT_NO_ZWRITE |
                OSK_MAT_TWO_SIDED;
    mt->shader_class = OSK_SHADER_EFFECT;
    mt->blend_src = 6; /* SRC_ALPHA */
    mt->blend_dst = 0; /* ONE (additive) */
    mt->uv_scale[0] = mt->uv_scale[1] = 1.f;
    mt->emissive[0] = mt->emissive[1] = mt->emissive[2] = mt->emissive[3] = 1.f;
    mt->alpha = alpha;
    u8 *v = p + vtx_off;
    if (taper_ends) {
        static const f32 vx[9] = {-0.55f, 0.f, 0.55f, -1.f, 0.f, 1.f, -0.15f, 0.f, 0.15f};
        static const f32 vz[9] = {0.f, 0.f, 0.f, 0.28f, 0.28f, 0.28f, 1.f, 1.f, 1.f};
        const u8 root_c[4] = {core[0], core[1], core[2], (u8)((u32)core[3] * 35u / 100u)};
        const u8 tip_c[4] = {core[0], core[1], core[2], 0};
        for (u32 i = 0; i < nv; i++, v += 20) {
            s16 q[4] = {(s16)lrintf(vx[i] * 32767.f), 0, (s16)lrintf(vz[i] * 32767.f), 0};
            memcpy(v, q, 8);
            s8 n[4] = {0, 127, 0, 0};
            memcpy(v + 8, n, 4);
            u16 uv[2] = {f32_to_half(0.5f + 0.5f * vx[i]), f32_to_half(vz[i])};
            memcpy(v + 12, uv, 4);
            const u8 *col = edge;
            if (i == 1) col = root_c;
            else if (i == 4) col = core;
            else if (i == 7) col = tip_c;
            memcpy(v + 16, col, 4);
        }
        static const u16 kIdx9[24] = {0, 1, 4, 0, 4, 3, 1, 2, 5, 1, 5, 4,
                                      3, 4, 7, 3, 7, 6, 4, 5, 8, 4, 8, 7};
        memcpy(p + idx_off, kIdx9, sizeof kIdx9);
    } else {
        static const f32 vx[6] = {-1.f, 0.f, 1.f, -1.f, 0.f, 1.f};
        static const f32 vz[6] = {0.f, 0.f, 0.f, 1.f, 1.f, 1.f};
        for (u32 i = 0; i < nv; i++, v += 20) {
            s16 q[4] = {(s16)lrintf(vx[i] * 32767.f), 0, (s16)lrintf(vz[i] * 32767.f), 0};
            memcpy(v, q, 8);
            s8 n[4] = {0, 127, 0, 0};
            memcpy(v + 8, n, 4);
            u16 uv[2] = {f32_to_half(0.5f + 0.5f * vx[i]), f32_to_half(vz[i])};
            memcpy(v + 12, uv, 4);
            memcpy(v + 16, (i == 1 || i == 4) ? core : edge, 4);
        }
        static const u16 kIdx6[12] = {0, 1, 4, 0, 4, 3, 1, 2, 5, 1, 5, 4};
        memcpy(p + idx_off, kIdx6, sizeof kIdx6);
    }
    OskMaterialTextures tex;
    memset(&tex, 0, sizeof tex);
    return X.gpu->mesh_create(X.gpu->user, cookie, &tex);
}

OskResult osk_magic_fx_init(const OskGpuApi *gpu, const OskMagicFxConfig *cfg) {
    memset(&X, 0, sizeof X);
    if (cfg) X.cfg = *cfg;
    else osk_magic_fx_default_config(&X.cfg);
    X.gpu = gpu;
    X.rng = 0x4D31u;
    if (gpu && gpu->mesh_alloc && gpu->mesh_create) {
        for (int f = 1; f < OSK_MAGIC_FX_COUNT; f++)
            for (int d = 0; d < 2; d++) {
                X.mesh[f][d] = make_disc_ex(kPal[f][0], kPal[f][1], d ? 0.38f : 1.f, 1);
                if (X.mesh[f][d]) X.st.meshes++;
            }
        static const u8 kSmokeCore[4] = {28, 22, 18, 175}, kSmokeRim[4] = {16, 12, 10, 0};
        X.smoke_mesh[0] = make_disc_ex(kSmokeCore, kSmokeRim, 0.85f, 0);
        X.smoke_mesh[1] = make_disc_ex(kSmokeCore, kSmokeRim, 0.42f, 0);
        for (int k = 0; k < 3; k++)
            for (int d = 0; d < 2; d++) {
                X.bolt_mesh[k][d] = make_ribbon_ex(kBeamPal[k][0], kBeamPal[k][1], d ? 0.45f : 1.f, k == 2);
                if (X.bolt_mesh[k][d]) X.st.meshes++;
            }
    }
    X.ok = 1;
    OSK_LOGI("magic fx: %u glow/bolt meshes, budget %.0f px^2, sprite cap %.0f px, %u draws", X.st.meshes,
             (double)X.cfg.px_budget, (double)X.cfg.max_sprite_px, X.cfg.max_sprites);
    return OSK_OK;
}

void osk_magic_fx_shutdown(void) {
    if (X.gpu && X.gpu->mesh_destroy) {
        for (int f = 0; f < OSK_MAGIC_FX_COUNT; f++)
            for (int d = 0; d < 2; d++)
                if (X.mesh[f][d]) X.gpu->mesh_destroy(X.gpu->user, X.mesh[f][d]);
        for (int d = 0; d < 2; d++)
            if (X.smoke_mesh[d]) X.gpu->mesh_destroy(X.gpu->user, X.smoke_mesh[d]);
        for (int k = 0; k < 3; k++)
            for (int d = 0; d < 2; d++)
                if (X.bolt_mesh[k][d]) X.gpu->mesh_destroy(X.gpu->user, X.bolt_mesh[k][d]);
    }
    memset(&X, 0, sizeof X);
}

static void cand(const f32 p[3], f32 size, u8 fx, u8 dim, u8 prio) {
    if (X.cand_n >= MAX_CANDIDATES || !fx) return;
    Sprite *s = &X.cand[X.cand_n++];
    memcpy(s->pos, p, sizeof s->pos);
    s->size = size, s->fx = fx, s->dim = dim, s->prio = prio;
}

static void push_beam(const f32 a[3], const f32 b[3], f32 half_w, u8 kind, u8 dim) {
    if (X.beam_n >= MAX_BEAMS) return;
    BeamSeg *s = &X.beams[X.beam_n++];
    memcpy(s->a, a, sizeof s->a);
    memcpy(s->b, b, sizeof s->b);
    s->half_w = half_w, s->kind = kind, s->dim = dim;
}

static f32 hash_snorm(u32 seed) {
    seed ^= seed >> 16;
    seed *= 0x7feb352du;
    seed ^= seed >> 15;
    seed *= 0x846ca68bu;
    seed ^= seed >> 16;
    return (f32)(seed & 0xFFFFu) * (2.f / 65535.f) - 1.f;
}

static void basis_from_dir(const f32 dir[3], f32 u[3], f32 v[3]) {
    f32 h[3] = {0.f, 0.f, 1.f};
    if (fabsf(dir[2]) > 0.9f) h[0] = 1.f, h[2] = 0.f;
    u[0] = dir[1] * h[2] - dir[2] * h[1];
    u[1] = dir[2] * h[0] - dir[0] * h[2];
    u[2] = dir[0] * h[1] - dir[1] * h[0];
    f32 l = sqrtf(u[0] * u[0] + u[1] * u[1] + u[2] * u[2]);
    if (l > 1e-5f) u[0] /= l, u[1] /= l, u[2] /= l;
    else u[0] = 1.f, u[1] = u[2] = 0.f;
    v[0] = dir[1] * u[2] - dir[2] * u[1];
    v[1] = dir[2] * u[0] - dir[0] * u[2];
    v[2] = dir[0] * u[1] - dir[1] * u[0];
}

/* Skyrim BSProceduralLightningController-style jagged branching electric arc from origin along dir for len units. */
static void emit_lightning_bolt(const f32 origin[3], const f32 dir[3], f32 len, int strands, f32 jitter_scale,
                                f32 core_w, f32 glow_w, u32 salt, u8 dim) {
    if (len < 1.f || strands <= 0) return;
    f32 u[3], v[3];
    basis_from_dir(dir, u, v);
    const u32 tick = (u32)(X.t * 24.f); /* crackles ~24 Hz like Skyrim's mutation rate */
    const int segs = len > 120.f ? 9 : 5;
    for (int st = 0; st < strands; st++) {
        f32 prev[3] = {origin[0], origin[1], origin[2]};
        const u32 sseed = tick * 2654435761u + (u32)st * 1597334677u + salt * 3812015801u;
        for (int i = 1; i <= segs; i++) {
            const f32 frac = (f32)i / (f32)segs;
            /* zero offset at start and smaller at end so bolt anchors cleanly at palm and target */
            const f32 env = sinf(frac * 3.14159265f) * (st == 0 ? 1.f : 1.35f);
            const f32 amp = jitter_scale * env;
            const f32 ju = hash_snorm(sseed + (u32)i * 73u) * amp;
            const f32 jv = hash_snorm(sseed + (u32)i * 197u + 17u) * amp;
            f32 cur[3];
            for (int k = 0; k < 3; k++)
                cur[k] = origin[k] + dir[k] * (len * frac) + u[k] * ju + v[k] * jv;
            const f32 w_core = core_w * (st == 0 ? 1.f : 0.7f);
            const f32 w_glow = glow_w * (st == 0 ? 1.f : 0.8f);
            push_beam(prev, cur, w_glow, 1, dim);
            push_beam(prev, cur, w_core, 0, dim);
            /* side fork branch on middle segments of primary strands */
            if (st < 2 && i >= 2 && i <= segs - 2 && ((sseed + (u32)i * 31u) & 3u) == 0u) {
                f32 fu = hash_snorm(sseed + (u32)i * 313u) * amp * 1.4f;
                f32 fv = hash_snorm(sseed + (u32)i * 419u) * amp * 1.4f;
                f32 mid[3], tip[3];
                const f32 flen = len * 0.14f;
                for (int k = 0; k < 3; k++) {
                    mid[k] = cur[k] + dir[k] * (flen * 0.5f) + u[k] * (fu * 0.6f) + v[k] * (fv * 0.6f);
                    tip[k] = cur[k] + dir[k] * flen + u[k] * fu + v[k] * fv;
                }
                push_beam(cur, mid, w_glow * 0.6f, 1, 1);
                push_beam(cur, mid, w_core * 0.55f, 0, dim);
                push_beam(mid, tip, w_core * 0.35f, 0, 1);
            }
            memcpy(prev, cur, sizeof prev);
        }
    }
}

/* Razor-thin 8-segment jagged electric fingertip crackles dancing around a Shock hand (matches Skyrim LE). */
static void emit_shock_hand_arcs(const f32 center[3], f32 radius, int count, u32 salt) {
    const u32 tick = (u32)(X.t * 22.f);
    for (int a = 0; a < count; a++) {
        const u32 s = tick * 2246822519u + (u32)a * 3266489917u + salt * 668265263u;
        const f32 ang0 = hash_snorm(s + 11u) * 3.14159265f;
        const f32 span = 1.3f + 0.7f * fabsf(hash_snorm(s + 19u));
        const f32 tilt = hash_snorm(s + 29u) * 1.35f;
        const f32 ct = cosf(tilt), st = sinf(tilt);
        const int segs = 7;
        f32 prev[3] = {center[0], center[1], center[2]};
        for (int i = 0; i <= segs; i++) {
            const f32 frac = (f32)i / (f32)segs;
            const f32 ang = ang0 + frac * span;
            const f32 r = radius * (0.35f + 0.45f * sinf(frac * 3.14159265f));
            const f32 env = sinf(frac * 3.14159265f);
            const f32 jx = hash_snorm(s + (u32)i * 47u + 3u) * radius * 0.36f * env;
            const f32 jy = hash_snorm(s + (u32)i * 83u + 7u) * radius * 0.36f * env;
            const f32 jz = hash_snorm(s + (u32)i * 127u + 13u) * radius * 0.36f * env;
            const f32 cx = cosf(ang) * r, sy = sinf(ang) * r;
            f32 cur[3] = {center[0] + cx + jx, center[1] + sy * ct + jy, center[2] + sy * st + jz};
            if (i > 0) {
                push_beam(prev, cur, 0.38f, 1, 1);
                push_beam(prev, cur, 0.13f, 0, 0);
            }
            memcpy(prev, cur, sizeof prev);
        }
    }
}

/* Delicate wispy golden sun-ray shafts radiating around a raised Healing hand (complement to HealFXHand01). */
static void emit_heal_rays(const f32 center[3], const f32 dir[3], f32 radius, int count, u32 salt) {
    f32 u[3], v[3];
    basis_from_dir(dir, u, v);
    const f32 spin = X.t * 0.45f + (f32)salt * 1.1f;
    for (int i = 0; i < count; i++) {
        const f32 ang = spin + (f32)i * (6.2831853f / (f32)count);
        const f32 ca = cosf(ang), sa = sinf(ang);
        const f32 len = radius * (0.70f + 0.35f * sinf(X.t * 4.5f + (f32)i * 2.1f));
        f32 tip[3];
        for (int k = 0; k < 3; k++) tip[k] = center[k] + (u[k] * ca + v[k] * sa) * len;
        push_beam(center, tip, 1.15f, 2, (u8)(i & 1));
    }
}

static void emit(const f32 p[3], const f32 v[3], f32 life, f32 s0, f32 s1, u8 fx, u8 dim, u8 prio) {
    Particle *q = NULL;
    for (u32 i = 0; i < MAX_PARTICLES && !q; i++)
        if (!X.part[i].live) q = &X.part[i];
    if (!q) return; /* pool full: drop (budget) */
    memcpy(q->pos, p, sizeof q->pos);
    memcpy(q->vel, v, sizeof q->vel);
    q->age = 0.f, q->life = life, q->size0 = s0, q->size1 = s1;
    q->fx = fx, q->dim = dim, q->prio = prio, q->live = 1;
}

void osk_magic_fx_update(const OskMagic *m, f32 dt) {
    if (!X.ok) return;
    X.t += dt;
    X.cand_n = 0;
    X.beam_n = 0;
    /* pooled particles */
    u32 live = 0;
    for (u32 i = 0; i < MAX_PARTICLES; i++) {
        Particle *q = &X.part[i];
        if (!q->live) continue;
        q->age += dt;
        if (q->age >= q->life) { q->live = 0; continue; }
        for (int k = 0; k < 3; k++) q->pos[k] += q->vel[k] * dt;
        f32 u = q->age / q->life;
        cand(q->pos, q->size0 + (q->size1 - q->size0) * u, q->fx, (u8)(q->dim || u > 0.6f), q->prio);
        live++;
    }
    X.st.particles = live;
    if (!m) return;
    /* Fire-and-forget beam release flashes (Lightning Bolt / Chain Lightning) */
    for (int h = 0; h < OSK_MAGIC_HANDS; h++) {
        const OskMagicCaster *c = &m->hand[h];
        if (c->beam_flash_t > 0.f && c->beam_flash_len > 1.f) {
            const f32 k = c->beam_flash_t / 0.22f;
            const int dual = c->beam_flash_dual != 0;
            emit_lightning_bolt(c->beam_flash_origin, c->beam_flash_dir, c->beam_flash_len, dual ? 4 : 3,
                                dual ? 20.f : 15.f, (dual ? 1.0f : 0.70f) * (0.5f + 0.5f * k),
                                (dual ? 3.2f : 2.3f) * (0.5f + 0.5f * k), (u32)(h + 17), (u8)(k < 0.4f));
            cand(c->beam_flash_origin, (dual ? 6.f : 4.5f) * k, OSK_MAGIC_FX_SHOCK, 0, 0);
        }
    }
    /* Dual-cast combined energy core & converged beam (Flames/Sparks/Frostbite/Firebolt/Ice Spike/etc.) */
    if (osk_magic_converged(m)) {
        const OskMagicSpell *s = m->hand[0].spell;
        const u8 st = m->hand[0].state;
        const u8 fx = s->fx ? s->fx : OSK_MAGIC_FX_GENERIC;
        const int art = (s->art & OSK_MAGIC_ART_ON) != 0;
        const f32 pulse = 1.f + 0.14f * sinf(X.t * 15.f);
        if (st == OSK_MAGIC_ST_CHARGING || st == OSK_MAGIC_ST_READY) {
            f32 ch = st == OSK_MAGIC_ST_CHARGING && s->charge_time > 0.f ? m->hand[0].t / s->charge_time : 1.f;
            if (ch > 1.f) ch = 1.f;
            if (!art) {
                cand(m->dual_origin, (4.5f + 5.5f * ch) * pulse, fx, 0, 0);
                cand(m->dual_origin, (8.5f + 7.0f * ch) * pulse, fx, 1, 1);
            }
            if (fx == OSK_MAGIC_FX_SHOCK) emit_shock_hand_arcs(m->dual_origin, 8.f + 6.f * ch, 4, 99u);
        } else if (st == OSK_MAGIC_ST_CASTING && (s->proj.type & OSK_PROJ_BEAM)) {
            f32 len = m->hand[0].stream_len > 1.f ? m->hand[0].stream_len : (s->proj.range > 0.f ? s->proj.range : 900.f);
            emit_lightning_bolt(m->dual_origin, m->dual_dir, len, 4, 18.f, 0.70f, 2.4f, 55u, 0);
            emit_shock_hand_arcs(m->dual_origin, 9.f, 4, 77u);
            if (!art) cand(m->dual_origin, 3.8f * pulse, OSK_MAGIC_FX_SHOCK, 1, 0);
        }
    }
    /* hands */
    for (int h = 0; h < OSK_MAGIC_HANDS; h++) {
        const OskMagicCaster *c = &m->hand[h];
        if (!c->spell || !c->spell->fx) continue;
        const OskMagicSpell *s = c->spell;
        const u8 fx = s->fx;
        const int art = (s->art & OSK_MAGIC_ART_ON) != 0;
        const f32 pulse = 1.f + 0.15f * sinf(X.t * 13.f + (f32)h);
        /* Crackling finger arcs on Shock spells (Sparks / Lightning Bolt) even when ShockHandEffects.nif is active */
        if (fx == OSK_MAGIC_FX_SHOCK && (m->ready || c->state != OSK_MAGIC_ST_IDLE)) {
            const int active = c->state == OSK_MAGIC_ST_CHARGING || c->state == OSK_MAGIC_ST_READY || c->state == OSK_MAGIC_ST_CASTING;
            if (!(osk_magic_converged(m) && active)) {
                emit_shock_hand_arcs(c->origin, active ? 10.f : 6.f, active ? 3 : 2, (u32)(h * 13 + 3));
            }
        }
        /* Healing: Skyrim's HealFXHand01 + HealConTargetFX01 (with BSStripParticleSystem ribbons) provide the real
         * textured golden glow, lightRays, and ascending wisps; add only delicate rising sparkles when NIF art is
         * mounted (no rigid spinning spoke wheel!), and soft tapered golden rays only as a no-art fallback. */
        if (fx == OSK_MAGIC_FX_HEAL && c->state == OSK_MAGIC_ST_CASTING) {
            if (!art) emit_heal_rays(c->origin, c->dir, 18.f, 6, (u32)(h + 1));
            if (frand() < dt * 14.f) {
                const f32 ang = frand() * 6.2831853f;
                const f32 rad = 4.f + 12.f * frand();
                f32 p[3] = {c->origin[0] + cosf(ang) * rad, c->origin[1] + sinf(ang) * rad, c->origin[2] - 8.f + 6.f * frand()};
                f32 v[3] = {-sinf(ang) * 8.f, cosf(ang) * 8.f, 26.f + 18.f * frand()};
                emit(p, v, 0.65f, 1.15f, 0.25f, fx, 1, 3);
            }
        }
        /* Fallback-only glow accents when NIF art is NOT mounted (avoid washing out real Skyrim NIF models with flat discs) */
        if (!art && fx == OSK_MAGIC_FX_WARD && c->state == OSK_MAGIC_ST_CASTING) {
            const f32 ramp = c->t < 0.35f ? c->t / 0.35f : 1.f;
            cand(c->origin, (3.5f + 2.5f * ramp) * pulse, OSK_MAGIC_FX_WARD, 1, 0);
        }
        if (!art && !c->dual && (c->state == OSK_MAGIC_ST_CHARGING || c->state == OSK_MAGIC_ST_READY)) {
            f32 ch = c->state == OSK_MAGIC_ST_CHARGING && s->charge_time > 0.f ? c->t / s->charge_time : 1.f;
            if (ch > 1.f) ch = 1.f;
            cand(c->origin, (3.2f + 3.8f * ch) * pulse, fx, 0, 0);
            cand(c->origin, (5.5f + 5.5f * ch) * pulse, fx, 1, 1);
        }
        /* Continuous beam spell (Sparks): procedural branching jagged lightning bolt(s) */
        if (c->state == OSK_MAGIC_ST_CASTING && (s->proj.type & OSK_PROJ_BEAM)) {
            if (!c->dual) { /* dual beam was already emitted once from dual_origin above */
                f32 len = c->stream_len > 1.f ? c->stream_len : (s->proj.range > 0.f ? s->proj.range : 900.f);
                emit_lightning_bolt(c->origin, c->dir, len, 3, 14.f, 0.48f, 1.7f, (u32)(h * 29 + 7), 0);
                cand(c->origin, 3.0f * pulse, OSK_MAGIC_FX_SHOCK, 1, 0);
            }
            continue;
        }
        if (art) continue; /* the app draws the game's own NIF models for idle/stream/missile */
        if (c->state == OSK_MAGIC_ST_IDLE) { /* readied spell: faint glow in the hand only while raised */
            if (m->ready) cand(c->origin, 3.5f * pulse, fx, 1, 0);
            continue;
        }
        if (c->state != OSK_MAGIC_ST_CASTING) continue;
        if (s->delivery == OSK_DELIVERY_SELF) continue;
        f32 len = c->stream_len > 0.f ? c->stream_len : (s->proj.range > 0.f ? s->proj.range : 600.f);
        { /* flames (and contact) fallback when art is absent */
            f32 speed = s->proj.speed > 0.f ? s->proj.speed : 900.f;
            f32 life = len / speed;
            if (life < 0.08f) life = 0.08f;
            int k = (int)(dt * 40.f + frand());
            for (int i = 0; i < k; i++) {
                f32 v[3] = {c->dir[0] * speed + (frand() - 0.5f) * 90.f, c->dir[1] * speed + (frand() - 0.5f) * 90.f,
                            c->dir[2] * speed + (frand() - 0.5f) * 90.f + 30.f};
                emit(c->origin, v, life, 4.f, 22.f, fx, 0, 2);
            }
        }
    }
    /* what NPCs cast: the beam of a held spell, a bolt just let go (the rest is the app's models) */
    for (u32 i = 0; i < OSK_MAGIC_MAX_NPC; i++) {
        const OskMagicNpcCast *c = &m->npc[i];
        if (!c->live || !c->spell || c->spell->delivery == OSK_DELIVERY_SELF || !(c->spell->proj.type & OSK_PROJ_BEAM)) continue;
        emit_lightning_bolt(c->origin, c->dir, c->stream_len > 1.f ? c->stream_len : c->spell->proj.range, 3, 14.f, 0.48f, 1.7f, i * 31u + 101u, 0);
    }
    for (u32 i = 0; i < OSK_MAGIC_NPC_FLASH; i++) {
        const f32 k = m->npc_flash[i].t / OSK_MAGIC_FLASH_S;
        if (k > 0.f)
            emit_lightning_bolt(m->npc_flash[i].origin, m->npc_flash[i].dir, m->npc_flash[i].len, 3, 15.f, 0.70f * (0.5f + 0.5f * k),
                                2.3f * (0.5f + 0.5f * k), i * 37u + 211u, (u8)(k < 0.4f));
    }
    /* projectiles and shout waves */
    for (u32 i = 0; i < OSK_MAGIC_MAX_PROJ; i++) {
        const OskMagicProjectile *p = &m->proj[i];
        if (!p->live || (p->spell && (p->spell->art & OSK_MAGIC_ART_ON))) continue;
        if (p->kind == 0) {
            cand(p->pos, 10.f, p->fx, 0, 1);
            for (int k = 1; k <= 2; k++) {
                f32 b[3] = {p->pos[0] - p->dir[0] * 18.f * k, p->pos[1] - p->dir[1] * 18.f * k, p->pos[2] - p->dir[2] * 18.f * k};
                cand(b, 9.f - 2.5f * k, p->fx, 1, 2);
            }
        } else { /* ring at the wave front */
            f32 half = (p->spell->proj.cone_spread > 0.f ? p->spell->proj.cone_spread : 15.f) * 0.0174533f;
            f32 r = p->travelled * tanf(half);
            f32 side[3] = {p->dir[1], -p->dir[0], 0.f};
            f32 sl = sqrtf(side[0] * side[0] + side[1] * side[1]);
            if (sl < 1e-4f) side[0] = 1.f, side[1] = 0.f, sl = 1.f;
            side[0] /= sl, side[1] /= sl;
            f32 fade = 1.f - p->travelled / (p->range > 0.f ? p->range : 1000.f);
            for (int k = 0; k < 6; k++) {
                f32 a = (f32)k * (6.2831853f / 6.f);
                f32 cs = cosf(a) * r, sn = sinf(a) * r;
                f32 q[3] = {p->pos[0] + side[0] * cs, p->pos[1] + side[1] * cs, p->pos[2] + sn};
                cand(q, 14.f + 22.f * (1.f - fade), p->fx, fade < 0.5f, 1);
            }
        }
    }
    /* ground hazards (walls, Blizzard): a few licks a second from each, when the game's model is not there */
    for (u32 i = 0; m->hazard_n && i < OSK_MAGIC_MAX_HAZARDS; i++) {
        const OskMagicHazard *z = &m->hazard[i];
        if (!z->live || z->art || frand() > dt * 9.f) continue;
        const f32 a = frand() * 6.2831853f, r = sqrtf(frand()) * z->radius * 0.7f;
        const f32 p[3] = {z->pos[0] + cosf(a) * r, z->pos[1] + sinf(a) * r, z->pos[2] + 6.f};
        const f32 v[3] = {(frand() - 0.5f) * 20.f, (frand() - 0.5f) * 20.f, 55.f + 45.f * frand()};
        emit(p, v, 0.55f, 13.f, 4.f, z->fx ? z->fx : (u8)OSK_MAGIC_FX_GENERIC, frand() < 0.5f, 2);
    }
    /* Candlelight orb */
    for (u32 i = 0; i < OSK_MAGIC_MAX_ACTIVE; i++) {
        const OskMagicActive *a = &m->active[i];
        if (a->remaining > 0.f && a->kind == OSK_MAGIC_ACT_LIGHT && a->target == 0 && m->light_pos[2] > -1e8f) {
            cand(m->light_pos, 4.f, OSK_MAGIC_FX_LIGHT, 0, 1);
            cand(m->light_pos, 10.f + sinf(X.t * 3.f), OSK_MAGIC_FX_LIGHT, 1, 3);
            break;
        }
    }
    /* impact & self-release bursts */
    for (int f = 1; f < OSK_MAGIC_FX_COUNT; f++) {
        if (!m->flash[f]) continue;
        const int cnt = (f == OSK_MAGIC_FX_ALTERATION || f == OSK_MAGIC_FX_LIGHT) ? 14 : 6;
        for (int k = 0; k < cnt; k++) {
            const f32 ang = (f32)k * (6.2831853f / (f32)cnt) + frand() * 0.3f;
            const f32 sp = (f == OSK_MAGIC_FX_ALTERATION || f == OSK_MAGIC_FX_LIGHT) ? (55.f + 75.f * frand()) : 160.f;
            f32 v[3] = {(f == OSK_MAGIC_FX_ALTERATION || f == OSK_MAGIC_FX_LIGHT) ? cosf(ang) * sp : (frand() - 0.5f) * 260.f,
                        (f == OSK_MAGIC_FX_ALTERATION || f == OSK_MAGIC_FX_LIGHT) ? sinf(ang) * sp : (frand() - 0.5f) * 260.f,
                        (frand() - 0.2f) * (f == OSK_MAGIC_FX_ALTERATION ? 140.f : 200.f)};
            emit(m->flash_pos[f], v, 0.40f, f == OSK_MAGIC_FX_ALTERATION ? 6.5f : 8.f, 2.f, (u8)f, k > cnt / 2, 1);
        }
    }
}

void osk_magic_fx_dragon_breath(const f32 origin[3], const f32 dir[3], f32 intensity) {
    if (!X.ok || !origin || !dir || intensity <= 0.01f) return;
    /* Layered Skyrim-style dragon fire stream: hot yellow-orange core jets + wide outer flames + billowing dark smoke. */
    const f32 spd = 1050.f;
    for (int i = 0; i < 4; i++) {
        const f32 spread = (i < 2) ? 140.f : 260.f;
        f32 p[3] = {origin[0] + dir[0] * (15.f * (f32)i), origin[1] + dir[1] * (15.f * (f32)i),
                    origin[2] + dir[2] * (15.f * (f32)i)};
        f32 v[3] = {dir[0] * spd + (frand() - 0.5f) * spread,
                    dir[1] * spd + (frand() - 0.5f) * spread,
                    dir[2] * spd + (frand() - 0.5f) * spread + 55.f};
        emit(p, v, 0.55f + 0.35f * frand(), 24.f * intensity, (95.f + 45.f * frand()) * intensity,
             OSK_MAGIC_FX_FIRE, (u8)(i >= 2), 1);
    }
    /* Billowing rising dark ash/smoke clouds enveloping the outer flame plume */
    for (int i = 0; i < 2; i++) {
        f32 p[3] = {origin[0] + dir[0] * 60.f + (frand() - 0.5f) * 35.f,
                    origin[1] + dir[1] * 60.f + (frand() - 0.5f) * 35.f,
                    origin[2] + dir[2] * 60.f + (frand() - 0.5f) * 35.f};
        f32 v[3] = {dir[0] * (spd * 0.65f) + (frand() - 0.5f) * 280.f,
                    dir[1] * (spd * 0.65f) + (frand() - 0.5f) * 280.f,
                    dir[2] * (spd * 0.65f) + 120.f + 90.f * frand()};
        emit(p, v, 0.95f + 0.55f * frand(), 42.f * intensity, 150.f * intensity, (u8)FX_SMOKE_ID, (u8)i, 2);
    }
}

static u64 sort_key(f32 dist, const OskFrameView *v) {
    f32 range = v->z_far > v->z_near ? v->z_far - v->z_near : 1.f;
    f32 t = (dist - v->z_near) / range;
    t = t < 0.f ? 0.f : t > 1.f ? 1.f : t;
    u32 d = 0xFFFFFFu - (u32)(t * 16777215.f); /* back to front */
    return ((u64)OSK_PASS_TRANSLUCENT << OSK_SORT_PASS_SHIFT) | (u64)d;
}

u32 osk_magic_fx_build_draws(const OskFrameView *v, OskDrawList *out) {
    u64 t0 = osk_time_us();
    X.st.sprites = X.st.draws = X.st.tris = X.st.dropped_budget = X.st.shrunk = 0;
    X.st.est_px = 0.f;
    if (!X.ok || !v || !out) return 0;
    /* camera basis from the view matrix rows (row-major world->view: row 0 right, row 1 up) */
    f32 right[3] = {v->view[0], v->view[1], v->view[2]};
    f32 up[3] = {v->view[4], v->view[5], v->view[6]};
    f32 proj_scale = 0.5f * X.cfg.viewport_h / tanf((v->fov_y > 0.1f ? v->fov_y : 1.13f) * 0.5f);
    /* priority passes: 0 hands, 1 projectiles / waves / orb, 2 streams / bursts, 3 decoration */
    for (u8 pr = 0; pr <= 3; pr++) {
        for (u32 i = 0; i < X.cand_n; i++) {
            Sprite *s = &X.cand[i];
            if (s->prio != pr) continue;
            f32 d[3] = {s->pos[0] - v->cam_pos[0], s->pos[1] - v->cam_pos[1], s->pos[2] - v->cam_pos[2]};
            f32 dist = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
            const f32 *vp = v->view_proj; /* clip w: behind / at the camera -> skip */
            f32 cw = vp[12] * s->pos[0] + vp[13] * s->pos[1] + vp[14] * s->pos[2] + vp[15];
            if (cw < v->z_near + 2.f || dist < v->z_near + 2.f) continue;
            f32 size = s->size;
            f32 px = size * proj_scale / dist;
            if (px > X.cfg.max_sprite_px) { size *= X.cfg.max_sprite_px / px; px = X.cfg.max_sprite_px; X.st.shrunk++; }
            f32 area = 3.14159f * px * px;
            OskGpuMesh g = (s->fx == FX_SMOKE_ID) ? X.smoke_mesh[s->dim] : X.mesh[s->fx][s->dim];
            if (!g || X.st.draws >= X.cfg.max_sprites || X.st.est_px + area > X.cfg.px_budget || out->count >= out->capacity) {
                X.st.dropped_budget++;
                continue;
            }
            f32 *w = (f32 *)osk_frame_alloc(12 * sizeof(f32), 16);
            if (!w) break;
            /* columns: local X -> right * size, local Y -> towards the camera, local Z -> up * size */
            f32 n[3] = {-d[0] / dist, -d[1] / dist, -d[2] / dist};
            for (int r = 0; r < 3; r++) {
                w[r * 4 + 0] = right[r] * size;
                w[r * 4 + 1] = n[r] * size;
                w[r * 4 + 2] = up[r] * size;
                w[r * 4 + 3] = s->pos[r];
            }
            OskDrawItem *it = &out->items[out->count++];
            memset(it->tint, 0, sizeof it->tint);
            memset(it->actor_tint, 0, sizeof it->actor_tint);
            it->sun_shade = 0; /* T-CHARS3 */
            it->lod_cell_mask = 0;
            it->snow = 0;
            it->sort_key = sort_key(dist, v);
            it->mesh = g;
            it->submesh = 0;
            it->pass = OSK_PASS_TRANSLUCENT;
            it->lod = 0;
            it->world = w;
            it->bones = NULL;
            X.st.draws++;
            X.st.tris += 8;
            X.st.est_px += area;
        }
    }
    /* Procedural camera-aligned ribbon segments (jagged lightning arcs & golden heal rays) */
    for (u32 i = 0; i < X.beam_n && out->count < out->capacity; i++) {
        const BeamSeg *b = &X.beams[i];
        OskGpuMesh g = b->kind < 3 ? X.bolt_mesh[b->kind][b->dim & 1] : 0;
        if (!g) continue;
        f32 seg[3] = {b->b[0] - b->a[0], b->b[1] - b->a[1], b->b[2] - b->a[2]};
        f32 slen = sqrtf(seg[0] * seg[0] + seg[1] * seg[1] + seg[2] * seg[2]);
        if (slen < 0.25f) continue;
        f32 mid[3] = {0.5f * (b->a[0] + b->b[0]), 0.5f * (b->a[1] + b->b[1]), 0.5f * (b->a[2] + b->b[2])};
        f32 to_cam[3] = {v->cam_pos[0] - mid[0], v->cam_pos[1] - mid[1], v->cam_pos[2] - mid[2]};
        f32 dist = sqrtf(to_cam[0] * to_cam[0] + to_cam[1] * to_cam[1] + to_cam[2] * to_cam[2]);
        if (dist < v->z_near + 1.f) continue;
        const f32 *vp = v->view_proj;
        f32 cw = vp[12] * mid[0] + vp[13] * mid[1] + vp[14] * mid[2] + vp[15];
        if (cw < v->z_near + 1.f) continue;
        /* side = normalize(to_cam x seg), normal = normalize(seg x side) */
        f32 side[3] = {to_cam[1] * seg[2] - to_cam[2] * seg[1], to_cam[2] * seg[0] - to_cam[0] * seg[2],
                       to_cam[0] * seg[1] - to_cam[1] * seg[0]};
        f32 sll = sqrtf(side[0] * side[0] + side[1] * side[1] + side[2] * side[2]);
        if (sll < 1e-4f) memcpy(side, right, sizeof side);
        else side[0] /= sll, side[1] /= sll, side[2] /= sll;
        f32 nrm[3] = {to_cam[0] / dist, to_cam[1] / dist, to_cam[2] / dist};
        f32 *w = (f32 *)osk_frame_alloc(12 * sizeof(f32), 16);
        if (!w) break;
        for (int r = 0; r < 3; r++) {
            w[r * 4 + 0] = side[r] * b->half_w;
            w[r * 4 + 1] = nrm[r];
            w[r * 4 + 2] = seg[r];
            w[r * 4 + 3] = b->a[r];
        }
        OskDrawItem *it = &out->items[out->count++];
        memset(it->tint, 0, sizeof it->tint);
        memset(it->actor_tint, 0, sizeof it->actor_tint);
        it->sun_shade = 0;
        it->lod_cell_mask = 0;
        it->snow = 0;
        it->sort_key = sort_key(dist, v);
        it->mesh = g;
        it->submesh = 0;
        it->pass = OSK_PASS_TRANSLUCENT;
        it->lod = 0;
        it->world = w;
        it->bones = NULL;
        X.st.draws++;
        X.st.tris += 4;
    }
    X.st.sprites = X.cand_n + X.beam_n;
    X.st.build_us = (u32)(osk_time_us() - t0);
    return X.st.draws;
}

const OskMagicFxStats *osk_magic_fx_stats(void) { return &X.st; }
