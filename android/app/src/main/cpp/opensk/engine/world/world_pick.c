/* osk_world_pick_ref (world_prop.h): the reference a ray meets first.
 *
 * What has collision is met by the collider's ray, which also stops at walls and the ground. The rest (plants, small
 * clutter, whatever has no shape or whose shape is not in memory) is met by its mesh's box, or its sphere while the mesh
 * loads, and only in front of that. */
#include "world/world_prop.h"

#include <math.h>
#include <string.h>

#include "world/world_landscape.h"
#include "world/world_prop_int.h"

static struct {
    OskWorldPickKindFn fn;
    void *user;
} K;
static OskWorldPropCollider s_col;
static int s_has_col;

void osk_world_pick_set_kind_fn(OskWorldPickKindFn fn, void *user) { K.fn = fn, K.user = user; }
void wp_pick_collider(const OskWorldPropCollider *c) {
    s_has_col = c != NULL && c->ray != NULL;
    if (c) s_col = *c;
}

static u32 ref_kind(const OskCellRef *r) {
    const u32 k = K.fn ? K.fn(K.user, r->base_form_id) : 0;
    if (k) return k;
    if (r->flags & OSK_REFF_DOOR) return OSK_PICK_DOOR;
    if (r->flags & OSK_REFF_ACTIVATOR) return OSK_PICK_ACTI;
    if (r->flags & OSK_REFF_CONTAINER) return OSK_PICK_CONT;
    if (r->flags & OSK_REFF_FLORA) return OSK_PICK_FLOR;
    if (r->flags & OSK_REFF_LIGHT) return OSK_PICK_LIGH;
    return OSK_PICK_OTHER;
}

/* Entry into a box in the object's space; from inside: the point nearest its middle, if that lies ahead. */
static int ray_box(const f32 o[3], const f32 d[3], const f32 mn[3], const f32 mx[3], f32 *t, int *axis) {
    f32 t0 = -1e30f, t1 = 1e30f;
    *axis = -1;
    for (int a = 0; a < 3; a++) {
        if (fabsf(d[a]) < 1e-12f) {
            if (o[a] < mn[a] || o[a] > mx[a]) return 0;
            continue;
        }
        f32 x = (mn[a] - o[a]) / d[a], y = (mx[a] - o[a]) / d[a];
        if (x > y) { const f32 s = x; x = y, y = s; }
        if (x > t0) t0 = x, *axis = a;
        if (y < t1) t1 = y;
    }
    if (t0 > t1 || t1 < 0.f) return 0;
    if (t0 < 0.f) {
        f32 num = 0.f, den = 0.f;
        for (int a = 0; a < 3; a++) num += (0.5f * (mn[a] + mx[a]) - o[a]) * d[a], den += d[a] * d[a];
        *axis = -1;
        if (num < 0.f) return 0;
        t0 = num / den;
    }
    *t = t0;
    return 1;
}
/* True if the ray [0, max_t] intersects the axis-aligned box [mn, mx] (including origin inside box pointing any direction). */
static int ray_aabb_hit(const f32 o[3], const f32 d[3], const f32 mn[3], const f32 mx[3], f32 max_t) {
    f32 t0 = 0.f, t1 = max_t;
    for (int a = 0; a < 3; a++) {
        if (fabsf(d[a]) < 1e-12f) {
            if (o[a] < mn[a] || o[a] > mx[a]) return 0;
            continue;
        }
        f32 x = (mn[a] - o[a]) / d[a], y = (mx[a] - o[a]) / d[a];
        if (x > y) { const f32 s = x; x = y, y = s; }
        if (x > t0) t0 = x;
        if (y < t1) t1 = y;
        if (t0 > t1) return 0;
    }
    return t1 >= 0.f;
}
static int ray_sphere(const f32 o[3], const f32 d[3], const f32 s[4], f32 *t) { /* unit d */
    const f32 v[3] = {s[0] - o[0], s[1] - o[1], s[2] - o[2]}, b = v[0] * d[0] + v[1] * d[1] + v[2] * d[2];
    const f32 vv = v[0] * v[0] + v[1] * v[1] + v[2] * v[2], h = s[3] * s[3] - (vv - b * b);
    if (h < 0.f) return 0;
    const f32 sh = sqrtf(h);
    if (b + sh < 0.f) return 0;
    *t = b > sh ? b - sh : 0.f;
    return 1;
}
/* A mesh at `world`, whose axes all have the same length. */
static int ray_mesh(const f32 o[3], const f32 d[3], OskResMesh m, const f32 world[12], const f32 sphere[4], f32 *t, f32 n[3]) {
    f32 mn[3], mx[3];
    for (int a = 0; a < 3; a++) n[a] = -d[a];
    if (!ray_sphere(o, d, sphere, t)) return 0;
    if (!m || !osk_res_mesh_bounds(m, mn, mx)) return 1;
    const f32 s2 = world[0] * world[0] + world[4] * world[4] + world[8] * world[8];
    if (!(s2 > 1e-12f)) return 0;
    f32 lo[3], ld[3];
    for (int a = 0; a < 3; a++) {
        lo[a] = (world[a] * (o[0] - world[3]) + world[4 + a] * (o[1] - world[7]) + world[8 + a] * (o[2] - world[11])) / s2;
        ld[a] = (world[a] * d[0] + world[4 + a] * d[1] + world[8 + a] * d[2]) / s2; /* t stays in world units */
    }
    int axis;
    if (!ray_box(lo, ld, mn, mx, t, &axis)) return 0;
    if (axis >= 0) {
        const f32 k = (ld[axis] > 0.f ? -1.f : 1.f) / sqrtf(s2);
        for (int a = 0; a < 3; a++) n[a] = world[a * 4 + axis] * k;
    }
    return 1;
}

typedef struct Pick {
    const f32 *o, *d;
    f32 best;
    u32 mask;
    OskWorldPickHit *hit;
    int found;
} Pick;

static void take(Pick *p, const OskWorldCell *c, u32 ri, u32 kind, f32 t, const f32 n[3], int exact) {
    const OskCellRef *r = &c->refs[ri];
    OskWorldPickHit *h = p->hit;
    p->best = t;
    p->found = 1;
    h->ref_id = r->form_id;
    h->base_form_id = r->base_form_id;
    h->cell_id = c->id;
    h->ref_index = ri;
    h->kind = kind;
    h->dist = t;
    for (int a = 0; a < 3; a++) h->pos[a] = p->o[a] + p->d[a] * t, h->normal[a] = n[a];
    h->exact = (u8)exact;
    h->ref = r;
}
/* 0 = not one to look at by its bounds */
static u32 wanted(const Pick *p, const OskWorldCell *c, u32 ri) {
    const OskCellRef *r = &c->refs[ri];
    const u32 kind = ref_kind(r);
    return (kind & p->mask) && !we_ref_off(c->id, ri) ? kind : 0;
}
static int shaped(u64 mesh) { return s_has_col && s_col.solid && mesh && s_col.solid(s_col.user, mesh); }
static u64 ref_mesh_key(const OskWorldCell *c, u32 ri) {
    const u16 m = c->refs[ri].mesh_index;
    return m < c->mesh_count ? c->mesh_keys[m] : 0;
}
static void try_at(Pick *p, const OskWorldCell *c, u32 ri, u64 key, OskResMesh m, const f32 world[12], const f32 sphere[4]) {
    f32 t, n[3];
    if (!ray_mesh(p->o, p->d, m, world, sphere, &t, n) || t >= p->best) return;
    const u32 kind = wanted(p, c, ri);
    if (kind && !shaped(key)) take(p, c, ri, kind, t, n, 0);
}
static void moved_sphere(const OskCellRef *r, const f32 world[12], f32 o[4]) {
    const f32 s = r->scale > 0.f ? r->scale : 1.f, k = 1.f / (s * s);
    const f32 d[3] = {r->sphere[0] - r->world[3], r->sphere[1] - r->world[7], r->sphere[2] - r->world[11]};
    f32 c[3];
    for (int a = 0; a < 3; a++) c[a] = (r->world[a] * d[0] + r->world[4 + a] * d[1] + r->world[8 + a] * d[2]) * k;
    osk_m34_point(world, c, o);
    o[3] = r->sphere[3];
}

int osk_world_pick_ref(const f32 origin[3], const f32 dir[3], f32 max_dist, u32 mask, OskWorldPickHit *out) {
    OskWorldPickHit tmp;
    const f32 len = sqrtf(dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2]);
    if (!(len > 1e-9f) || !(max_dist > 0.f)) return 0;
    const f32 d[3] = {dir[0] / len, dir[1] / len, dir[2] / len};
    Pick p = {origin, d, max_dist, mask, out ? out : &tmp, 0};
    memset(p.hit, 0, sizeof *p.hit);

    OskWorldPropSolid s;
    if (s_has_col && s_col.ray(s_col.user, origin, d, max_dist, &s)) {
        p.best = s.dist; /* nothing behind it */
        const OskWorldCell *c = s.cell_id ? osk_world_cell(s.cell_id) : NULL;
        const u32 kind = c && s.ref_index < c->ref_count ? wanted(&p, c, s.ref_index) : 0;
        if (kind) take(&p, c, s.ref_index, kind, s.dist, s.normal, 1);
    }
    /* where they were placed */
    const u32 slots = w_cell_slots();
    for (u32 ci = 0; ci < slots; ci++) {
        WCellRefs v;
        if (!w_cell_refs(ci, &v)) continue;
        for (int a = 0; a < 3; a++) v.bmin[a] -= 64.f, v.bmax[a] += 64.f;
        if (!ray_aabb_hit(origin, d, v.bmin, v.bmax, p.best)) continue;
        for (u32 k = 0; k < v.n4; k++) {
            const f32 x = v.x[k] - origin[0], y = v.y[k] - origin[1], z = v.z[k] - origin[2], r = v.r[k];
            const f32 b = x * d[0] + y * d[1] + z * d[2];
            if (r <= 0.f || b + r < 0.f || b - r > p.best || x * x + y * y + z * z - b * b > r * r) continue;
            const u32 ri = v.src[k];
            f32 pos[3], rot[3];
            if ((v.bits[0] && v.bits[0][ri >> 5] >> (ri & 31u) & 1u) || (v.bits[1] && v.bits[1][ri >> 5] >> (ri & 31u) & 1u)) continue;
            const OskCellRef *ref = &v.cell->refs[ri];
            if ((ref->flags & OSK_REFF_PERSISTENT) && w_script_moved(ref->form_id, pos, rot)) continue;
            try_at(&p, v.cell, ri, ref_mesh_key(v.cell, ri), w_ref_mesh(v.cell->id, ri), ref->world, ref->sphere);
        }
    }
    /* what moved: props, what the physics threw about, what a script put elsewhere */
    static u32 cr[OSK_WORLD_PROPS][2];
    const u32 np = wp_moved_list(cr, OSK_WORLD_PROPS);
    for (u32 i = 0; i < np; i++) {
        const OskWorldCell *c = osk_world_cell(cr[i][0]);
        const u32 ri = cr[i][1];
        f32 world[12], sp[4];
        int whole, solid;
        if (!c || ri >= c->ref_count || !wp_moved(cr[i][0], ri, world, &whole, &solid)) continue;
        if (whole) {
            moved_sphere(&c->refs[ri], world, sp);
            try_at(&p, c, ri, solid ? ref_mesh_key(c, ri) : 0, w_ref_mesh(c->id, ri), world, sp);
            continue;
        }
        OskWorldPropPart part[OSK_PROP_TRACKS];
        f32 sphere[OSK_PROP_TRACKS][4];
        const u32 n = wp_moved_parts(cr[i][0], ri, part, sphere, OSK_PROP_TRACKS);
        for (u32 k = 0; k < n; k++)
            if (sphere[k][3] > 0.f) try_at(&p, c, ri, part[k].mesh, 0, part[k].world, sphere[k]);
    }
    u32 cell, ri;
    const f32 *at;
    for (u32 i = 0; w_phys_moved(i, &cell, &ri, &at); i++) {
        const OskWorldCell *c = osk_world_cell(cell);
        f32 sp[4];
        if (!c || ri >= c->ref_count) continue;
        moved_sphere(&c->refs[ri], at, sp);
        try_at(&p, c, ri, 0, w_ref_mesh(cell, ri), at, sp); /* its shape is the physics', no static one */
    }
    u32 form;
    f32 pos[3], rot[3];
    for (u32 i = 0; w_script_moved_at(i, &form, pos, rot); i++) {
        f32 world[12], sp[4];
        if (!form || wp_draws_form(form) || !w_ref_find(form, &cell, &ri)) continue;
        const OskWorldCell *c = osk_world_cell(cell);
        const OskCellRef *r = &c->refs[ri];
        w_euler_matrix(pos, rot, r->scale > 0.f ? r->scale : 1.f, world);
        moved_sphere(r, world, sp);
        try_at(&p, c, ri, ref_mesh_key(c, ri), w_ref_mesh(cell, ri), world, sp);
    }
    return p.found;
}
