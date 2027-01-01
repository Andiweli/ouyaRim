/* Who knows of the player (engine/game/stealth.h), part of app.c: each person and creature about looks for itself, every one
 * to two seconds, whether the player sneaks or not. */
/* Something heard: OSK sound level 0 loud, 1 normal, 2 silent, 3 very loud. */
static void app_detect_noise(u32 level) {
    DT.action = s_detect.gmst.sound_level[level < 4 ? level : 1], DT.action_s = s_detect.gmst.action_s;
}
/* Something struck there (an arrow), by the player's doing. */
static void app_detect_event(const f32 pos[3], f32 level) {
    int k = 0;
    for (int i = 1; i < 4; i++) if (DT.noise[i].left < DT.noise[k].left) k = i;
    memcpy(DT.noise[k].pos, pos, sizeof DT.noise[k].pos);
    DT.noise[k].level = level, DT.noise[k].left = s_detect.gmst.event_s;
}
/* An enemy that is not fighting goes to see what is there: the loudest of what it hears, or the player half seen. */
static void app_detect_wonders(OskDetected *d, const OskActorState *s, OskCombatant *c, const OskStealthHider *h, const OskStealthWatcher *w, f32 score) {
    if (!c || !d->foe || (c->flags & OSK_CBT_F_IN_COMBAT) || c->foe || s->dragon) return;
    const f32 *at = score > 0.f ? h->pos : NULL;
    f32 best = 0.f;
    for (int i = 0; score <= 0.f && i < 4; i++) {
        if (DT.noise[i].left <= 0.f) continue;
        const f32 *p = DT.noise[i].pos, from[3] = {s->pos[0], s->pos[1], s->pos[2] + 100.f};
        const f32 x = p[0] - s->pos[0], y = p[1] - s->pos[1], z = p[2] - from[2], dist = sqrtf(x * x + y * y + z * z);
        const f32 to[3] = {from[0] + x * 0.95f, from[1] + y * 0.95f, from[2] + z * 0.95f};
        const int line = app_stealth_los(NULL, from, to);
        f32 off = fabsf(remainderf(atan2f(x, y) - s->heading, 6.2831853f)) * 57.29578f;
        const f32 e = osk_stealth_event_score(&s_detect.gmst, h, w, DT.noise[i].level, dist, line, line && off < 0.5f * s_detect.gmst.view_cone);
        if (e > best) best = e, at = p;
    }
    if (!at) return;
    if (at != h->pos) osk_detection_heard(&s_detect, d);
    if (CB.clock >= c->wonders_until) OSK_LOGI("combat: %08x goes to see what is at %.0f %.0f (%s)", (unsigned)c->ref_id, (double)at[0], (double)at[1], at == h->pos ? "the player, half seen" : "a noise");
    c->wonders_until = CB.clock + OSK_LOST_SEARCH_S;
    osk_actors_set_search(c->ref_id, at, OSK_LOST_SEARCH_S);
}
static u32 app_detect_weapon_sound(u32 form) {
    static const u8 by_kind[10] = {1, 1, 2, 1, 1, 0, 0, 2, 1, 1}; /* (records without it: what nearly all of the kind have) */
    OskRecWeap w;
    if (!form || !osk_rec_lookup_row(&CB.weap, osk_item_base(form), &w, sizeof w)) return 1;
    return w.sound_level ? w.sound_level - 1u : by_kind[w.anim_type < 10 ? w.anim_type : 0];
}
static void app_detect_spell(u32 spell) {
    const int level = app_magic_cast_sound(spell);
    if (level >= 0) app_detect_noise((u32)level);
}
static void app_detect_blows(f32 dt) {
    const u32 a = CB.pc.action;
    const int swings = a == OSK_BODY_ACT_ATTACK_R || a == OSK_BODY_ACT_ATTACK_L || a == OSK_BODY_ACT_POWER || a == OSK_BODY_ACT_BASH ||
                       a == OSK_BODY_ACT_BASH_POWER || a == OSK_BODY_ACT_BOW_LOOSE;
    if (swings && (a != DT.act || CB.pc.action_t < DT.act_t)) {
        OskInvEquipStats es;
        osk_inv_equip_stats(&es);
        app_detect_noise(app_detect_weapon_sound(es.weapon));
    }
    DT.act = a, DT.act_t = CB.pc.action_t;
    DT.action_s -= dt;
    if (DT.action_s <= 0.f) DT.action = DT.action_s = 0.f;
    for (int i = 0; i < 4; i++) if (DT.noise[i].left > 0.f) DT.noise[i].left -= dt;
}
/* The light on somebody x 100: the place's and every lamp's (in the shade or not is asked for the player only). */
static f32 app_light_at(const f32 pos[3]) {
    const f32 at[3] = {pos[0], pos[1], pos[2] + 60.f};
    OskLightCand l[OSK_LSLOT_CAND];
    f32 light = osk_stealth_light(at, DT.amb, DT.sun, NULL, 0, 0);
    const u32 n = osk_world_light_candidates(at, 0.f, NULL, l, OSK_LSLOT_CAND);
    for (u32 i = 0; i < n; i++) light += osk_stealth_light(at, NULL, NULL, l[i].l, 9, 1);
    return light;
}
static f32 app_player_light(const OskFrameView *v, f32 dt) {
    DT.light_t -= dt;
    if (DT.light_t > 0.f) return DT.light;
    DT.light_t = 0.5f;
    const f32 *amb = v->ambient_color, *sun = v->sun_color, at[3] = {A.player.pos[0], A.player.pos[1], A.player.pos[2] + 60.f};
    DT.ambient = 100.f * fmaxf(amb[0], fmaxf(amb[1], amb[2]));
    memcpy(DT.amb, amb, sizeof DT.amb), memcpy(DT.sun, sun, sizeof DT.sun);
    if (A.col) { /* in the shade of something? */
        const f32 head[3] = {at[0], at[1], A.player.pos[2] + 90.f};
        OskRayHit hit;
        if (osk_collision_raycast(A.col, head, v->sun_dir, 6000.f, &hit)) sun = NULL;
    }
    /* every lamp that reaches here, seen or not, then what is carried or cast (light_set[7] = -1) */
    OskLightCand c[OSK_LSLOT_CAND];
    f32 light = osk_stealth_light(at, amb, sun, NULL, 0, 0);
    const u32 n = osk_world_light_candidates(at, 0.f, NULL, c, OSK_LSLOT_CAND);
    for (u32 i = 0; i < n; i++) light += osk_stealth_light(at, NULL, NULL, c[i].l, 9, 1);
    for (u32 i = 0; i < v->light_set_count; i++)
        if (v->light_set[i][7] < 0.f) light += osk_stealth_light(at, NULL, NULL, v->light_set[i], 9, 1);
    return DT.light = light * app_magic_light_mult(0);
}
static void app_player_hides(OskStealthHider *h, const OskFrameView *v, f32 dt) {
    memset(h, 0, sizeof *h);
    memcpy(h->pos, A.player.pos, sizeof h->pos);
    h->eye_z = osk_player_eye_height(&A.player);
    h->skill = app_skill_value(OSK_AV_SNEAK);
    h->light = app_player_light(v, dt), h->ambient = DT.ambient;
    OskInvEnchBonuses eb;
    osk_inv_total_bonuses(&eb);
    h->noise = 1.f - eb.muffle - app_player_av_bonus(OSK_AV_MOVEMENT_NOISE_MULT);
    DT.weight_t -= dt;
    if (DT.weight_t <= 0.f) {
        OskInvEquipStats es;
        osk_inv_equip_stats(&es);
        DT.weight = es.equip_weight, DT.weight_t = 1.f;
    }
    h->weight = DT.weight;
    h->action = DT.action;
    h->perks = app_player_perks();
    h->size = 1;
    h->player = 1, h->sneaking = A.player.sneaking != 0, h->exterior = !DR.interior;
    h->invisible = (u8)(eb.invisibility || app_magic_has_status(0, OSK_MGEF_ARCH_INVISIBILITY));
    /* on the run: past 0.5 x (1 + fJogInterpolationBetweenWalkAndRun 0.65) of the way from its walk to its run (0x6ab210) */
    const f32 speed = sqrtf(A.player.vel[0] * A.player.vel[0] + A.player.vel[1] * A.player.vel[1]);
    const OskMoveSpeeds *m = &A.player.settings->move[osk_player_move_type(&A.player)];
    h->moving = speed > 5.f, h->running = A.player.sprinting || speed > 0.175f * m->forward_walk + 0.825f * m->forward_run;
}
static void app_watcher(OskStealthWatcher *w, const OskActorState *s, OskQuestSys *qs, const OskCombatant *c) {
    OskQuestActorStats st;
    f32 v = 0.f;
    memset(w, 0, sizeof *w);
    w->ref = s->ref_id, w->heading = s->heading;
    memcpy(w->pos, s->pos, sizeof w->pos);
    /* The eyes are where the head is: lower on somebody who sits, inside the bucket over it (#189). Not where an old pose had it. */
    static u32 head;
    f32 m[12];
    if (!head) head = osk_anim_name_hash("NPC Head [Head]");
    if (osk_actors_node_xform(s->ref_id, head, m) && hypotf(m[3] - s->pos[0], m[7] - s->pos[1]) < 60.f && fabsf(m[11] - s->pos[2]) < 200.f)
        w->eye[0] = m[3], w->eye[1] = m[7], w->eye[2] = m[11];
    w->skill = qs && osk_quest_actor_stats(qs, s->ref_id, s->npc_id, &st) ? (f32)st.skill[OSK_AV_SNEAK - OSK_AV_FIRST_SKILL] : 15.f;
    w->sleeping = s->rests == 2 || s->rests == 4;
    w->flying = s->flies;
    w->blindness = app_magic_av_bonus(s->ref_id, 84);
    w->night_eye = qs && osk_quest_actor_value(qs, s->ref_id, 55, 0, &v) && v > 0.f;
    w->other_fight = c && c->foe;
}
/* Every frame, before those who fight are asked what they do. */
static void app_detect_frame(const OskFrameView *v, f32 dt, int free_cam) {
    static OskActorState as[OSK_DETECT_MAX];
    OskQuestSys *qs = osk_quest_app_sys();
    OskStealthHider h;
    int line = 0, range = 0;
    app_detect_blows(dt);
    app_player_hides(&h, v, dt);
    const u32 n = osk_actors_list(as, OSK_DETECT_MAX);
    osk_detection_begin(&s_detect);
    for (u32 i = 0; i < n; i++) {
        if (as[i].dead || !as[i].loaded) continue;
        OskCombatant *c = osk_combatant_get(as[i].ref_id);
        OskDetected *d = osk_detection_step(&s_detect, as[i].ref_id, c && (c->flags & OSK_CBT_F_HOSTILE), h.sneaking, dt);
        if (!d) break;
        if (d->next_s <= 0.f) {
            OskStealthWatcher w;
            app_watcher(&w, &as[i], qs, c);
            f32 score = OSK_STEALTH_FAR;
            d->line = 0;
            if (!s_undetected && !(qs && (osk_quest_commander(qs, as[i].ref_id) == 0x14u || osk_quest_is_teammate(qs, as[i].ref_id)))) {
                const f32 dx = as[i].pos[0] - h.pos[0], dy = as[i].pos[1] - h.pos[1], dz = as[i].pos[2] - h.pos[2], dist = sqrtf(dx * dx + dy * dy + dz * dz);
                if (dist < osk_stealth_range(&s_detect.gmst, &h, &w)) {
                    int view = 0;
                    d->line = (u8)osk_stealth_line(&s_detect.gmst, &h, &w, app_stealth_los, NULL, &view);
                    score = osk_stealth_score(&s_detect.gmst, &h, &w, dist, d->line, view, NULL);
                }
            }
            osk_detection_set(&s_detect, d, score, h.sneaking);
            static int trace = -1;
            if (trace < 0) trace = getenv("OSK_DETECT_TRACE") != NULL;
            if (trace && (d->foe || as[i].dragon))
                OSK_LOGI("detect: %08x score %.0f line %d points %.0f flags %x light %.0f run %d (%.0f %.0f %.0f), the player %.0f %.0f %.0f", (unsigned)as[i].ref_id, (double)score, d->line, (double)d->points,
                         c ? (unsigned)c->flags : 0u, (double)h.light, h.running, (double)as[i].pos[0], (double)as[i].pos[1], (double)as[i].pos[2], (double)h.pos[0], (double)h.pos[1], (double)h.pos[2]);
            if (!s_undetected && !osk_detected_knows(d)) app_detect_wonders(d, &as[i], c, &h, &w, score);
        }
        line |= d->line, range |= d->score > OSK_STEALTH_FAR;
    }
    osk_detection_end(&s_detect);
    const f32 eye = osk_detection_eye(&s_detect);
    CB.eye = eye;
    if (!h.sneaking || free_cam) { DT.seen = 0; return; }
    /* 0x739db0: known to nobody, but in somebody's sight, trains Sneak by the second; out of a fight only on the move */
    if (CB.pc.in_combat ? eye > 0.f && eye < 1.f : eye < 1.f && range && line && h.moving) DT.xp_t += dt;
    if (DT.xp_t >= 1.f) app_skills_action(OSK_SKA_SNEAK_UNSEEN, DT.xp_t), DT.xp_t = 0.f;
    /* 0x733140: the eye closes in the middle of a fight */
    if (eye >= 1.f) DT.seen = 1;
    else if (eye <= 0.f && DT.seen) { DT.seen = 0; if (CB.pc.in_combat) app_skills_action(OSK_SKA_SNEAK_HIDDEN, 0.f); }
}
/* 1 = one of them notices another, by the same score. Nobody but the player crouches, so only how far, how loud, how lit. */
static int app_notices(const OskCombatant *c, u32 who) {
    OskActorState a, b;
    OskStealthHider h;
    OskStealthWatcher w;
    int view = 0;
    if (!osk_actors_get(c->ref_id, &a) || !osk_actors_get(who, &b)) return 0;
    app_watcher(&w, &a, osk_quest_app_sys(), c);
    w.other_fight = 0;
    memset(&h, 0, sizeof h);
    memcpy(h.pos, b.pos, sizeof h.pos);
    h.eye_z = 0.9f * b.cap_height;
    h.noise = 1.f, h.size = 1, h.exterior = !DR.interior, h.moving = b.moving;
    OskQuestActorStats st;
    if (b.sneaking) h.sneaking = 1, h.skill = osk_quest_app_sys() && osk_quest_actor_stats(osk_quest_app_sys(), who, b.npc_id, &st) ? (f32)st.skill[OSK_AV_SNEAK - OSK_AV_FIRST_SKILL] : 15.f;
    h.flying = b.flies;
    h.invisible = (u8)app_magic_has_status(who, OSK_MGEF_ARCH_INVISIBILITY);
    const f32 dx = a.pos[0] - b.pos[0], dy = a.pos[1] - b.pos[1], dz = a.pos[2] - b.pos[2], dist = sqrtf(dx * dx + dy * dy + dz * dz);
    if (dist >= osk_stealth_range(&s_detect.gmst, &h, &w)) return 0;
    h.light = app_light_at(b.pos), h.ambient = DT.ambient;
    if (osk_stealth_score(&s_detect.gmst, &h, &w, dist, 1, 1, NULL) <= 0.f) return 0; /* (not even in plain view) */
    const int line = osk_stealth_line(&s_detect.gmst, &h, &w, app_stealth_los, NULL, &view);
    return osk_stealth_score(&s_detect.gmst, &h, &w, dist, line, view, NULL) > 0.f;
}
/* 1 = this one knows where the player is. One not about does not (it did, unless he hid: nobody is after him before looking). */
static int app_detects_player(u32 ref) {
    const OskDetected *d = osk_detection_of(&s_detect, ref);
    if (s_undetected) return 0;
    return osk_detected_knows(d); /* (no entry: not loaded, or a horse) */
}
/* Enough to go for him. */
static int app_foe_detects_player(u32 ref) { return !s_undetected && osk_detected_foe_knows(osk_detection_of(&s_detect, ref)); }
