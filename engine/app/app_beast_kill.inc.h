/* The forms' finishing moves (included by app.c after app_beast.inc.h; app_killmove.inc.h runs them and shows them).
 * IDLE WerewolfPaired..: a blow of the right claw that would kill a person becomes the mauling three times in ten, of the left one the
 * feeding, of both the smashed or the thrown head. IDLE VampireLordLeft/RightPowerAttackFeed: a power attack that would kill a person
 * is always the bite, from the front or from behind; the scripts hear "BiteStart" (DLC1PlayerVampireChangeScript: a point towards the
 * next perk). Neither asks whether there are more enemies about, as the armed player's moves do. */
enum { BK_NONE = 0, BK_MAUL, BK_FEED, BK_SMASH, BK_THROW, BK_BITE_FRONT, BK_BITE_BACK, BK_MOVES };
static const struct { u8 clip; f32 len; const char *his; } kBk[BK_MOVES] = { /* len: PairedStop, PairEnd of the form's half */
    [BK_MAUL] = {OSK_BEAST_KILL_MAUL, 4.5f, "ww_pairedmaulingwithhuman"},
    [BK_FEED] = {OSK_BEAST_KILL_FEED, 6.667f, "ww_pairedfeedingwithhuman"},
    [BK_SMASH] = {OSK_BEAST_KILL_SMASH, 4.333f, "ww_pairedheadsmash"},
    [BK_THROW] = {OSK_BEAST_KILL_THROW, 1.694f, "ww_pairedheadthrow"},
    [BK_BITE_FRONT] = {OSK_VLORD_BITE_FRONT, 2.333f, "vampirelord_feedfront"},
    [BK_BITE_BACK] = {OSK_VLORD_BITE_BACK, 2.953f, "vampirelord_feedback"}};
static struct {
    u32 ref;       /* who would die */
    u8 behind;
    u8 move[3];    /* of the left claw, the right one, both */
    f32 wait;
    const OskBeastBlow *blow;
} BK;

static const OskBeastBlow *bk_blow(void) { return BK.blow; }
static u64 bk_key(u32 move) {
    char p[128];
    snprintf(p, sizeof p, "meshes/actors/character/animations/killmoves/2_%s.hkx", kBk[move].his);
    return osk_path_key(p);
}
static const OskBeastBlow *bk_blow_of(int hand) {
    if (BF.kind == OSK_BEAST_VLORD) return osk_vlord_blow(hand ? OSK_BEAST_ATK_RIGHT_POWER : OSK_BEAST_ATK_LEFT_POWER);
    return osk_beast_blow(hand == 0 ? OSK_BEAST_ATK_LEFT : hand == 1 ? OSK_BEAST_ATK_RIGHT : OSK_BEAST_ATK_BACKHAND);
}
static void bk_drop(void) {
    for (int h = 0; h < 3; h++) if (BK.move[h]) osk_actors_clip_forget(bk_key(BK.move[h]));
    memset(&BK, 0, sizeof BK);
}
static int bk_would_kill(const OskCombatant *c, const OskBeastBlow *bl) {
    OskHit h = CB.pc.weapon;
    if (bl->power) h.power = 1, h.power_mult = bl->damage;
    else h.weapon_damage *= bl->damage;
    OskBlow blow = app_blow(0x14u, c->ref_id, 0u);
    OskDefense d = c->def;
    d.blocking = (u8)osk_actors_is_blocking(c->ref_id);
    d.health_mult = osk_difficulty_dealt;
    s_blow_kind = bl->type;
    osk_cperk_prepare_hit(&blow, &h, &d, &CB.gmst);
    s_blow_kind = 0;
    d.armor_rating = osk_cperk_armor_rating(blow.target, 0, d.armor_rating);
    return osk_combat_would_kill(&h, &d, &c->av, &CB.gmst, NULL);
}
/* Could these two be in one? *behind: it stands at their back. */
static int bk_case(u32 i, u8 *behind) {
    OskQuestSys *qs = osk_quest_app_sys();
    const u32 ref = CB.cap_ref[i];
    const OskCombatant *c = osk_combatant_get(ref);
    f32 turn = 0.f, at[3];
    if (!qs || !c || c->flags & (OSK_CBT_F_DEAD | OSK_CBT_F_ESSENTIAL) || cb_rides(ref) || osk_combat_brawl_with(&s_brawl, ref) || !osk_actors_can_pair(ref)) return 0;
    if (!osk_quest_ref_has_keyword(qs, ref, KYWD_NPC) || !osk_actors_position(ref, at, &turn)) return 0;
    if (BF.kind == OSK_BEAST_VLORD && osk_quest_commander(qs, ref)) return 0; /* IsCommandedActor */
    turn -= A.player.heading;
    turn -= 6.2831853f * floorf(turn / 6.2831853f);
    *behind = (u8)(turn < 1.5707963f || turn > 4.712389f);
    return 1;
}
static int bk_free(void) {
    return BF.on && beast_shown() && !KM.plays && !CB.pc.dead && !A.player.swimming && A.player.grounded && !osk_dialogue_active() && A.camera.mode != OSK_CAMERA_FREE &&
           DR.phase == OSK_APP_TRANSITION_NONE && !(BF.kind == OSK_BEAST_VLORD && BF.v.air) && !A.player.sprinting;
}
/* As km_look: a few times a second, who would die of the next blow; what it would be is read ahead. */
static void bk_look(f32 dt) {
    if (KM.plays || (BK.wait -= dt) > 0.f) return;
    BK.wait = 0.1f;
    int best = -1;
    f32 bd = 1e9f;
    for (u32 i = 0; i < CB.cap_n && bk_free(); i++) {
        const f32 dx = CB.caps[i].feet[0] - A.player.pos[0], dy = CB.caps[i].feet[1] - A.player.pos[1], d = sqrtf(dx * dx + dy * dy) - CB.caps[i].radius;
        const OskCombatant *c = osk_combatant_get(CB.cap_ref[i]);
        if (!c || (c->flags & OSK_CBT_F_DEAD) || d > KM_LOOK_AHEAD || d >= bd || !osk_combat_facing(A.player.pos, A.player.heading, CB.caps[i].feet, 1.05f)) continue;
        bd = d, best = (int)i;
    }
    const OskCombatant *c = best >= 0 ? osk_combatant_get(CB.cap_ref[best]) : NULL;
    const int lord = BF.kind == OSK_BEAST_VLORD;
    u8 behind = 0;
    if (!c || !bk_case((u32)best, &behind) || !(bk_would_kill(c, bk_blow_of(0)) || bk_would_kill(c, bk_blow_of(1)) || (!lord && bk_would_kill(c, bk_blow_of(2))))) {
        if (BK.ref) bk_drop();
        return;
    }
    if (BK.ref != c->ref_id || (lord && behind != BK.behind)) {
        bk_drop();
        BK.ref = c->ref_id, BK.behind = behind;
        if (lord) BK.move[0] = BK.move[1] = behind ? BK_BITE_BACK : BK_BITE_FRONT;
        else {
            const int all = s_km_test.name[0] != 0; /* (a test always wants one) */
            if (all || km_chance(30.f)) BK.move[0] = BK_FEED;
            if (all || km_chance(29.f)) BK.move[1] = BK_MAUL;
            if (km_chance(30.f)) BK.move[2] = BK_SMASH;
            else if (all || km_chance(30.f)) BK.move[2] = BK_THROW;
        }
    }
    for (int h = 0; h < 3; h++) {
        f32 at[4];
        if (BK.move[h] && (osk_actors_beast_want(kBk[BK.move[h]].clip) < 0 || osk_actors_clip_ready(BK.ref, bk_key(BK.move[h]), at) < 0)) BK.move[h] = 0; /* (data converted before) */
    }
}
/* It is about to strike so: 1 = this instead. */
static int bk_begin(u32 wish) {
    const int lord = BF.kind == OSK_BEAST_VLORD, power = wish == OSK_BEAST_W_LEFT_POWER || wish == OSK_BEAST_W_RIGHT_POWER;
    const int hand = wish == OSK_BEAST_W_BOTH ? 2 : wish == OSK_BEAST_W_RIGHT || wish == OSK_BEAST_W_RIGHT_POWER;
    const u32 m = BK.move[hand];
    const int i = BK.ref ? cb_cap(BK.ref) : -1;
    const OskCombatant *c = BK.ref ? osk_combatant_get(BK.ref) : NULL;
    f32 place[4], x, y;
    u8 behind;
    if (!m || power != lord || i < 0 || !c || !bk_free() || !bk_case((u32)i, &behind) || (lord && behind != BK.behind) || !bk_would_kill(c, bk_blow_of(hand))) return 0;
    if (osk_actors_beast_want(kBk[m].clip) <= 0 || osk_actors_clip_ready(BK.ref, bk_key(m), place) <= 0) return 0;
    const f32 *p = A.player.pos, *q = CB.caps[i].feet, dx = q[0] - p[0], dy = q[1] - p[1];
    if (fabsf(q[2] - p[2]) > KM_HEIGHT || sqrtf(dx * dx + dy * dy) > OSK_BEAST_REACH + CB.caps[i].radius || !osk_combat_facing(p, A.player.heading, q, bk_blow_of(hand)->strike * 0.0174533f)) return 0;
    const f32 h = atan2f(dx, dy) - atan2f(place[0], place[1]);
    km_turn(h, place[0], place[1], &x, &y);
    const f32 to[3] = {p[0] + x, p[1] + y, p[2]};
    if (!cb_sees(p, to) || !cb_sees(q, to) || fabsf(sit_floor(to, 60.f, p[2] - 1000.f) - p[2]) > KM_HEIGHT) return 0;
    BK.blow = bk_blow_of(hand);
    km_drop();
    KM.beast = 1, KM.hit = 1, KM.ref = BK.ref, KM.kind = KM_PERSON, KM.name = kBk[m].his, KM.clip_v = bk_key(m);
    memcpy(KM.place, place, sizeof KM.place), memcpy(KM.at, p, sizeof KM.at);
    KM.plays = 1, KM.t = 0.f, KM.h = h, KM.len = kBk[m].len;
    f32 room[4];
    static const f32 way[4] = {1.5707963f, -1.5707963f, 0.f, 3.1415927f};
    for (int n = 0; n < 4; n++) room[n] = km_room(p, h + way[n]);
    KM.path = (u8)(s_km_test.path >= 0 && s_km_test.path < KM_TEST_EYES ? s_km_test.path : (int)km_path(KM_PERSON, KM.len, room[0], room[1], room[2], room[3]));
    CB.pc.spared = 1;
    if (lord && power) osk_av_spend(&CB.pc.av, OSK_AV_STAMINA, osk_combat_power_attack_cost_ex(0.f, BK.blow->stamina, 0, &CB.gmst), &CB.gmst);
    sit_place(p, h);
    osk_beast_pairs(lord ? &BF.v.b : &BF.b, kBk[m].clip, KM.len);
    km_tell(0);
    BK.ref = 0, BK.move[0] = BK.move[1] = BK.move[2] = 0;
    OSK_LOGI("beast: %s on %08x, camera %u", KM.name, (unsigned)KM.ref, KM.path);
    if (lord) beast_event(NULL, OSK_VLORD_EV_SCRIPT, "BiteStart");
    return 1;
}
