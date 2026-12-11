/* engine/actor/ragdoll: see ragdoll.h. Rigid capsules, position based (small substeps, each joint and contact solved
 * once per substep by moving and turning the bodies; velocities follow from where they went). */
#include "actor/ragdoll.h"

#include <math.h>
#include <stddef.h>
#include <string.h>

#define SUBSTEP (1.f / 120.f)
#define MAX_SUBSTEPS 6
#define GRAVITY 686.f     /* units / s^2 */
#define RUB 0.7f          /* friction against the world */
#define SPIN_DAMP 2.5f
#define STILL_V 7.f
#define STILL_W 0.5f

static inline f32 dot3(const f32 *a, const f32 *b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
static inline void cross3(const f32 *a, const f32 *b, f32 *o) {
    const f32 x = a[1] * b[2] - a[2] * b[1], y = a[2] * b[0] - a[0] * b[2], z = a[0] * b[1] - a[1] * b[0];
    o[0] = x, o[1] = y, o[2] = z;
}
static inline f32 norm3(f32 *a) {
    const f32 l = sqrtf(dot3(a, a));
    if (l > 1e-8f) a[0] /= l, a[1] /= l, a[2] /= l;
    return l;
}
static void qrot(const f32 *q, const f32 *v, f32 *o) {
    f32 t[3], c[3];
    cross3(q, v, t);
    t[0] *= 2.f, t[1] *= 2.f, t[2] *= 2.f;
    cross3(q, t, c);
    const f32 x = v[0] + q[3] * t[0] + c[0], y = v[1] + q[3] * t[1] + c[1], z = v[2] + q[3] * t[2] + c[2];
    o[0] = x, o[1] = y, o[2] = z;
}
static void qnorm(f32 *q) {
    const f32 l = sqrtf(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);
    if (l > 1e-8f) for (int k = 0; k < 4; k++) q[k] /= l;
    else q[0] = q[1] = q[2] = 0.f, q[3] = 1.f;
}
/* q turned by the small rotation d (axis * angle, world) */
static void qturn(f32 *q, f32 dx, f32 dy, f32 dz) {
    const f32 x = q[0], y = q[1], z = q[2], w = q[3];
    q[0] += 0.5f * (dx * w + dy * z - dz * y);
    q[1] += 0.5f * (dy * w + dz * x - dx * z);
    q[2] += 0.5f * (dz * w + dx * y - dy * x);
    q[3] += 0.5f * (-dx * x - dy * y - dz * z);
    qnorm(q);
}
static void mat_to_q(const f32 m[9], f32 *q) {
    const f32 t = m[0] + m[4] + m[8];
    if (t > 0.f) {
        const f32 s = sqrtf(t + 1.f) * 2.f;
        q[3] = 0.25f * s, q[0] = (m[7] - m[5]) / s, q[1] = (m[2] - m[6]) / s, q[2] = (m[3] - m[1]) / s;
    } else if (m[0] > m[4] && m[0] > m[8]) {
        const f32 s = sqrtf(1.f + m[0] - m[4] - m[8]) * 2.f;
        q[3] = (m[7] - m[5]) / s, q[0] = 0.25f * s, q[1] = (m[1] + m[3]) / s, q[2] = (m[2] + m[6]) / s;
    } else if (m[4] > m[8]) {
        const f32 s = sqrtf(1.f + m[4] - m[0] - m[8]) * 2.f;
        q[3] = (m[2] - m[6]) / s, q[0] = (m[1] + m[3]) / s, q[1] = 0.25f * s, q[2] = (m[5] + m[7]) / s;
    } else {
        const f32 s = sqrtf(1.f + m[8] - m[0] - m[4]) * 2.f;
        q[3] = (m[3] - m[1]) / s, q[0] = (m[2] + m[6]) / s, q[1] = (m[5] + m[7]) / s, q[2] = 0.25f * s;
    }
    qnorm(q);
}
static void q_to_mat(const f32 *q, f32 m[9]) {
    const f32 x = q[0], y = q[1], z = q[2], w = q[3];
    m[0] = 1 - 2 * (y * y + z * z), m[1] = 2 * (x * y - z * w), m[2] = 2 * (x * z + y * w);
    m[3] = 2 * (x * y + z * w), m[4] = 1 - 2 * (x * x + z * z), m[5] = 2 * (y * z - x * w);
    m[6] = 2 * (x * z - y * w), m[7] = 2 * (y * z + x * w), m[8] = 1 - 2 * (x * x + y * y);
}
static void mul34(const f32 *a, const f32 *b, f32 *o) {
    for (int r = 0; r < 3; r++) {
        for (int c = 0; c < 3; c++) o[r * 4 + c] = a[r * 4] * b[c] + a[r * 4 + 1] * b[4 + c] + a[r * 4 + 2] * b[8 + c];
        o[r * 4 + 3] = a[r * 4] * b[3] + a[r * 4 + 1] * b[7] + a[r * 4 + 2] * b[11] + a[r * 4 + 3];
    }
}
/* inverse of a rotation * uniform scale + translation */
static void inv34(const f32 *m, f32 *o) {
    const f32 s2 = m[0] * m[0] + m[4] * m[4] + m[8] * m[8], k = s2 > 1e-12f ? 1.f / s2 : 0.f;
    for (int r = 0; r < 3; r++) {
        for (int c = 0; c < 3; c++) o[r * 4 + c] = m[c * 4 + r] * k;
        o[r * 4 + 3] = -(o[r * 4] * m[3] + o[r * 4 + 1] * m[7] + o[r * 4 + 2] * m[11]);
    }
}

int osk_ragdoll_start(OskRagdoll *r, const OskRagdollBody *def, u32 count, const OskAnimSkeleton *skel,
                      const OskAnimMat34 *model, const f32 world[12], const f32 vel[3], const f32 fall[2]) {
    memset(r, 0, offsetof(OskRagdoll, local));
    if (!count || count > OSK_RAGDOLL_MAX_BODIES || skel->bone_count > OSK_RAGDOLL_BONES) return 0;
    r->def = def;
    r->n = count;
    r->bones = skel->bone_count;
    memset(r->body_of, -1, sizeof r->body_of);
    const f32 ws = sqrtf(world[0] * world[0] + world[4] * world[4] + world[8] * world[8]);
    for (u32 i = 0; i < count; i++) {
        const OskRagdollBody *d = &def[i];
        OskRagBody *b = &r->b[i];
        const int bone = osk_anim_skeleton_find(skel, d->bone);
        if (bone < 0 || d->parent >= (s16)i) return 0;
        b->bone = (s16)bone;
        b->parent = d->parent;
        r->body_of[bone] = (s8)i;
        f32 m[12], R[9], c[3];
        mul34(world, model[bone], m);
        const f32 s = sqrtf(m[0] * m[0] + m[4] * m[4] + m[8] * m[8]);
        if (!(s > 1e-4f) || !(ws > 1e-4f)) return 0;
        for (int k = 0; k < 9; k++) R[k] = m[(k / 3) * 4 + k % 3] / s;
        mat_to_q(R, b->q);
        b->scale = s / ws;
        for (int k = 0; k < 3; k++) {
            b->com[k] = d->com[k] * s;
            b->ball[0][k] = (d->a[k] - d->com[k]) * s;
            b->ball[1][k] = (d->b[k] - d->com[k]) * s;
            b->jc[k] = (d->joint_child[k] - d->com[k]) * s;
        }
        b->r = d->radius * s;
        qrot(b->q, b->com, c);
        for (int k = 0; k < 3; k++) b->x[k] = m[k * 4 + 3] + c[k], b->v[k] = vel ? vel[k] : 0.f;
        if (b->parent >= 0) {
            const f32 ps = r->b[b->parent].scale * ws;
            for (int k = 0; k < 3; k++) b->jp[k] = (d->joint_parent[k] - def[b->parent].com[k]) * ps;
        }
        f32 ab[3] = {b->ball[1][0] - b->ball[0][0], b->ball[1][1] - b->ball[0][1], b->ball[1][2] - b->ball[0][2]};
        const f32 len = sqrtf(dot3(ab, ab));
        b->balls = len > b->r ? 2 : 1;
        if (b->balls == 1) for (int k = 0; k < 3; k++) b->ball[0][k] += ab[k] * 0.5f;
        const f32 mass = d->mass > 0.5f ? d->mass : 0.5f, jl = sqrtf(dot3(b->jc, b->jc));
        b->im = 1.f / mass;
        /* about the middle, from its size; a light body on a long arm would spin wild */
        const f32 R2 = b->r * b->r * 0.4f + len * len / 12.f;
        b->ii = 1.f / (mass * (R2 > jl * jl * 0.25f ? R2 : jl * jl * 0.25f));
    }
    memcpy(r->safe, r->b[0].x, sizeof r->safe);
    if (fall)
        for (u32 i = 0; i < count; i++) /* the higher up, the faster it tips over */
            for (int k = 0; k < 2; k++) r->b[i].v[k] += fall[k] * (r->b[i].x[2] - world[11]) * 0.01f;
    for (u32 i = 0; i < skel->bone_count; i++) {
        const s16 p = skel->parent[i];
        if (p < 0) memcpy(r->local[i], model[i], sizeof r->local[i]);
        else {
            f32 inv[12];
            inv34(model[p], inv);
            mul34(inv, model[i], r->local[i]);
        }
    }
    return 1;
}

/* Two bodies (either NULL) meet at x + ra / rb: moved so that the gap d (from a's point to b's) closes. */
static void pull(OskRagBody *a, const f32 *ra, OskRagBody *b, const f32 *rb, const f32 *d) {
    f32 n[3] = {d[0], d[1], d[2]}, ca[3] = {0}, cb[3] = {0};
    const f32 c = norm3(n);
    if (c < 1e-5f) return;
    f32 w = 0.f;
    if (a) cross3(ra, n, ca), w += a->im + dot3(ca, ca) * a->ii;
    if (b) cross3(rb, n, cb), w += b->im + dot3(cb, cb) * b->ii;
    if (w <= 0.f) return;
    const f32 l = c / w;
    if (a) {
        for (int k = 0; k < 3; k++) a->x[k] += n[k] * l * a->im;
        qturn(a->q, ca[0] * l * a->ii, ca[1] * l * a->ii, ca[2] * l * a->ii);
    }
    if (b) {
        for (int k = 0; k < 3; k++) b->x[k] -= n[k] * l * b->im;
        qturn(b->q, -cb[0] * l * b->ii, -cb[1] * l * b->ii, -cb[2] * l * b->ii);
    }
}
/* a turned towards d, b away from it (d: axis * angle that would line a up with b) */
static void twist(OskRagBody *a, OskRagBody *b, const f32 *d) {
    const f32 w = a->ii + b->ii;
    if (w <= 0.f) return;
    const f32 ka = a->ii / w, kb = -b->ii / w;
    qturn(a->q, d[0] * ka, d[1] * ka, d[2] * ka);
    qturn(b->q, d[0] * kb, d[1] * kb, d[2] * kb);
}
/* The angle from na (on a) to nb (on b) about n stays within lo..hi. */
static void limit(OskRagBody *a, OskRagBody *b, const f32 *n, const f32 *na, const f32 *nb, f32 lo, f32 hi) {
    f32 c[3];
    cross3(na, nb, c);
    const f32 phi = atan2f(dot3(c, n), dot3(na, nb));
    f32 over = phi < lo ? phi - lo : phi > hi ? phi - hi : 0.f;
    if (over == 0.f) return;
    /* the nearer way round */
    if (over < 0.f && phi + 6.28319f - hi < -over) over = phi + 6.28319f - hi;
    else if (over > 0.f && lo - (phi - 6.28319f) < over) over = phi - 6.28319f - lo;
    over = over > 0.3f ? 0.3f : over < -0.3f ? -0.3f : over; /* no faster than a limb can be thrown */
    const f32 d[3] = {n[0] * over, n[1] * over, n[2] * over};
    twist(a, b, d);
}

static void joint(OskRagdoll *r, u32 i) {
    const OskRagdollBody *d = &r->def[i];
    OskRagBody *c = &r->b[i], *p = &r->b[c->parent];
    f32 rp[3], rc[3], g[3];
    if (d->joint == OSK_RAGJ_HINGE || d->joint == OSK_RAGJ_LIMITED) {
        f32 ap[3], ac[3], pp[3], pc[3];
        qrot(p->q, d->axis_parent, ap);
        qrot(c->q, d->axis_child, ac);
        if (d->joint == OSK_RAGJ_HINGE) {
            f32 e[3];
            cross3(ap, ac, e);
            if (dot3(ap, ac) < 0.f) norm3(e);
            twist(p, c, e);
            qrot(p->q, d->axis_parent, ap);
            qrot(p->q, d->perp_parent, pp);
            qrot(c->q, d->perp_child, pc);
            const f32 k = dot3(pc, ap);
            for (int j = 0; j < 3; j++) pc[j] -= ap[j] * k;
            limit(p, c, ap, pp, pc, d->limit[0], d->limit[1]);
        } else {
            f32 e[3];
            cross3(ap, ac, e); /* the cone */
            if (norm3(e) > 1e-5f) limit(p, c, e, ap, ac, -d->limit[0], d->limit[0]);
            qrot(c->q, d->axis_child, ac); /* the plane */
            qrot(p->q, d->perp_parent, pp);
            f32 s = dot3(ac, pp);
            s = s < -1.f ? -1.f : s > 1.f ? 1.f : s;
            const f32 phi = asinf(s), want = phi < d->limit[1] ? d->limit[1] : phi > d->limit[2] ? d->limit[2] : phi;
            if (want != phi) {
                cross3(pp, ac, e);
                if (norm3(e) > 1e-5f) {
                    f32 k = want - phi;
                    k = k > 0.3f ? 0.3f : k < -0.3f ? -0.3f : k; /* the angle between pp and ac is 90 deg - phi */
                    const f32 dd[3] = {e[0] * k, e[1] * k, e[2] * k};
                    twist(c, p, (const f32[3]){-dd[0], -dd[1], -dd[2]});
                }
            }
            qrot(p->q, d->axis_parent, ap); /* round its own axis */
            qrot(c->q, d->axis_child, ac);
            f32 n[3] = {ap[0] + ac[0], ap[1] + ac[1], ap[2] + ac[2]};
            if (norm3(n) > 0.2f) {
                qrot(p->q, d->perp_parent, pp);
                qrot(c->q, d->perp_child, pc);
                const f32 kp = dot3(pp, n), kc = dot3(pc, n);
                for (int j = 0; j < 3; j++) pp[j] -= n[j] * kp, pc[j] -= n[j] * kc;
                if (norm3(pp) > 0.1f && norm3(pc) > 0.1f) limit(p, c, n, pp, pc, d->limit[3] - 0.2f, d->limit[4] + 0.2f);
            }
        }
    }
    qrot(p->q, c->jp, rp);
    qrot(c->q, c->jc, rc);
    for (int k = 0; k < 3; k++) g[k] = c->x[k] + rc[k] - p->x[k] - rp[k];
    pull(p, rp, c, rc, g);
}

static void contact(OskRagBody *b) {
    for (u32 e = 0; e < b->balls; e++) {
        if (!b->has[e]) continue;
        for (u32 s = 0; s < 2; s++) {
            if (!(b->has[e] & (1u << s))) continue;
            const f32 *pl = b->plane[e][s];
            f32 rr[3];
            qrot(b->q, b->ball[e], rr);
            f32 at[3] = {b->x[0] + rr[0], b->x[1] + rr[1], b->x[2] + rr[2]};
            f32 in = pl[3] + b->r - dot3(pl, at);
            if (in <= 0.f) continue;
            if (in > 5.f) in = 5.f;
            b->touch |= (u8)(1u << (e * 2 + s));
            f32 up[3] = {pl[0] * in, pl[1] * in, pl[2] * in};
            f32 arm[3] = {rr[0] - pl[0] * b->r, rr[1] - pl[1] * b->r, rr[2] - pl[2] * b->r};
            pull(b, arm, NULL, NULL, up);
            /* rubbing: where the touching point has slid to since the substep began */
            f32 la[3], was[3], iq[4] = {-b->q[0], -b->q[1], -b->q[2], b->q[3]};
            qrot(b->q, b->ball[e], rr);
            for (int k = 0; k < 3; k++) arm[k] = rr[k] - pl[k] * b->r;
            qrot(iq, arm, la);
            qrot(b->pq, la, was);
            f32 sl[3];
            for (int k = 0; k < 3; k++) sl[k] = b->px[k] + was[k] - b->x[k] - arm[k];
            const f32 nn = dot3(sl, pl);
            for (int k = 0; k < 3; k++) sl[k] -= pl[k] * nn;
            const f32 l = sqrtf(dot3(sl, sl)), most = RUB * in;
            if (l > most && l > 1e-6f) for (int k = 0; k < 3; k++) sl[k] *= most / l;
            pull(b, arm, NULL, NULL, sl);
        }
    }
}

/* What each end of each body is above, and what stands between it and the body it hangs on. */
static void look(OskRagdoll *r, const OskCollisionWorld *col) {
    const u32 odd = r->frame++ & 1u;
    OskRayHit h;
    { /* the root first: the way it came must be free */
        OskRagBody *b = &r->b[0];
        f32 d[3] = {b->x[0] - r->safe[0], b->x[1] - r->safe[1], b->x[2] - r->safe[2]};
        const f32 l = norm3(d);
        if (l > 0.01f && osk_collision_raycast(col, r->safe, d, l + 1.f, &h)) {
            for (int k = 0; k < 3; k++) b->x[k] = h.point[k] + h.normal[k] * (b->r > 4.f ? b->r * 0.5f : 2.f);
        }
        memcpy(r->safe, b->x, sizeof r->safe);
    }
    for (u32 i = 0; i < r->n; i++) {
        OskRagBody *b = &r->b[i];
        for (u32 e = 0; e < b->balls; e++) {
            f32 c[3];
            qrot(b->q, b->ball[e], c);
            for (int k = 0; k < 3; k++) c[k] += b->x[k];
            if (!odd || i == 0) {
                const f32 up = b->r > 8.f ? b->r : 8.f, o[3] = {c[0], c[1], c[2] + up}, dn[3] = {0.f, 0.f, -1.f};
                b->has[e] &= 2;
                f32 z, n[3];
                if (osk_collision_raycast(col, o, dn, up + b->r + 24.f, &h) && h.normal[2] > 0.1f) {
                    memcpy(b->plane[e][0], h.normal, 12);
                    b->plane[e][0][3] = dot3(h.normal, h.point);
                    b->has[e] |= 1;
                } else if (osk_collision_terrain_height(col, c[0], c[1], &z, n) && c[2] < z && c[2] > z - 96.f) {
                    b->plane[e][0][0] = b->plane[e][0][1] = 0.f, b->plane[e][0][2] = 1.f, b->plane[e][0][3] = z;
                    b->has[e] |= 1;
                }
            } else {
                const f32 *f = r->b[b->parent].x;
                f32 d[3] = {c[0] - f[0], c[1] - f[1], c[2] - f[2]};
                const f32 l = norm3(d);
                b->has[e] &= 1;
                if (l > 0.5f && osk_collision_raycast(col, f, d, l + b->r, &h)) {
                    memcpy(b->plane[e][1], h.normal, 12);
                    b->plane[e][1][3] = dot3(h.normal, h.point);
                    b->has[e] |= 2;
                }
            }
        }
    }
}

int osk_ragdoll_step(OskRagdoll *r, const OskCollisionWorld *col, f32 dt) {
    if (!col) return 0;
    { /* nothing under it (its cell is not loaded, or gone again): it stays where it is until there is */
        const f32 dn[3] = {0.f, 0.f, -1.f}, o[3] = {r->b[0].x[0], r->b[0].x[1], r->b[0].x[2] + 32.f};
        f32 z, n[3];
        OskRayHit h;
        if (!osk_collision_raycast(col, o, dn, 8000.f, &h) && !osk_collision_terrain_height(col, o[0], o[1], &z, n)) {
            r->t += dt;
            return r->t > 8.f;
        }
    }
    look(r, col);
    r->carry += dt;
    u32 n = (u32)(r->carry / SUBSTEP + 0.5f);
    if (n > MAX_SUBSTEPS) n = MAX_SUBSTEPS, r->carry = 0.f;
    else r->carry -= (f32)n * SUBSTEP;
    const f32 h = SUBSTEP;
    /* it comes to rest: the longer it lies the less it stirs */
    const f32 spin = 1.f - (SPIN_DAMP + (r->t > 1.2f ? 6.f * (r->t - 1.2f) : 0.f)) * h, slow = 1.f - (0.1f + (r->t > 1.2f ? 3.f * (r->t - 1.2f) : 0.f)) * h;
    for (u32 s = 0; s < n; s++) {
        for (u32 i = 0; i < r->n; i++) {
            OskRagBody *b = &r->b[i];
            memcpy(b->px, b->x, sizeof b->px);
            memcpy(b->pq, b->q, sizeof b->pq);
            b->v[2] -= GRAVITY * h;
            for (int k = 0; k < 3; k++) b->x[k] += b->v[k] * h;
            qturn(b->q, b->w[0] * h, b->w[1] * h, b->w[2] * h);
        }
        for (u32 i = 1; i < r->n; i++) joint(r, i);
        for (u32 i = r->n - 1; i > 0; i--) joint(r, i);
        for (u32 i = 0; i < r->n; i++) contact(&r->b[i]);
        for (u32 i = 0; i < r->n; i++) {
            OskRagBody *b = &r->b[i];
            const f32 *q = b->q, *p = b->pq;
            f32 sp = 0.f;
            for (int k = 0; k < 3; k++) b->v[k] = (b->x[k] - b->px[k]) / h;
            for (u32 t = 0; t < 4; t++) { /* pushed out of something is not thrown off it */
                if (!(b->touch & (1u << t))) continue;
                const f32 *pl = b->plane[t >> 1][t & 1], off = dot3(b->v, pl) - 25.f;
                if (off > 0.f) for (int k = 0; k < 3; k++) b->v[k] -= pl[k] * off;
            }
            b->touch = 0;
            for (int k = 0; k < 3; k++) sp += b->v[k] * b->v[k];
            if (sp > 1200.f * 1200.f) for (int k = 0; k < 3; k++) b->v[k] *= 1200.f / sqrtf(sp);
            /* q * conj(p) */
            f32 dw = q[3] * p[3] + q[0] * p[0] + q[1] * p[1] + q[2] * p[2];
            f32 dq[3] = {-q[3] * p[0] + q[0] * p[3] - q[1] * p[2] + q[2] * p[1], -q[3] * p[1] + q[1] * p[3] - q[2] * p[0] + q[0] * p[2],
                         -q[3] * p[2] + q[2] * p[3] - q[0] * p[1] + q[1] * p[0]};
            const f32 k2 = (dw < 0.f ? -2.f : 2.f) / h;
            f32 ws = 0.f;
            for (int k = 0; k < 3; k++) b->w[k] = dq[k] * k2 * spin, ws += b->w[k] * b->w[k], b->v[k] *= slow;
            if (ws > 20.f * 20.f) for (int k = 0; k < 3; k++) b->w[k] *= 20.f / sqrtf(ws);
        }
    }
    r->t += dt;
    f32 v = 0.f, w = 0.f;
    for (u32 i = 0; i < r->n; i++) {
        const f32 a = dot3(r->b[i].v, r->b[i].v), c = dot3(r->b[i].w, r->b[i].w);
        if (a > v) v = a;
        if (c > w) w = c;
    }
    r->still = v < STILL_V * STILL_V && w < STILL_W * STILL_W ? r->still + dt : 0.f;
    return r->still > 0.35f || r->t > 8.f || (r->t > 4.f && v < 900.f);
}

void osk_ragdoll_push(OskRagdoll *r, const f32 vel[3]) {
    for (u32 i = 0; i < r->n; i++)
        for (int k = 0; k < 3; k++) r->b[i].v[k] += vel[k];
}

void osk_ragdoll_place(const OskRagdoll *r, f32 pos[3]) {
    f32 z = 1e30f;
    for (u32 i = 0; i < r->n; i++) {
        const OskRagBody *b = &r->b[i];
        for (u32 e = 0; e < b->balls; e++) {
            f32 c[3];
            qrot(b->q, b->ball[e], c);
            if (b->x[2] + c[2] - b->r < z) z = b->x[2] + c[2] - b->r;
        }
    }
    pos[0] = r->b[0].x[0], pos[1] = r->b[0].x[1], pos[2] = z;
}

void osk_ragdoll_pose(const OskRagdoll *r, const OskAnimSkeleton *skel, const f32 world[12], OskAnimMat34 *model) {
    f32 inv[12];
    inv34(world, inv);
    const f32 ws = sqrtf(world[0] * world[0] + world[4] * world[4] + world[8] * world[8]);
    /* the root's bones above it (they carry nothing that is seen) go with it */
    for (u32 i = 0; i < r->bones; i++) {
        const s16 p = skel->parent[i];
        const int k = r->body_of[i];
        if (p < 0) memcpy(model[i], r->local[i], sizeof model[i]);
        else mul34(model[p], r->local[i], model[i]);
        if (k < 0) continue;
        const OskRagBody *b = &r->b[k];
        f32 R[9], m[12], c[3], o[12];
        q_to_mat(b->q, R);
        qrot(b->q, b->com, c);
        const f32 s = b->scale * ws;
        for (int j = 0; j < 3; j++) m[j * 4] = R[j * 3] * s, m[j * 4 + 1] = R[j * 3 + 1] * s, m[j * 4 + 2] = R[j * 3 + 2] * s, m[j * 4 + 3] = b->x[j] - c[j];
        mul34(inv, m, o);
        for (int j = 0; j < 3; j++) {
            model[i][j * 4] = o[j * 4], model[i][j * 4 + 1] = o[j * 4 + 1], model[i][j * 4 + 2] = o[j * 4 + 2];
            if (k == 0) model[i][j * 4 + 3] = o[j * 4 + 3];
        }
    }
}
