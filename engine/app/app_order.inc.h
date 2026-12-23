/* Orders to a follower (included by app.c). "I need you to do something" (Actor.SetDoingFavor) hands the follower over: from
 * then on CROSS is an order for what is under the crosshair, as far as fFavorRequestPickDistance: use that, take that, go and
 * stand there, fight them. CIRCLE, going too far away or waiting too long ends it (fFavorRequestRadius, fFavorRequestWaitTimer). */
#define ORDER_PICK_DISTANCE 2100.f
#define ORDER_RADIUS 4000.f
#define ORDER_WAIT_S 40.f
enum { ORDER_NONE = 0, ORDER_STAND, ORDER_USE, ORDER_SIT, ORDER_TAKE, ORDER_LOOT, ORDER_FIGHT };
static struct {
    u32 ref;                            /* who it is; 0 = nobody is being ordered about */
    f32 idle;                           /* how long he has had nothing to do */
    f32 hold[3];                        /* where he stands meanwhile */
    u8 held;
    u32 given;                          /* how many orders so far */
    u8 at_him;                          /* the crosshair is on himself: CROSS speaks to him as ever */
    u8 doing, aim;                      /* ORDER_*: what he is at, what CROSS would tell him now */
    u32 to_ref, aim_ref, aim_base, seat; /* seat: what he sits in */
    f32 to[3], aim_pos[3], best, t;     /* best / t: the nearest he came, and how long ago */
    char prompt[96];
} s_order;

static int order_on(void) { return s_order.ref && !s_order.at_him; }
static void order_said(u32 subtype) { osk_dialogue_bark(s_order.ref, subtype, 1); }
static void order_end(void) {
    if (!s_order.ref) return;
    OSK_LOGI("order: %08x is let go", (unsigned)s_order.ref);
    osk_actors_set_directive(s_order.ref, NULL);
    osk_actors_follower_set_doing_favor(s_order.ref, 0);
    if (osk_quest_app_sys()) osk_quest_set_actor_state(osk_quest_app_sys(), s_order.ref, OSK_QAS_DOING_FAVOR, 0);
    memset(&s_order, 0, sizeof s_order);
}
/* Actor.SetDoingFavor */
static void order_begin(u32 ref, int on) {
    OskActorState as;
    if (!on) {
        if (s_order.ref == ref) order_end();
        return;
    }
    if (s_order.ref == ref || !osk_actors_get_loaded(ref, &as) || as.dead) return;
    order_end();
    s_order.ref = ref, s_order.held = 1;
    memcpy(s_order.hold, as.pos, 12);
    OSK_LOGI("order: %08x waits to be told what to do", (unsigned)ref);
}
static int order_kind(const OskQuestSys *qs, u32 ref, u32 base) {
    OskRecFurn fu;
    if (osk_quest_ref_is_actor(qs, ref)) return osk_quest_ref_dead(qs, ref) ? ORDER_LOOT : ORDER_FIGHT;
    if (!base) base = osk_quest_ref_base(qs, ref);
    const u32 kind = osk_quest_ref_kind(qs, ref);
    return kind == OSK_FOURCC('A', 'C', 'T', 'I') || kind == OSK_FOURCC('D', 'O', 'O', 'R') ? ORDER_USE
         : osk_quest_is_furniture(qs, ref) || ui_row("UFRN", base, &fu, sizeof fu) ? ORDER_SIT
         : osk_items_is_container(base) ? ORDER_LOOT
         : osk_items_kind(base) != OSK_ITEM_NONE ? ORDER_TAKE : ORDER_NONE;
}
/* What the crosshair is on, seen as an order. */
static void order_aim(const OskFrameView *v) {
    OskQuestSys *qs = osk_quest_app_sys();
    f32 fwd[3], eye[3];
    OskRayHit hit;
    OskActorPick pk;
    OskActorState as;
    OskWorldItemTarget it;
    s_order.aim = ORDER_NONE, s_order.aim_ref = s_order.aim_base = 0;
    aim_ray(v, fwd, eye);
    const int wall = A.col && osk_collision_raycast(A.col, eye, fwd, ORDER_PICK_DISTANCE, &hit);
    f32 reach = wall ? hit.distance : ORDER_PICK_DISTANCE;
    if (wall) {
        u32 base = 0;
        const u32 ref = hit_ref(&hit, &base);
        const int what = ref && !parent_only(ref) && !osk_quest_ref_disabled(qs, ref) ? order_kind(qs, ref, base) : ORDER_NONE;
        s_order.aim = ORDER_STAND, memcpy(s_order.aim_pos, hit.point, 12);
        if (what) s_order.aim = (u8)what, s_order.aim_ref = ref, s_order.aim_base = base;
    }
    memset(&it, 0, sizeof it);
    osk_witems_pick(eye, fwd, reach + 16.f, reach + 16.f, &it);
    if (it.type == OSK_WTARGET_ITEM) s_order.aim = ORDER_TAKE, s_order.aim_ref = it.ref, s_order.aim_base = it.base, memcpy(s_order.aim_pos, it.pos, 12), reach = it.dist;
    const u32 who = osk_actors_pick(eye, fwd, reach + 16.f, OSK_ACTOR_PICK_DEAD, &pk);
    s_order.at_him = who && who == s_order.ref && pk.dist < 200.f;
    if (s_order.at_him) s_order.aim = ORDER_NONE, s_order.aim_ref = 0;
    if (who && who != s_order.ref && osk_actors_get(who, &as)) {
        s_order.aim = as.dead ? ORDER_LOOT : ORDER_FIGHT;
        s_order.aim_ref = who, s_order.aim_base = as.npc_id, memcpy(s_order.aim_pos, as.pos, 12);
    }
}
static void order_name(char *out, u32 cap) {
    out[0] = 0;
    if (s_order.aim_ref && !((s_order.aim == ORDER_FIGHT || s_order.aim == ORDER_LOOT) && app_person_name(s_order.aim_ref, s_order.aim_base, out, cap)))
        form_name(s_order.aim_base, out, cap);
    items_sanitize(out);
}
/* The order is given: he says so, or that he will not. */
static int order_give(int what, u32 ref, const f32 at[3]) {
    OskQuestSys *qs = osk_quest_app_sys();
    OskActorState foe;
    s_order.idle = 0.f;
    int moral = 0;
    if (what == ORDER_FIGHT && !(osk_actors_get(ref, &foe) && foe.combat) && !osk_quest_actor_hostile(qs, ref)) moral = 1; /* (somebody who has done nothing) */
    if (!what || moral || (osk_quest_actor_state(qs, s_order.ref) & OSK_QAS_NO_FAVOR)) {
        order_said(moral ? OSK_FOURCC('M', 'R', 'E', 'F') : OSK_FOURCC('R', 'E', 'F', 'U'));
        return 0;
    }
    OSK_LOGI("order: %08x is told %d on %08x (%.0f %.0f %.0f)", (unsigned)s_order.ref, what, (unsigned)ref, (double)at[0], (double)at[1], (double)at[2]);
    order_said(OSK_FOURCC('A', 'G', 'R', 'E'));
    s_order.doing = (u8)what, s_order.to_ref = ref, s_order.best = 1e9f, s_order.t = 0.f, s_order.held = 0, s_order.seat = 0, s_order.given++;
    memcpy(s_order.to, at, 12);
    osk_quest_actor_waits(qs, s_order.ref, 0);
    return 1;
}
/* Everything in a chest or on a body goes to him, as far as the lock lets him. */
static int order_loot(u32 ref) {
    OskQuestSys *qs = osk_quest_app_sys();
    const u32 lv = ref_lock(ref);
    if (lv) {
        f32 skill = 0.f;
        if (lv > 100 || !osk_quest_actor_value(qs, s_order.ref, OSK_AV_LOCKPICKING, 0, &skill) || skill < (f32)lv) return 0;
        lock_set(ref, 0);
    }
    if (!osk_quest_activate(qs, ref, s_order.ref)) return 0;
    OskInventory *c = things_of(ref, 1);
    if (!osk_quest_ref_is_actor(qs, ref)) prop_lid(ref, osk_quest_ref_base(qs, ref), 1);
    for (u32 guard = 0; c && c->n && guard < 256; guard++) {
        const u32 form = c->s[c->n - 1].form, n0 = c->n;
        const s32 k = c->s[c->n - 1].count;
        osk_quest_item_moves(qs, form, k > 0 ? k : 1, ref, s_order.ref);
        if (c->n == n0 && c->s[c->n - 1].form == form && c->s[c->n - 1].count >= k) break; /* (it stays there) */
    }
    osk_loot_touch(ref);
    return 1;
}
static void order_done(void) {
    OskQuestSys *qs = osk_quest_app_sys();
    const int what = s_order.doing;
    const u32 ref = s_order.to_ref, by = s_order.ref;
    int ok = 1;
    OskActorState as;
    s_order.doing = ORDER_NONE, s_order.idle = 0.f;
    if (what != ORDER_USE && osk_actors_get_loaded(by, &as)) s_order.held = 1, memcpy(s_order.hold, as.pos, 12);
    if (what == ORDER_SIT) { /* (Boethiah's pillar is a seat too: its script takes him) */
        if (osk_quest_activate(qs, ref, by)) s_order.seat = ref, memcpy(s_order.hold, s_order.to, 12);
        else s_order.held = 0;
    }
    if (what == ORDER_STAND || s_order.seat) osk_quest_actor_waits(qs, by, 1); /* he stays there, also when he is let go */
    if (what == ORDER_USE) {
        const u32 lv = ref_lock(ref);
        f32 skill = 0.f;
        if (lv && lv <= 100 && osk_quest_actor_value(qs, by, OSK_AV_LOCKPICKING, 0, &skill) && skill >= (f32)lv) lock_set(ref, 0);
        else if (lv) ok = 0;
        if (ok) osk_quest_activate(qs, ref, by); /* (its scripts may do all there is to do and hold the rest back) */
    } else if (what == ORDER_TAKE) {
        ok = !osk_quest_ref_disabled(qs, ref) && osk_quest_activate(qs, ref, by);
        if (ok) osk_witems_set_taken(ref, 1), osk_quest_item_moves(qs, ref, 1, 0, by);
    } else if (what == ORDER_LOOT) ok = order_loot(ref);
    OSK_LOGI("order: %08x %s %08x", (unsigned)by, ok ? "has done it:" : "cannot:", (unsigned)ref);
    if (!ok) order_said(OSK_FOURCC('R', 'E', 'F', 'U'));
}
/* He goes there (after the quests' own directives, which this one stands above). */
static void order_step(f32 dt) {
    OskActorState as, foe;
    OskActorDirective d;
    OskQuestSys *qs = osk_quest_app_sys();
    if (!s_order.ref) return;
    if (!qs || !osk_actors_get_loaded(s_order.ref, &as) || as.dead || !(osk_quest_actor_state(qs, s_order.ref) & OSK_QAS_DOING_FAVOR)) { order_end(); return; }
    if (hypotf(as.pos[0] - A.player.pos[0], as.pos[1] - A.player.pos[1]) > ORDER_RADIUS || (!s_order.doing && !osk_dialogue_active() && (s_order.idle += dt) > ORDER_WAIT_S)) {
        order_said(OSK_FOURCC('F', 'E', 'X', 'T'));
        order_end();
        return;
    }
    if (s_order.doing == ORDER_FIGHT) {
        if (!osk_actors_get(s_order.to_ref, &foe) || foe.dead) s_order.doing = ORDER_NONE;
        else if (!as.combat && (s_order.t -= dt) <= 0.f) s_order.t = 3.f, osk_quest_actor_combat_state(qs, s_order.ref, s_order.to_ref, 1);
        return;
    }
    if (osk_quest_actor_in_scene(qs, s_order.ref)) { s_order.doing = ORDER_NONE, s_order.held = 0; return; } /* (the pillar has him) */
    if (as.combat || (!s_order.doing && !s_order.held)) return;
    memset(&d, 0, sizeof d);
    d.kind = 1, d.still = 1;
    if (!s_order.doing) {
        memcpy(d.goal, s_order.hold, 12), d.radius = 64.f, d.seat = s_order.seat;
        osk_actors_set_directive(s_order.ref, &d);
        return;
    }
    const f32 dist = hypotf(s_order.to[0] - as.pos[0], s_order.to[1] - as.pos[1]), up = fabsf(s_order.to[2] - as.pos[2]);
    if (dist < s_order.best - 8.f) s_order.best = dist, s_order.t = 0.f;
    else s_order.t += dt;
    const f32 near_ = s_order.doing == ORDER_STAND ? 56.f : 110.f;
    if ((dist < near_ && up < 220.f) || (s_order.t > 2.5f && dist < 260.f && up < 260.f)) { order_done(); return; } /* (as near as it lets him) */
    if (s_order.t > 12.f) { /* there is no way there */
        OSK_LOGI("order: %08x finds no way to %08x, %.0f away", (unsigned)s_order.ref, (unsigned)s_order.to_ref, (double)dist);
        s_order.doing = ORDER_NONE, s_order.held = 1, memcpy(s_order.hold, as.pos, 12);
        order_said(OSK_FOURCC('R', 'E', 'F', 'U'));
        return;
    }
    memcpy(d.goal, s_order.to, 12);
    d.radius = 48.f, d.exact = 1, d.speed = dist > 300.f ? 2 : 1;
    osk_actors_set_directive(s_order.ref, &d);
}
/* Before the crosshair's own things: the prompt, and what CROSS and CIRCLE are while he is being told. 1 = it is on. */
static int order_frame(const OskFrameView *v, OskInput *in) {
    static const char *const kDo[] = {"", "Wait there", "Use", "Sit", "Take", "Search", "Attack"};
    char name[48];
    if (!s_order.ref || osk_dialogue_active() || DR.phase != OSK_APP_TRANSITION_NONE || app_paused()) return 0;
    order_aim(v);
    if (s_order.at_him) return 0;
    DR.target = NULL, DR.target_ref = 0;
    order_name(name, sizeof name);
    if (s_order.aim) snprintf(s_order.prompt, sizeof s_order.prompt, name[0] ? "~ %s\n%.47s" : "~ %s%.0s", kDo[s_order.aim], name);
    else s_order.prompt[0] = 0;
    if (in->pressed & OSK_BTN_CIRCLE) {
        order_said(OSK_FOURCC('F', 'E', 'X', 'T'));
        order_end();
    } else if (in->pressed & OSK_BTN_CROSS) order_give(s_order.aim, s_order.aim_ref, s_order.aim_pos);
    in->pressed &= ~(u32)(OSK_BTN_CROSS | OSK_BTN_CIRCLE);
    return 1;
}
