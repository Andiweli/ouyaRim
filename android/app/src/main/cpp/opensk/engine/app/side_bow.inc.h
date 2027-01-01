/* Part of app.c: the test player's bow, for somebody he is after and cannot walk to (the archer on Fort Hraggstad's wall:
 * no navmesh leads up there, in Skyrim either; a player shoots him down). To a spot he sees him from, then arrow after
 * arrow. Only with a bow and arrows of his own; the sword is back in his hand when it is over (bot_frame arms him). */
#ifndef OSK_DEVICE
static int feel_start(const f32 goal[3]); /* app_feel.inc.h */
#else
#define feel_start(goal) 0
#endif
#define BOT_BOW_FAR 1700.f /* cb_player_aim looks for a mark up to 1800 off */
static struct { u32 ref, tried, aside, vain; /* aside: not the one he is after, only one who stands out of his reach */ int spot_ok, thing; f32 spot[3], draw, unseen_t, t, there_t, mark[3]; u32 shots; } s_bot_bow; /* thing: no actor but what stands at `mark` (a statue an arrow is to hit) */
static void bot_bow_stop(void) { memset(&s_bot_bow, 0, sizeof s_bot_bow); }
static u32 s_bow_vain, s_bow_vain_new; /* his arrows did nothing to this one (Hevnoraak on his dais): to him on foot */
static int bot_bow_mark(u32 ref, OskActorState *as) { /* whom he shoots at, or a thing: the shield round Harkon's shrine */
    u32 w, c;
    if (osk_actors_get_loaded(ref, as)) return 1;
    OskQuestSys *qs = osk_quest_app_sys();
    if (!qs || !ref || osk_quest_ref_is_actor(qs, ref) || osk_quest_ref_disabled(qs, ref)) return 0;
    memset(as, 0, sizeof *as);
    if (!osk_quest_ref_position(qs, ref, as->pos, &w, &c)) return 0;
    as->pos[2] -= 80.f; /* (its middle, as a chest) */
    return 1;
}
static int bot_bow_start_with(u32 ref, u32 with) {
    if (ref == s_bow_vain) return 0;
    const OskInventory *inv = osk_inv_player();
    OskItemInfo it;
    u32 bow = 0, arrows = 0;
    f32 top = -1.f;
    for (u32 i = 0; inv && i < inv->n; i++) {
        if (inv->s[i].kind == OSK_ITEM_AMMO) arrows |= inv->s[i].count > 0;
        else if (inv->s[i].kind == OSK_ITEM_WEAPON && osk_items_get(inv->s[i].form, &it) && it.anim_type == 7 && (inv->s[i].form == with || (!with && it.damage > top))) bow = inv->s[i].form, top = it.damage;
    }
    if (!bow || !arrows) return 0;
    if (!osk_inv_is_equipped(bow) && osk_inv_equip(bow, 1) != OSK_OK) return 0;
    for (u32 i = 0; !CB.ammo_form && i < inv->n; i++) if (inv->s[i].kind == OSK_ITEM_AMMO) osk_inv_equip(inv->s[i].form, 1);
    bot_bow_stop();
    s_bot_bow.ref = ref;
    OSK_LOGI("side: no way to %08x: the bow %08x", (unsigned)ref, (unsigned)bow);
    return 1;
}
static int bot_bow_start(u32 ref) { return bot_bow_start_with(ref, 0); }
static int bot_bow_thing(u32 ref, const f32 mark[3]) {
    if (!bot_bow_start(ref)) return 0;
    s_bot_bow.thing = 1, memcpy(s_bot_bow.mark, mark, 12), s_bot_bow.mark[2] -= 116.f; /* (it aims at a head over a parapet) */
    return 1;
}
/* Harkon behind the shield of his shrine: Auriel's Bow breaks it, as Serana tells him (else he waits for the last of the helpers) */
static void bot_bow_harkon(void) {
    OskQuestSys *qs = osk_quest_app_sys();
    OskActorState as;
    if (!qs || (s_bot_bow.ref == 0x0200F6A0u) == (osk_inv_count(osk_inv_player(), 0x02000800u) > 0 && bot_bow_mark(0x0200F6A0u, &as))) return;
    if (s_bot_bow.ref == 0x0200F6A0u) bot_bow_stop();
    else if (bot_bow_start_with(0x0200F6A0u, 0x02000800u)) s_bot_bow.aside = 3;
}
static u32 s_bow_even; /* near him, and no blow reaches: arrows for this one all the same (behind a ladder, BQ01) */
static int bot_bow_near(void) { /* (one who stands before him is for the sword) */
    for (u32 i = 0; i < CB.cap_n; i++) {
        const OskCombatant *c = osk_combatant_get(CB.cap_ref[i]);
        if (c && CB.cap_ref[i] != s_bow_even && !(c->flags & OSK_CBT_F_DEAD) && (c->flags & OSK_CBT_F_HOSTILE) && !side_friend(CB.cap_ref[i]) && fabsf(CB.caps[i].feet[2] - A.player.pos[2]) < 90.f &&
            hypotf(CB.caps[i].feet[0] - A.player.pos[0], CB.caps[i].feet[1] - A.player.pos[1]) < 260.f) return 1;
    }
    return 0;
}
/* his chest, or only his head over a parapet (2) */
static int bot_bow_clear(const f32 from[3], const f32 feet[3]) {
    const f32 head[3] = {feet[0], feet[1], feet[2] + 28.f};
    return cb_sees(from, feet) ? 1 : cb_sees(from, head) ? 2 : 0;
}
static int bot_bow_sees(OskActorState *as) {
    if (s_bot_bow.thing) { memset(as, 0, sizeof *as), memcpy(as->pos, s_bot_bow.mark, 12); return 2; }
    if (!s_bot_bow.ref || !bot_bow_mark(s_bot_bow.ref, as) || as->dead) return 0;
    return hypotf(as->pos[0] - A.player.pos[0], as->pos[1] - A.player.pos[1]) < BOT_BOW_FAR ? bot_bow_clear(A.player.pos, as->pos) : 0;
}
/* where he goes while he does not see him: 0 = nowhere near */
static int bot_bow_spot(f32 out[3]) {
    static f32 pts[OSK_NAV_MAX_PATH][3];
    OskActorState as;
    if (!s_bot_bow.ref || !bot_bow_mark(s_bot_bow.ref, &as)) return 0;
    /* (he waits there a while: the other walks to and fro behind his parapet) */
    if (s_bot_bow.spot_ok && s_bot_bow.there_t < 12.f && s_bot_bow.unseen_t < 60.f) {
        memcpy(out, s_bot_bow.spot, 12);
        return 1;
    }
    if (s_bot_bow.spot_ok && ++s_bot_bow.vain == 3u && !s_bot_bow.aside) { /* three spots and no arrow off: on foot then, over the rocks and up the wall */
        const u32 ref = s_bot_bow.ref;
        if (feel_start(as.pos)) {
            OSK_LOGI("side: not seen from there: feels his way to %08x", (unsigned)ref);
            bot_bow_stop();
            return 0;
        }
    }
    if (s_bot_bow.tried >= 16u * 6u * 4u) { /* looked all round: once more from where he is now */
        if (s_bot_bow.unseen_t < 8.f) return 0;
        s_bot_bow.tried = 0;
    }
    s_bot_bow.spot_ok = 0, s_bot_bow.unseen_t = s_bot_bow.there_t = 0.f;
    while (s_bot_bow.tried < 16u * 6u * 4u && !s_bot_bow.spot_ok) { /* from the middle distance out and in, from the ground up */
        static const f32 k_r[6] = {900.f, 1200.f, 700.f, 1500.f, 500.f, 350.f}, k_z[4] = {-500.f, 0.f, -900.f, 400.f};
        const u32 k = s_bot_bow.tried++;
        const f32 w = 0.3926991f * (f32)(k % 16u * 5u % 16u), r = k_r[k / 16u % 6u];
        const f32 p[3] = {as.pos[0] + sinf(w) * r, as.pos[1] + cosf(w) * r, as.pos[2] + k_z[k / 96u]};
        f32 z;
        if (!osk_nav_locate(p, &z)) {
            OskRayHit h; /* (the mesh within 160 units up and down only: the ground there) */
            const f32 o[3] = {p[0], p[1], p[2] + 400.f}, down[3] = {0.f, 0.f, -1.f};
            if (!A.col || !osk_collision_raycast(A.col, o, down, 900.f, &h) || !osk_nav_locate(h.point, &z)) continue;
        }
        const f32 s[3] = {p[0], p[1], z};
        /* (off the mesh himself, close under the wall: straight back from it) */
        const int off = !osk_nav_locate(A.player.pos, NULL) && hypotf(s[0] - A.player.pos[0], s[1] - A.player.pos[1]) < 1500.f && cb_sees(A.player.pos, s);
        if (!bot_bow_clear(s, as.pos) || (!off && !osk_nav_find_path(A.player.pos, s, pts, OSK_NAV_MAX_PATH))) continue;
        memcpy(s_bot_bow.spot, s, 12), s_bot_bow.spot_ok = 1;
        OSK_LOGI("side: %08x is seen from (%.0f %.0f %.0f)", (unsigned)s_bot_bow.ref, (double)s[0], (double)s[1], (double)s[2]);
    }
    if (!s_bot_bow.spot_ok) return 0;
    memcpy(out, s_bot_bow.spot, 12);
    return 1;
}
/* every frame: 1 = he stands and shoots */
static int bot_bow(OskInput *in, f32 dt) {
    OskActorState as;
    if (!s_bot_bow.ref) return 0;
    if ((s_bot_bow.t += dt) > 2.f && !CB.pc.ranged) { bot_bow_stop(); return 0; }
    const int sees = bot_bow_sees(&as);
    if (s_bot_bow.aside && s_bot_bow.aside < 3u && (osk_actors_is_dead(s_bot_bow.ref) || bot_bow_near() || s_bot_bow.t > 60.f || (!sees && s_bot_bow.unseen_t > 5.f && s_bot_bow.aside < 2u))) { bot_bow_stop(); return 0; }
    if (s_bot_bow.aside == 1u && s_bot_struck_t > 16.f && s_bot_bow.t > 16.f) { s_bow_vain = s_bot_bow.ref, s_bow_vain_new = 1, bot_bow_stop(); return 0; }
    if (!sees) {
        s_bot_bow.unseen_t += dt, s_bot_bow.draw = 0.f;
        if (s_bot_bow.spot_ok && hypotf(s_bot_bow.spot[0] - A.player.pos[0], s_bot_bow.spot[1] - A.player.pos[1]) < 140.f) s_bot_bow.there_t += dt;
        return 0;
    }
    s_bot_bow.unseen_t = 0.f;
    in->buttons = in->pressed = 0;
    in->lx = in->ly = 0.f;
    const f32 dx = as.pos[0] - A.player.pos[0], dy = as.pos[1] - A.player.pos[1], l = hypotf(dx, dy) + 1.f;
    A.camera.mode = OSK_CAMERA_FIRST;
    A.camera.yaw = atan2f(dx, dy), A.camera.pitch = atan2f(as.pos[2] + (sees == 1 ? 80.f : 116.f) - A.player.pos[2] - osk_player_eye_height(&A.player), l);
    if (sees == 2 || s_bot_bow.aside == 3u) A.camera.pitch += 0.5f * OSK_ARROW_FALL * l / (OSK_ARROW_SPEED * OSK_ARROW_SPEED) - 0.0349f; /* (cb_player_aim finds only whom it sees whole: its own tilt and the arrow's fall) */
    { /* one in flight is where it will be when the arrow comes (he aimed at where a dragon was: 9 of 58 hit) */
        static f32 was[3], v[3];
        static u32 of;
        for (int k = 0; k < 3; k++) v[k] = of == s_bot_bow.ref && dt > 0.f ? v[k] + ((as.pos[k] - was[k]) / dt - v[k]) * fminf(dt * 6.f, 1.f) : 0.f;
        of = s_bot_bow.ref, memcpy(was, as.pos, 12);
        const f32 t = l / OSK_ARROW_SPEED;
        if (as.dragon && v[0] * v[0] + v[1] * v[1] + v[2] * v[2] > 250.f * 250.f) {
            const f32 ex = dx + v[0] * t, ey = dy + v[1] * t, el = hypotf(ex, ey) + 1.f;
            A.camera.yaw = atan2f(ex, ey);
            A.camera.pitch = atan2f(as.pos[2] + v[2] * t + 80.f - A.player.pos[2] - osk_player_eye_height(&A.player), el) + 0.5f * OSK_ARROW_FALL * el / (OSK_ARROW_SPEED * OSK_ARROW_SPEED) - 0.0349f;
        }
    }
    if (!CB.pc.weapon_drawn) { if (CB.pc.action == OSK_BODY_ACT_NONE) in->buttons = in->pressed = A.settings.btn_ready; return 1; }
    s_bot_bow.draw += dt;
    if (s_bot_bow.draw > 3.6f) s_bot_bow.draw = 0.f, s_bot_bow.shots++;
    if (s_bot_bow.draw < 2.4f) {
        in->buttons = A.settings.btn_attack;
        if (s_bot_bow.draw <= dt * 1.5f) in->pressed = A.settings.btn_attack;
    }
    return 1;
}
