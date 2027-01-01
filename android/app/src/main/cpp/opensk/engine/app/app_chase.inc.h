/* Through a load door in a fight (#263), part of app.c. An enemy knows where the player is for as long as it takes to lose him
 * (fCombatDetectionLostTimeLimit), the place behind a door too: who can run to the door in that time comes out of it after him.
 * Who runs from a fight may take a door as well (fCombatFleeUseDoorChance ..) and is behind it then. Whoever was put behind a door
 * here goes home by himself later (put_step in quest_ai.c). */
#define CHASE_MAX 4u          /* so many come after him: the nearest */
#define CHASE_RUN 370.f       /* units/s: a person's run (kMoveType in actor.c) */
#define CHASE_APART 90.f
#define FLEE_DOOR_CHANCE 0.33f /* fCombatFleeUseDoorChance */
#define FLEE_DOOR_FAR 1024.f   /* fCombatFleeDoorDistanceMax */
#define FLEE_DOOR_FOE 200.f    /* fCombatFleeDoorTargetCheckDistance */
#define FLEE_DOOR_AGAIN_S 30.f /* fCombatFleeLastDoorRestrictTime */
static struct {
    struct { u32 ref; f32 t; u8 fled, put, saved; } c[CHASE_MAX + 1u]; /* on the way to the door, there in t seconds; fled: was through it before him; put: is there, and its body comes; saved: out of a save, which does not say that it fights */
    u32 n, door, world, cell;                /* the door, where it leads */
    f32 pos[3], heading;
    struct { u32 ref; f32 t; OskDoorLink l; f32 at[3]; u8 on, gone; } f[CHASE_MAX]; /* who runs: thought of a door t seconds ago, takes it, is through it */
} s_chase;
static void chase_forget(void) { memset(&s_chase, 0, sizeof s_chase); }
/* In a save (one is made right behind a door): who is still on the way. */
#define CHASE_CHUNK OSK_FOURCC('C', 'H', 'A', 'S')
typedef struct { u32 n, door, world, cell; f32 pos[3], heading; struct { u32 ref; f32 t; u32 fled; } c[CHASE_MAX]; } ChaseSave;
static void chase_save(OskSaveWriter *w) {
    ChaseSave cs = {.door = s_chase.door, .world = s_chase.world, .cell = s_chase.cell, .heading = s_chase.heading};
    memcpy(cs.pos, s_chase.pos, sizeof cs.pos);
    for (u32 i = 0; i < s_chase.n; i++)
        if (!s_chase.c[i].put) cs.c[cs.n].ref = s_chase.c[i].ref, cs.c[cs.n].t = s_chase.c[i].t, cs.c[cs.n++].fled = s_chase.c[i].fled;
    if (cs.n) osk_save_put(w, CHASE_CHUNK, 1, &cs, (u32)sizeof cs);
}
static void chase_load(const OskSaveImage *img) {
    u32 n = 0;
    ChaseSave cs;
    const void *p = osk_save_find(img, CHASE_CHUNK, &n, NULL);
    chase_forget();
    if (!p || n != sizeof cs) return;
    memcpy(&cs, p, sizeof cs);
    if (cs.n > CHASE_MAX || !(fabsf(cs.pos[0]) < 1e7f && fabsf(cs.pos[1]) < 1e7f && fabsf(cs.pos[2]) < 1e7f && fabsf(cs.heading) < 100.f)) return;
    s_chase.door = cs.door, s_chase.world = cs.world, s_chase.cell = cs.cell, s_chase.heading = cs.heading;
    memcpy(s_chase.pos, cs.pos, sizeof cs.pos);
    for (; s_chase.n < cs.n; s_chase.n++) s_chase.c[s_chase.n].ref = cs.c[s_chase.n].ref, s_chase.c[s_chase.n].t = osk_f32_in(cs.c[s_chase.n].t, 0.f, 60.f), s_chase.c[s_chase.n].fled = cs.c[s_chase.n].fled != 0, s_chase.c[s_chase.n].saved = 1;
}
static int chase_on(u32 ref) {
    for (u32 i = 0; i < s_chase.n; i++) if (s_chase.c[i].ref == ref) return 1;
    return 0;
}
/* On its feet, its own master, and one that opens doors. */
static int chase_can(OskQuestSys *qs, const OskCombatant *c) {
    OskActorState as;
    return qs && !(c->flags & OSK_CBT_F_DEAD) && !c->brawls && !(c->mood & OSK_MOOD_CALM) && !osk_combatant_paralyzed(c) && osk_actors_get_loaded(c->ref_id, &as) &&
           as.loaded && !as.dead && !osk_actors_is_getting_up(c->ref_id) && opens_doors(c->ref_id) && !osk_quest_actor_restrained(qs, c->ref_id) &&
           !osk_quest_actor_in_scene(qs, c->ref_id) && !osk_quest_actor_bleeding(qs, c->ref_id);
}
/* The player goes through a door. */
static void chase_leave(const OskDoorLink *l, const Travel *d) {
    static f32 way[OSK_NAV_MAX_PATH][3];
    OskQuestSys *qs = osk_quest_app_sys();
    f32 front[3];
    s_chase.n = 0;
    if (!qs || CB.pc.dead || s_combat_ai_disabled) return;
    if (!osk_quest_door_front(qs, l->ref_form_id, front)) memcpy(front, A.player.pos, sizeof front);
    s_chase.door = l->ref_form_id, s_chase.world = d->interior_cell ? 0u : d->world, s_chase.cell = d->interior_cell;
    memcpy(s_chase.pos, d->pos, sizeof s_chase.pos), s_chase.heading = d->heading;
    for (u32 i = 0; i < CB.cap_n; i++) {
        const OskCombatant *c = osk_combatant_get(CB.cap_ref[i]);
        if (!c || CB.cap_dragon[i] || (c->flags & (OSK_CBT_F_HOSTILE | OSK_CBT_F_IN_COMBAT)) != (OSK_CBT_F_HOSTILE | OSK_CBT_F_IN_COMBAT)) continue;
        if (c->target != 1 || c->flees || c->searches || c->area_back || !chase_can(qs, c)) continue;
        const OskQuestFightOrder *o = osk_quest_fight_order(qs, c->ref_id, 0x14u);
        if (o && o->kind != OSK_QFO_NONE) continue; /* (it keeps to its place) */
        const u32 n = osk_nav_find_path(CB.caps[i].feet, front, way, OSK_NAV_MAX_PATH);
        if (!n || hypotf(way[n - 1u][0] - front[0], way[n - 1u][1] - front[1]) > 128.f) continue; /* no way there, or a long one */
        f32 len = 0.f;
        const f32 *p = CB.caps[i].feet;
        for (u32 k = 0; k < n; p = way[k++]) len += hypotf(way[k][0] - p[0], way[k][1] - p[1]);
        const f32 t = len / (CHASE_RUN * fmaxf(osk_combat_speed_mult(c->speed_mult + app_magic_av_bonus(c->ref_id, 30)), 0.1f));
        if (c->lost_t + t >= OSK_LOST_AFTER_S) continue;
        u32 at = s_chase.n;
        for (; at && s_chase.c[at - 1u].t > t; at--) s_chase.c[at] = s_chase.c[at - 1u];
        s_chase.c[at].ref = c->ref_id, s_chase.c[at].t = t, s_chase.c[at].fled = s_chase.c[at].put = s_chase.c[at].saved = 0;
        if (s_chase.n < CHASE_MAX) s_chase.n++;
    }
    for (u32 i = 0; i < CHASE_MAX && s_chase.n < CHASE_MAX; i++) /* whom he follows has run on from there */
        if (s_chase.f[i].ref && s_chase.f[i].gone && s_chase.f[i].l.ref_form_id == l->ref_form_id)
            s_chase.c[s_chase.n].ref = s_chase.f[i].ref, s_chase.c[s_chase.n].t = 0.f, s_chase.c[s_chase.n].put = s_chase.c[s_chase.n].saved = 0, s_chase.c[s_chase.n++].fled = 1, s_chase.f[i].ref = 0;
    for (u32 i = 0; i < s_chase.n; i++) if (!s_chase.c[i].fled) OSK_LOGI("combat: %08x comes after the player through door %08x, %.1f s behind", (unsigned)s_chase.c[i].ref, (unsigned)s_chase.door, (double)s_chase.c[i].t);
}
/* Out of the door, not into who stands there; so far from it at the least. */
static void chase_spot(u32 k, f32 far, f32 out[3]) {
    memcpy(out, s_chase.pos, sizeof s_chase.pos);
    for (u32 i = far > 0.f ? 0u : 8u; i < 17u; i++) { /* around it far off, right there, around it near by */
        const f32 a = s_chase.heading + (f32)((i + (i > 8u ? k : 0u)) % 8u) * 0.785398f, r = i < 8u ? far : i > 8u ? 110.f : 0.f;
        f32 p[3] = {s_chase.pos[0] + sinf(a) * r, s_chase.pos[1] + cosf(a) * r, s_chase.pos[2]}, z = p[2];
        int taken = hypotf(p[0] - A.player.pos[0], p[1] - A.player.pos[1]) < CHASE_APART;
        for (u32 j = 0; j < CB.cap_n && !taken; j++) taken = hypotf(p[0] - CB.caps[j].feet[0], p[1] - CB.caps[j].feet[1]) < 60.f && fabsf(p[2] - CB.caps[j].feet[2]) < 128.f;
        if (taken || (i != 8u && (!osk_nav_locate(p, &z) || fabsf(z - p[2]) > 64.f))) continue;
        if (i < 8u) {
            static f32 way[OSK_NAV_MAX_PATH][3];
            const u32 n = osk_nav_find_path(s_chase.pos, p, way, OSK_NAV_MAX_PATH);
            if (!n || hypotf(way[n - 1u][0] - p[0], way[n - 1u][1] - p[1]) > 64.f) continue;
        }
        p[2] = z;
        memcpy(out, p, sizeof p);
        return;
    }
}
/* Every frame of play. */
static void chase_step(f32 dt) {
    OskQuestSys *qs = osk_quest_app_sys();
    for (u32 i = 0; i < CHASE_MAX; i++) if (s_chase.f[i].ref) s_chase.f[i].t += dt;
    if (!s_chase.n || !qs || DR.phase == OSK_APP_TRANSITION_LOADING) return;
    const int here = s_chase.cell ? DR.interior && DR.interior_cell == s_chase.cell : !DR.interior && DR.cur_world == s_chase.world;
    if (DR.phase == OSK_APP_TRANSITION_NONE && !here) { s_chase.n = 0; return; } /* he is somewhere else by now */
    for (u32 i = 0; i < s_chase.n; i++) {
        if ((s_chase.c[i].t -= dt) > 0.f || !here || DR.phase == OSK_APP_TRANSITION_FADE_OUT) continue;
        const u32 ref = s_chase.c[i].ref;
        const int fled = s_chase.c[i].fled, saved = s_chase.c[i].saved;
        OskCombatant *c = osk_combatant_get(ref);
        if (s_chase.c[i].put) {
            if (cb_cap(ref) >= 0 || s_chase.c[i].t < -5.f) s_chase.c[i--] = s_chase.c[--s_chase.n];
            continue;
        }
        const u32 k = i;
        s_chase.c[i].put = 1;
        if (c ? c->flags & OSK_CBT_F_DEAD : !fled && !saved) continue;
        if (osk_actors_is_dead(ref) || osk_quest_ref_disabled(qs, ref) == 1) continue;
        if (!fled && ((!saved && (c->flags & (OSK_CBT_F_HOSTILE | OSK_CBT_F_IN_COMBAT)) != (OSK_CBT_F_HOSTILE | OSK_CBT_F_IN_COMBAT)) || CB.pc.dead ||
                      !passes_lock(qs, ref, s_chase.door))) continue; /* (the left-behind rule ends its fight) */
        f32 at[3];
        chase_spot(k, fled ? 400.f : 0.f, at);
        osk_quest_put_ref(qs, ref, at, s_chase.heading, s_chase.world, s_chase.cell);
        OSK_LOGI("combat: %08x %s the door, %.0f from it", (unsigned)ref, fled ? "has run on from" : "is through", (double)hypotf(at[0] - s_chase.pos[0], at[1] - s_chase.pos[1]));
        if (fled || !c) continue;
        if (saved && c->flags & OSK_CBT_F_HOSTILE) c->flags |= OSK_CBT_F_IN_COMBAT;
        c->lost_t = c->far_t = 0.f, c->area_on = c->area_back = 0;
        memcpy(c->last_seen, A.player.pos, sizeof c->last_seen);
    }
}
/* Who runs in a fight, from `foe`: the spot before the door it takes, 0 none. At the door it goes through. */
static int chase_flees(const OskCombatant *c, const f32 self[3], const f32 foe[3], f32 to[3]) {
    OskQuestSys *qs = osk_quest_app_sys();
    u32 k = CHASE_MAX;
    for (u32 i = 0; i < CHASE_MAX; i++) if (s_chase.f[i].ref == c->ref_id) k = i;
    for (u32 i = 0; i < CHASE_MAX && k == CHASE_MAX; i++) if (!s_chase.f[i].ref || s_chase.f[i].t > FLEE_DOOR_AGAIN_S) k = i, s_chase.f[i].ref = 0;
    if (k == CHASE_MAX) return 0;
    if (!s_chase.f[k].ref || s_chase.f[k].t > FLEE_DOOR_AGAIN_S) { /* it thinks of it */
        static f32 way[OSK_NAV_MAX_PATH][3];
        const OskWorldCell *cells[64];
        s_chase.f[k].ref = c->ref_id, s_chase.f[k].t = 0.f, s_chase.f[k].on = s_chase.f[k].gone = 0;
        if (!chase_can(qs, c) || cb_rand() >= FLEE_DOOR_CHANCE) return 0;
        f32 best = FLEE_DOOR_FAR;
        const u32 n = osk_world_ready_cells(cells, 64);
        for (u32 i = 0; i < n; i++)
            for (u32 j = 0; j < cells[i]->door_count; j++) {
                const OskDoorLink *l = &cells[i]->doors[j];
                f32 p[3];
                if (l->flags & OSK_DOORLINK_DEST_UNRESOLVED || !osk_quest_door_front(qs, l->ref_form_id, p)) continue;
                const f32 d = hypotf(p[0] - self[0], p[1] - self[1]);
                if (d >= best || fabsf(p[2] - self[2]) > 512.f || hypotf(p[0] - foe[0], p[1] - foe[1]) < FLEE_DOOR_FOE || !passes_lock(qs, c->ref_id, l->ref_form_id) ||
                    osk_quest_ref_disabled(qs, l->ref_form_id)) continue;
                if (!osk_nav_find_path(self, p, way, OSK_NAV_MAX_PATH)) continue;
                best = d, s_chase.f[k].l = *l, s_chase.f[k].on = 1;
                memcpy(s_chase.f[k].at, p, sizeof p);
            }
        if (s_chase.f[k].on) OSK_LOGI("combat: %08x runs for door %08x, %.0f away", (unsigned)c->ref_id, (unsigned)s_chase.f[k].l.ref_form_id, (double)best);
    }
    if (!s_chase.f[k].on) return 0;
    const f32 *at = s_chase.f[k].at;
    if (hypotf(at[0] - foe[0], at[1] - foe[1]) < 96.f) { s_chase.f[k].on = 0; return 0; } /* he stands in the way */
    if (hypotf(at[0] - self[0], at[1] - self[1]) < 80.f && DR.phase == OSK_APP_TRANSITION_NONE) {
        const OskDoorLink *l = &s_chase.f[k].l;
        const u32 cell = l->flags & OSK_DOORLINK_DEST_INTERIOR ? l->dest_cell_form_id : 0u;
        s_chase.f[k].on = 0, s_chase.f[k].t = 0.f;
        if (!osk_quest_activate(qs, l->ref_form_id, c->ref_id)) return 0; /* (its scripts hold it shut) */
        s_chase.f[k].gone = 1;
        osk_quest_put_ref(qs, c->ref_id, OSK_F3(l->dest_pos), l->dest_rot[2], cell ? 0u : l->dest_world_form_id, cell);
        OSK_LOGI("combat: %08x has fled through door %08x", (unsigned)c->ref_id, (unsigned)l->ref_form_id);
        return 0;
    }
    memcpy(to, at, sizeof s_chase.f[k].at);
    return 1;
}
