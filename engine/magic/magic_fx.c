/* engine/magic visuals: see magic_fx.h (Agent M1). */
#include "magic/magic_fx.h"

#include "core/frame.h"
#include "core/log.h"
#include "core/profile.h"

#include <math.h>
#include <string.h>

#define MAX_PARTICLES 192
#define MAX_CANDIDATES 256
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

static struct {
    int ok;
    const OskGpuApi *gpu;
    OskMagicFxConfig cfg;
    OskGpuMesh mesh[OSK_MAGIC_FX_COUNT][2]; /* [family][0 full, 1 dim] */
    OskGpuMesh smoke_mesh[2];               /* alpha-blended billowing soot/ash smoke for dragon fire breath */
    Particle part[MAX_PARTICLES];
    Sprite cand[MAX_CANDIDATES];
    u32 cand_n;
    u32 rng;
    f32 t;
    OskMagicFxStats st;
} X;

/* core / rim colours (sRGB bytes; additive, so the rim alpha 0 fades the disc out) */
static const u8 kPal[OSK_MAGIC_FX_COUNT][2][4] = {
    {{0, 0, 0, 0}, {0, 0, 0, 0}},
    {{255, 196, 96, 255}, {255, 72, 8, 0}},     /* fire */
    {{210, 235, 255, 255}, {90, 150, 255, 0}},   /* frost */
    {{235, 240, 255, 255}, {110, 130, 255, 0}},  /* shock */
    {{255, 240, 190, 255}, {255, 196, 80, 0}},   /* heal */
    {{235, 242, 255, 255}, {150, 190, 255, 0}},  /* light */
    {{215, 225, 255, 150}, {150, 170, 220, 0}},  /* force (translucent wave) */
    {{235, 190, 255, 255}, {140, 90, 255, 0}},   /* generic */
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
    }
    X.ok = 1;
    OSK_LOGI("magic fx: %u glow meshes (512 B each), budget %.0f px^2, sprite cap %.0f px, %u draws", X.st.meshes,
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
    }
    memset(&X, 0, sizeof X);
}

static void cand(const f32 p[3], f32 size, u8 fx, u8 dim, u8 prio) {
    if (X.cand_n >= MAX_CANDIDATES || !fx) return;
    Sprite *s = &X.cand[X.cand_n++];
    memcpy(s->pos, p, sizeof s->pos);
    s->size = size, s->fx = fx, s->dim = dim, s->prio = prio;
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
    /* hands */
    for (int h = 0; h < OSK_MAGIC_HANDS; h++) {
        const OskMagicCaster *c = &m->hand[h];
        if (!c->spell || !c->spell->fx) continue;
        /* art: the app draws the game's own models (app/fx_art.h), all but a beam's bolt */
        const int art = (c->spell->art & OSK_MAGIC_ART_ON) != 0;
        if (art && !(c->state == OSK_MAGIC_ST_CASTING && (c->spell->proj.type & OSK_PROJ_BEAM))) continue;
        u8 fx = c->spell->fx;
        f32 pulse = 1.f + 0.15f * sinf(X.t * 13.f + (f32)h);
        if (c->state == OSK_MAGIC_ST_IDLE) { /* readied spell: faint glow in the hand only while raised */
            if (m->ready) cand(c->origin, 3.5f * pulse, fx, 1, 0);
            continue;
        }
        f32 charge = c->state == OSK_MAGIC_ST_CHARGING && c->spell->charge_time > 0.f ? c->t / c->spell->charge_time : 1.f;
        if (!art) cand(c->origin, (3.f + 4.f * charge) * pulse, fx, 0, 0);
        if (c->state != OSK_MAGIC_ST_CASTING) continue;
        const OskMagicSpell *s = c->spell;
        if (s->delivery == OSK_DELIVERY_SELF) { /* healing: motes rising around the hand */
            if (frand() < dt * 18.f) {
                f32 p[3] = {c->origin[0] + (frand() - 0.5f) * 20.f, c->origin[1] + (frand() - 0.5f) * 20.f, c->origin[2] - 6.f};
                f32 v[3] = {0.f, 0.f, 40.f + 30.f * frand()};
                emit(p, v, 0.6f, 2.f, 1.f, fx, 1, 3);
            }
            continue;
        }
        f32 len = c->stream_len > 0.f ? c->stream_len : (s->proj.range > 0.f ? s->proj.range : 600.f);
        if (s->proj.type & OSK_PROJ_BEAM) { /* sparks: jittered sprites along the bolt, redrawn every frame */
            const int n = 6;
            for (int i = 1; i <= n; i++) {
                f32 t = len * (f32)i / (f32)n;
                f32 p[3] = {c->origin[0] + c->dir[0] * t + (frand() - 0.5f) * 10.f, c->origin[1] + c->dir[1] * t + (frand() - 0.5f) * 10.f,
                            c->origin[2] + c->dir[2] * t + (frand() - 0.5f) * 10.f};
                cand(p, 4.f + 2.f * frand(), fx, i > 2, 2);
            }
        } else { /* flames (and contact): particles travelling at the projectile speed, growing */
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
    /* Candlelight orb */
    for (u32 i = 0; i < OSK_MAGIC_MAX_ACTIVE; i++) {
        const OskMagicActive *a = &m->active[i];
        if (a->remaining > 0.f && a->kind == OSK_MAGIC_ACT_LIGHT && a->target == 0 && m->light_pos[2] > -1e8f) {
            cand(m->light_pos, 4.f, OSK_MAGIC_FX_LIGHT, 0, 1);
            cand(m->light_pos, 10.f + sinf(X.t * 3.f), OSK_MAGIC_FX_LIGHT, 1, 3);
            break;
        }
    }
    /* impact bursts */
    for (int f = 1; f < OSK_MAGIC_FX_COUNT; f++) {
        if (!m->flash[f]) continue;
        for (int k = 0; k < 6; k++) {
            f32 v[3] = {(frand() - 0.5f) * 260.f, (frand() - 0.5f) * 260.f, (frand() - 0.2f) * 200.f};
            emit(m->flash_pos[f], v, 0.35f, 8.f, 3.f, (u8)f, k > 2, 2);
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
    X.st.sprites = X.cand_n;
    X.st.build_us = (u32)(osk_time_us() - t0);
    return X.st.draws;
}

const OskMagicFxStats *osk_magic_fx_stats(void) { return &X.st; }
