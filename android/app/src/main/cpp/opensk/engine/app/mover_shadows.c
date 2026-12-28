#include "app/mover_shadows.h"

#include "actor/actor.h"
#include "core/log.h"
#include "core/frame.h"
#include "game/player_body.h"
#include "core/profile.h"

#include <math.h>
#include <string.h>

#define MIN_SUN 0.12f   /* the sun's height (sine) below which nothing throws one */
#define NEAR_MARGIN 6.f
#define RING OSK_SHADOW_RING

static struct {
    int on;
    u32 caps, tris, us;
} M;

void osk_mover_shadows_set(int on) {
    M.on = on;
    osk_actors_set_shadows(on);
}

void osk_mover_shadows_stats(u32 *caps, u32 *tris, u32 *us) { *caps = M.caps, *tris = M.tris, *us = M.us; }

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

static f32 dot3(const f32 *a, const f32 *b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }

/* The outline of a part as the sun sees it, the same way round for all, and how deep each of its corners lies. q: the joints
 * (right, up, away from the sun). */
static void outline(const f32 q[3][3], const f32 r[3], f32 o[RING][3]) {
    f32 d[2][2], n[3][2], t[2][2];
    const f32 ax = q[2][0] - q[0][0], ay = q[2][1] - q[0][1], al = sqrtf(ax * ax + ay * ay);
    for (int i = 0; i < 2; i++) {
        const f32 x = q[i + 1][0] - q[i][0], y = q[i + 1][1] - q[i][1], l = sqrtf(x * x + y * y);
        if (l > 0.5f) d[i][0] = x / l, d[i][1] = y / l;
        else if (al > 0.5f) d[i][0] = ax / al, d[i][1] = ay / al;
        else d[i][0] = 1.f, d[i][1] = 0.f; /* it points at the sun */
    }
    for (int i = 0; i < 2; i++) n[i * 2][0] = -d[i][1], n[i * 2][1] = d[i][0];
    n[1][0] = n[0][0] + n[2][0], n[1][1] = n[0][1] + n[2][1];
    const f32 m = sqrtf(n[1][0] * n[1][0] + n[1][1] * n[1][1]);
    if (m > 0.3f) n[1][0] /= m, n[1][1] /= m;
    else n[1][0] = n[0][0], n[1][1] = n[0][1]; /* bent back on itself */
    for (int e = 0; e < 2; e++) { /* the ends are round: a point ahead, and the sides a little before the joint */
        const f32 *j = q[e * 2], *f = d[e], s = e ? r[2] : -r[0];
        t[e][0] = f[0] * s, t[e][1] = f[1] * s;
        o[e * 4][0] = j[0] + t[e][0], o[e * 4][1] = j[1] + t[e][1], o[e * 4][2] = j[2];
    }
    for (int i = 0; i < 3; i++) {
        const f32 w = i == 1 ? r[1] : 0.9f * r[i], bx = i == 1 ? 0.f : 0.42f * t[i >> 1][0], by = i == 1 ? 0.f : 0.42f * t[i >> 1][1];
        f32 *a = o[1 + i], *b = o[7 - i];
        a[0] = q[i][0] + bx - n[i][0] * w, a[1] = q[i][1] + by - n[i][1] * w, a[2] = q[i][2];
        b[0] = q[i][0] + bx + n[i][0] * w, b[1] = q[i][1] + by + n[i][1] * w, b[2] = q[i][2];
    }
}

void osk_mover_shadows_build(const OskFrameView *v, const f32 player_pos[3], int player_casts, OskDrawList *list) {
    (void)player_pos;
    list->shadow = NULL;
    M.caps = M.tris = M.us = 0;
    if (!M.on || v->interior || v->sun_dir[2] < MIN_SUN) return;
    f32 tint[3];
    ground_tint(v, 100.f, tint);
    if (tint[1] > 0.93f) return; /* an overcast sky */
    const u64 t0 = osk_time_us();
    OskShadowPart own[OSK_SHADOW_RIG_MAX];
    const u32 no = player_casts ? osk_body_shadows(own, OSK_SHADOW_RIG_MAX) : 0;
    u32 na = 0;
    const OskShadowPart *act = osk_actors_shadows(&na);
    if (!(no + na)) return;
    OskShadowDraw *d = (OskShadowDraw *)osk_frame_alloc(sizeof *d, 16);
    f32 (*vb)[3] = d ? (f32(*)[3])osk_frame_alloc((size_t)(no + na) * 2u * RING * 12u, 16) : NULL;
    if (!vb) return;
    /* A space of the sun's own: right (level), up, and away from it. There a body's shadow is its outline, pulled along the
     * third axis, and the graphics chip turns it back into the world. */
    f32 (*ax)[3] = d->axis;
    const f32 *sun = v->sun_dir, sl = 1.f / sqrtf(dot3(sun, sun)), flat = sqrtf(sun[0] * sun[0] + sun[1] * sun[1]);
    for (int k = 0; k < 3; k++) ax[2][k] = -sun[k] * sl;
    ax[0][0] = flat > 1e-3f ? -ax[2][1] / (flat * sl) : 1.f, ax[0][1] = flat > 1e-3f ? ax[2][0] / (flat * sl) : 0.f, ax[0][2] = 0.f;
    ax[1][0] = ax[2][1] * ax[0][2] - ax[2][2] * ax[0][1], ax[1][1] = ax[2][2] * ax[0][0] - ax[2][0] * ax[0][2], ax[1][2] = ax[2][0] * ax[0][1] - ax[2][1] * ax[0][0];
    /* the near plane's middle, and how far its corners are from it: a volume that comes that close is counted from behind */
    const f32 f = v->proj[14] < 0.f ? -1.f : 1.f; /* (w = f * z of the eye) */
    const f32 h = v->z_near * tanf(0.5f * v->fov_y), room = h * 2.04f + NEAR_MARGIN;
    f32 eye[3], c[3];
    for (int k = 0; k < 3; k++) c[k] = f * v->view[8 + k] * v->z_near;
    for (int k = 0; k < 3; k++) eye[k] = dot3(c, ax[k]);
    u32 n = 0, inside = 0, who = ~0u;
    f32 far = 0.f;
    int seen = 0;
    const u32 max = no + na;
    for (u32 i = 0; i < max; i++) {
        const OskShadowPart *p = i < no ? &own[i] : &act[i - no];
        f32 q[3][3], a[3];
        for (int j = 0; j < 3; j++) {
            for (int k = 0; k < 3; k++) a[k] = p->p[j][k] - v->cam_pos[k];
            for (int k = 0; k < 3; k++) q[j][k] = dot3(a, ax[k]);
        }
        const f32 dist = sqrtf(dot3(a, a));
        if (p->who != who) who = p->who, seen = dist < 10000.f && fog_at(v, dist) <= 0.45f; /* (one tint for all: those far off would be too dark) */
        if (!seen) continue;
        f32 o[RING][3], end[RING], lo[3] = {1e9f, 1e9f, 1e9f}, hi[3] = {-1e9f, -1e9f, -1e9f};
        outline((const f32(*)[3])q, p->r, o);
        const f32 floor = osk_shadow_floor(p->low, v->sun_dir[2]) - v->cam_pos[2];
        for (int k = 0; k < RING; k++) {
            end[k] = (floor - o[k][1] * ax[1][2]) / ax[2][2];
            if (!(end[k] < o[k][2] + OSK_SHADOW_REACH)) end[k] = o[k][2] + OSK_SHADOW_REACH;
            if (end[k] < o[k][2] + 1.f) end[k] = o[k][2] + 1.f;
            for (int e = 0; e < 3; e++) lo[e] = fminf(lo[e], o[k][e]), hi[e] = fmaxf(hi[e], o[k][e]);
            hi[2] = fmaxf(hi[2], end[k]);
        }
        const int in = eye[0] > lo[0] - room && eye[0] < hi[0] + room && eye[1] > lo[1] - room && eye[1] < hi[1] + room &&
                       eye[2] > lo[2] - room && eye[2] < hi[2] + room;
        f32 (*w)[3] = vb + (in ? max - ++inside : n++) * 2u * RING;
        for (int k = 0; k < RING; k++) {
            memcpy(w[k], o[k], 12);
            w[RING + k][0] = o[k][0], w[RING + k][1] = o[k][1], w[RING + k][2] = end[k];
        }
        far += dist;
    }
    if (!(n + inside)) return;
    if (inside && n + inside < max) memmove(vb + n * 2u * RING, vb + (max - inside) * 2u * RING, (size_t)inside * 2u * RING * 12u);
    n += inside;
    ground_tint(v, far / (f32)n, d->tint);
    d->verts = vb[0], d->n = n, d->inside = inside;
    list->shadow = d;
    M.caps = n;
    M.tris = n * OSK_SHADOW_TRIS;
    M.us = (u32)(osk_time_us() - t0);
}
