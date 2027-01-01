/* Included by app.c, after items_activate. What the player holds in front of himself, as in Skyrim: Activate pressed on a loose thing or
 * a body and let go at once takes or searches it; held for fZKeyDelay it is lifted (a body dragged) and follows the crosshair on a
 * spring (game/pull.h), also with the button up again: the next press lets go, as it is let go itself (TESV.exe 0x7724c0,
 * 0x74c580), and the thing keeps the speed it had. Blows, menus, a talk or a drawn weapon do not take it out of his hand; a horse,
 * a door, his death do, and whatever holds it back farther than OSK_PULL_BREAK. Telekinesis holds its thing the same way. */
#include "game/pull.h"

static struct {
    u8 asked, corpse;      /* the button is down on `tap`, not yet long enough */
    u8 letting;            /* the button is down again, to let go */
    f32 t, dist, weight;
    u32 body;              /* loose things: the physics body in the hand */
    OskWorldItemTarget tap;
} GR;

static int grab_full(void) { return s_grab.active && s_grab.mode == OSK_GRAB_MODE_HAND && !osk_dialogue_active(); } /* CROSS only lets go */
static u32 grab_body(u32 ref) { /* 0xFF000000 | slot: something dropped */
    if ((ref >> 24) != 0xFFu) return app_phys_body(ref);
    const u32 i = ref & 0xFFFFFFu;
    return i < OSK_WITEMS_DROPPED_MAX ? IT.drop_body[i] : 0;
}
static void grab_forget(void) { /* a load: whatever it was is gone */
    osk_phys_hold(0, NULL, NULL);
    osk_grab_init(&s_grab);
    A.player.dragging = 0;
    memset(&GR, 0, sizeof GR);
}
static void grab_drop(void) {
    if (!s_grab.active) return;
    const u32 ref = s_grab.ref_id;
    if (GR.corpse) osk_actors_hold(ref, NULL, NULL, NULL);
    else osk_phys_hold(0, NULL, NULL);
    osk_grab_init(&s_grab);
    A.player.dragging = 0;
    memset(&GR, 0, sizeof GR);
    if (osk_quest_app_sys()) osk_quest_ref_grabbed(osk_quest_app_sys(), ref, 0);
    OSK_LOGI("app: lets go of %08x", (unsigned)ref);
}
/* Takes hold of it where the ray meets it. */
static int grab_take(u32 ref, int corpse, const f32 eye[3], const f32 fwd[3], f32 dist, OskGrabMode mode) {
    f32 at[3], c[3], r = 0.f;
    grab_drop();
    for (int k = 0; k < 3; k++) at[k] = eye[k] + fwd[k] * dist;
    memset(&GR, 0, sizeof GR);
    if (corpse) {
        if (!((GR.weight = osk_actors_hold(ref, at, at, NULL)) > 0.f)) return 0;
    } else {
        GR.body = grab_body(ref);
        if (GR.body && mode == OSK_GRAB_MODE_HAND && osk_phys_mass(GR.body) > OSK_PULL_MOST) return 0;
        if (!GR.body || !osk_phys_sphere(GR.body, c, &r)) return 0;
        const f32 d[3] = {at[0] - c[0], at[1] - c[1], at[2] - c[2]};
        if (d[0] * d[0] + d[1] * d[1] + d[2] * d[2] > r * r) memcpy(at, c, sizeof at); /* (beside it) */
        if (!osk_phys_hold(GR.body, mode == OSK_GRAB_MODE_HAND ? at : NULL, at)) return 0;
        GR.weight = osk_phys_mass(GR.body);
    }
    GR.corpse = (u8)corpse, GR.dist = dist;
    A.player.dragging = mode == OSK_GRAB_MODE_HAND && GR.weight > OSK_PULL_HEAVY; /* at a walk */
    s_grab.active = 1, s_grab.mode = (u8)mode, s_grab.ref_id = ref, s_grab.is_ragdoll = (u8)corpse, s_grab.mass = GR.weight, s_grab.hold_dist = dist;
    if (osk_quest_app_sys()) osk_quest_ref_grabbed(osk_quest_app_sys(), ref, 1);
    OSK_LOGI("app: holds %08x (%s, %.1f kg) %.0f away", (unsigned)ref, corpse ? "a body" : "a thing", (double)GR.weight, (double)dist);
    return 1;
}
/* Telekinesis: on, it is at `dist` along the crosshair; off, thrown along `dir` at `speed`. */
static void grab_telekinesis(u32 ref, int on, f32 dist, const f32 dir[3], f32 speed) {
    f32 fwd[3], eye[3];
    if (on) {
        aim_ray(&s_aim_view, fwd, eye);
        if (s_grab.active && s_grab.ref_id == ref) GR.dist = dist;
        else grab_take(ref, 0, eye, fwd, dist, OSK_GRAB_MODE_TELEKINESIS);
    } else if (s_grab.active && s_grab.mode == OSK_GRAB_MODE_TELEKINESIS) {
        const u32 body = GR.body;
        const f32 v[3] = {dir[0] * speed, dir[1] * speed, dir[2] * speed};
        grab_drop();
        if (speed > 0.f) osk_phys_push(body, NULL, v);
    }
}
/* After the target of this frame is known, before CROSS is used on it. */
static void grab_frame(const OskFrameView *v, OskInput *in, f32 dt) {
    const int down = (in->buttons & OSK_BTN_CROSS) != 0, talks = osk_dialogue_active();
    const int hands = DR.phase == OSK_APP_TRANSITION_NONE && A.camera.mode != OSK_CAMERA_FREE && !s_mount.active && !(CB.ok && CB.pc.dead);
    const int free_hands = hands && !DR.target && !talks;
    if (app_paused()) return;
    f32 fwd[3], eye[3], dist = 0.f;
    aim_ray(v, fwd, eye);
    if (s_grab.active) {
        const int hand = s_grab.mode == OSK_GRAB_MODE_HAND;
        f32 to[3], now[3];
        for (int k = 0; k < 3; k++) to[k] = eye[k] + fwd[k] * GR.dist;
        const int gone = !hands || !(GR.corpse ? osk_actors_hold(s_grab.ref_id, NULL, to, now) > 0.f : osk_phys_hold(GR.body, NULL, to) && osk_phys_held(now));
        if (!hand) { /* telekinesis */
            if (gone) grab_drop();
            return;
        }
        const f32 d[3] = {now[0] - to[0], now[1] - to[1], now[2] - to[2]};
        const int slips = !gone && d[0] * d[0] + d[1] * d[1] + d[2] * d[2] > OSK_PULL_BREAK * OSK_PULL_BREAK; /* stuck behind something */
        if (gone || slips || (GR.letting && !down)) {
            if (GR.letting) in->pressed &= ~(u32)OSK_BTN_CROSS;
            grab_drop();
            return;
        }
        if (talks) return; /* (there it chooses the line) */
        if (in->pressed & OSK_BTN_CROSS) GR.letting = 1;
        memset(&IT.target, 0, sizeof IT.target), memset(&s_use, 0, sizeof s_use), DR.target = NULL, DR.target_ref = DR.target_dest = DR.swing = 0;
        in->pressed &= ~(u32)OSK_BTN_CROSS;
        return;
    }
    if (GR.asked) {
        GR.t += dt;
        if (free_hands && down && GR.t < OSK_PULL_DELAY) { in->pressed &= ~(u32)OSK_BTN_CROSS; return; }
        const OskWorldItemTarget tap = GR.tap;
        GR.asked = 0;
        if (!free_hands) return;
        if (down && tap.ref && grab_take(tap.ref, tap.type == OSK_WTARGET_CORPSE, eye, fwd, tap.dist, OSK_GRAB_MODE_HAND)) return;
        if (tap.type != OSK_WTARGET_NONE) IT.target = tap, in->pressed |= OSK_BTN_CROSS; /* taken, read, searched */
        return;
    }
    if (!free_hands || !(in->pressed & OSK_BTN_CROSS) || !down || s_use.ref) return;
    const u32 ty = IT.target.type;
    if (ty == OSK_WTARGET_ITEM || ty == OSK_WTARGET_DROPPED || ty == OSK_WTARGET_CORPSE) GR.tap = IT.target;
    else if (ty == OSK_WTARGET_NONE) { /* nothing to take, but loose: a bucket, a skull */
        OskRayHit hit;
        const f32 reach = A.settings.activate_length, wall = osk_collision_raycast(A.col, eye, fwd, reach, &hit) ? hit.distance + 16.f : reach;
        const u32 ref = app_phys_pick(eye, fwd, wall < reach ? wall : reach, &dist);
        if (!ref || osk_actors_pick(eye, fwd, 200.f, OSK_ACTOR_PICK_CONE, &(OskActorPick){0})) return; /* (somebody to talk to) */
        memset(&GR.tap, 0, sizeof GR.tap);
        GR.tap.ref = ref, GR.tap.dist = dist;
    } else return;
    GR.asked = 1, GR.t = 0.f;
    in->pressed &= ~(u32)OSK_BTN_CROSS;
}
