/* Included by app.c, after app_grab.inc.h and app_sit.inc.h. Telling a follower what to do, as in Skyrim: Activate held on a teammate
 * who takes orders, or "I need you to do something" (Actor.SetDoingFavor), and from then on what the crosshair points at, up to
 * fFavorRequestPickDistance off, is theirs to do: go and stand there, take it, empty it, open it, use it, sit on it, attack them.
 * They say so, or that they will not, run there and do it, and stay for the next order. It is over with Back, a talk, a menu, a way out
 * of here, fFavorRequestWaitTimer without an order, or when one leads them more than fFavorRequestRadius from the player. */
#define ORDERS_REACH 2100.f  /* GMST fFavorRequestPickDistance */
#define ORDERS_RADIUS 4000.f /* GMST fFavorRequestRadius */
#define ORDERS_WAIT 40.f     /* GMST fFavorRequestWaitTimer */
#define ORDERS_TALK 200.f
enum { ORDER_NONE, ORDER_STAND, ORDER_THING /* something of the world items */, ORDER_DOOR, ORDER_LOAD_DOOR, ORDER_USE, ORDER_SIT, ORDER_ATTACK, ORDER_TALK };
typedef struct OrderAim {
    u8 kind, owned;
    u32 ref, base, lock;
    f32 dist, pos[3], radius;
    OskWorldItemTarget thing;
    char prompt[OSK_PROMPT_LEN];
} OrderAim;
static struct {
    u32 ref, npc;     /* who is told, 0 nobody */
    u32 asked;        /* a script began it: once the talk is over */
    u32 tap;          /* Activate is down on them, not yet long enough */
    u8 doing, box;    /* on the way to `o`; the help box about this is up: 1 to come, 2 seen */
    f32 tap_t, left, slow_t, at[3]; /* at: where they were when they last got on */
    OrderAim o;       /* the last order: they stay by it */
    OrderAim now;     /* what a press would tell them this frame */
    u32 given;        /* how many they have taken */
} ORD;

static int orders_on(void) { return ORD.ref != 0; }
static void orders_forget(void) { memset(&ORD, 0, sizeof ORD); }
static int orders_live(u32 ref, OskActorState *as) {
    OskQuestSys *qs = osk_quest_app_sys();
    return qs && ref && osk_actors_get_loaded(ref, as) && !as->dead && !osk_quest_ref_disabled(qs, ref) && !osk_quest_actor_bleeding(qs, ref);
}
/* Holding Activate on them starts it. */
static int orders_takes(u32 ref) {
    OskQuestSys *qs = osk_quest_app_sys();
    OskActorState as;
    return orders_live(ref, &as) && !as.combat && osk_quest_takes_orders(qs, ref) && !osk_quest_actor_in_scene(qs, ref);
}
static void orders_say(u32 what) { osk_dialogue_bark(ORD.ref, what, 1); }
static void orders_end(int says) {
    OskQuestSys *qs = osk_quest_app_sys();
    OskActorState as;
    if (!ORD.ref) return;
    if (says && orders_live(ORD.ref, &as) && !as.combat) orders_say(OSK_FOURCC('F', 'E', 'X', 'T'));
    if (qs) osk_quest_set_actor_state(qs, ORD.ref, OSK_QAS_DOING_FAVOR, 0);
    OSK_LOGI("orders: %08x is let go", (unsigned)ORD.ref);
    orders_forget();
}
static void orders_begin(u32 ref) {
    OskQuestSys *qs = osk_quest_app_sys();
    OskActorState as;
    if (ORD.ref == ref) { ORD.left = ORDERS_WAIT; return; }
    orders_end(0);
    if (!orders_live(ref, &as)) return;
    memset(&ORD, 0, sizeof ORD);
    ORD.ref = ref, ORD.npc = as.npc_id, ORD.left = ORDERS_WAIT;
    memcpy(ORD.o.pos, as.pos, sizeof ORD.o.pos); /* they wait to be told */
    if (!(osk_quest_actor_state(qs, ref) & OSK_QAS_DOING_FAVOR)) { /* (a script's own SetDoingFavor has told the story manager) */
        osk_quest_set_actor_state(qs, ref, OSK_QAS_DOING_FAVOR, 1);
        osk_quest_story_player_favor(qs, ref);
    }
    orders_say(OSK_FOURCC('S', 'H', 'O', 'W'));
    ORD.box = 1;
    osk_ui_help_first(OSK_HELP_FOLLOWER);
    OSK_LOGI("orders: %08x waits to be told", (unsigned)ref);
}
/* Actor.SetDoingFavor */
static void orders_service(u32 ref, int on) {
    if (on) ORD.asked = ref;
    else if (ORD.asked == ref) ORD.asked = 0;
    else if (ORD.ref == ref) orders_end(0);
}

/* What they would be told to do by a press now. */
static void orders_aim(const OskFrameView *v, OrderAim *a) {
    OskQuestSys *qs = osk_quest_app_sys();
    f32 fwd[3], eye[3];
    OskRayHit hit;
    char name[OSK_NAME_LEN] = "", lock[48] = "";
    memset(a, 0, sizeof *a);
    aim_ray(v, fwd, eye);
    const int got = osk_collision_raycast(A.col, eye, fwd, ORDERS_REACH, &hit);
    const f32 wall = got ? hit.distance : ORDERS_REACH;
    /* people */
    OskActorPick pk;
    const u32 who = osk_actors_pick(eye, fwd, wall + 16.f, 0, &pk);
    /* things: what the player's own hand would be on, from further off. No press is about: it is theirs */
    const f32 reach = A.settings.activate_length;
    A.settings.activate_length = ORDERS_REACH;
    door_find_target(v);
    items_target(v);
    use_frame(v);
    A.settings.activate_length = reach;
    const OskWorldItemTarget t = IT.target;
    const OskQuestUse u = s_use;
    const u32 door = DR.target_ref, swing = DR.swing;
    if (door) {
        a->kind = swing ? ORDER_DOOR : ORDER_LOAD_DOOR, a->ref = door, a->base = swing ? SW.d[swing - 1].base : 0, a->dist = wall;
        a->lock = !swing ? door_lock(DR.target) : SW.d[swing - 1].open ? 0 : ref_lock(door);
        for (int k = 0; k < 3; k++) a->pos[k] = eye[k] + fwd[k] * wall;
        door_prompt(a->prompt, sizeof a->prompt);
    } else if (u.ref) {
        a->kind = osk_quest_is_furniture(qs, u.ref) ? ORDER_SIT : ORDER_USE, a->ref = u.ref, a->base = u.base, a->dist = u.dist;
        for (int k = 0; k < 3; k++) a->pos[k] = eye[k] + fwd[k] * u.dist;
        a->owned = a->kind == ORDER_SIT && is_owned(u.ref, DR.interior ? DR.interior_cell : 0);
        snprintf(a->prompt, sizeof a->prompt, "~ %s", u.prompt);
    } else if (t.type != OSK_WTARGET_NONE) {
        a->kind = t.type == OSK_WTARGET_USE && !use_harvest(&t) ? ORDER_SIT : ORDER_THING, a->ref = t.ref, a->base = t.base, a->dist = t.dist, a->owned = t.owned, a->thing = t;
        memcpy(a->pos, t.pos, sizeof a->pos);
        items_target_name(&t, name, sizeof name);
        const char *verb = t.owned ? ui_text("sSteal", "Steal") : ui_text("sTake", "Take");
        if (t.type == OSK_WTARGET_CONTAINER) {
            if ((a->lock = ref_lock(t.ref))) verb = ui_text("sUnlock", "Unlock"), lock_line(a->lock, lock, sizeof lock);
            else verb = t.owned ? ui_text("sStealFrom", "Steal from") : ui_text("sTakeAll", "Take All");
        } else if (t.type == OSK_WTARGET_CORPSE) verb = ui_text("sSearch", "Search");
        else if (t.type == OSK_WTARGET_USE && !use_harvest(&t)) verb = ui_say(t.kind == OSK_WUSE_BED ? "Sleep" : "Use");
        else if (t.type == OSK_WTARGET_USE && !t.owned) verb = ui_say("Harvest");
        snprintf(a->prompt, sizeof a->prompt, "~%s %s\n%s%s", t.owned ? "!" : "", verb, name, lock);
    }
    DR.target = NULL, DR.target_ref = DR.target_dest = DR.swing = 0;
    memset(&IT.target, 0, sizeof IT.target), memset(&s_use, 0, sizeof s_use), memset(&s_seat, 0, sizeof s_seat);
    if (who && (!a->kind || pk.dist < a->dist)) {
        const char *nm = osk_quest_ref_name(qs, who);
        memset(a, 0, sizeof *a);
        a->kind = who == ORD.ref ? ORDER_TALK : ORDER_ATTACK, a->ref = who, a->base = pk.npc_id, a->dist = pk.dist;
        memcpy(a->pos, pk.pos, sizeof a->pos);
        if (!nm[0] && app_person_name(who, pk.npc_id, name, sizeof name)) nm = name;
        if (a->kind == ORDER_TALK && a->dist > ORDERS_TALK) a->kind = ORDER_NONE;
        else snprintf(a->prompt, sizeof a->prompt, "~ %s\n%s", a->kind == ORDER_TALK ? ui_text("sTalk", "Talk") : ui_text("sAttack", "Attack"), nm);
        return;
    }
    if (a->kind || !got) return;
    /* the ground, where somebody can walk; of a wall, what is before it */
    f32 p[3] = {hit.point[0] + hit.normal[0] * 24.f, hit.point[1] + hit.normal[1] * 24.f, hit.point[2] + 8.f}, z;
    if (!osk_nav_locate(p, &z)) return;
    a->kind = ORDER_STAND, a->dist = hit.distance;
    a->pos[0] = p[0], a->pos[1] = p[1], a->pos[2] = z;
    snprintf(a->prompt, sizeof a->prompt, "~ %s\n", ui_text("sWaitHere", "Wait There"));
}

static f32 orders_av(int av) {
    f32 x = 0.f;
    return osk_quest_actor_value(osk_quest_app_sys(), ORD.ref, av, 0, &x) ? x : 0.f;
}
static OskInventory *orders_bag(void) { return osk_loot_open(ORD.ref, ORD.npc, OSK_CONT_KIND_CORPSE); }
static int orders_can_open(const OrderAim *a) { /* a key, or a pick and the skill for it */
    OskInventory *bag = orders_bag();
    OskRecLock l;
    if (!a->lock) return 1;
    if (!bag) return 0;
    if (lock_row(a->ref, &l) && l.key && osk_inv_count(bag, l.key) > 0) return 1;
    return a->lock <= 100 && osk_inv_count(bag, 0xA) > 0 && orders_av(14 /* Lockpicking */) >= (f32)a->lock;
}
/* 0 = they will, else what they say instead: REFU they cannot, MREF it goes against their morals. */
static u32 orders_refuse(const OrderAim *a) {
    static const u32 no = OSK_FOURCC('R', 'E', 'F', 'U'), wrong = OSK_FOURCC('M', 'R', 'E', 'F');
    OskQuestSys *qs = osk_quest_app_sys();
    OskActorState as;
    const f32 morality = orders_av(3);
    if (!a->kind || !orders_live(ORD.ref, &as) || as.combat) return no;
    if (a->ref && osk_quest_actor_state(qs, a->ref) & OSK_QAS_NO_FAVOR) return no;
    switch (a->kind) {
    case ORDER_THING:
        if (a->thing.type == OSK_WTARGET_CORPSE) return no;
        /* fall through */
    case ORDER_DOOR: case ORDER_LOAD_DOOR:
        if (a->owned && morality > 2.f) return wrong;
        return orders_can_open(a) ? 0 : no;
    case ORDER_SIT:
        return a->owned ? wrong : osk_quest_player_seat(qs) == a->ref ? no : 0;
    case ORDER_ATTACK: {
        const int r = osk_quest_reaction(qs, ORD.ref, a->ref);
        if (r >= 2 || osk_quest_takes_orders(qs, a->ref)) return no;
        if (app_actor_crime_faction(a->ref) && morality > 0.f && r != 1 && osk_quest_player_rank(qs, a->ref) >= 0 && !osk_quest_actor_hostile(qs, a->ref)) return wrong;
        return 0;
    }
    default: return 0;
    }
}
static void orders_give(const OrderAim *a) {
    const u32 no = orders_refuse(a);
    OskActorState as;
    OSK_LOGI("orders: %08x %s %d %08x at %.0f %.0f %.0f", (unsigned)ORD.ref, no ? "refuses" : "goes for", a->kind, (unsigned)a->ref, (double)a->pos[0], (double)a->pos[1], (double)a->pos[2]);
    orders_say(no ? no : OSK_FOURCC('A', 'G', 'R', 'E'));
    if (no) return;
    ORD.given++;
    ORD.o = *a, ORD.doing = 1, ORD.slow_t = 0.f, ORD.left = ORDERS_WAIT;
    ORD.o.radius = a->kind == ORDER_STAND ? 25.f : a->kind == ORDER_ATTACK ? 300.f : 90.f;
    if (osk_actors_get_loaded(ORD.ref, &as)) memcpy(ORD.at, as.pos, sizeof ORD.at);
}

/* They are there. */
static void orders_take(OskWorldItemTarget *t) {
    OskQuestSys *qs = osk_quest_app_sys();
    OskInventory *bag = orders_bag();
    if (!bag) return;
    if (t->type == OSK_WTARGET_ARROW) {
        u32 n = 0;
        const u32 form = osk_arrows_take(t->kind, 0, &n);
        if (form) osk_inv_add(bag, form, (s32)n, 0);
    } else if (t->type == OSK_WTARGET_CONTAINER) {
        OskInventory *in = osk_loot_open(t->ref, t->base, OSK_CONT_KIND_CONTAINER);
        if (!osk_quest_activate(qs, t->ref, ORD.ref) || !in) return;
        if (prop_lid(t->ref, t->base, 1)) IT.lid = t->ref, IT.lid_base = t->base, IT.lid_shown = 1, IT.lid_t = 1.5f;
        in = osk_loot_open(t->ref, t->base, OSK_CONT_KIND_CONTAINER), bag = orders_bag(); /* (its scripts may have filled it) */
        for (u32 i = in && bag ? in->n : 0; i-- > 0;)
            if (i < in->n) osk_inv_transfer(in, i, in->s[i].count, bag, t->owned ? OSK_INVF_STOLEN : 0);
        osk_loot_touch(t->ref);
    } else if (t->type == OSK_WTARGET_USE) {
        OskRecHarvest h;
        u32 seed = osk_loot_seed(t->ref);
        if (!osk_quest_activate(qs, t->ref, ORD.ref) || !ui_row("UHRV", t->base, &h, sizeof h)) return;
        osk_loot_add_entry(h.item, 1, &seed, osk_loot_level(), bag);
        osk_witems_set_taken(t->ref, 1);
    } else {
        if (t->type == OSK_WTARGET_ITEM && !osk_quest_activate(qs, t->ref, ORD.ref)) return;
        osk_witems_take_to(t, bag);
    }
    osk_loot_touch(ORD.ref);
}
static void orders_do(void) {
    OskQuestSys *qs = osk_quest_app_sys();
    OrderAim *o = &ORD.o;
    ORD.doing = 0, ORD.left = ORDERS_WAIT;
    OSK_LOGI("orders: %08x is there (%d %08x)", (unsigned)ORD.ref, o->kind, (unsigned)o->ref);
    if (o->lock && ref_lock(o->ref)) {
        if (!orders_can_open(o)) return;
        lock_set(o->ref, 0);
    }
    switch (o->kind) {
    case ORDER_THING: orders_take(&o->thing); break;
    case ORDER_DOOR: osk_quest_door_use(qs, o->ref, o->base, ORD.ref); break;
    case ORDER_USE:
        prop_used(o->ref);
        osk_quest_activate(qs, o->ref, ORD.ref);
        break;
    case ORDER_SIT: osk_quest_activate(qs, o->ref, ORD.ref); break; /* (the walk there ends in it; its scripts know who sits: Boethiah's pillar) */
    case ORDER_ATTACK: osk_quest_actor_combat_state(qs, ORD.ref, o->ref, 1); break;
    default: break;
    }
}
static void orders_walk(f32 dt) {
    OskActorState as, t;
    if (!osk_actors_get_loaded(ORD.ref, &as)) return;
    if (ORD.o.kind == ORDER_ATTACK) {
        if (!orders_live(ORD.o.ref, &t)) { ORD.doing = 0; memcpy(ORD.o.pos, as.pos, sizeof as.pos); return; }
        memcpy(ORD.o.pos, t.pos, sizeof t.pos);
    }
    const f32 dx = ORD.o.pos[0] - as.pos[0], dy = ORD.o.pos[1] - as.pos[1], d = sqrtf(dx * dx + dy * dy);
    const f32 px = as.pos[0] - A.player.pos[0], py = as.pos[1] - A.player.pos[1], mx = as.pos[0] - ORD.at[0], my = as.pos[1] - ORD.at[1];
    if (px * px + py * py > ORDERS_RADIUS * ORDERS_RADIUS) { orders_end(1); return; }
    if (mx * mx + my * my > 40.f * 40.f) ORD.slow_t = 0.f, memcpy(ORD.at, as.pos, sizeof ORD.at);
    else ORD.slow_t += dt;
    if (ORD.o.kind == ORDER_SIT && as.rests) { orders_do(); return; }
    const int stopped = ORD.slow_t > 1.f; /* as near as they can: at a table's edge, before the thing on a shelf */
    if (ORD.o.kind != ORDER_SIT && (d <= fmaxf(ORD.o.radius, 70.f) || (stopped && d < ORD.o.radius + 130.f))) { orders_do(); return; }
    if (ORD.slow_t > 8.f) { /* no way there */
        ORD.doing = 0, ORD.left = ORDERS_WAIT;
        memcpy(ORD.o.pos, as.pos, sizeof as.pos), ORD.o.kind = ORDER_NONE;
        orders_say(OSK_FOURCC('R', 'E', 'F', 'U'));
    }
}
/* Theirs in place of the follow package's (qg_directives). 0 = nobody is told anything. */
static u32 orders_directive(OskActorDirective *d) {
    OskActorState as;
    if (!ORD.ref || !osk_actors_get_loaded(ORD.ref, &as) || as.combat || osk_quest_combat_target(osk_quest_app_sys(), ORD.ref)) return 0;
    memset(d, 0, sizeof *d);
    d->kind = 1, d->still = 1, d->speed = 2;
    d->radius = ORD.o.kind == ORDER_STAND ? 25.f : ORD.o.kind == ORDER_ATTACK ? 300.f : ORD.o.kind ? 64.f : 48.f;
    d->drawn = ORD.o.kind == ORDER_ATTACK;
    if (ORD.o.kind == ORDER_SIT) d->seat = ORD.o.ref;
    memcpy(d->goal, ORD.o.pos, sizeof d->goal);
    return ORD.ref;
}
/* Before anything else has the crosshair. 1 = it is on what they shall do. */
static int orders_frame(const OskFrameView *v, OskInput *in, f32 dt) {
    OskActorState as;
    if (app_paused()) {
        if (ORD.ref && ORD.box != 1) orders_end(0);
        return ORD.ref != 0;
    }
    if (ORD.box) ORD.box = 0;
    if (ORD.asked && !osk_dialogue_active()) {
        const u32 ref = ORD.asked;
        ORD.asked = 0;
        orders_begin(ref);
    }
    if (!ORD.ref) return 0;
    if (!orders_live(ORD.ref, &as) || !osk_quest_is_teammate(osk_quest_app_sys(), ORD.ref) || osk_dialogue_active() || DR.phase != OSK_APP_TRANSITION_NONE || (CB.ok && CB.pc.dead) || s_mount.active || A.camera.mode == OSK_CAMERA_FREE) {
        orders_end(0);
        return 0;
    }
    if (in->pressed & OSK_BTN_CIRCLE) {
        in->pressed &= ~(u32)OSK_BTN_CIRCLE;
        orders_end(1);
        return 0;
    }
    if (ORD.doing) orders_walk(dt);
    else if ((ORD.left -= dt) <= 0.f) orders_end(1);
    if (!ORD.ref) return 0;
    const u32 press = in->pressed & OSK_BTN_CROSS;
    in->pressed &= ~(u32)OSK_BTN_CROSS;
    OrderAim a;
    orders_aim(v, &a);
    ORD.now = a;
    snprintf(IT.prompt, sizeof IT.prompt, "%s", a.prompt);
    if (press && a.kind == ORDER_TALK) {
        orders_end(0);
        if (osk_dialogue_begin(a.ref)) OSK_LOGI("app: talking to %08x", (unsigned)a.ref);
    } else if (press) orders_give(&a);
    return 1;
}
/* After the target of this frame is known: Activate on a teammate. Let go at once it talks to them, held it gives them orders. */
static int orders_press(const OskFrameView *v, OskInput *in, f32 dt) {
    const int down = (in->buttons & OSK_BTN_CROSS) != 0;
    const int can = !DR.target && DR.phase == OSK_APP_TRANSITION_NONE && A.camera.mode != OSK_CAMERA_FREE && !osk_dialogue_active() && !s_mount.active && !s_grab.active && !A.player.sneaking && !(CB.ok && CB.pc.dead);
    if (app_paused()) return ORD.tap != 0;
    if (ORD.tap) {
        const u32 ref = ORD.tap;
        in->pressed &= ~(u32)OSK_BTN_CROSS;
        if (can && down && (ORD.tap_t += dt) < OSK_PULL_DELAY) return 1;
        ORD.tap = 0;
        if (can && down) orders_begin(ref);
        else if (can && osk_dialogue_begin(ref)) OSK_LOGI("app: talking to %08x", (unsigned)ref);
        return 1;
    }
    if (!can || !down || !(in->pressed & OSK_BTN_CROSS) || s_use.ref || s_seat.ref || IT.target.type != OSK_WTARGET_NONE) return 0;
    f32 fwd[3], eye[3];
    aim_ray(v, fwd, eye);
    const u32 ref = talk_pick(eye, fwd, NULL);
    if (!ref || !orders_takes(ref)) return 0;
    ORD.tap = ref, ORD.tap_t = 0.f;
    in->pressed &= ~(u32)OSK_BTN_CROSS;
    return 1;
}
