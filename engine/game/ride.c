#include "game/ride.h"

#include <math.h>
#include <string.h>

const char *const osk_ride_clip_name[OSK_RIDE_CLIPS] = {
    "idle", "walkforward", "trotforward", "trotforwardl", "trotforwardr", "runforward", "runforwardl", "runforwardr", "sprintforward",
    "turnloopingl", "turnloopingr", "jumpstart", "jumpfall", "jumpland", "jumpstart_sprint", "jumpfall_sprint", "jumpland_sprint",
    "idle_rearup", "staggerbacksmall", "staggerbacklarge", "staggerforward", "swimf", "idle_head1", "idle_head2", "idle_head3",
    "idle_head4", "idle_headshake", "idle_tail1", "idle_tail2", "idle_tail3", "idle_tail4", "idle_tail5", "idle_tail6", "paired_mount",
    "paired_dismount"};
const f32 osk_ride_clip_len[OSK_RIDE_CLIPS] = {
    4.f, 1.1f, 0.6f, 0.6f, 0.6f, 0.4667f, 0.4667f, 0.4667f, 0.5333f, 1.1333f, 1.1333f, 1.6f, 5.8333f, 0.5f, 1.5333f, 5.8333f, 0.5667f,
    1.6f, 1.0667f, 1.2667f, 1.0667f, 1.1333f, 4.f, 4.f, 4.f, 4.f, 2.f, 2.f, 2.f, 4.f, 2.f, 2.f, 4.f, OSK_RIDE_MOUNT_S, OSK_RIDE_DISMOUNT_S};

/* Horse_ForwardBlend: where each gait's clip is at home, and how fast it plays there. */
#define V_WALK 125.112f
#define V_TROT_SLOW 214.f
#define V_TROT 303.906f
#define V_RUN 450.f
#define V_SPRINT 627.f
#define TROT_SLOW 0.704f
#define TURN_FULL 2.3562f /* the leaning clips have it all at 135 degrees a second */
#define TURN_CLIP 1.9635f /* TurnLooping plays at |TurnDelta / 112.5| */
#define BLEND_S 0.2f      /* blendDefault */
#define MIN_SPEED 5.f     /* fMinSpeed */

typedef struct Hoof { f32 t; u8 back; } Hoof;
static const Hoof kWalk[] = {{0.2f, 0}, {0.4667f, 1}, {0.8f, 0}, {1.0f, 1}}, kTrot[] = {{0.1667f, 1}, {0.5f, 0}},
                  kRun[] = {{0.0667f, 1}, {0.1667f, 0}, {0.2f, 1}, {0.3333f, 0}}, kSprint[] = {{0.1f, 0}, {0.2333f, 0}, {0.4333f, 1}, {0.533f, 1}},
                  kJump[] = {{0.0667f, 1}, {0.1667f, 0}, {0.2f, 1}, {0.3f, 0}, {0.5f, 1}, {0.5333f, 1}};

int osk_ride_loops(u32 c) { return c <= OSK_RIDE_TURN_R || c == OSK_RIDE_FALL || c == OSK_RIDE_FALL_SPRINT || c == OSK_RIDE_SWIM; }
void osk_ride_begin(OskRideAnim *a, u32 seed) {
    memset(a, 0, sizeof *a);
    a->rnd = seed | 1u;
    a->fade = 1.f;
    a->pose.n = 1, a->pose.l[0].w = 1.f;
}
static u32 rnd(OskRideAnim *a, u32 n) {
    a->rnd = a->rnd * 1664525u + 1013904223u;
    return (a->rnd >> 16) % n;
}
static void put(OskRidePose *p, u32 clip, f32 t, f32 w) {
    if (w <= 0.004f || p->n >= OSK_RIDE_LAYERS) return;
    OskRideLayer *l = &p->l[p->n++];
    l->clip = (u8)clip, l->t = t, l->w = w;
}
static void gait(OskRidePose *p, u32 c, f32 phase, f32 side, f32 w) { /* c, c + 1 its left one, c + 2 its right one */
    const f32 t = phase * osk_ride_clip_len[c], s = side < 0.f ? -side : side;
    put(p, c, t, w * (1.f - s));
    put(p, side < 0.f ? c + 1u : c + 2u, t, w * s);
}
static void hooves(const Hoof *h, u32 n, f32 a, f32 b, f32 len, OskRideEventFn fn, void *user) {
    for (u32 i = 0; fn && i < n; i++)
        for (f32 t = h[i].t; t < b + 1e-6f; t += len)
            if (t > a) fn(user, h[i].back ? "FootBack" : "FootFront");
}
static u8 wanted(const OskRideAnim *a, const OskRideIn *in) {
    if (in->mount) return in->mount == 1 ? OSK_RIDE_ST_MOUNT : OSK_RIDE_ST_DISMOUNT;
    if (in->swim) return OSK_RIDE_ST_SWIM;
    if (in->stagger) return OSK_RIDE_ST_STAGGER;
    if (in->jump) return OSK_RIDE_ST_JUMP;
    if (in->air) return a->state == OSK_RIDE_ST_JUMP && !in->fall && a->t < (a->sprint ? 1.263f : 1.333f) ? OSK_RIDE_ST_JUMP : OSK_RIDE_ST_FALL;
    if (a->state == OSK_RIDE_ST_JUMP || a->state == OSK_RIDE_ST_FALL) return OSK_RIDE_ST_LAND;
    if (a->state == OSK_RIDE_ST_LAND && a->t < (a->sprint ? 0.3f : 0.2333f)) return OSK_RIDE_ST_LAND;
    if (in->rear) return OSK_RIDE_ST_REAR;
    if (a->state == OSK_RIDE_ST_REAR && a->t < OSK_RIDE_REAR_S && in->speed < MIN_SPEED) return OSK_RIDE_ST_REAR;
    if (a->state == OSK_RIDE_ST_STAGGER && a->t < osk_ride_clip_len[a->clip]) return OSK_RIDE_ST_STAGGER;
    if (in->speed >= MIN_SPEED) return in->sprint ? OSK_RIDE_ST_SPRINT : OSK_RIDE_ST_MOVE;
    return fabsf(in->turn) > 0.12f ? OSK_RIDE_ST_TURN : OSK_RIDE_ST_STAND;
}

void osk_ride_step(OskRideAnim *a, const OskRideIn *in, f32 dt, OskRideEventFn fn, void *user) {
    if (dt < 0.f) dt = 0.f;
    if (dt > 0.1f) dt = 0.1f;
    const u8 st = wanted(a, in), was = a->state;
    const f32 k = dt * 10.f < 1.f ? dt * 10.f : 1.f;
    a->speed += (in->speed - a->speed) * k;
    a->turn += (in->turn - a->turn) * k;
    if (st != was || (in->stagger && st == OSK_RIDE_ST_STAGGER) || (st == OSK_RIDE_ST_REAR && in->rear)) {
        a->from = a->pose; /* as it stands now; at most six of it, the light ones first to go */
        while (a->from.n > 4) {
            u32 m = 0;
            for (u32 i = 1; i < a->from.n; i++) if (a->from.l[i].w < a->from.l[m].w) m = i;
            a->from.l[m] = a->from.l[--a->from.n];
        }
        f32 sum = 0.f;
        for (u32 i = 0; i < a->from.n; i++) sum += a->from.l[i].w;
        for (u32 i = 0; i < a->from.n && sum > 0.f; i++) a->from.l[i].w /= sum;
        a->fade = 0.f;
        const int gaits = (was == OSK_RIDE_ST_MOVE || was == OSK_RIDE_ST_SPRINT) && (st == OSK_RIDE_ST_MOVE || st == OSK_RIDE_ST_SPRINT);
        if (!gaits && (st == OSK_RIDE_ST_MOVE || st == OSK_RIDE_ST_SPRINT)) a->phase = 0.f;
        a->t = 0.f, a->state = st;
        if (st == OSK_RIDE_ST_MOUNT) a->fade = 1.f; /* (its horse stands as in the idle clip; the rider comes from his feet) */
        if (st == OSK_RIDE_ST_JUMP) a->sprint = in->sprint;
        else if (st == OSK_RIDE_ST_FALL && was != OSK_RIDE_ST_JUMP) a->sprint = in->sprint;
        if (st == OSK_RIDE_ST_STAGGER) a->clip = (u8)(in->stagger == 3 ? OSK_RIDE_STAGGER_FWD : in->stagger == 2 ? OSK_RIDE_STAGGER_LARGE : OSK_RIDE_STAGGER_SMALL);
        if (st == OSK_RIDE_ST_STAND) a->idle = OSK_RIDE_IDLE, a->loops = (u8)(1u + rnd(a, 2));
        if (st == OSK_RIDE_ST_MOVE || st == OSK_RIDE_ST_SPRINT) a->speed = in->speed;
        dt = 0.f;
    }
    const f32 t0 = a->t;
    a->t += dt;
    if (a->fade < 1.f) {
        a->fade = a->fade + dt / BLEND_S < 1.f ? a->fade + dt / BLEND_S : 1.f;
        for (u32 i = 0; i < a->from.n; i++) { /* what is left behind goes on meanwhile */
            OskRideLayer *l = &a->from.l[i];
            const f32 len = osk_ride_clip_len[l->clip];
            l->t += dt;
            if (l->t > len) l->t = osk_ride_loops(l->clip) ? fmodf(l->t, len) : len;
        }
    }
    OskRidePose p;
    p.n = 0;
    f32 side = a->turn / TURN_FULL;
    side = side < -1.f ? -1.f : side > 1.f ? 1.f : side;
    switch (a->state) {
    case OSK_RIDE_ST_STAND: {
        if (a->t >= osk_ride_clip_len[a->idle]) { /* PickNewIdle: now and then the head or the tail */
            a->t -= osk_ride_clip_len[a->idle];
            const u8 old = a->idle;
            if (a->loops) a->loops--, a->idle = OSK_RIDE_IDLE;
            else a->idle = (u8)(OSK_RIDE_HEAD1 + rnd(a, OSK_RIDE_TAIL6 - OSK_RIDE_HEAD1 + 1)), a->loops = (u8)(1u + rnd(a, 3));
            if (a->idle != old) a->from.n = 1, a->from.l[0].clip = old, a->from.l[0].t = osk_ride_loops(old) ? 0.f : osk_ride_clip_len[old], a->from.l[0].w = 1.f, a->fade = 0.f;
        }
        put(&p, a->idle, a->t, 1.f);
        break;
    }
    case OSK_RIDE_ST_TURN: {
        const u32 c = a->turn < 0.f ? OSK_RIDE_TURN_L : OSK_RIDE_TURN_R;
        a->phase += dt * fabsf(a->turn) / TURN_CLIP / osk_ride_clip_len[c];
        a->phase -= floorf(a->phase);
        put(&p, c, a->phase * osk_ride_clip_len[c], 1.f);
        break;
    }
    case OSK_RIDE_ST_MOVE: case OSK_RIDE_ST_SPRINT: {
        const int sprint = a->state == OSK_RIDE_ST_SPRINT;
        const f32 v = a->speed < MIN_SPEED ? MIN_SPEED : a->speed;
        /* the clip on either side of the speed, its cycle as it plays there, and the share of the second */
        f32 w = 0.f, len;
        u32 lo = OSK_RIDE_WALK, hi = OSK_RIDE_WALK;
        const Hoof *h = kWalk;
        u32 hn = 4;
        if (sprint) len = osk_ride_clip_len[OSK_RIDE_SPRINT] * V_SPRINT / (v > 300.f ? v : 300.f), h = kSprint;
        else if (v < V_WALK) len = 1.1f / (v / V_WALK > 0.04f ? v / V_WALK : 0.04f);
        else if (v < V_TROT_SLOW) w = (v - V_WALK) / (V_TROT_SLOW - V_WALK), hi = OSK_RIDE_TROT, len = 1.1f + (0.6f / TROT_SLOW - 1.1f) * w;
        else if (v < V_TROT) lo = hi = OSK_RIDE_TROT, len = 0.6f / (TROT_SLOW + (1.f - TROT_SLOW) * (v - V_TROT_SLOW) / (V_TROT - V_TROT_SLOW));
        else lo = OSK_RIDE_TROT, hi = OSK_RIDE_RUN, w = v < V_RUN ? (v - V_TROT) / (V_RUN - V_TROT) : 1.f, len = 0.6f + (0.4667f - 0.6f) * w;
        const u32 heard = w > 0.5f ? hi : lo;
        if (!sprint && heard == OSK_RIDE_TROT) h = kTrot, hn = 2;
        else if (!sprint && heard == OSK_RIDE_RUN) h = kRun;
        const f32 cl = osk_ride_clip_len[sprint ? OSK_RIDE_SPRINT : heard], ph0 = a->phase;
        a->phase += dt / len;
        hooves(h, hn, ph0 * cl, a->phase * cl, cl, fn, user);
        a->phase -= floorf(a->phase);
        if (sprint) put(&p, OSK_RIDE_SPRINT, a->phase * osk_ride_clip_len[OSK_RIDE_SPRINT], 1.f);
        else {
            if (lo == OSK_RIDE_WALK) put(&p, OSK_RIDE_WALK, a->phase * 1.1f, 1.f - w);
            else gait(&p, lo, a->phase, side, lo == hi ? 1.f : 1.f - w);
            if (w > 0.f) gait(&p, hi, a->phase, side, w);
        }
        break;
    }
    case OSK_RIDE_ST_JUMP:
        put(&p, a->sprint ? OSK_RIDE_JUMP_SPRINT : OSK_RIDE_JUMP, a->t, 1.f);
        hooves(kJump, 6, t0, a->t, 1e9f, fn, user);
        break;
    case OSK_RIDE_ST_FALL: {
        const u32 c = a->sprint ? OSK_RIDE_FALL_SPRINT : OSK_RIDE_FALL;
        put(&p, c, fmodf(a->t, osk_ride_clip_len[c]), 1.f);
        break;
    }
    case OSK_RIDE_ST_LAND:
        put(&p, a->sprint ? OSK_RIDE_LAND_SPRINT : OSK_RIDE_LAND, a->t, 1.f);
        break;
    case OSK_RIDE_ST_REAR: put(&p, OSK_RIDE_REAR, a->t, 1.f); break;
    case OSK_RIDE_ST_STAGGER: put(&p, a->clip, a->t < osk_ride_clip_len[a->clip] ? a->t : osk_ride_clip_len[a->clip], 1.f); break;
    case OSK_RIDE_ST_SWIM: put(&p, OSK_RIDE_SWIM, fmodf(a->t, osk_ride_clip_len[OSK_RIDE_SWIM]), 1.f); break;
    case OSK_RIDE_ST_MOUNT: put(&p, OSK_RIDE_MOUNT, a->t < OSK_RIDE_MOUNT_S ? a->t : OSK_RIDE_MOUNT_S, 1.f); break;
    default: put(&p, OSK_RIDE_DISMOUNT, a->t < OSK_RIDE_DISMOUNT_S ? a->t : OSK_RIDE_DISMOUNT_S, 1.f); break;
    }
    if (a->fade < 1.f) {
        const f32 s = a->fade * a->fade * (3.f - 2.f * a->fade);
        for (u32 i = 0; i < p.n; i++) p.l[i].w *= s;
        for (u32 i = 0; i < a->from.n; i++) put(&p, a->from.l[i].clip, a->from.l[i].t, a->from.l[i].w * (1.f - s));
    }
    f32 sum = 0.f;
    for (u32 i = 0; i < p.n; i++) sum += p.l[i].w;
    for (u32 i = 0; i < p.n; i++) p.l[i].w /= sum;
    a->pose = p;
}

const f32 *osk_ride_root(u32 clip) {
    /* the clips' own bone over 'NPC Root [Root]': beside the horse and turned to it; in the saddle */
    static const f32 kOn[12] = {0.f, 1.f, 0.f, OSK_RIDE_ON_X, -1.f, 0.f, 0.f, 0.f, 0.f, 0.f, 1.f, 0.f};
    static const f32 kOff[12] = {1.f, 0.f, 0.f, 1.674f, 0.f, 0.99851f, -0.05458f, 4.417f, 0.f, 0.05458f, 0.99851f, 130.44f};
    return clip == OSK_RIDE_MOUNT ? kOn : clip == OSK_RIDE_DISMOUNT ? kOff : NULL;
}
