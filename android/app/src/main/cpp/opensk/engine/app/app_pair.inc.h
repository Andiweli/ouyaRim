/* What a script has two of them do together (Actor.PlayIdleWithTarget; part of app.c): the stab in the back as one first comes to
 * Markarth and on Calixto's last victim, Gormlaith on the dragon's head, the Companions' cut wrist, the wolf spirit let out. The
 * clips are those of killmoves.osk: the one who acts has NAME, the other 2_NAME, which begins where he stands to the first. */
#define PS_MAX 2
#define PS_FAR 1000.f   /* [ASSUMED] farther apart they are not brought together */
#define PS_WAIT 10.f    /* so long the clips may take to be read */
#define PS_LATER 15.f   /* so long a killing waits until the two can: one is in the air still, or on its way (a game loaded in the middle of the scene) */
static const struct { u32 idle; const char *name; } kPairIdle[] = {
    {0x000F465Au, "1hmkillmovebackstab"}, {0x000F4661u, "1hmkillmovedragonrodeostabshort"}, {0x0010194Cu, "wwcutwrist"}, {0x000F93F0u, "extractwerewolfspirit"}};
static const struct { u32 race; const char *folder; } kPairRace[] = {{0x00012E82u, "dragon"}, {0x001052A3u, "dragon"}, {0x000CDD84u, "werewolfbeast"}, {0x0001320Au, "canine"}, {0x00106C10u, "canine"}};
static struct {
    u32 a, b;           /* who acts, on whom; 0: none */
    const char *name;
    u64 ka, kb;
    u8 kills, big, plays, dead;
    f32 t, len, at[3], h, place[4];
} PS[PS_MAX];
static struct { u32 a, idle, b; f32 t; } s_ps_later[PS_MAX];
static u8 s_ps_now;     /* whose event it is */

static void ps_free(u32 ref) {
    OskActorDirective d;
    memset(&d, 0, sizeof d);
    d.pair = 1;
    osk_actors_set_directive(ref, &d);
}
static void ps_end(u32 i) {
    if (PS[i].plays) ps_free(PS[i].a), ps_free(PS[i].b);
    osk_actors_clip_forget(PS[i].ka), osk_actors_clip_forget(PS[i].kb);
    memset(&PS[i], 0, sizeof PS[i]);
}
static void ps_forget(void) {
    for (u32 i = 0; i < PS_MAX; i++)
        if (PS[i].a) ps_end(i);
    memset(s_ps_later, 0, sizeof s_ps_later);
}
static int ps_try(u32 a, u32 idle, u32 b) {
    const char *name = NULL, *folder = "character";
    f32 p[3], q[3];
    OskActorHeard o;
    for (u32 i = 0; i < OSK_ARRAY_COUNT(kPairIdle); i++)
        if (kPairIdle[i].idle == idle) name = kPairIdle[i].name;
    if (!name || !b || a == b || a == 0x14u || b == 0x14u || !osk_actors_position(a, p, NULL) || !osk_actors_position(b, q, NULL) || !osk_actors_can_pair_led(a) || !osk_actors_can_pair_led(b) ||
        !osk_actors_heard(b, &o)) return 0;
    const f32 dx = q[0] - p[0], dy = q[1] - p[1];
    if (dx * dx + dy * dy > PS_FAR * PS_FAR || fabsf(q[2] - p[2]) > 400.f) return 0;
    for (u32 i = 0; i < OSK_ARRAY_COUNT(kPairRace); i++)
        if (kPairRace[i].race == o.race) folder = kPairRace[i].folder;
    char s[160];
    snprintf(s, sizeof s, "meshes/actors/character/animations/killmoves/%s.hkx", name);
    const u64 ka = osk_path_key(s);
    snprintf(s, sizeof s, "meshes/actors/%s/animations/killmoves/2_%s.hkx", folder, name);
    const u64 kb = osk_path_key(s);
    if (osk_actors_clip_ready(a, ka, NULL) < 0 || osk_actors_clip_ready(b, kb, NULL) < 0) return 0; /* (another kind of body, or data converted before) */
    for (u32 i = 0; i < PS_MAX; i++)
        if (PS[i].a == a || PS[i].b == a || PS[i].a == b || PS[i].b == b) return 0;
    for (u32 i = 0; i < PS_MAX; i++) {
        if (PS[i].a) continue;
        PS[i].a = a, PS[i].b = b, PS[i].name = name, PS[i].ka = ka, PS[i].kb = kb;
        PS[i].kills = strstr(name, "kill") != NULL, PS[i].big = !strcmp(folder, "dragon");
        OSK_LOGI("quest: %08x and %08x together: %s", (unsigned)a, (unsigned)b, name);
        return 1;
    }
    return 0;
}
static int ps_alive(u32 ref) {
    const OskCombatant *c = osk_combatant_get(ref);
    f32 p[3];
    return osk_actors_position(ref, p, NULL) && !(c && c->flags & OSK_CBT_F_DEAD);
}
static int ps_kills(u32 idle) {
    for (u32 i = 0; i < OSK_ARRAY_COUNT(kPairIdle); i++)
        if (kPairIdle[i].idle == idle) return strstr(kPairIdle[i].name, "kill") != NULL;
    return 0;
}
/* A scene waits for the death its script has one of them bring about: what cannot be done just now is done a moment later. */
static int ps_begin(u32 a, u32 idle, u32 b) {
    if (ps_try(a, idle, b)) return 1;
    if (!ps_kills(idle) || !b || a == b || a == 0x14u || b == 0x14u || !ps_alive(a) || !ps_alive(b)) return 0;
    for (u32 i = 0; i < PS_MAX; i++) if (PS[i].b == b || s_ps_later[i].b == b) return 0;
    for (u32 i = 0; i < PS_MAX; i++) {
        if (s_ps_later[i].b) continue;
        s_ps_later[i].a = a, s_ps_later[i].idle = idle, s_ps_later[i].b = b, s_ps_later[i].t = 0.f;
        OSK_LOGI("quest: %08x and %08x: not yet (idle %08x)", (unsigned)a, (unsigned)b, (unsigned)idle);
        return 1;
    }
    return 0;
}
int osk_app_pair(u32 a, u32 idle, u32 b) { return ps_begin(a, idle, b); }
static void ps_dies(u32 who, u32 by) { /* no blow, so that a "ghost" dies of it too (Margret in Markarth is one until the scene is over) */
    OskCombatant *b = osk_combatant_get(who);
    OskQuestSys *qs = osk_quest_app_sys();
    if (qs && (osk_quest_actor_protection(qs, who) & (OSK_QACT_ESSENTIAL | OSK_QACT_PROTECTED) || osk_quest_actor_state(qs, who) & OSK_QAS_DEFERRED_KILL)) {
        if (b) b->av.cur[OSK_AV_HEALTH] = b->av.base[OSK_AV_HEALTH] * 0.35f;
        app_bleedout(qs, who);
    } else if (!b || !(b->flags & OSK_CBT_F_DEAD)) {
        if (b) b->flags |= OSK_CBT_F_DEAD, b->av.cur[OSK_AV_HEALTH] = 0.f;
        osk_actors_command(who, OSK_ACTOR_CMD_DIE);
        quest_on_kill(who, by);
    }
}
static void ps_kill(u32 i) { /* the clip's KillActor */
    PS[i].dead = 1;
    ps_dies(PS[i].b, PS[i].a);
    ps_free(PS[i].b);
}
static void ps_event(void *user, const OskAnimEvent *ev, const char *e) {
    const u32 i = s_ps_now, ref = user ? PS[i].b : PS[i].a;
    f32 p[3];
    (void)ev;
    if (!e || !osk_actors_position(ref, p, NULL)) return;
    e += !strncmp(e, "2_", 2) ? 2 : !strncmp(e, "NPC", 3) ? 3 : 0;
    if (!strcmp(e, "KillActor")) { if (user && PS[i].kills && !PS[i].dead) ps_kill(i); }
    else if (!strcmp(e, "DeathEmote")) osk_dialogue_bark(ref, OSK_FOURCC('D', 'E', 'T', 'H'), 1);
    else if (!strcmp(e, "HitFrame")) { /* it goes in */
        const int k = cb_cap(PS[i].b);
        if (!user && PS[i].kills && k >= 0) {
            fxe_blow(CB.caps[k].feet, CB.caps[k].height, CB.caps[k].radius, p, PS[i].b, ref);
            if (fxe_bleeds(PS[i].b)) osk_actors_weapon_blood(ref);
        }
    } else cb_actor_event(NULL, ref, e, p);
}
static void ps_tell(u32 i, int way) {
    OskActorDirective d;
    memset(&d, 0, sizeof d);
    d.pair = 1, d.kind = 2, d.once = 1, d.afoot = 1, d.t = PS[i].t;
    d.ease = 0.25f, d.idle_clip = PS[i].ka, d.drawn = PS[i].kills;
    sit_at(way, PS[i].t, PS[i].at, PS[i].h, d.anchor, &d.heading);
    d.anchor[2] = sit_floor(d.anchor, 60.f, PS[i].at[2]);
    d.anchor_rot[2] = d.heading;
    memcpy(d.goal, d.anchor, sizeof d.goal);
    osk_actors_set_directive(PS[i].a, &d);
    if (PS[i].dead) return;
    f32 x, y;
    km_turn(PS[i].h, PS[i].place[0], PS[i].place[1], &x, &y);
    d.drawn = 0, d.idle_clip = PS[i].kb, d.ease = PS[i].big ? 0.5f : 0.25f;
    d.anchor[0] = PS[i].at[0] + x, d.anchor[1] = PS[i].at[1] + y, d.anchor[2] = PS[i].at[2] + PS[i].place[2];
    d.anchor_rot[2] = d.heading = PS[i].h - PS[i].place[3];
    memcpy(d.goal, d.anchor, sizeof d.goal);
    osk_actors_set_directive(PS[i].b, &d);
}
static void ps_frame(f32 dt) {
    for (u32 i = 0; i < PS_MAX; i++) {
        if (!s_ps_later[i].b || dt <= 0.f) continue;
        const u32 a = s_ps_later[i].a, b = s_ps_later[i].b;
        s_ps_later[i].t += dt;
        const int over = !ps_alive(a) || !ps_alive(b);
        if (!over && !ps_try(a, s_ps_later[i].idle, b)) {
            if (s_ps_later[i].t < PS_LATER) continue;
            ps_dies(b, a);
        }
        memset(&s_ps_later[i], 0, sizeof s_ps_later[i]);
    }
    for (u32 i = 0; i < PS_MAX; i++) {
        if (!PS[i].a || dt <= 0.f) continue;
        if (!ps_alive(PS[i].a) || (!PS[i].dead && !ps_alive(PS[i].b))) { ps_end(i); continue; } /* (one was quicker) */
        char s[80];
        snprintf(s, sizeof s, "killmoves/%s", PS[i].name);
        const int way = osk_body_clip_ask(s);
        const f32 t0 = PS[i].t;
        if (!PS[i].plays) {
            f32 p[3], q[3], turn = 0.f;
            const int ra = osk_actors_clip_ready(PS[i].a, PS[i].ka, NULL), rb = osk_actors_clip_ready(PS[i].b, PS[i].kb, PS[i].place);
            PS[i].t += dt;
            if (ra < 0 || rb < 0 || way < 0 || PS[i].t > PS_WAIT) {
                if (PS[i].kills) ps_kill(i); /* (the scene goes on from his death) */
                ps_end(i);
                continue;
            }
            if (!ra || !rb || way <= 0 || osk_body_clip_duration(way) <= 0.f || !osk_actors_position(PS[i].a, p, NULL) || !osk_actors_position(PS[i].b, q, &turn)) continue;
            if (PS[i].big) { /* he gets up to it, it stays */
                f32 x, y;
                PS[i].h = turn + PS[i].place[3];
                km_turn(PS[i].h, PS[i].place[0], PS[i].place[1], &x, &y);
                PS[i].at[0] = q[0] - x, PS[i].at[1] = q[1] - y, PS[i].at[2] = q[2] - PS[i].place[2];
            } else {
                PS[i].h = atan2f(q[0] - p[0], q[1] - p[1]) - atan2f(PS[i].place[0], PS[i].place[1]);
                memcpy(PS[i].at, p, sizeof p);
            }
            PS[i].plays = 1, PS[i].t = 0.f, PS[i].len = osk_body_clip_duration(way);
            ps_tell(i, way);
            continue;
        }
        PS[i].t += dt;
        ps_tell(i, way);
        s_ps_now = (u8)i;
        osk_actors_clip_events(PS[i].a, PS[i].ka, t0, PS[i].t, ps_event, NULL);
        if (PS[i].a && !PS[i].dead) osk_actors_clip_events(PS[i].b, PS[i].kb, t0, PS[i].t, ps_event, &PS[i]);
        if (PS[i].t < PS[i].len) continue;
        if (PS[i].kills && !PS[i].dead) ps_kill(i);
        ps_end(i);
    }
}
