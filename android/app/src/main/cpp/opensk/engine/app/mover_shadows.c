#include "app/mover_shadows.h"

#include "actor/actor.h"
#include "core/log.h"
#include "core/frame.h"
#include "game/player_body.h"
#include "core/profile.h"

#include "../../third_party/shadowforge/shadowforge.h"

#include <math.h>
#include <string.h>

#define MAX_CAPS 96u
#define MIN_SUN 0.12f   /* the sun's height (sine) below which nothing throws one */
#define REACH 700.f     /* the longest */

static struct {
    sf_context *sf;
    sf_caster c[MAX_CAPS];
    u32 shown; /* casters not hidden */
    int on, wait;
    u32 caps, tris, us;
} M;

void osk_mover_shadows_set(int on) {
    M.on = on;
    osk_actors_set_shadows(on);
}

void osk_mover_shadows_stats(u32 *caps, u32 *tris, u32 *us) { *caps = M.caps, *tris = M.tris, *us = M.us; }

static int make(void) {
    sf_config cfg;
    sf_config_preset(&cfg, SF_QUALITY_VITA_LOW);
    cfg.max_casters = cfg.max_proxies = (int)MAX_CAPS;
    cfg.max_hull_points = 8;
    cfg.max_lights = 1;
    cfg.max_vertices = 4096;
    cfg.max_indices = 16384;
    cfg.max_batches = 8;
    cfg.static_resident = 0;
    cfg.default_max_extrusion = REACH;
    cfg.clamp_margin = 2.f;
    cfg.near_margin = 6.f;
    M.sf = sf_create(&cfg, NULL);
    if (!M.sf) return 0;
    sf_proxy_desc p;
    memset(&p, 0, sizeof p);
    p.type = SF_PROXY_CAPSULE;
    p.b[2] = 1.f;
    p.radius = 1.f;
    for (u32 i = 0; i < MAX_CAPS; i++) M.c[i] = sf_caster_create(M.sf, &p, 1, SF_CASTER_HIDDEN);
    return 1;
}

/* How much fog there is at a distance (shaders/inc_common.cg osk_fog). */
static f32 fog_at(const OskFrameView *v, f32 dist) {
    const f32 range = v->fog_far - v->fog_near;
    f32 f = range > 1.f ? (dist - v->fog_near) / range : 0.f;
    f = f < 0.f ? 0.f : f > 1.f ? 1.f : f;
    if (v->env_valid) f = fminf(powf(f, v->fog_power), v->fog_max);
    const f32 m = fminf(dist * v->mist / OSK_MIST_FAR, v->mist);
    return f + (1.f - f) * m;
}

/* What the ground there looks like without the sun, as a share of what it looks like in it: a flat grey surface, with
 * the fog before it, graded. */
static void ground_tint(const OskFrameView *v, f32 dist, f32 out[3]) {
    f32 lit[3], dim[3];
    const f32 f = fog_at(v, dist);
    for (int i = 0; i < 3; i++) {
        const f32 amb = v->env_valid ? v->ambient_matrix[i][2] + v->ambient_matrix[i][3] : v->ambient_color[i];
        dim[i] = (amb > 0.f ? amb : 0.f) * 0.22f;
        lit[i] = dim[i] + v->sun_color[i] * v->sun_dir[2] * 0.22f;
        const f32 fc = (v->env_valid ? v->fog_near_color[i] + (v->fog_color[i] - v->fog_near_color[i]) * f : v->fog_color[i]) * f;
        dim[i] = dim[i] * (1.f - f) + fc;
        lit[i] = lit[i] * (1.f - f) + fc;
    }
    for (int i = 0; i < 3; i++) {
        f32 a = dim[i], b = lit[i];
        if (v->env_valid) {
            const f32 *g = v->grade[i];
            a = g[0] * dim[0] + g[1] * dim[1] + g[2] * dim[2] + g[3];
            b = g[0] * lit[0] + g[1] * lit[1] + g[2] * lit[2] + g[3];
        }
        const f32 t = b > 0.02f ? a / b : 1.f;
        out[i] = t < 0.15f ? 0.15f : t > 1.f ? 1.f : t;
    }
}

void osk_mover_shadows_build(const OskFrameView *v, const f32 player_pos[3], int player_casts, OskDrawList *list) {
    list->shadow = NULL;
    M.caps = M.tris = M.us = 0;
    if (!M.on || v->interior || v->sun_dir[2] < MIN_SUN) return;
    OskShadowDraw *d = NULL;
    f32 tint[3];
    ground_tint(v, 100.f, tint);
    if (tint[1] > 0.93f) return; /* an overcast sky */
    if (!M.sf) { /* (no memory: again in ten seconds) */
        if (M.wait) {
            M.wait--;
            return;
        }
        if (!make()) {
            M.wait = 600;
            return;
        }
    }
    const u64 t0 = osk_time_us();
    OskShadowCap own[OSK_SHADOW_RIG_MAX];
    const u32 no = player_casts ? osk_body_shadows(own, OSK_SHADOW_RIG_MAX) : 0;
    u32 na = 0, n = 0;
    const OskShadowCap *act = osk_actors_shadows(&na);
    f32 low = 1e9f, far = 0.f;
    for (u32 i = 0; i < no + na && n < MAX_CAPS; i++) {
        const OskShadowCap *c = i < no ? &own[i] : &act[i - no];
        f32 a[3], b[3];
        for (int k = 0; k < 3; k++) a[k] = c->a[k] - v->cam_pos[k], b[k] = c->b[k] - v->cam_pos[k];
        if (!(fabsf(a[0]) + fabsf(b[0]) + fabsf(a[1]) + fabsf(b[1]) < 20000.f)) continue;
        const f32 dist = sqrtf(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]);
        if (fog_at(v, dist) > 0.45f) continue; /* (one tint for all: those far off would be too dark) */
        far += dist;
        low = fminf(low, fminf(a[2], b[2]) - c->r);
        sf_caster_set_world_capsule(M.sf, M.c[n], 0, a, b, c->r);
        n++;
    }
    for (u32 i = 0; i < n || i < M.shown; i++) sf_caster_set_flags(M.sf, M.c[i], i < n ? 0u : SF_CASTER_HIDDEN);
    M.shown = n;
    if (!n) return;
    ground_tint(v, far / (f32)n, tint);
    (void)player_pos;
    sf_light L;
    memset(&L, 0, sizeof L);
    L.type = SF_LIGHT_DIRECTIONAL;
    for (int k = 0; k < 3; k++) L.direction[k] = -v->sun_dir[k];
    L.stencil_bits = 4;
    sf_set_light(M.sf, 0, &L);
    const sf_plane under = {{0.f, 0.f, 1.f}, 30.f - low}; /* a little below the lowest feet */
    sf_set_receiver_planes(M.sf, &under, 1);
    sf_view view;
    memset(&view, 0, sizeof view);
    const f32 *vp = v->view_proj;
    for (int r = 0; r < 4; r++) { /* theirs: columns, from the camera */
        for (int k = 0; k < 3; k++) view.view_proj[k * 4 + r] = vp[r * 4 + k];
        view.view_proj[12 + r] = vp[r * 4] * v->cam_pos[0] + vp[r * 4 + 1] * v->cam_pos[1] + vp[r * 4 + 2] * v->cam_pos[2] + vp[r * 4 + 3];
    }
    const f32 *R = v->view;
    const f32 f = v->proj[14] < 0.f ? -1.f : 1.f; /* (w = f * z of the eye) */
    const f32 h = v->z_near * tanf(0.5f * v->fov_y), wd = h * 960.f / 544.f;
    for (int k = 0; k < 4; k++)
        for (int i = 0; i < 3; i++)
            view.near_corners[k][i] = f * R[8 + i] * v->z_near + R[i] * (k == 1 || k == 2 ? wd : -wd) + R[4 + i] * (k > 1 ? h : -h);
    view.viewport_w = 960, view.viewport_h = 544;
    const sf_drawlist *dl = sf_build(M.sf, &view);
    if (dl->num_indices > 0 && dl->num_resolves > 0) {
        d = (OskShadowDraw *)osk_frame_alloc(sizeof *d, 16);
        f32 *vb = d ? (f32 *)osk_frame_alloc((size_t)dl->num_vertices * 12u, 16) : NULL;
        u16 *ib = vb ? (u16 *)osk_frame_alloc((size_t)dl->num_indices * 2u, 16) : NULL;
        if (ib) {
            memcpy(vb, dl->vertices, (size_t)dl->num_vertices * 12u);
            memcpy(ib, dl->indices, (size_t)dl->num_indices * 2u);
            memset(d, 0, sizeof *d);
            d->verts = vb, d->idx = ib;
            d->nverts = (u32)dl->num_vertices, d->nidx = (u32)dl->num_indices;
            for (int i = 0; i < dl->num_batches && d->nbatch < OSK_ARRAY_COUNT(d->batch); i++) {
                d->batch[d->nbatch].first = dl->batches[i].first_index;
                d->batch[d->nbatch].count = dl->batches[i].index_count;
                d->batch[d->nbatch].base = dl->batches[i].base_vertex;
                d->batch[d->nbatch].zfail = dl->batches[i].mode == SF_ZFAIL;
                d->nbatch++;
            }
            memcpy(d->tint, tint, sizeof d->tint);
            list->shadow = d;
        }
    }
    M.caps = n;
    M.tris = (u32)dl->num_indices / 3u;
    M.us = (u32)(osk_time_us() - t0);
}
