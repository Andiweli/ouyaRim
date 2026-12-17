/* Arrows: see arrows.h. */
#include "app/arrows.h"

#include <math.h>
#include <string.h>

#include "asset/resource.h"
#include "core/frame.h"
#include "world/cull.h"

#define STUCK_S 40.f
#define FLY_S 8.f

typedef struct Arrow {
    u8 st; /* 0 free, 1 flies, 2 stuck */
    u8 first;
    u32 shooter, ammo;
    u64 place;
    OskResMesh res;
    f32 pos[3], vel[3], dir[3], t, damage;
} Arrow;
static Arrow s_a[OSK_ARROWS_MAX];

static void drop(Arrow *a) {
    if (a->res) osk_res_release(a->res);
    memset(a, 0, sizeof *a);
}
void osk_arrows_clear(void) {
    for (u32 i = 0; i < OSK_ARROWS_MAX; i++) drop(&s_a[i]);
}
u32 osk_arrows_flying(void) {
    u32 n = 0;
    for (u32 i = 0; i < OSK_ARROWS_MAX; i++) n += s_a[i].st == 1;
    return n;
}
void osk_arrow_aim(const f32 from[3], const f32 at[3], f32 speed, f32 out[3]) {
    f32 d[3] = {at[0] - from[0], at[1] - from[1], at[2] - from[2]};
    const f32 l = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]), t = speed > 1.f ? l / speed : 0.f;
    d[2] += 0.5f * OSK_ARROW_FALL * t * t;
    const f32 m = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    if (m < 1e-3f) { out[0] = 0.f, out[1] = 1.f, out[2] = 0.f; return; }
    for (int i = 0; i < 3; i++) out[i] = d[i] / m;
}

void osk_arrow_loose(u32 shooter, u32 ammo, u64 mesh, const f32 from[3], const f32 dir[3], f32 speed, f32 damage, u64 place) {
    Arrow *a = NULL;
    for (u32 i = 0; i < OSK_ARROWS_MAX && !a; i++)
        if (!s_a[i].st) a = &s_a[i];
    if (!a) { /* the one that has been stuck longest */
        for (u32 i = 0; i < OSK_ARROWS_MAX; i++)
            if (s_a[i].st == 2 && (!a || s_a[i].t > a->t)) a = &s_a[i];
        if (!a) return;
        drop(a);
    }
    a->st = 1;
    a->first = 1;
    a->shooter = shooter;
    a->ammo = ammo;
    a->place = place;
    a->damage = damage;
    memcpy(a->pos, from, sizeof a->pos);
    for (int i = 0; i < 3; i++) a->dir[i] = dir[i], a->vel[i] = dir[i] * speed;
    a->res = mesh ? osk_res_mesh_acquire(mesh, 1e5f) : 0;
}

/* Where on the way from p to q the capsule is struck (0..1), -1 = it is not. */
static f32 strikes(const f32 p[3], const f32 q[3], const OskCombatCapsule *c) {
    const f32 lo[3] = {c->feet[0], c->feet[1], c->feet[2] + c->radius};
    const f32 hi[3] = {c->feet[0], c->feet[1], c->feet[2] + (c->height > 2.f * c->radius ? c->height - c->radius : c->radius)};
    f32 s = 0.f;
    const f32 d2 = osk_combat_seg_seg_dist2(p, q, lo, hi, &s, NULL);
    return d2 <= c->radius * c->radius ? s : -1.f;
}

void osk_arrows_update(const OskArrowWorld *w, f32 dt, OskArrowHitFn fn, void *user) {
    for (u32 i = 0; i < OSK_ARROWS_MAX; i++) {
        Arrow *a = &s_a[i];
        if (!a->st) continue;
        if (a->place != w->place) { drop(a); continue; }
        a->t += dt;
        if (a->st == 2) {
            if (a->t > STUCK_S) drop(a);
            continue;
        }
        if (a->t > FLY_S) { drop(a); continue; }
        a->vel[2] -= OSK_ARROW_FALL * dt;
        f32 q[3] = {a->pos[0] + a->vel[0] * dt, a->pos[1] + a->vel[1] * dt, a->pos[2] + a->vel[2] * dt};
        f32 d[3] = {q[0] - a->pos[0], q[1] - a->pos[1], q[2] - a->pos[2]};
        const f32 l = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
        if (l < 1e-3f) continue;
        for (int k = 0; k < 3; k++) a->dir[k] = d[k] / l;
        f32 end = 1.f;
        OskRayHit rh;
        const int wall = w->col && osk_collision_raycast(w->col, a->pos, a->dir, l, &rh);
        if (wall) end = rh.distance / l;
        if (w->through) {
            const f32 to[3] = {a->pos[0] + d[0] * end, a->pos[1] + d[1] * end, a->pos[2] + d[2] * end};
            w->through(a->pos, to, a->vel);
        }
        /* whoever stands nearest on the way to there */
        u8 passed[64] = {0};
        for (;;) {
            f32 best = end;
            u32 who = ~1u;
            for (u32 k = 0; k < w->cap_n && k < 64u; k++) {
                if (passed[k] || w->cap_ref[k] == a->shooter) continue;
                const f32 s = strikes(a->pos, q, &w->caps[k]);
                if (s >= 0.f && s < best) best = s, who = k;
            }
            if (w->player && a->shooter != OSK_ARROW_PLAYER) {
                const f32 s = strikes(a->pos, q, w->player);
                if (s >= 0.f && s < best) best = s, who = ~0u;
            }
            if (who == ~1u) break;
            OskArrowHit h;
            memset(&h, 0, sizeof h);
            h.shooter = a->shooter;
            h.cap = who;
            h.victim = who == ~0u ? OSK_ARROW_PLAYER : w->cap_ref[who];
            h.damage = a->damage;
            h.ammo = a->ammo;
            for (int k = 0; k < 3; k++) h.pos[k] = a->pos[k] + d[k] * best, h.dir[k] = a->dir[k];
            if (!fn || fn(user, &h)) { /* into the body: gone */
                drop(a);
                break;
            }
            if (who == ~0u) break;
            passed[who] = 1;
        }
        if (!a->st) continue;
        if (wall) {
            if (fn) {
                OskArrowHit h;
                memset(&h, 0, sizeof h);
                h.shooter = a->shooter, h.cap = ~0u, h.ammo = a->ammo, h.wall = &rh;
                for (int k = 0; k < 3; k++) h.pos[k] = rh.point[k], h.dir[k] = a->dir[k];
                fn(user, &h);
            }
            for (int k = 0; k < 3; k++) a->pos[k] = rh.point[k] + a->dir[k] * 6.f;
            a->st = 2;
            a->t = 0.f;
            continue;
        }
        memcpy(a->pos, q, sizeof q);
    }
}

void osk_arrows_draw(const OskFrameView *v, OskDrawList *out) {
    (void)v;
    for (u32 i = 0; i < OSK_ARROWS_MAX; i++) {
        Arrow *a = &s_a[i];
        if (!a->st || !a->res) continue;
        osk_res_touch(a->res, 1e5f);
        const OskResSubmeshInfo *subs = NULL;
        u32 n = 0;
        OskGpuMesh g = osk_res_mesh_draw_info(a->res, &subs, &n, NULL);
        if (!g) continue;
        f32 *w = (f32 *)osk_frame_alloc(12 * sizeof(f32), 16);
        if (!w) return;
        /* +Y of the mesh along the flight, its point at the place */
        f32 x[3] = {a->dir[1], -a->dir[0], 0.f};
        const f32 xl = sqrtf(x[0] * x[0] + x[1] * x[1]);
        if (xl > 1e-4f) x[0] /= xl, x[1] /= xl; else x[0] = 1.f, x[1] = 0.f;
        const f32 z[3] = {x[1] * a->dir[2] - x[2] * a->dir[1], x[2] * a->dir[0] - x[0] * a->dir[2], x[0] * a->dir[1] - x[1] * a->dir[0]};
        for (int r = 0; r < 3; r++) w[r * 4] = x[r], w[r * 4 + 1] = a->dir[r], w[r * 4 + 2] = z[r], w[r * 4 + 3] = a->pos[r];
        for (u32 k = 0; k < n && out->count < out->capacity; k++) {
            const u32 pass = subs[k].pass;
            if (a->st == 2 && pass == OSK_PASS_TRANSLUCENT) continue; /* the streak behind it */
            OskDrawItem *it = &out->items[out->count++];
            memset(it, 0, sizeof *it);
            it->sort_key = ((u64)(pass & 0xFu) << OSK_SORT_PASS_SHIFT) | ((u64)(subs[k].shader & 0x3Fu) << OSK_SORT_SHADER_SHIFT) |
                           ((u64)(subs[k].material_sort & 0x3FFFFFFFu) << OSK_SORT_MATERIAL_SHIFT);
            it->mesh = g;
            it->submesh = subs[k].submesh;
            it->pass = (u8)pass;
            it->snow = OSK_DRAW_BODY;
            it->world = w;
        }
    }
}
