/* The player in the saddle (game/ride.h): the third-person body's part. Included by player_body.c.
 * The rider's clips are played by name like those of the furniture (osk_body_clip) and laid out in the horse's space: each is
 * for the horse's SaddleBone, but for the two of getting on and off. With a weapon out the graph has clips of its own (folder
 * patch), and its blows, its bow and its drawing take the whole body. */

typedef struct RideAct { const char *clip; f32 len, hit, next; } RideAct;
/* The graph strikes in two clips, MC_1HM_ChargePre (attackRelease at 0.367 s) and MC_1HM_ChargeRelease. */
#define RIDE_PRE_S 0.3667f
static const RideAct kRideBlow[2] = {{"patch/mc_1hm_chargerelease_r", RIDE_PRE_S + 0.932f, RIDE_PRE_S + 0.3333f, RIDE_PRE_S + 0.632f},
                                     {"patch/mc_1hm_chargerelease_l", RIDE_PRE_S + 0.932f, RIDE_PRE_S + 0.2667f, RIDE_PRE_S + 0.533f}};
static const f32 kRideSwing[2] = {RIDE_PRE_S + 0.2667f, RIDE_PRE_S + 0.2f}; /* weaponSwing */
/* by the weapon: sword, dagger, axe, mace, two-handed, bow (len: WeapEquip_Out / Unequip_Out, hit: weaponDraw / weaponSheathe) */
static const RideAct kRideDraw[6] = {
    {"patch/mc_1hm_equip", 1.4333f, 0.5667f, 0.f}, {"patch/mc_1hm_equipdagger", 1.3333f, 0.6f, 0.f}, {"patch/mc_1hm_equipaxe", 1.4333f, 0.4667f, 0.f},
    {"patch/mc_1hm_equipmace", 1.4333f, 0.4667f, 0.f}, {"patch/mc_2hm_equip", 1.663f, 0.6f, 0.f}, {"patch/mc_bow_equip", 1.2f, 0.4667f, 0.f}};
static const RideAct kRideAway[6] = {
    {"patch/mc_1hm_unequip", 2.f, 0.9f, 0.f}, {"patch/mc_1hm_unequipdagger", 1.3333f, 0.9f, 0.f}, {"patch/mc_1hm_unequipaxe", 1.3333f, 0.8333f, 0.f},
    {"patch/mc_1hm_unequipmace", 1.3333f, 0.8333f, 0.f}, {"patch/mc_2hm_unequip", 1.664f, 0.8033f, 0.f}, {"patch/mc_bow_unequip", 0.998f, 0.5333f, 0.f}};
static const RideAct kRideBow[3] = {{"patch/mc_bow_drawlight", 1.6667f, 0.8f, 0.f}, {"patch/mc_bow_idledrawn", 1.f, 0.f, 0.f}, {"patch/mc_bow_release", 0.76f, OSK_BOW_FLIES_S, OSK_BOW_AGAIN_S}};
static const RideAct kRideStagger = {"patch/mc_1hm_staggerbacksmall", 1.0667f, 0.f, 0.f};
/* The same clip with a weapon out; NULL: the graph has none, it plays the idle with it. */
static const char *const kRideArmed[OSK_RIDE_CLIPS] = {
    [OSK_RIDE_IDLE] = "idle", [OSK_RIDE_WALK] = "walkforward", [OSK_RIDE_TROT] = "trotforward", [OSK_RIDE_TROT_L] = "trotforwardl",
    [OSK_RIDE_TROT_R] = "trotforwardr", [OSK_RIDE_RUN] = "runforward", [OSK_RIDE_RUN_L] = "runforwardl", [OSK_RIDE_RUN_R] = "runforwardr",
    [OSK_RIDE_SPRINT] = "sprintforward", [OSK_RIDE_JUMP] = "jumpstart", [OSK_RIDE_FALL] = "jumpfall", [OSK_RIDE_LAND] = "jumpland",
    [OSK_RIDE_JUMP_SPRINT] = "jumpstart", [OSK_RIDE_FALL_SPRINT] = "jumpfall", [OSK_RIDE_LAND_SPRINT] = "jumpland", [OSK_RIDE_REAR] = "idle_rearup",
    [OSK_RIDE_STAGGER_SMALL] = "staggerbacksmall", [OSK_RIDE_STAGGER_LARGE] = "staggerbacklarge", [OSK_RIDE_STAGGER_FWD] = "staggerforward"};

static int ride_weapon(void) {
    const u32 a = B.weapon_anim;
    return a == 2 ? 1 : a == 3 ? 2 : a == 4 ? 3 : a == 5 || a == 6 ? 4 : a == 7 || a == 9 ? 5 : 0;
}
static int ride_bow(void) { return ride_weapon() == 5; }
/* What an action is in the saddle; NULL: nothing of the kind there (no blocking, no bashing). */
static const RideAct *ride_act(u32 a) {
    switch (a) {
    case OSK_BODY_ACT_ATTACK_R: case OSK_BODY_ACT_ATTACK_L: case OSK_BODY_ACT_POWER: return &kRideBlow[B.ride_left != 0];
    case OSK_BODY_ACT_EQUIP: return &kRideDraw[ride_weapon()];
    case OSK_BODY_ACT_UNEQUIP: return &kRideAway[ride_weapon()];
    case OSK_BODY_ACT_BOW_DRAW: return &kRideBow[0];
    case OSK_BODY_ACT_BOW_HOLD: return &kRideBow[1];
    case OSK_BODY_ACT_BOW_LOOSE: return &kRideBow[2];
    case OSK_BODY_ACT_STAGGER: return &kRideStagger;
    default: return NULL;
    }
}
static f32 ride_time(u32 a, int what) {
    const RideAct *c = ride_act(a);
    return !c ? 0.f : what == 0 ? c->len : what == 1 ? c->hit : c->next > 0.f ? c->next : 0.67f * c->len;
}
static int ride_blow(u32 a) { return a == OSK_BODY_ACT_ATTACK_R || a == OSK_BODY_ACT_ATTACK_L || a == OSK_BODY_ACT_POWER; }
void osk_body_set_riding(int on, int left) {
    B.riding = (u8)(on != 0);
    B.ride_left = (u8)(left != 0);
}
static u32 ride_events(u32 a, f32 t0, f32 t1, OskAnimEventFn fn, void *user) {
    if (ride_blow(a)) {
        const f32 s = kRideSwing[B.ride_left != 0];
        if (!(t0 < s && t1 >= s)) return 0;
        OskAnimEvent ev;
        memset(&ev, 0, sizeof ev);
        ev.time = s;
        fn(user, &ev, "weaponSwing");
        return 1;
    }
    const RideAct *c = ride_act(a);
    char n[64];
    if (!c) return 0;
    snprintf(n, sizeof n, "horse_rider/%s", c->clip);
    return osk_body_clip_events(osk_body_clip(n), t0, t1, fn, user);
}

static int ride_clip(u32 clip, int armed) {
    char n[64];
    if (!armed || clip == OSK_RIDE_SWIM || clip == OSK_RIDE_MOUNT || clip == OSK_RIDE_DISMOUNT) snprintf(n, sizeof n, "horse_rider/%s", osk_ride_clip_name[clip]);
    else if (ride_bow() && (!kRideArmed[clip] || clip == OSK_RIDE_IDLE)) snprintf(n, sizeof n, "horse_rider/patch/mc_bow_idleheld");
    else snprintf(n, sizeof n, "horse_rider/patch/mc_1hm_%s", kRideArmed[clip] ? kRideArmed[clip] : "idle");
    return osk_body_clip(n);
}
int osk_body_ride_load(int armed) {
    static const u8 kFirst[] = {OSK_RIDE_MOUNT, OSK_RIDE_IDLE, OSK_RIDE_WALK, OSK_RIDE_TROT, OSK_RIDE_RUN, OSK_RIDE_SPRINT, OSK_RIDE_TURN_L, OSK_RIDE_TURN_R,
                                OSK_RIDE_TROT_L, OSK_RIDE_TROT_R, OSK_RIDE_RUN_L, OSK_RIDE_RUN_R, OSK_RIDE_JUMP, OSK_RIDE_FALL, OSK_RIDE_LAND, OSK_RIDE_REAR,
                                OSK_RIDE_JUMP_SPRINT, OSK_RIDE_FALL_SPRINT, OSK_RIDE_LAND_SPRINT, OSK_RIDE_SWIM, OSK_RIDE_DISMOUNT};
    const u32 clock = B.clip_clock;
    for (u32 pass = 0; pass <= (armed ? 1u : 0u); pass++)
        for (u32 i = 0; i < sizeof kFirst; i++) {
            const size_t was = B.tracked;
            ride_clip(kFirst[i], (int)pass);
            if (B.tracked != was) return 0; /* one a frame */
        }
    B.clip_clock = clock + 1u;
    return 1;
}
static void ride_forget(void) { /* off the horse: what only a rider needs goes */
    for (u32 i = 0; i < OSK_BODY_CLIPS; i++) {
        BClip *c = &B.clips[i];
        if (!c->mem || strncmp(c->name, "horse_rider/", 12)) continue;
        B.tracked -= c->size;
        osk_mem_track(OSK_MEM_ACTORS, -(ptrdiff_t)c->size);
        free(c->mem);
        memset(c, 0, sizeof *c);
    }
}

static void mat_quat(const f32 *m, f32 q[4]) { /* a rotation, x y z w */
    const f32 tr = m[0] + m[5] + m[10];
    if (tr > 0.f) {
        const f32 s = sqrtf(tr + 1.f) * 2.f;
        q[3] = 0.25f * s, q[0] = (m[9] - m[6]) / s, q[1] = (m[2] - m[8]) / s, q[2] = (m[4] - m[1]) / s;
    } else if (m[0] > m[5] && m[0] > m[10]) {
        const f32 s = sqrtf(1.f + m[0] - m[5] - m[10]) * 2.f;
        q[3] = (m[9] - m[6]) / s, q[0] = 0.25f * s, q[1] = (m[1] + m[4]) / s, q[2] = (m[2] + m[8]) / s;
    } else if (m[5] > m[10]) {
        const f32 s = sqrtf(1.f + m[5] - m[0] - m[10]) * 2.f;
        q[3] = (m[2] - m[8]) / s, q[0] = (m[1] + m[4]) / s, q[1] = 0.25f * s, q[2] = (m[6] + m[9]) / s;
    } else {
        const f32 s = sqrtf(1.f + m[10] - m[0] - m[5]) * 2.f;
        q[3] = (m[4] - m[1]) / s, q[0] = (m[2] + m[8]) / s, q[1] = (m[6] + m[9]) / s, q[2] = 0.25f * s;
    }
}
/* Puts the whole pose where `m` says: every bone without a parent moves with it. */
static void pose_place(const OskAnimSkeleton *sk, OskAnimPose *p, const f32 *m) {
    f32 q[4];
    mat_quat(m, q);
    for (u32 b = 0; b < sk->bone_count; b++) {
        if (sk->parent[b] >= 0) continue;
        const f32 x = p->tx[b], y = p->ty[b], z = p->tz[b];
        p->tx[b] = m[0] * x + m[1] * y + m[2] * z + m[3], p->ty[b] = m[4] * x + m[5] * y + m[6] * z + m[7], p->tz[b] = m[8] * x + m[9] * y + m[10] * z + m[11];
        const f32 bx = p->qx[b], by = p->qy[b], bz = p->qz[b], bw = p->qw[b];
        p->qx[b] = q[3] * bx + q[0] * bw + q[1] * bz - q[2] * by;
        p->qy[b] = q[3] * by - q[0] * bz + q[1] * bw + q[2] * bx;
        p->qz[b] = q[3] * bz + q[0] * by - q[1] * bx + q[2] * bw;
        p->qw[b] = q[3] * bw - q[0] * bx - q[1] * by - q[2] * bz;
    }
}
/* One more clip into the mix `out`, which holds `*sum` so far. */
static void ride_mix(const BRig *r, OskAnimPose *out, f32 *sum, int clip, f32 t, int loops, const f32 *root, f32 w) {
    const BClip *c = clip_at(clip);
    if (!c || w <= 0.f) return;
    OskAnimPose *to = *sum > 0.f ? B.pe : out;
    osk_anim_pose_bind(&r->skel, to);
    osk_anim_sample(&c->clip, osk_anim_time(&c->clip, t, loops), to);
    if (r->tail0 >= 0) osk_tails_sample(&c->clip, t, B.t_idle, to);
    pose_place(&r->skel, to, root);
    *sum += w;
    if (to != out) osk_anim_blend(out, out, to, w / *sum, r->skel.bone_count);
}
/* The upper body turns to where the bow aims (BSDirectAtModifier MC_BSDirectAtModifier_Bow: up to 90 degrees either way). */
static void ride_aim(const BRig *r, OskAnimPose *p, f32 yaw, f32 pitch) {
    const f32 lim = 1.5708f, y = (yaw > lim ? lim : yaw < -lim ? -lim : yaw) / 3.f;
    for (int k = 0; k < 3; k++) {
        const int b = r->spines[k];
        if (b < 0 || r->skel.parent[b] < 0) continue;
        f32 q[4];
        bone_turn(r, p, r->skel.parent[b], q); /* the horse's up as the bone's parent sees it */
        const f32 sn = sinf(-y * 0.5f), cs = cosf(y * 0.5f);
        const f32 tx = 2.f * (q[0] * q[2] - q[3] * q[1]) * sn, ty = 2.f * (q[1] * q[2] + q[3] * q[0]) * sn, tz = (1.f - 2.f * (q[0] * q[0] + q[1] * q[1])) * sn;
        const f32 bx = p->qx[b], by = p->qy[b], bz = p->qz[b], bw = p->qw[b];
        p->qx[b] = cs * bx + tx * bw + ty * bz - tz * by;
        p->qy[b] = cs * by - tx * bz + ty * bw + tz * bx;
        p->qz[b] = cs * bz + tx * by - ty * bx + tz * bw;
        p->qw[b] = cs * bw - tx * bx - ty * by - tz * bz;
    }
    spine_twist(r, p, pitch);
}
/* The rider's pose, in the horse's space, over what he does on his feet (B.pa, which stays while he gets on and comes back after). */
static void ride_pose(BRig *r, const OskBodyFrame *f, f32 dt) {
    const OskBodyRide *R = f->ride;
    const u32 n = r->skel.bone_count;
    if (!R && B.ride_w <= 0.f) return;
    if (R) {
        const RideAct *act = f->action ? ride_act(f->action) : NULL;
        const u32 key = act ? f->action + 1u : 0u;
        if (B.ride_w <= 0.f) B.ride_arm = f->weapon_drawn ? 1.f : 0.f, B.ride_act = 0, B.ride_act_w = 0.f;
        B.ride_arm = approach(B.ride_arm, f->weapon_drawn ? 1.f : 0.f, 5.f, dt);
        if (key && key != B.ride_act) { /* one after the other: from the last one's pose */
            if (B.ride_act && B.ride_act_w > 0.f) B.ride_from = B.ride_act, B.ride_from_t = B.ride_act_t, B.ride_from_w = B.ride_act_w;
            else B.ride_from = 0;
            B.ride_act = key, B.ride_x = B.ride_from ? 0.f : 1.f;
        }
        if (key) B.ride_act_t = f->action_t;
        f32 want = key ? 1.f : 0.f;
        if (act && act->len > 0.f && f->action != OSK_BODY_ACT_BOW_HOLD && f->action != OSK_BODY_ACT_BOW_DRAW && f->action_t > act->len - 0.15f) want = 0.f;
        B.ride_act_w = approach(B.ride_act_w, want, 6.f, dt);
        B.ride_x = approach(B.ride_x, 1.f, 6.f, dt);
        if (B.ride_x >= 1.f) B.ride_from = 0;
        OskAnimPose *p = B.pb;
        f32 sum = 0.f;
        const f32 act_w = R->clip ? 0.f : B.ride_act_w, base = 1.f - act_w;
        if (R->clip) ride_mix(r, p, &sum, R->clip, B.t_idle, 1, R->saddle, 1.f);
        for (u32 i = 0; !R->clip && i < R->pose->n; i++) {
            const OskRideLayer *l = &R->pose->l[i];
            const f32 *root = osk_ride_root(l->clip);
            if (!root) root = R->saddle;
            const int own = kRideArmed[l->clip] != NULL, bare = l->clip == OSK_RIDE_SWIM || l->clip == OSK_RIDE_MOUNT || l->clip == OSK_RIDE_DISMOUNT;
            const f32 arm = bare ? 0.f : B.ride_arm;
            ride_mix(r, p, &sum, arm < 1.f ? ride_clip(l->clip, 0) : 0, l->t, osk_ride_loops(l->clip), root, l->w * base * (1.f - arm));
            ride_mix(r, p, &sum, arm > 0.f ? ride_clip(l->clip, 1) : 0, own && l->clip != OSK_RIDE_IDLE ? l->t : B.t_idle, own ? osk_ride_loops(l->clip) : 1, root, l->w * base * arm);
        }
        for (int k = 0; k < 2; k++) {
            const u32 a = k ? B.ride_act : B.ride_from;
            const f32 t = k ? B.ride_act_t : B.ride_from_t, w = act_w * (k ? B.ride_x : 1.f - B.ride_x);
            const RideAct *c = a ? ride_act(a - 1u) : NULL;
            if (!c || w <= 0.f) continue;
            char nm[64];
            const int blow = ride_blow(a - 1u);
            const f32 rel = blow ? (t - RIDE_PRE_S) / 0.1f : 1.f, x = rel <= 0.f ? 0.f : rel < 1.f ? rel : 1.f;
            if (x < 1.f) ride_mix(r, p, &sum, osk_body_clip(B.ride_left ? "horse_rider/patch/mc_1hm_chargepre_l" : "horse_rider/patch/mc_1hm_chargepre_r"), t, 0, R->saddle, w * (1.f - x));
            snprintf(nm, sizeof nm, "horse_rider/%s", c->clip);
            if (x > 0.f) ride_mix(r, p, &sum, osk_body_clip(nm), blow ? t - RIDE_PRE_S : t, a - 1u == OSK_BODY_ACT_BOW_HOLD, R->saddle, w * x);
        }
        if (sum <= 0.f) { /* none of its clips (older data): as he stands, at the saddle's height */
            *p = *B.pa;
            f32 m[12];
            memcpy(m, R->saddle, sizeof m);
            m[11] -= 68.f;
            pose_place(&r->skel, p, m);
        }
        const int aims = f->action == OSK_BODY_ACT_BOW_DRAW || f->action == OSK_BODY_ACT_BOW_HOLD || f->action == OSK_BODY_ACT_BOW_LOOSE;
        B.ride_aim = approach(B.ride_aim, aims ? 1.f : 0.f, 5.f, dt);
        if (B.ride_aim > 0.f) {
            f32 y = f->yaw - R->heading;
            y -= 6.2831853f * floorf(y / 6.2831853f + 0.5f);
            ride_aim(r, p, y * B.ride_aim, f->pitch * B.ride_aim);
        }
        *B.ride_last = *p;
        heading_world(B.ride_world, R->heading, R->pos);
        if (f->scale > 0.f && f->scale != 1.f) { /* his height: about the saddle, where he sits */
            f32 *w = B.ride_world, seat[3];
            const f32 s[3] = {R->saddle[3], R->saddle[7], R->saddle[11]};
            mat34_point(w, s, seat);
            for (int i = 0; i < 3; i++)
                for (int j = 0; j < 3; j++) w[i * 4 + j] *= f->scale;
            for (int i = 0; i < 3; i++) w[i * 4 + 3] = seat[i] - (w[i * 4] * s[0] + w[i * 4 + 1] * s[1] + w[i * 4 + 2] * s[2]);
        }
    } else *B.pb = *B.ride_last;
    if (B.ride_w <= 0.f) B.ride_in = R ? R->at_once : 0;
    B.ride_w = R && B.ride_in ? 1.f : approach(B.ride_w, R ? 1.f : 0.f, 5.f, dt);
    if (B.ride_w < 1.f) { /* his own pose where he stands, seen from the horse */
        f32 inv[12], rel[12];
        const f32 *w = B.ride_world;
        const f32 s2 = w[0] * w[0] + w[4] * w[4] + w[8] * w[8]; /* (his height, squared) */
        for (int i = 0; i < 3; i++)
            for (int j = 0; j < 3; j++) inv[i * 4 + j] = w[j * 4 + i] / s2;
        for (int i = 0; i < 3; i++) inv[i * 4 + 3] = -(inv[i * 4] * w[3] + inv[i * 4 + 1] * w[7] + inv[i * 4 + 2] * w[11]);
        mat34_mul(inv, r->world, rel);
        pose_place(&r->skel, B.pa, rel);
        osk_anim_blend(B.pa, B.pa, B.pb, B.ride_w * B.ride_w * (3.f - 2.f * B.ride_w), n);
    } else *B.pa = *B.pb;
    memcpy(r->world, B.ride_world, sizeof r->world);
    if (!R && B.ride_w <= 0.f) ride_forget();
}
