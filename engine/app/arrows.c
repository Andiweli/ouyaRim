/* Arrows: see arrows.h. */
#include "app/arrows.h"

#include <math.h>
#include <string.h>

#include <osk/records.h>
#include <osk/records_magic.h>

#include "asset/resource.h"
#include "core/frame.h"
#include "game/game_math.h"
#include "game/rec_lookup.h"
#include "world/cull.h"

#define STUCK_S 60.f
#define FLY_S 8.f
#define SHAFT 60.f    /* of an arrow, from the point to the feathers */
#define PICK_R 14.f   /* as small things are taken (osk_witems_pick) */
#define SEEN 6000.f   /* one that stands somewhere is not drawn from farther off */
#define PROJ_CACHE_N 8

typedef struct OskArrow {
    u8 st; /* 0 free, 1 flies, 2 stuck in wall/world, 3 stuck in actor/corpse */
    u8 first;
    u8 bolt;
    u8 pad;
    u32 shooter;
    u32 number;
    u32 ammo_form;
    u32 stuck_actor_ref; /* 0 = wall/world, else victim actor ref */
    u64 place;
    OskResMesh res;
    f32 pos[3], vel[3], dir[3];
    f32 stuck_offset[3]; /* offset from stuck actor capsule feet, or with `limb` the place and the way within that bone */
    f32 stuck_dir[3];
    u32 limb;
    f32 speed, gravity;  /* per-arrow PROJ speed (units/s) & gravity (units/s2) */
    f32 t, damage, shooter_skill;
} OskArrow;

static OskArrow s_a[OSK_ARROWS_MAX];
static u32 s_number;

/* attached: the slots of s_a that stand in actors, oldest at `head` (a ring); kept: what their loot will hold */
static struct { u8 slot[OSK_MAX_ATTACHED_ARROWS]; u8 head, n; } s_att;
static struct { u32 actor, ammo, count; } s_kept[OSK_MAX_RECOVERED_ARROWS];
static u32 s_kept_next, s_rng = 0x9E3779B9u;
static OskArrowRecovery s_recov;
static int s_recov_on;

static struct {
    int tried;
    OskRecLookup ammo, proj;
    struct { u32 ammo; f32 speed, gravity; } cache[PROJ_CACHE_N];
    u32 next;
} s_rec;

static f32 norm_gravity(f32 g) {
    if (g <= 0.f) return OSK_ARROW_FALL;
    return g <= 10.f ? g * OSK_ARROW_GRAV_UNIT : g;
}

static void rec_ensure(void) {
    if (s_rec.tried) return;
    s_rec.tried = 1;
    osk_rec_lookup_open(&s_rec.ammo, OSK_FOURCC('A', 'M', 'M', 'O'));
    osk_rec_lookup_open(&s_rec.proj, OSK_FOURCC('P', 'R', 'O', 'J'));
}

void osk_arrow_proj_params(u32 ammo_form, f32 *out_speed, f32 *out_gravity) {
    f32 sp = OSK_ARROW_SPEED, gr = OSK_ARROW_FALL;
    if (ammo_form) {
        for (u32 i = 0; i < PROJ_CACHE_N; i++) {
            if (s_rec.cache[i].ammo == ammo_form) {
                if (out_speed) *out_speed = s_rec.cache[i].speed;
                if (out_gravity) *out_gravity = s_rec.cache[i].gravity;
                return;
            }
        }
        rec_ensure();
        OskRecAmmo ar;
        OskRecProj pr;
        if (s_rec.ammo.ok && s_rec.proj.ok && osk_rec_lookup_row(&s_rec.ammo, ammo_form, &ar, sizeof ar) &&
            ar.projectile && osk_rec_lookup_row(&s_rec.proj, ar.projectile, &pr, sizeof pr)) {
            if (pr.speed > 0.f) sp = pr.speed;
            if (pr.gravity > 0.f) gr = norm_gravity(pr.gravity);
        }
        u32 slot = s_rec.next++ % PROJ_CACHE_N;
        s_rec.cache[slot].ammo = ammo_form;
        s_rec.cache[slot].speed = sp;
        s_rec.cache[slot].gravity = gr;
    }
    if (out_speed) *out_speed = sp;
    if (out_gravity) *out_gravity = gr;
}

static void attach_remove(u8 slot) {
    for (u32 i = 0; i < s_att.n; i++) {
        if (s_att.slot[(s_att.head + i) % OSK_MAX_ATTACHED_ARROWS] != slot) continue;
        for (; i + 1 < s_att.n; i++)
            s_att.slot[(s_att.head + i) % OSK_MAX_ATTACHED_ARROWS] = s_att.slot[(s_att.head + i + 1) % OSK_MAX_ATTACHED_ARROWS];
        s_att.n--;
        return;
    }
}

static void drop(OskArrow *a) {
    if (a->st == 3) attach_remove((u8)(a - s_a));
    if (a->res) osk_res_release(a->res);
    memset(a, 0, sizeof *a);
}

static void attach_add(u8 slot) {
    if (s_att.n == OSK_MAX_ATTACHED_ARROWS) drop(&s_a[s_att.slot[s_att.head]]); /* ring full: the oldest shaft goes */
    s_att.slot[(s_att.head + s_att.n++) % OSK_MAX_ATTACHED_ARROWS] = slot;
}

void osk_arrows_seed(u32 seed) { s_rng = seed ? seed : 0x9E3779B9u; }

void osk_arrows_set_recovery(const OskArrowRecovery *r) {
    s_recov_on = r != NULL;
    if (r) s_recov = *r;
}

int osk_arrow_recovery_chance(const OskArrowRecovery *r, int by_player) {
    int c = r && r->chance_pct >= 0 ? r->chance_pct : OSK_ARROW_RECOVERY_PCT;
    if (by_player && r && r->hunters) c += r->perk_pct >= 0 ? r->perk_pct : OSK_ARROW_RECOVERY_PERK_PCT;
    return c < 0 ? 0 : c > 100 ? 100 : c;
}

/* TESV.exe FUN_00799ab0: rand % 100 < chance -> the arrow goes into whom it struck */
static void recovery_roll(u32 actor, u32 ammo, int by_player) {
    if (!s_recov_on || !ammo) return;
    s_rng ^= s_rng << 13, s_rng ^= s_rng >> 17, s_rng ^= s_rng << 5;
    if ((int)(s_rng % 100u) >= osk_arrow_recovery_chance(&s_recov, by_player)) return;
    u32 slot = OSK_MAX_RECOVERED_ARROWS;
    for (u32 i = 0; i < OSK_MAX_RECOVERED_ARROWS; i++) {
        if (s_kept[i].count && s_kept[i].actor == actor && s_kept[i].ammo == ammo) { s_kept[i].count++; return; }
        if (!s_kept[i].count && slot == OSK_MAX_RECOVERED_ARROWS) slot = i;
    }
    if (slot == OSK_MAX_RECOVERED_ARROWS) slot = s_kept_next++ % OSK_MAX_RECOVERED_ARROWS;
    s_kept[slot].actor = actor, s_kept[slot].ammo = ammo, s_kept[slot].count = 1;
}

u32 osk_arrows_attached(u32 actor) {
    u32 n = 0;
    for (u32 i = 0; i < s_att.n; i++) n += s_a[s_att.slot[(s_att.head + i) % OSK_MAX_ATTACHED_ARROWS]].stuck_actor_ref == actor;
    return n;
}

u32 osk_arrows_recover_actor(u32 actor, u32 *out_ammo, u32 *out_counts, u32 cap) {
    if (!actor) return 0;
    for (u32 i = s_att.n; i-- > 0;) { /* the shafts: taken (or broken) with the body */
        OskArrow *a = &s_a[s_att.slot[(s_att.head + i) % OSK_MAX_ATTACHED_ARROWS]];
        if (a->stuck_actor_ref == actor) drop(a);
    }
    u32 n = 0;
    for (u32 i = 0; i < OSK_MAX_RECOVERED_ARROWS; i++) {
        if (!s_kept[i].count || s_kept[i].actor != actor) continue;
        if (n < cap && out_ammo && out_counts) {
            out_ammo[n] = s_kept[i].ammo;
            out_counts[n] = s_kept[i].count;
            n++;
        }
        memset(&s_kept[i], 0, sizeof s_kept[i]);
    }
    return n;
}

void osk_arrows_clear(void) {
    for (u32 i = 0; i < OSK_ARROWS_MAX; i++) drop(&s_a[i]);
    memset(&s_att, 0, sizeof s_att);
    memset(s_kept, 0, sizeof s_kept);
    if (s_rec.tried) {
        osk_rec_lookup_close(&s_rec.ammo);
        osk_rec_lookup_close(&s_rec.proj);
        memset(&s_rec, 0, sizeof s_rec);
    }
}

u32 osk_arrows_flying(void) {
    u32 n = 0;
    for (u32 i = 0; i < OSK_ARROWS_MAX; i++) n += s_a[i].st == 1;
    return n;
}

u32 osk_arrows_stuck(void) {
    u32 n = 0;
    for (u32 i = 0; i < OSK_ARROWS_MAX; i++) n += (s_a[i].st == 2 || s_a[i].st == 3);
    return n;
}

void osk_arrow_launch(f32 power, f32 bow_speed, f32 *speed, f32 *gravity) { /* TESV.exe 0x59a230, 0x59a280, 0x78be90 */
    static OskRecGmstCache c[6];
    const f32 least = osk_rec_gmst_f32_cached(&c[0], "fArrowMinPower", 0.35f), slowest = osk_rec_gmst_f32_cached(&c[1], "fArrowMinVelocity", 0.2f);
    const f32 weak = osk_rec_gmst_f32_cached(&c[2], "fArrowWeakGravity", 1.75f) * OSK_ARROW_GRAV_UNIT;
    const f32 p = power < least ? least : power < 1.f ? power : 1.f;
    f32 v = slowest + (p - least) / (1.f - least) * (1.f - slowest);
    if (bow_speed > 0.f) {
        const f32 light = osk_rec_gmst_f32_cached(&c[3], "fArrowMinBowVelocity", 0.7f), lo = osk_rec_gmst_f32_cached(&c[4], "fArrowBowSlowMult", 0.5f);
        const f32 hi = osk_rec_gmst_f32_cached(&c[5], "fArrowBowFastMult", 1.f), s = bow_speed < lo ? lo : bow_speed < hi ? bow_speed : hi;
        v *= 1.f - (s - lo) * (1.f - light) / (hi - lo);
    }
    *speed *= v;
    *gravity = weak - p * (weak - *gravity);
}

void osk_arrow_from_body(const f32 body[3], const f32 fwd[3], f32 from[3]) {
    const f32 d[3] = {from[0] - body[0], from[1] - body[1], from[2] - body[2]}, ahead = gm_dot(d, fwd);
    for (int k = 0; ahead > 0.f && k < 3; k++) from[k] -= fwd[k] * ahead;
}

void osk_arrow_aim_ex(const f32 from[3], const f32 at[3], f32 speed, f32 gravity, f32 out[3]) {
    f32 d[3] = {at[0] - from[0], at[1] - from[1], at[2] - from[2]};
    const f32 sp = speed > 1.f ? speed : OSK_ARROW_SPEED;
    const f32 gr = norm_gravity(gravity);
    const f32 l = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    const f32 t = l / sp;
    d[2] += 0.5f * gr * t * t;
    const f32 m = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    if (m < 1e-3f) { out[0] = 0.f, out[1] = 1.f, out[2] = 0.f; return; }
    for (int i = 0; i < 3; i++) out[i] = d[i] / m;
}

void osk_arrow_aim(const f32 from[3], const f32 at[3], f32 speed, f32 out[3]) {
    osk_arrow_aim_ex(from, at, speed, OSK_ARROW_FALL, out);
}

u32 osk_arrows_fire_ex(const OskArrowFire *p) {
    if (!p) return 0;
    OskArrow *a = NULL;
    for (u32 i = 0; i < OSK_ARROWS_MAX && !a; i++)
        if (!s_a[i].st) a = &s_a[i];
    if (!a) { /* recycle the one that has been stuck longest */
        for (u32 i = 0; i < OSK_ARROWS_MAX; i++)
            if (s_a[i].st >= 2 && (!a || s_a[i].t > a->t)) a = &s_a[i];
        if (!a) return 0;
        drop(a);
    }
    f32 proj_speed = OSK_ARROW_SPEED, proj_grav = OSK_ARROW_FALL;
    if (p->speed <= 0.f || p->gravity <= 0.f) osk_arrow_proj_params(p->ammo, &proj_speed, &proj_grav);
    if (p->bolt && proj_speed == OSK_ARROW_SPEED) proj_speed = OSK_BOLT_SPEED; /* no bolt PROJ of its own */
    const f32 speed = p->speed > 0.f ? p->speed : proj_speed;
    const f32 grav = p->gravity > 0.f ? norm_gravity(p->gravity) : proj_grav;

    a->st = 1;
    a->first = 1;
    a->bolt = p->bolt;
    a->shooter = p->shooter;
    a->ammo_form = p->ammo;
    a->stuck_actor_ref = 0, a->limb = 0;
    a->place = p->place;
    a->speed = speed;
    a->gravity = grav;
    a->damage = p->damage;
    a->shooter_skill = p->shooter_skill;
    memcpy(a->pos, p->from, sizeof a->pos);
    for (int i = 0; i < 3; i++) a->dir[i] = p->dir[i], a->vel[i] = p->dir[i] * speed;
    a->res = p->mesh ? osk_res_mesh_acquire(p->mesh, 1e5f) : 0;
    if (!++s_number) s_number = 1;
    return a->number = s_number;
}
int osk_arrow_flight(u32 number, f32 pos[3], f32 vel[3]) {
    for (u32 i = 0; i < OSK_ARROWS_MAX; i++)
        if (s_a[i].st == 1 && s_a[i].number == number) {
            memcpy(pos, s_a[i].pos, sizeof s_a[i].pos), memcpy(vel, s_a[i].vel, sizeof s_a[i].vel);
            return 1;
        }
    return 0;
}

void osk_arrows_fire(u32 shooter, u32 ammo, u64 mesh, const f32 from[3], const f32 dir[3], f32 speed, f32 damage, u64 place) {
    OskArrowFire f;
    memset(&f, 0, sizeof f);
    f.shooter = shooter;
    f.ammo = ammo;
    f.mesh = mesh;
    memcpy(f.from, from, sizeof f.from);
    memcpy(f.dir, dir, sizeof f.dir);
    f.speed = speed;
    f.gravity = 0.f; /* read from PROJ record (fallback OSK_ARROW_FALL) */
    f.damage = damage;
    f.shooter_skill = 0.f;
    f.place = place;
    osk_arrows_fire_ex(&f);
}

void osk_arrow_loose(u32 shooter, u32 ammo, u64 mesh, const f32 from[3], const f32 dir[3], f32 speed, f32 damage, u64 place) {
    osk_arrows_fire(shooter, ammo, mesh, from, dir, speed, damage, place);
}

/* Where on the way from p to q the capsule is struck (0..1), -1 = it is not. */
static f32 strikes(const f32 p[3], const f32 q[3], const OskCombatCapsule *c) {
    const f32 lo[3] = {c->feet[0], c->feet[1], c->feet[2] + c->radius};
    const f32 hi[3] = {c->feet[0], c->feet[1], c->feet[2] + (c->height > 2.f * c->radius ? c->height - c->radius : c->radius)};
    f32 s = 0.f;
    const f32 d2 = osk_combat_seg_seg_dist2(p, q, lo, hi, &s, NULL);
    return d2 <= c->radius * c->radius ? s : -1.f;
}

u32 osk_arrow_meets(const OskArrowWorld *w, u32 shooter, const f32 from[3], const f32 vel[3], f32 gravity, f32 *out) {
    const f32 dt = 1.f / 30.f;
    f32 p[3] = {from[0], from[1], from[2]}, v[3] = {vel[0], vel[1], vel[2]}, way = 0.f;
    for (f32 t = 0.f; t < FLY_S; t += dt) {
        v[2] -= gravity * dt;
        const f32 l = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]) * dt;
        if (l < 1e-3f) break;
        const f32 q[3] = {p[0] + v[0] * dt, p[1] + v[1] * dt, p[2] + v[2] * dt}, d[3] = {v[0] * dt / l, v[1] * dt / l, v[2] * dt / l};
        OskRayHit rh;
        const int wall = w->col && osk_collision_raycast(w->col, p, d, l, &rh);
        f32 best = wall ? rh.distance / l : 1.f;
        u32 who = ~0u;
        for (u32 k = 0; k < w->cap_n; k++) {
            if (w->cap_ref[k] == shooter || (w->player_rides && w->cap_ref[k] == w->player_rides)) continue;
            const f32 s = strikes(p, q, &w->caps[k]);
            if (s >= 0.f && s < best) best = s, who = k;
        }
        way += l * best;
        if (who != ~0u) { if (out) *out = way; return who; }
        if (wall) break;
        memcpy(p, q, sizeof p);
    }
    return ~0u;
}

void osk_arrows_update(const OskArrowWorld *w, f32 dt, OskArrowHitFn fn, void *user) {
    for (u32 i = 0; i < OSK_ARROWS_MAX; i++) {
        OskArrow *a = &s_a[i];
        if (!a->st) continue;
        if (a->place != w->place) { drop(a); continue; }
        a->t += dt;
        if (a->st == 2) continue; /* until its place is needed (osk_arrows_fire_ex) or the player goes elsewhere */
        if (a->st == 3) {
            if (a->t > STUCK_S) { drop(a); continue; }
            /* Follow the struck actor/corpse capsule while it remains present. */
            f32 m[12];
            if (a->limb && w->limb_now && w->limb_now(a->stuck_actor_ref, a->limb, m)) {
                const f32 *o = a->stuck_offset, *d = a->stuck_dir;
                for (int c = 0; c < 3; c++) {
                    a->pos[c] = m[c * 4] * o[0] + m[c * 4 + 1] * o[1] + m[c * 4 + 2] * o[2] + m[c * 4 + 3];
                    a->dir[c] = m[c * 4] * d[0] + m[c * 4 + 1] * d[1] + m[c * 4 + 2] * d[2];
                }
                const f32 l = sqrtf(a->dir[0] * a->dir[0] + a->dir[1] * a->dir[1] + a->dir[2] * a->dir[2]);
                for (int c = 0; c < 3 && l > 1e-4f; c++) a->dir[c] /= l;
            } else if (a->stuck_actor_ref && !a->limb) {
                for (u32 k = 0; k < w->cap_n; k++) {
                    if (w->cap_ref[k] == a->stuck_actor_ref) {
                        for (int c = 0; c < 3; c++) a->pos[c] = w->caps[k].feet[c] + a->stuck_offset[c];
                        break;
                    }
                }
            }
            continue;
        }
        if (a->t > FLY_S) { drop(a); continue; }
        a->vel[2] -= a->gravity * dt;
        f32 q[3] = {a->pos[0] + a->vel[0] * dt, a->pos[1] + a->vel[1] * dt, a->pos[2] + a->vel[2] * dt};
        f32 d[3] = {q[0] - a->pos[0], q[1] - a->pos[1], q[2] - a->pos[2]};
        const f32 l = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
        if (l < 1e-3f) continue;
        for (int k = 0; k < 3; k++) a->dir[k] = d[k] / l;
        f32 end = 1.f;
        OskRayHit rh;
        OskRayHit th;
        int wall = w->col && osk_collision_raycast(w->col, a->pos, a->dir, l, &rh);
        if (w->thing && w->thing(a->pos, a->dir, wall ? rh.distance : l, &th)) rh = th, wall = 1;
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
                if (passed[k] || w->cap_ref[k] == a->shooter || (a->shooter == OSK_ARROW_PLAYER && w->player_rides && w->cap_ref[k] == w->player_rides)) continue;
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
            h.ammo = a->ammo_form;
            h.shooter_skill = a->shooter_skill;
            h.speed = a->speed;
            h.bolt = a->bolt;
            for (int k = 0; k < 3; k++) h.pos[k] = a->pos[k] + d[k] * best, h.dir[k] = a->dir[k];
            h.zone = (u8)osk_combat_hitzone_at(NULL, who == ~0u ? w->player : &w->caps[who], h.pos);
            if (!fn || fn(user, &h)) {
                if (who == ~0u) {
                    /* Hit the player: drop to avoid blocking 1st-person view. */
                    drop(a);
                } else {
                    /* Stick into hit actor/corpse so arrows remain visible and retrievable. */
                    recovery_roll(h.victim, a->ammo_form, a->shooter == OSK_ARROW_PLAYER);
                    attach_add((u8)i);
                    a->st = 3;
                    a->t = 0.f;
                    a->stuck_actor_ref = h.victim;
                    f32 m[12], in[3] = {h.pos[0], h.pos[1], h.pos[2]};
                    a->limb = w->limb && w->limb_now ? w->limb(h.victim, in, a->dir) : 0u;
                    if (a->limb && !w->limb_now(h.victim, a->limb, m)) a->limb = 0;
                    for (int k = 0; k < 3; k++) a->pos[k] = in[k] + a->dir[k] * (a->limb ? 9.f : 4.f);
                    for (int k = 0; k < 3; k++) {
                        if (!a->limb) { a->stuck_offset[k] = a->pos[k] - w->caps[who].feet[k]; continue; }
                        const f32 s2 = m[k] * m[k] + m[k + 4] * m[k + 4] + m[k + 8] * m[k + 8]; /* (a bone's axes are at right angles, all as long) */
                        a->stuck_offset[k] = (m[k] * (a->pos[0] - m[3]) + m[k + 4] * (a->pos[1] - m[7]) + m[k + 8] * (a->pos[2] - m[11])) / s2;
                        a->stuck_dir[k] = (m[k] * a->dir[0] + m[k + 4] * a->dir[1] + m[k + 8] * a->dir[2]) / s2;
                    }
                }
                break;
            }
            if (who == ~0u) break;
            passed[who] = 1;
        }
        if (a->st != 1) continue;
        if (wall) {
            if (fn) {
                OskArrowHit h;
                memset(&h, 0, sizeof h);
                h.shooter = a->shooter;
                h.cap = ~0u;
                h.ammo = a->ammo_form;
                h.damage = a->damage;
                h.shooter_skill = a->shooter_skill;
                h.speed = a->speed;
                h.bolt = a->bolt;
                h.wall = &rh;
                for (int k = 0; k < 3; k++) h.pos[k] = rh.point[k], h.dir[k] = a->dir[k];
                fn(user, &h);
            }
            for (int k = 0; k < 3; k++) a->pos[k] = rh.point[k] + a->dir[k] * 6.f;
            a->st = 2;
            a->stuck_actor_ref = 0;
            a->t = 0.f;
            continue;
        }
        memcpy(a->pos, q, sizeof q);
    }
}

int osk_arrows_pick(const f32 eye[3], const f32 fwd[3], f32 reach, f32 occluder, OskArrowPick *out) {
    if (!eye || !fwd || reach <= 0.f) return 0;
    f32 best = 1e9f;
    int found = -1;
    for (u32 i = 0; i < OSK_ARROWS_MAX; i++) {
        const OskArrow *a = &s_a[i];
        if (a->st != 2 || !a->ammo_form) continue;
        /* along the shaft from the feathers to the point: the nearest place the view passes closely enough */
        f32 p[3], t = 0.f, m2 = 1e9f;
        for (f32 s = SHAFT; s >= 0.f && m2 > PICK_R * PICK_R; s -= PICK_R * 0.5f) {
            f32 v[3];
            for (int k = 0; k < 3; k++) p[k] = a->pos[k] - a->dir[k] * s, v[k] = p[k] - eye[k];
            t = gm_dot(v, fwd), m2 = gm_dot(v, v) - t * t;
        }
        if (t < 1.f || t > reach || m2 > PICK_R * PICK_R || occluder < t - 40.f) continue;
        const f32 score = t + sqrtf(m2 > 0.f ? m2 : 0.f) * 4.f;
        if (score >= best) continue;
        best = score, found = (int)i;
        if (out) {
            out->slot = i, out->ammo_form = a->ammo_form, out->dist = t;
            memcpy(out->pos, p, sizeof out->pos);
        }
    }
    return found >= 0;
}

u32 osk_arrows_take(u32 slot, int hunters_discipline, u32 *out_count) {
    if (out_count) *out_count = 0;
    if (slot >= OSK_ARROWS_MAX) return 0;
    OskArrow *a = &s_a[slot];
    if ((a->st != 2 && a->st != 3) || !a->ammo_form) return 0;
    const u32 ammo = a->ammo_form;
    if (a->st == 3 && s_recov_on) { /* pulled out of a body: what was kept for its loot goes with it */
        for (u32 i = 0; i < OSK_MAX_RECOVERED_ARROWS; i++)
            if (s_kept[i].count && s_kept[i].actor == a->stuck_actor_ref && s_kept[i].ammo == ammo) { s_kept[i].count--; break; }
    }
    if (out_count) *out_count = hunters_discipline && !s_recov_on ? 2u : 1u;
    drop(a);
    return ammo;
}

u32 osk_arrows_take_actor(u32 actor_ref, int hunters_discipline, u32 *out_ammo, u32 *out_counts, u32 cap) {
    if (!actor_ref) return 0;
    if (s_recov_on) return osk_arrows_recover_actor(actor_ref, out_ammo, out_counts, cap);
    const u32 per = hunters_discipline ? 2u : 1u;
    u32 n = 0;
    for (u32 i = 0; i < OSK_ARROWS_MAX; i++) {
        OskArrow *a = &s_a[i];
        if (a->st != 3 || a->stuck_actor_ref != actor_ref || !a->ammo_form) continue;
        const u32 ammo = a->ammo_form;
        drop(a);
        if (!out_ammo || !out_counts || !cap) { n++; continue; }
        int found = 0;
        for (u32 k = 0; k < n; k++) {
            if (out_ammo[k] == ammo) { out_counts[k] += per; found = 1; break; }
        }
        if (!found && n < cap) {
            out_ammo[n] = ammo;
            out_counts[n] = per;
            n++;
        }
    }
    return n;
}

void osk_arrows_draw(const OskFrameView *v, OskDrawList *out) {
    for (u32 i = 0; i < OSK_ARROWS_MAX; i++) {
        OskArrow *a = &s_a[i];
        if (!a->st || !a->res) continue;
        const f32 far[3] = {a->pos[0] - v->cam_pos[0], a->pos[1] - v->cam_pos[1], a->pos[2] - v->cam_pos[2]};
        if (a->st >= 2 && gm_dot(far, far) > SEEN * SEEN) continue;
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
            if (a->st >= 2 && pass == OSK_PASS_TRANSLUCENT && subs[k].shader == OSK_SHADER_EFFECT) continue; /* the streak behind it */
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
