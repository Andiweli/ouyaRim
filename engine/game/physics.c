/* engine/game/physics: see physics.h. */
#include "game/physics.h"

#include <math.h>
#include <stddef.h>
#include <string.h>

#include "core/profile.h"
#ifdef OSK_PHYS_DEBUG
#include <stdio.h>
#endif

#define SUBSTEP (1.f / 120.f)
#define MAX_SUBSTEPS 4
#define GRAVITY 686.f   /* havok's 9.8 m/s^2 in game units */
#define SLOP 0.4f       /* a corner may sink this far before it is pushed out (no jitter at rest) */
#define SPEC 3.f        /* contact planes are looked for this much beyond where a corner will be */
#define SLEEP_V 5.f
#define SLEEP_W 0.25f
#define SLEEP_S 0.5f
#define MAX_TRIS 768
#define MAX_V 2400.f    /* units/s */
#define MAX_W 40.f      /* rad/s */
#define BOUNCE_V 90.f   /* slower than this nothing bounces */
#define IMPACT_V 150.f

typedef struct Body {
    const OskPhysBody *def;
    u64 user;
    u16 gen;
    u8 used, awake, sphere, nc;
    u8 touch;           /* lying on another body this frame */
    f32 x[3], q[4], v[3], w[3];
    f32 px[3], pq[4];
    f32 fx[3], fq[4];   /* where it was when the frame began (rest is judged by the whole frame) */
    f32 cx[3], cq[4];   /* where it was when its contact planes were found */
    u8 cage;            /* frames since */
    f32 im, ii[3];      /* inverse mass, inverse principal moments (inertia frame) */
    f32 rot[9];         /* inertia frame -> object space */
    f32 com[3];         /* object space */
    f32 scale, r, rr;   /* placement scale; bounding radius about x; corner radius */
    f32 fric, rest, lin_damp, ang_damp;
    f32 still, age, impact_t;
    u32 material;
    u32 pmask;          /* corners with a contact plane this frame */
    f32 c[OSK_PHYS_MAX_VERTS][3];   /* corners, inertia frame, scaled */
    f32 pl[OSK_PHYS_MAX_VERTS][4];  /* their contact plane: n.p >= d keeps them out */
    f32 vn[OSK_PHYS_MAX_VERTS];     /* approach speed along it when found (restitution) */
} Body;

static struct {
    const OskPhysHeader *h;
    const OskPhysBody *defs;
    const f32 *verts, *planes;
    Body b[OSK_PHYS_SLOTS];
    u16 gen;
    f32 carry;
    OskPhysStats st;
    OskPhysImpactFn impact;
    void *impact_user;
    OskColTri tris[MAX_TRIS];
    f32 tpl[MAX_TRIS][4];    /* plane of each gathered triangle */
    f32 tmn[MAX_TRIS][3], tmx[MAX_TRIS][3];
} P;

/* ---------------------------------------------------------------- math */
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
static void qnorm(f32 *q) {
    const f32 l = sqrtf(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);
    if (l > 1e-8f) for (int k = 0; k < 4; k++) q[k] /= l;
    else q[0] = q[1] = q[2] = 0.f, q[3] = 1.f;
}
static void q_to_mat(const f32 *q, f32 m[9]) {
    const f32 x = q[0], y = q[1], z = q[2], w = q[3];
    m[0] = 1 - 2 * (y * y + z * z), m[1] = 2 * (x * y - z * w), m[2] = 2 * (x * z + y * w);
    m[3] = 2 * (x * y + z * w), m[4] = 1 - 2 * (x * x + z * z), m[5] = 2 * (y * z - x * w);
    m[6] = 2 * (x * z - y * w), m[7] = 2 * (y * z + x * w), m[8] = 1 - 2 * (x * x + y * y);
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
static inline void mv(const f32 m[9], const f32 *v, f32 *o) { /* o = m v */
    const f32 x = m[0] * v[0] + m[1] * v[1] + m[2] * v[2], y = m[3] * v[0] + m[4] * v[1] + m[5] * v[2],
              z = m[6] * v[0] + m[7] * v[1] + m[8] * v[2];
    o[0] = x, o[1] = y, o[2] = z;
}
static inline void mtv(const f32 m[9], const f32 *v, f32 *o) { /* o = m^T v */
    const f32 x = m[0] * v[0] + m[3] * v[1] + m[6] * v[2], y = m[1] * v[0] + m[4] * v[1] + m[7] * v[2],
              z = m[2] * v[0] + m[5] * v[1] + m[8] * v[2];
    o[0] = x, o[1] = y, o[2] = z;
}
/* q turned by the small world rotation d (axis * angle) */
static void qturn(f32 *q, f32 dx, f32 dy, f32 dz) {
    const f32 x = q[0], y = q[1], z = q[2], w = q[3];
    q[0] += 0.5f * (dx * w + dy * z - dz * y);
    q[1] += 0.5f * (dy * w + dz * x - dx * z);
    q[2] += 0.5f * (dz * w + dx * y - dy * x);
    q[3] += 0.5f * (-dx * x - dy * y - dz * z);
    qnorm(q);
}

/* ---------------------------------------------------------------- table */
int osk_phys_set_table(const void *payload, u32 size) {
    memset(&P.h, 0, sizeof P.h), P.defs = NULL, P.verts = P.planes = NULL;
    const OskPhysHeader *h = (const OskPhysHeader *)payload;
    if (!h || size < sizeof *h || h->magic != OSK_PHYSICS_MAGIC || h->version != OSK_PHYSICS_VERSION) return 0;
    const u64 need = sizeof *h + (u64)h->body_count * sizeof(OskPhysBody) + (u64)h->vert_count * 12u + (u64)h->plane_count * 16u;
    if (need > size) return 0;
    P.h = h;
    P.defs = (const OskPhysBody *)(h + 1);
    P.verts = (const f32 *)(const void *)(P.defs + h->body_count);
    P.planes = P.verts + h->vert_count * 3u;
    for (u32 i = 0; i < h->body_count; i++) {
        const OskPhysBody *d = &P.defs[i];
        if (d->vert_first + d->vert_count > h->vert_count || d->plane_first + d->plane_count > h->plane_count ||
            d->vert_count > OSK_PHYS_MAX_VERTS || !d->vert_count) {
            P.h = NULL;
            return 0;
        }
    }
    return 1;
}
u32 osk_phys_def_count(void) { return P.h ? P.h->body_count : 0u; }
const OskPhysBody *osk_phys_def(u64 key) {
    if (!P.h) return NULL;
    u32 lo = 0, hi = P.h->body_count;
    while (lo < hi) {
        const u32 m = (lo + hi) / 2;
        if (P.defs[m].mesh_key < key) lo = m + 1;
        else hi = m;
    }
    return lo < P.h->body_count && P.defs[lo].mesh_key == key ? &P.defs[lo] : NULL;
}

/* ---------------------------------------------------------------- bodies */
static Body *body_of(u32 h) {
    const u32 i = (h & 0xFFFFu) - 1u;
    if (!h || i >= OSK_PHYS_SLOTS || !P.b[i].used || P.b[i].gen != (u16)(h >> 16)) return NULL;
    return &P.b[i];
}
static u32 handle_of(const Body *b) { return (u32)b->gen << 16 | (u32)(b - P.b + 1); }

static u32 awake_count(void) {
    u32 n = 0;
    for (u32 i = 0; i < OSK_PHYS_SLOTS; i++) n += P.b[i].used && P.b[i].awake;
    return n;
}
static void sleep_body(Body *b) {
    b->awake = 0, b->still = 0.f;
    memset(b->v, 0, sizeof b->v), memset(b->w, 0, sizeof b->w);
    P.st.slept++;
}
/* Room for one more awake body: the one awake longest goes to sleep. */
static void make_room(void) {
    if (awake_count() < OSK_PHYS_AWAKE) return;
    Body *old = NULL;
    for (u32 i = 0; i < OSK_PHYS_SLOTS; i++)
        if (P.b[i].used && P.b[i].awake && (!old || P.b[i].age > old->age)) old = &P.b[i];
    if (old) sleep_body(old);
}
static void wake(Body *b) {
    if (b->awake) return;
    make_room();
    b->awake = 1, b->still = 0.f, b->age = 0.f, b->cage = 0;
    P.st.woke++;
}

static Body *new_slot(void) {
    Body *free_b = NULL, *sleeper = NULL;
    for (u32 i = 0; i < OSK_PHYS_SLOTS; i++) {
        if (!P.b[i].used) { free_b = &P.b[i]; break; }
        if (!P.b[i].awake && (!sleeper || P.b[i].age > sleeper->age)) sleeper = &P.b[i];
    }
    Body *b = free_b ? free_b : sleeper; /* full: the longest asleep gives its slot up (it keeps its last pose
                                            through the caller, who owns where things lie) */
    if (!b) return NULL;
    const u16 g = (u16)(++P.gen ? P.gen : ++P.gen);
    memset(b, 0, offsetof(Body, c));
    b->gen = g;
    b->used = 1;
    return b;
}

static void place(Body *b, const f32 world[12]) {
    const f32 s = sqrtf(world[0] * world[0] + world[4] * world[4] + world[8] * world[8]);
    b->scale = s > 1e-4f ? s : 1.f;
    f32 Rw[9], R[9];
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 3; j++) Rw[i * 3 + j] = world[i * 4 + j] / b->scale;
    /* R(q) = Rw * rot (object rotation times inertia frame) */
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 3; j++) R[i * 3 + j] = Rw[i * 3] * b->rot[j] + Rw[i * 3 + 1] * b->rot[3 + j] + Rw[i * 3 + 2] * b->rot[6 + j];
    mat_to_q(R, b->q);
    for (int i = 0; i < 3; i++)
        b->x[i] = world[i * 4] * b->com[0] + world[i * 4 + 1] * b->com[1] + world[i * 4 + 2] * b->com[2] + world[i * 4 + 3];
    memcpy(b->px, b->x, sizeof b->px), memcpy(b->pq, b->q, sizeof b->pq);
}

u32 osk_phys_add(const OskPhysBody *def, const f32 world[12], u64 user, int wake_it) {
    if (!def || !P.h) return OSK_PHYS_NONE;
    Body *b = new_slot();
    if (!b) return OSK_PHYS_NONE;
    b->def = def, b->user = user;
    memcpy(b->rot, def->rot, sizeof b->rot), memcpy(b->com, def->com, sizeof b->com);
    place(b, world);
    const f32 s = b->scale, m = def->mass > 0.05f ? def->mass : 0.05f;
    b->im = 1.f / m;
    for (int k = 0; k < 3; k++) {
        f32 I = def->inertia[k] * s * s;
        const f32 lo = m * def->radius * def->radius * s * s * 0.02f; /* a sliver spins, but not wildly */
        b->ii[k] = 1.f / (I > lo ? I : (lo > 1e-6f ? lo : 1e-6f));
    }
    const f32 *v = P.verts + def->vert_first * 3u;
    b->nc = (u8)def->vert_count;
    for (u32 i = 0; i < def->vert_count; i++) {
        const f32 o[3] = {v[i * 3] - def->com[0], v[i * 3 + 1] - def->com[1], v[i * 3 + 2] - def->com[2]};
        mtv(b->rot, o, b->c[i]);
        for (int k = 0; k < 3; k++) b->c[i][k] *= s;
    }
    b->r = def->radius * s, b->rr = 0.25f;
    b->fric = def->friction > 0.05f ? def->friction : 0.05f;
    b->rest = def->restitution < 0.f ? 0.f : def->restitution > 0.9f ? 0.9f : def->restitution;
    b->lin_damp = def->lin_damp, b->ang_damp = def->ang_damp > 0.02f ? def->ang_damp : 0.02f;
    b->material = def->material;
    if (wake_it) wake(b);
    return handle_of(b);
}

u32 osk_phys_add_sphere(f32 radius, f32 mass, const f32 world[12], u64 user) {
    Body *b = new_slot();
    if (!b) return OSK_PHYS_NONE;
    b->user = user, b->sphere = 1, b->nc = 1;
    const f32 I[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};
    memcpy(b->rot, I, sizeof I);
    place(b, world);
    b->scale = 1.f;
    const f32 m = mass > 0.05f ? mass : 0.05f, ii = 1.f / (0.4f * m * radius * radius);
    b->im = 1.f / m, b->ii[0] = b->ii[1] = b->ii[2] = ii;
    b->r = b->rr = radius;
    b->fric = 0.6f, b->rest = 0.15f, b->lin_damp = 0.05f, b->ang_damp = 0.4f;
    wake(b);
    return handle_of(b);
}

void osk_phys_remove(u32 h) {
    Body *b = body_of(h);
    if (b) b->used = 0, b->awake = 0;
}
void osk_phys_clear(void) {
    for (u32 i = 0; i < OSK_PHYS_SLOTS; i++) P.b[i].used = P.b[i].awake = 0;
}
u32 osk_phys_find(u64 user) {
    for (u32 i = 0; i < OSK_PHYS_SLOTS; i++)
        if (P.b[i].used && P.b[i].user == user) return handle_of(&P.b[i]);
    return OSK_PHYS_NONE;
}
u64 osk_phys_user(u32 h) {
    const Body *b = body_of(h);
    return b ? b->user : 0u;
}
int osk_phys_awake(u32 h) {
    const Body *b = body_of(h);
    return b && b->awake;
}

void osk_phys_push(u32 h, const f32 at[3], const f32 vel[3]) {
    Body *b = body_of(h);
    if (!b) return;
    wake(b);
    for (int k = 0; k < 3; k++) b->v[k] += vel[k];
    if (at && !b->sphere) { /* an off-centre blow turns it: as an impulse m * vel at `at` */
        f32 r[3] = {at[0] - b->x[0], at[1] - b->x[1], at[2] - b->x[2]}, L[3], R[9], lb[3];
        const f32 m = 1.f / b->im, J[3] = {vel[0] * m, vel[1] * m, vel[2] * m};
        cross3(r, J, L);
        q_to_mat(b->q, R);
        mtv(R, L, lb);
        for (int k = 0; k < 3; k++) lb[k] *= b->ii[k];
        mv(R, lb, L);
        for (int k = 0; k < 3; k++) b->w[k] += L[k];
    }
}
void osk_phys_spin(u32 h, const f32 w[3]) {
    Body *b = body_of(h);
    if (!b) return;
    wake(b);
    for (int k = 0; k < 3; k++) b->w[k] += w[k];
}

int osk_phys_matrix(u32 h, f32 world[12]) {
    const Body *b = body_of(h);
    if (!b) return 0;
    f32 R[9], M[9];
    q_to_mat(b->q, R);
    /* object -> world rotation = R(q) * rot^T, scaled */
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 3; j++)
            M[i * 3 + j] = (R[i * 3] * b->rot[j * 3] + R[i * 3 + 1] * b->rot[j * 3 + 1] + R[i * 3 + 2] * b->rot[j * 3 + 2]) * b->scale;
    for (int i = 0; i < 3; i++) {
        world[i * 4] = M[i * 3], world[i * 4 + 1] = M[i * 3 + 1], world[i * 4 + 2] = M[i * 3 + 2];
        world[i * 4 + 3] = b->x[i] - (M[i * 3] * b->com[0] + M[i * 3 + 1] * b->com[1] + M[i * 3 + 2] * b->com[2]);
    }
    return 1;
}
int osk_phys_sphere(u32 h, f32 c[3], f32 *r) {
    const Body *b = body_of(h);
    if (!b) return 0;
    memcpy(c, b->x, 12);
    *r = b->r;
    return 1;
}
u32 osk_phys_list(u32 *out, u32 max) {
    u32 n = 0;
    for (u32 i = 0; i < OSK_PHYS_SLOTS && n < max; i++)
        if (P.b[i].used) out[n++] = handle_of(&P.b[i]);
    return n;
}
void osk_phys_set_impact_fn(OskPhysImpactFn fn, void *user) { P.impact = fn, P.impact_user = user; }
const OskPhysStats *osk_phys_stats(void) { return &P.st; }

/* ---------------------------------------------------------------- solver */
/* Moves b so that its point at arm r (world, from x) goes `d` (world); returns the generalised inverse mass used. */
static void shift(Body *b, const f32 R[9], const f32 *r, const f32 *n, f32 lambda) {
    f32 rn[3], t[3];
    for (int k = 0; k < 3; k++) b->x[k] += n[k] * lambda * b->im;
    cross3(r, n, rn);
    mtv(R, rn, t);
    for (int k = 0; k < 3; k++) t[k] *= b->ii[k] * lambda;
    mv(R, t, rn);
    qturn(b->q, rn[0], rn[1], rn[2]);
}
static f32 inv_mass_at(const Body *b, const f32 R[9], const f32 *r, const f32 *n) {
    f32 rn[3], t[3];
    cross3(r, n, rn);
    mtv(R, rn, t);
    return b->im + t[0] * t[0] * b->ii[0] + t[1] * t[1] * b->ii[1] + t[2] * t[2] * b->ii[2];
}
static void corner_world(const Body *b, const f32 R[9], u32 i, f32 r[3], f32 p[3]) {
    if (b->sphere) r[0] = r[1] = r[2] = 0.f;
    else mv(R, b->c[i], r);
    for (int k = 0; k < 3; k++) p[k] = b->x[k] + r[k];
}

/* Contact planes for b's corners from the triangles near it (once a frame). */
static void find_contacts(Body *b, const OskCollisionWorld *col, f32 dt) {
    f32 Rm[9];
    q_to_mat(b->q, Rm);
    const f32 sp = sqrtf(dot3(b->v, b->v)) + sqrtf(dot3(b->w, b->w)) * b->r, reach = sp * dt + SPEC + b->rr;
    f32 mn[3], mx[3];
    for (int k = 0; k < 3; k++) mn[k] = b->x[k] - b->r - reach, mx[k] = b->x[k] + b->r + reach;
    mn[2] -= GRAVITY * dt * dt;
    const u64 g0 = osk_time_us();
    const u32 nt = osk_collision_gather(col, mn, mx, P.tris, MAX_TRIS);
    P.st.gather_us += (f32)(osk_time_us() - g0);
    P.st.tris += nt;
    /* triangles whose plane passes within reach of the body's bounding sphere, and whose box meets it: the few that
     * matter (a bucket of a building's mesh brings hundreds that do not) */
    const f32 R = b->r + reach + b->rr;
    u32 keep = 0;
    for (u32 t = 0; t < nt; t++) {
        const f32 *a = P.tris[t].v[0], *bb = P.tris[t].v[1], *c = P.tris[t].v[2];
        f32 lo[3], hi[3];
        for (int k = 0; k < 3; k++) {
            lo[k] = fminf(a[k], fminf(bb[k], c[k])) - 0.5f;
            hi[k] = fmaxf(a[k], fmaxf(bb[k], c[k])) + 0.5f;
        }
        if (b->x[0] + R < lo[0] || b->x[0] - R > hi[0] || b->x[1] + R < lo[1] || b->x[1] - R > hi[1] ||
            b->x[2] + R + GRAVITY * dt * dt < lo[2] || b->x[2] - R - GRAVITY * dt * dt > hi[2])
            continue;
        f32 e1[3] = {bb[0] - a[0], bb[1] - a[1], bb[2] - a[2]}, e2[3] = {c[0] - a[0], c[1] - a[1], c[2] - a[2]}, n[3];
        cross3(e1, e2, n);
        if (norm3(n) < 1e-6f) continue;
        const f32 dpl = dot3(n, a), sx = dot3(n, b->x) - dpl;
        if (sx > R || sx < -R - 24.f) continue;
        if (P.tris[t].owner == OSK_COL_OWNER_NONE && n[2] < 0.f) n[0] = -n[0], n[1] = -n[1], n[2] = -n[2]; /* terrain faces up */
        if (keep != t) P.tris[keep] = P.tris[t];
        memcpy(P.tpl[keep], n, 12);
        P.tpl[keep][3] = dot3(n, a);
        memcpy(P.tmn[keep], lo, 12), memcpy(P.tmx[keep], hi, 12);
        keep++;
    }
    b->pmask = 0;
    P.st.kept += keep;
    if (!keep) return;
    for (u32 i = 0; i < b->nc; i++) {
        f32 r[3], p[3], vc[3];
        corner_world(b, Rm, i, r, p);
        cross3(b->w, r, vc);
        for (int k = 0; k < 3; k++) vc[k] += b->v[k];
        vc[2] -= GRAVITY * dt;
        const f32 cr = sqrtf(dot3(vc, vc)) * dt + SPEC + b->rr;
        f32 best = 1e30f;
        for (u32 t = 0; t < keep; t++) {
            if (p[0] + cr < P.tmn[t][0] || p[0] - cr > P.tmx[t][0] || p[1] + cr < P.tmn[t][1] || p[1] - cr > P.tmx[t][1] ||
                p[2] + cr < P.tmn[t][2] || p[2] - cr > P.tmx[t][2])
                continue;
            f32 n[3] = {P.tpl[t][0], P.tpl[t][1], P.tpl[t][2]}, d = P.tpl[t][3];
            f32 s = dot3(n, p) - d;
            /* two-sided: the side the corner is on (a little behind still counts as in front: it sank, it did not
             * pass through); terrain only from above */
            if (s < -(b->rr + 2.f) && P.tris[t].owner != OSK_COL_OWNER_NONE) n[0] = -n[0], n[1] = -n[1], n[2] = -n[2], d = -d, s = -s;
            if (s < -(b->rr + 24.f)) continue; /* far under terrain: not this one */
            const f32 vn = dot3(vc, n);
            if (s > b->rr + SPEC + (vn < 0.f ? -vn * dt : 0.f)) continue;
            /* over the triangle? (its projection inside, with the corner's radius to spare) */
            const f32 *a = P.tris[t].v[0], *bb = P.tris[t].v[1], *c = P.tris[t].v[2];
            const f32 q[3] = {p[0] - n[0] * s, p[1] - n[1] * s, p[2] - n[2] * s};
            const f32 *vv[3] = {a, bb, c};
            int out = 0;
            for (int e = 0; e < 3 && !out; e++) {
                const f32 *u = vv[e], *w = vv[(e + 1) % 3];
                f32 ed[3] = {w[0] - u[0], w[1] - u[1], w[2] - u[2]}, en[3], uq[3] = {q[0] - u[0], q[1] - u[1], q[2] - u[2]};
                cross3(ed, n, en);
                const f32 l = norm3(en);
                if (l < 1e-6f) { out = 1; break; }
                const f32 dist = dot3(en, uq);
                /* the third vertex is on the inside */
                const f32 *o = vv[(e + 2) % 3];
                const f32 od = (o[0] - u[0]) * en[0] + (o[1] - u[1]) * en[1] + (o[2] - u[2]) * en[2];
                if ((od < 0.f ? dist : -dist) > b->rr + 0.5f) out = 1;
            }
            if (out) continue;
            if (s < best) {
                best = s;
                memcpy(b->pl[i], n, 12);
                b->pl[i][3] = d + b->rr;
                b->vn[i] = vn;
            }
        }
        if (best < 1e29f) b->pmask |= 1u << i;
    }
}

/* Corners of a inside b's hull (or sphere) push both apart. */
static void pair(Body *a, Body *b) {
    f32 Ra[9], Rb[9];
    q_to_mat(a->q, Ra), q_to_mat(b->q, Rb);
    const f32 *bp = b->def ? P.planes + b->def->plane_first * 4u : NULL;
    const u32 bn = b->def ? b->def->plane_count : 0u;
    for (u32 i = 0; i < a->nc; i++) {
        f32 r[3], p[3], l[3], d[3] = {0};
        corner_world(a, Ra, i, r, p);
        f32 n[3], depth;
        if (b->sphere) {
            for (int k = 0; k < 3; k++) n[k] = p[k] - b->x[k];
            const f32 len = norm3(n);
            depth = b->r + a->rr - len;
            if (depth <= 0.f || len < 1e-4f) continue;
        } else {
            /* the point in b's object space: p_o = rot * (R^T (p - x)) / scale + com */
            f32 rel[3] = {p[0] - b->x[0], p[1] - b->x[1], p[2] - b->x[2]}, li[3];
            mtv(Rb, rel, li);
            mv(b->rot, li, l);
            for (int k = 0; k < 3; k++) l[k] = l[k] / b->scale + b->com[k];
            f32 most = -1e30f;
            u32 mj = 0;
            int in = 1;
            for (u32 j = 0; j < bn && in; j++) {
                const f32 *pl = bp + j * 4u, s = (pl[0] * l[0] + pl[1] * l[1] + pl[2] * l[2] - pl[3]) * b->scale - a->rr;
                if (s >= 0.f) in = 0;
                else if (s > most) most = s, mj = j;
            }
            if (!in) continue;
            depth = -most;
            const f32 *pl = bp + mj * 4u;
            mtv(b->rot, pl, d); /* object -> inertia frame (rot^T n) */
            mv(Rb, d, n);
        }
        if (depth > 6.f) depth = 6.f;
        f32 rb[3] = {p[0] - b->x[0], p[1] - b->x[1], p[2] - b->x[2]};
        const f32 wa = inv_mass_at(a, Ra, r, n), wb = b->awake ? inv_mass_at(b, Rb, rb, n) : 0.f;
        if (wa + wb <= 0.f) continue;
        const f32 lam = depth / (wa + wb);
        shift(a, Ra, r, n, lam);
        if (b->awake) {
            const f32 m[3] = {-n[0], -n[1], -n[2]};
            shift(b, Rb, rb, m, lam);
        } else if (depth > 1.f) wake(b);
        q_to_mat(a->q, Ra);
        if (b->awake) q_to_mat(b->q, Rb);
        if (n[2] > 0.5f) a->touch = 1;
        if (n[2] < -0.5f) b->touch = 1;
        /* friction: a's touching point may slip over b's surface no further than mu * depth */
        {
            f32 Rpa[9], Rpb[9], ra0[3], p0a[3], pb0[3], li[3], sl[3];
            q_to_mat(a->pq, Rpa);
            if (a->sphere) {
                const f32 down[3] = {-n[0] * a->rr, -n[1] * a->rr, -n[2] * a->rr};
                f32 lo[3];
                memcpy(ra0, down, sizeof ra0);
                mtv(Rpa, down, lo);
                mv(Ra, lo, r);
                for (int k = 0; k < 3; k++) p[k] = a->x[k] + r[k];
            } else {
                mv(Rpa, a->c[i], ra0);
                corner_world(a, Ra, i, r, p);
            }
            for (int k = 0; k < 3; k++) p0a[k] = a->px[k] + ra0[k];
            /* the point of b under it, where that point of b was a substep ago */
            const f32 rel[3] = {p[0] - b->x[0], p[1] - b->x[1], p[2] - b->x[2]};
            mtv(Rb, rel, li);
            if (b->awake) {
                q_to_mat(b->pq, Rpb);
                mv(Rpb, li, pb0);
                for (int k = 0; k < 3; k++) pb0[k] += b->px[k];
            } else memcpy(pb0, p, sizeof pb0);
            for (int k = 0; k < 3; k++) sl[k] = p0a[k] - pb0[k]; /* undo (a's move) - (b's move) */
            const f32 sn = dot3(sl, n);
            for (int k = 0; k < 3; k++) sl[k] -= n[k] * sn;
            f32 l = norm3(sl);
            const f32 mu = sqrtf(a->fric * b->fric), most = mu * (depth + GRAVITY * SUBSTEP * SUBSTEP * 0.5f) * 1.6f;
            if (l > 1e-6f) {
                if (l > most) l = most;
                rb[0] = p[0] - b->x[0], rb[1] = p[1] - b->x[1], rb[2] = p[2] - b->x[2];
                const f32 fa = inv_mass_at(a, Ra, r, sl), fb = b->awake ? inv_mass_at(b, Rb, rb, sl) : 0.f;
                if (fa + fb > 0.f) {
                    const f32 lt = l / (fa + fb);
                    shift(a, Ra, r, sl, lt);
                    q_to_mat(a->q, Ra);
                    if (b->awake) {
                        const f32 m[3] = {-sl[0], -sl[1], -sl[2]};
                        shift(b, Rb, rb, m, lt);
                        q_to_mat(b->q, Rb);
                    }
                }
            }
        }
    }
}

/* A character's capsule shoves the body's corners out of it (sideways mostly; it walks through clutter). */
static int shove(Body *b, const OskPhysChar *c, int apply) {
    const f32 lo = c->feet[2] + c->radius, hi = c->feet[2] + c->height - c->radius;
    f32 dx = b->x[0] - c->feet[0], dy = b->x[1] - c->feet[1];
    if (dx * dx + dy * dy > (b->r + c->radius) * (b->r + c->radius) || b->x[2] + b->r < c->feet[2] ||
        b->x[2] - b->r > c->feet[2] + c->height)
        return 0;
    f32 R[9];
    q_to_mat(b->q, R);
    int hit = 0;
    for (u32 i = 0; i < b->nc; i++) {
        f32 r[3], p[3];
        corner_world(b, R, i, r, p);
        const f32 z = p[2] < lo ? lo : p[2] > hi ? hi : p[2];
        f32 n[3] = {p[0] - c->feet[0], p[1] - c->feet[1], p[2] - z};
        const f32 len = norm3(n), depth = c->radius + b->rr - len;
        if (depth <= 0.f || len < 1e-4f) continue;
        hit = 1;
        if (!apply) return 1;
        const f32 w = inv_mass_at(b, R, r, n);
        if (w <= 0.f) continue;
        shift(b, R, r, n, (depth > 4.f ? 4.f : depth) / w);
        q_to_mat(b->q, R);
    }
    if (hit && apply) { /* it is carried along with the walker, a little */
        const f32 k = 0.15f;
        for (int a = 0; a < 2; a++) b->x[a] += c->vel[a] * k * SUBSTEP;
    }
    return hit;
}

static void contacts(Body *b, f32 h, u32 pass) {
    f32 R[9];
    q_to_mat(b->q, R);
    f32 Rp[9];
    q_to_mat(b->pq, Rp);
    for (u32 ii = 0; ii < b->nc; ii++) {
        const u32 i = pass & 1u ? b->nc - 1u - ii : ii; /* each way in turn: one way only leans it */
        if (!(b->pmask & (1u << i))) continue;
        f32 r[3], p[3];
        corner_world(b, R, i, r, p);
        const f32 *n = b->pl[i];
        const f32 pen = n[3] - dot3(n, p);
        if (pen <= -SLOP) continue;
        if (pen > 0.f) { /* all the way out each substep: velocities come from positions, so this is rest */
            const f32 w = inv_mass_at(b, R, r, n);
            if (w > 0.f) shift(b, R, r, n, (pen > 8.f ? 8.f : pen) / w);
            q_to_mat(b->q, R);
        }
        /* friction: the touching point may slide no further than mu * (how hard it was pressed) */
        f32 r0[3], p0[3], sl[3];
        if (b->sphere) { /* the material point that touched last substep, where it is now */
            const f32 down[3] = {-n[0] * b->rr, -n[1] * b->rr, -n[2] * b->rr};
            f32 lo[3];
            memcpy(r0, down, sizeof r0);
            mtv(Rp, down, lo);
            mv(R, lo, r);
            for (int k = 0; k < 3; k++) p[k] = b->x[k] + r[k];
        } else {
            mv(Rp, b->c[i], r0);
            corner_world(b, R, i, r, p);
        }
        for (int k = 0; k < 3; k++) p0[k] = b->px[k] + r0[k];
        for (int k = 0; k < 3; k++) sl[k] = p0[k] - p[k];
        const f32 sn = dot3(sl, n);
        for (int k = 0; k < 3; k++) sl[k] -= n[k] * sn;
        f32 l = norm3(sl);
        const f32 press = (pen > 0.f ? pen : 0.f) + GRAVITY * h * h * 0.5f;
        const f32 most = b->fric * press * 1.6f;
        if (l < 1e-6f) continue;
        if (l > most) l = most;
        const f32 w = inv_mass_at(b, R, r, sl);
        if (w > 0.f) shift(b, R, r, sl, l / w);
        q_to_mat(b->q, R);
    }
}

void osk_phys_step(const OskCollisionWorld *col, f32 dt, const OskPhysChar *chars, u32 nchar) {
    const u64 t0 = osk_time_us();
    P.st.contacts = P.st.tris = 0;
    P.st.gather_us = P.st.find_us = 0.f;
    P.st.kept = P.st.reused = 0;
    if (dt <= 0.f || !col) return;
    if (dt > 0.1f) dt = 0.1f;
    /* sleeping bodies a character walks into wake */
    for (u32 i = 0; i < OSK_PHYS_SLOTS; i++) {
        Body *b = &P.b[i];
        if (!b->used) continue;
        b->age += dt;
        if (b->awake) continue;
        for (u32 c = 0; c < nchar; c++) {
            const f32 sp = chars[c].vel[0] * chars[c].vel[0] + chars[c].vel[1] * chars[c].vel[1];
            if (sp > 25.f && shove(b, &chars[c], 0)) { wake(b); break; }
        }
    }
    u32 n_awake = 0;
    for (u32 i = 0; i < OSK_PHYS_SLOTS; i++) {
        Body *b = &P.b[i];
        if (!b->used || !b->awake) continue;
        n_awake++;
        memcpy(b->fx, b->x, sizeof b->fx), memcpy(b->fq, b->q, sizeof b->fq);
        b->touch = 0;
        /* the world does not move: planes found while it lies (nearly) where it is now still hold, for a few frames */
        const f32 dx = b->x[0] - b->cx[0], dy = b->x[1] - b->cx[1], dz = b->x[2] - b->cx[2];
        const f32 cqd = fabsf(b->q[0] * b->cq[0] + b->q[1] * b->cq[1] + b->q[2] * b->cq[2] + b->q[3] * b->cq[3]);
        const f32 spd2 = dot3(b->v, b->v) * dt * dt;
        if (b->cage && b->cage < 6 && dx * dx + dy * dy + dz * dz < 0.5f && spd2 < 0.25f && cqd > 0.99995f) {
            b->cage++;
            P.st.reused++;
        } else {
            const u64 f0 = osk_time_us();
            find_contacts(b, col, dt);
            P.st.find_us += (f32)(osk_time_us() - f0);
            memcpy(b->cx, b->x, sizeof b->cx), memcpy(b->cq, b->q, sizeof b->cq);
            b->cage = 1;
        }
        for (u32 k = 0; k < b->nc; k++) P.st.contacts += (b->pmask >> k) & 1u;
    }
    P.carry += dt;
    u32 n = (u32)(P.carry / SUBSTEP + 0.5f);
    if (n > MAX_SUBSTEPS) n = MAX_SUBSTEPS, P.carry = 0.f;
    else P.carry -= (f32)n * SUBSTEP;
    const f32 h = SUBSTEP;
    for (u32 s = 0; s < n && n_awake; s++) {
        for (u32 i = 0; i < OSK_PHYS_SLOTS; i++) {
            Body *b = &P.b[i];
            if (!b->used || !b->awake) continue;
            memcpy(b->px, b->x, sizeof b->px), memcpy(b->pq, b->q, sizeof b->pq);
            b->v[2] -= GRAVITY * h;
            for (int k = 0; k < 3; k++) b->x[k] += b->v[k] * h;
            qturn(b->q, b->w[0] * h, b->w[1] * h, b->w[2] * h);
        }
        for (u32 i = 0; i < OSK_PHYS_SLOTS; i++) {
            Body *a = &P.b[i];
            if (!a->used || !a->awake) continue;
            for (u32 j = 0; j < OSK_PHYS_SLOTS; j++) {
                Body *b = &P.b[j];
                if (j == i || !b->used || (b->awake && j < i)) continue;
                const f32 d[3] = {a->x[0] - b->x[0], a->x[1] - b->x[1], a->x[2] - b->x[2]}, rr = a->r + b->r + 1.f;
                if (dot3(d, d) > rr * rr) continue;
                pair(a, b);
                if (b->awake) pair(b, a);
            }
            for (u32 c = 0; c < nchar; c++) shove(a, &chars[c], 1);
            contacts(a, h, s);
        }
        for (u32 i = 0; i < OSK_PHYS_SLOTS; i++) {
            Body *b = &P.b[i];
            if (!b->used || !b->awake) continue;
            for (int k = 0; k < 3; k++) b->v[k] = (b->x[k] - b->px[k]) / h;
            const f32 *q = b->q, *p = b->pq;
            const f32 dw = q[3] * p[3] + q[0] * p[0] + q[1] * p[1] + q[2] * p[2];
            const f32 dq[3] = {-q[3] * p[0] + q[0] * p[3] - q[1] * p[2] + q[2] * p[1], -q[3] * p[1] + q[1] * p[3] - q[2] * p[0] + q[0] * p[2],
                               -q[3] * p[2] + q[2] * p[3] - q[0] * p[1] + q[1] * p[0]};
            const f32 k2 = (dw < 0.f ? -2.f : 2.f) / h;
            for (int k = 0; k < 3; k++) b->w[k] = dq[k] * k2;
            /* bounce: corners that came in fast leave at restitution times that speed; all of them at once from the
             * same velocities (one at a time, a flat landing would set it spinning) */
            f32 R[9], dv[3] = {0}, dwb[3] = {0};
            q_to_mat(b->q, R);
            u32 nb = 0;
            for (u32 c = 0; c < b->nc; c++) {
                if (!(b->pmask & (1u << c))) continue;
                f32 r[3], pc[3], vc[3];
                corner_world(b, R, c, r, pc);
                const f32 *pl = b->pl[c];
                if (pl[3] - dot3(pl, pc) < -SLOP) continue;
                cross3(b->w, r, vc);
                for (int k = 0; k < 3; k++) vc[k] += b->v[k];
                const f32 vin = b->vn[c], vn = dot3(vc, pl);
                if (vin < -IMPACT_V && P.impact && b->impact_t <= 0.f) {
                    P.impact(P.impact_user, handle_of(b), b->user, pc, -vin, b->material);
                    b->impact_t = 0.15f;
                }
                if (vin < -BOUNCE_V) {
                    const f32 want = -vin * b->rest, w = inv_mass_at(b, R, r, pl);
                    if (vn < want && w > 0.f) {
                        const f32 j = (want - vn) / w;
                        f32 rn[3], t[3];
                        for (int k = 0; k < 3; k++) dv[k] += pl[k] * j * b->im;
                        cross3(r, pl, rn);
                        mtv(R, rn, t);
                        for (int k = 0; k < 3; k++) t[k] *= b->ii[k] * j;
                        mv(R, t, rn);
                        for (int k = 0; k < 3; k++) dwb[k] += rn[k];
                        nb++;
                    }
                    b->vn[c] = 0.f; /* once */
                }
            }
            if (nb) {
                const f32 f = 1.f / (f32)nb;
                for (int k = 0; k < 3; k++) b->v[k] += dv[k] * f, b->w[k] += dwb[k] * f;
            }
            /* havok's damping (per second) */
            const f32 lk = 1.f - b->lin_damp * h, ak = 1.f - b->ang_damp * h;
            f32 vv = 0.f, ww = 0.f;
            for (int k = 0; k < 3; k++) b->v[k] *= lk, b->w[k] *= ak, vv += b->v[k] * b->v[k], ww += b->w[k] * b->w[k];
            if (vv > MAX_V * MAX_V) for (int k = 0; k < 3; k++) b->v[k] *= MAX_V / sqrtf(vv);
            if (ww > MAX_W * MAX_W) for (int k = 0; k < 3; k++) b->w[k] *= MAX_W / sqrtf(ww);
        }
    }
    /* rest */
    for (u32 i = 0; i < OSK_PHYS_SLOTS; i++) {
        Body *b = &P.b[i];
        if (!b->used || !b->awake) continue;
        if (b->impact_t > 0.f) b->impact_t -= dt;
        /* how far it went this frame, not how the last substep left it (the solver's two directions of pass
         * cancel over a frame and would keep it awake forever) */
        const f32 d[3] = {b->x[0] - b->fx[0], b->x[1] - b->fx[1], b->x[2] - b->fx[2]};
        const f32 cq = fabsf(b->q[0] * b->fq[0] + b->q[1] * b->fq[1] + b->q[2] * b->fq[2] + b->q[3] * b->fq[3]);
        const f32 ang = 2.f * acosf(cq > 1.f ? 1.f : cq), vv = dot3(d, d) / (dt * dt), ww = ang * ang / (dt * dt);
        const int resting = b->pmask != 0 || b->touch;
        b->still = vv < SLEEP_V * SLEEP_V && ww < SLEEP_W * SLEEP_W && resting ? b->still + dt : 0.f;
        /* lying on something, hardly moving, for a long time: rest (a sliver that rocks forever) */
        if (b->still > SLEEP_S || (b->age > 10.f && resting && vv < 30.f * 30.f) || b->age > 30.f) sleep_body(b);
        /* fell out of the world */
        if (b->x[2] < -60000.f) b->used = 0, b->awake = 0;
    }
    P.st.bodies = 0, P.st.awake = 0;
    for (u32 i = 0; i < OSK_PHYS_SLOTS; i++) P.st.bodies += P.b[i].used, P.st.awake += P.b[i].used && P.b[i].awake;
    P.st.us = (f32)(osk_time_us() - t0);
#ifdef OSK_PHYS_DEBUG
    for (u32 i = 0; i < OSK_PHYS_SLOTS; i++) {
        const Body *b = &P.b[i];
        if (b->used && b->awake && ((u32)(b->age * 60.f + 0.5f) % 30u) == 0u)
            printf("  body %u age %.2f x %.2f %.2f %.2f v %.2f %.2f %.2f w %.3f %.3f %.3f mask %x still %.2f\n", i, (double)b->age,
                   (double)b->x[0], (double)b->x[1], (double)b->x[2], (double)b->v[0], (double)b->v[1], (double)b->v[2],
                   (double)b->w[0], (double)b->w[1], (double)b->w[2], (unsigned)b->pmask, (double)b->still);
    }
#endif
}
