/* The test player where no walking map leads on (a stair that comes up out of a trap, a ledge, a gap in the map): he tries the
 * place out as a person with a controller would, with the player's own controller in the game's collision, from where he stands
 * until he stands at the goal or where the map leads there, and then walks and jumps that way. Computer only; app.c includes it.
 * (host/reach.c asks the same of a place from the command line.) */
#define FEEL_CELL 40.f   /* two places are the same within this */
#define FEEL_NODES 24000u
#define FEEL_HASH 65536u
#define FEEL_DIRS 16
#define FEEL_FALL 750.f  /* deeper falls hurt badly: not that way (750: 143 points by fJumpFallHeight*) */
#define FEEL_SECONDS 8.0   /* .. of searching at most */
typedef struct FeelNode { f32 p[3], g; s32 from; u8 jump; u16 walks; /* the directions he can as well walk in */ } FeelNode;
static struct {
    FeelNode *n;
    s32 *hash, *open;
    u32 nn, nopen;
    f32 way[1024][3];
    u8 jump[1024];
    u32 len, at;
    f32 t, goal[3];
    u32 again;
    struct { f32 from[3], goal[3]; int late; } no[16]; /* there is none (late: the search ran out of time: once more, longer) */
    u32 nno;
    struct { f32 from[3], to[3]; } bar[16]; /* steps of a way he felt that he did not manage: not those again */
    u32 nbar;
    f32 rest[1024][3];                       /* what was left of that way behind such a step: to get back on it is enough */
    u8 rest_jump[1024];
    u32 nrest;
} FEEL;

static int feel_on(void) { return FEEL.len != 0; }
static void feel_end(void) { FEEL.len = 0, BOT.n = 0, BOT.plan_t = 0.f; }
static f32 feel_dist(const f32 a[3], const f32 b[3]) { return sqrtf((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) + (a[2] - b[2]) * (a[2] - b[2])); }
/* What is open: 2 * a place, + 1 for the leaps from it, which come later (he does not always land where the search did) */
static f32 feel_key(s32 e) { return FEEL.n[e >> 1].g + (e & 1 ? 600.f : 0.f); }
static void feel_push(s32 e) {
    u32 k = FEEL.nopen++;
    for (; k && feel_key(FEEL.open[(k - 1u) / 2u]) > feel_key(e); k = (k - 1u) / 2u) FEEL.open[k] = FEEL.open[(k - 1u) / 2u];
    FEEL.open[k] = e;
}
static s32 feel_pop(void) {
    if (!FEEL.nopen) return -1;
    const s32 top = FEEL.open[0], last = FEEL.open[--FEEL.nopen];
    u32 k = 0;
    for (u32 c; (c = 2u * k + 1u) < FEEL.nopen; k = c) {
        if (c + 1u < FEEL.nopen && feel_key(FEEL.open[c + 1u]) < feel_key(FEEL.open[c])) c++;
        if (feel_key(FEEL.open[c]) >= feel_key(last)) break;
        FEEL.open[k] = FEEL.open[c];
    }
    FEEL.open[k] = last;
    return top;
}
static s32 feel_add(const f32 p[3], const f32 goal[3], s32 from, u8 jump) {
    const s32 c[3] = {(s32)floorf(p[0] / FEEL_CELL), (s32)floorf(p[1] / FEEL_CELL), (s32)floorf(p[2] / 48.f)};
    u32 h = ((u32)c[0] * 73856093u ^ (u32)c[1] * 19349663u ^ (u32)c[2] * 83492791u) & (FEEL_HASH - 1u);
    for (; FEEL.hash[h]; h = (h + 1u) & (FEEL_HASH - 1u)) {
        const f32 *q = FEEL.n[FEEL.hash[h] - 1].p;
        if ((s32)floorf(q[0] / FEEL_CELL) == c[0] && (s32)floorf(q[1] / FEEL_CELL) == c[1] && (s32)floorf(q[2] / 48.f) == c[2]) return -1;
    }
    if (FEEL.nn >= FEEL_NODES) return -1;
    FeelNode *n = &FEEL.n[FEEL.nn];
    memcpy(n->p, p, 12);
    n->g = feel_dist(p, goal), n->from = from, n->jump = jump, n->walks = 0;
    FEEL.hash[h] = (s32)++FEEL.nn;
    feel_push(2 * ((s32)FEEL.nn - 1));
    return (s32)FEEL.nn - 1;
}
/* On from `p` along `yaw`: 1 = he stands somewhere afterwards (out). */
static int feel_go(const OskGameSettings *gs, const f32 p[3], f32 yaw, int jump, int settle, f32 out[3]) {
    OskPlayer pl;
    osk_player_init(&pl, gs, p, yaw);
    pl.health_max = 100.f, pl.view_yaw = yaw;
    OskInput none = {0}, in = {0};
    for (int i = 0; i < settle; i++) osk_player_update(&pl, &none, 1.f / 30.f, A.col);
    if (!pl.grounded && !pl.swimming && settle < 45) return 0; /* (where he himself is, wedged between two rocks: out of there all the same) */
    in.ly = 1.f;
    f32 top = pl.pos[2];
    if (jump) in.buttons = in.pressed = gs->btn_jump;
    for (int i = 0; i < 90; i++) {
        osk_player_update(&pl, &in, 1.f / 30.f, A.col);
        in.pressed = 0, in.buttons = 0;
        if (pl.pos[2] > top) top = pl.pos[2];
        if (i >= (jump ? 3 : 6) && (pl.grounded || pl.swimming)) break;
    }
    if ((!pl.grounded && !pl.swimming) || (top - pl.pos[2] > FEEL_FALL && !pl.swimming)) return 0;
    memcpy(out, pl.pos, 12);
    return 1;
}
/* Held on his way to `to`: the heading for a step from which he gets on best (nought when straight on does as well, or none does). */
static int feel_aside(const f32 p[3], const f32 to[3], f32 *yaw) {
    const OskGameSettings *gs = A.player.settings;
    const f32 on = atan2f(to[0] - p[0], to[1] - p[1]);
    f32 best = 60.f, straight = 0.f;
    int got = 0;
    for (int k = 0; k < 15; k++) {
        const f32 y = on + 0.2f * (f32)((k + 1) / 2) * (k & 1 ? 1.f : -1.f);
        f32 a[3], b[3];
        if (!feel_go(gs, p, y, 0, 2, a)) continue;
        for (int i = 0; i < 2; i++) {
            if (!feel_go(gs, a, atan2f(to[0] - a[0], to[1] - a[1]), 0, 0, b)) break;
            memcpy(a, b, 12);
        }
        const f32 won = hypotf(to[0] - p[0], to[1] - p[1]) - hypotf(to[0] - a[0], to[1] - a[1]);
        if (!k) straight = won;
        if (won > best) best = won, *yaw = y, got = k != 0;
    }
    return got && best > straight + 30.f;
}
/* The map's way is one to walk: no leg of it goes down a shaft (it links the rim with the water below, and he would run about
 * on the rim). */
static int feel_walks(const f32 from[3], f32 pts[][3], u32 n) {
    const f32 *p = from;
    f32 nz;
    const int on_map = osk_nav_locate(from, &nz);
    if (on_map && fabsf(nz - from[2]) > 80.f) return 0; /* (the floor under the one he stands on: Forelhost's shaft) */
    if (!on_map && n && pts[0][2] - from[2] > 60.f) return 0; /* (beside the map and below it: in the water round Apocrypha's halls) */
    for (u32 i = 0; i < n; i++) { /* (its first leg is on his side of the wall: a corner beside the doorway belongs to the next room's floor, Windhelm's palace) */
        const f32 e[3] = {pts[i][0] - from[0], pts[i][1] - from[1], pts[i][2] - from[2]}, l = sqrtf(e[0] * e[0] + e[1] * e[1] + e[2] * e[2]);
        if (l < 60.f) continue;
        const f32 o[3] = {from[0], from[1], from[2] + 70.f}, u[3] = {e[0] / l, e[1] / l, e[2] / l};
        OskRayHit h;
        u32 base = 0;
        if (osk_collision_raycast(A.col, o, u, l < 250.f ? l : 250.f, &h) && osk_quest_ref_kind(osk_quest_app_sys(), hit_ref(&h, &base)) != OSK_FOURCC('D', 'O', 'O', 'R')) return 0;
        break;
    }
    for (u32 i = 0; i < n; p = pts[i++]) {
        const f32 dz = fabsf(pts[i][2] - p[2]);
        if (i < 2u && dz > 60.f && dz > 0.8f * hypotf(pts[i][0] - p[0], pts[i][1] - p[1])) return 0; /* (up out of a pool) */
        if (dz > 150.f && dz > 1.2f * hypotf(pts[i][0] - p[0], pts[i][1] - p[1])) return 0;
    }
    return 1;
}
static int s_feel_all; /* every step of it is felt, whatever the map says */
/* A way from here to `goal`: 1 = he has one and goes it (feel_step). */
static int feel_start(const f32 goal[3]) {
    double most = s_feel_all ? 1.5 : FEEL_SECONDS;
    if (feel_dist(FEEL.goal, goal) > 100.f) FEEL.nbar = FEEL.nrest = 0;
    for (u32 i = 0; i < FEEL.nno && i < OSK_ARRAY_COUNT(FEEL.no); i++)
        if (feel_dist(FEEL.no[i].from, A.player.pos) < 250.f && feel_dist(FEEL.no[i].goal, goal) < 100.f) {
            if (!FEEL.no[i].late) return 0;
            FEEL.no[i].late = 0, most = 4. * FEEL_SECONDS;
        }
    /* asked again and again from about here for the same place: the map's word is worth nothing, all the way is felt */
    static f32 last_from[3], last_goal[3];
    static u32 same;
    same = feel_dist(last_from, A.player.pos) < 400.f && feel_dist(last_goal, goal) < 600.f ? same + 1u : 0;
    memcpy(last_from, A.player.pos, 12), memcpy(last_goal, goal, 12);
    const int strict = same >= 2u || s_feel_all;
    const f32 close = same % 4u == 3u ? 45.f : 125.f; /* (and all but there was not past what holds him: a root of Neloth's tower) */
    if (!A.col) return 0;
    FEEL.n = (FeelNode *)calloc(FEEL_NODES, sizeof *FEEL.n), FEEL.hash = (s32 *)calloc(FEEL_HASH, sizeof(s32)), FEEL.open = (s32 *)calloc(2u * FEEL_NODES, sizeof(s32));
    FEEL.nn = FEEL.nopen = FEEL.len = FEEL.at = 0;
    static OskGameSettings gs;
    osk_game_settings_defaults(&gs);
    static f32 pts[OSK_NAV_MAX_PATH][3];
    s32 found = -1;
    u32 best = 0, asked = 0, back_on = 0;
    const u64 t0 = osk_time_us();
    if (FEEL.n && FEEL.hash && FEEL.open) {
        /* first without the leaps over floor he can as well walk on (they cost most of the time), then with all of them */
        for (int all = 0; all < 2 && found < 0 && (double)(osk_time_us() - t0) < most * 1e6; all++) {
          memset(FEEL.hash, 0, FEEL_HASH * sizeof(s32)), FEEL.nn = FEEL.nopen = 0, best = 0;
          feel_add(A.player.pos, goal, -1, 0);
          for (s32 e; found < 0 && (e = feel_pop()) >= 0 && (double)(osk_time_us() - t0) < most * 1e6;) {
            const s32 i = e >> 1;
            const int jump = e & 1;
                for (int d = 0; d < FEEL_DIRS && found < 0; d++) {
                    f32 q[3];
                    const f32 *o = FEEL.n[i].p;
                    if (jump && !all && FEEL.n[i].walks >> d & 1u) continue;
                    if (!feel_go(&gs, o, (f32)d * (6.2831853f / FEEL_DIRS), jump, i ? 4 : 45, q)) continue;
                    if (!jump && hypotf(q[0] - o[0], q[1] - o[1]) > 50.f && fabsf(q[2] - o[2]) < 40.f) FEEL.n[i].walks |= (u16)(1u << d);
                    int barred = 0;
                    for (u32 b = 0; b < FEEL.nbar && b < OSK_ARRAY_COUNT(FEEL.bar); b++) barred |= feel_dist(FEEL.bar[b].from, o) < 40.f && feel_dist(FEEL.bar[b].to, q) < 50.f;
                    if (barred) continue;
                    const s32 k = feel_add(q, goal, i, (u8)jump);
                    if (k < 0) continue;
                    if (FEEL.n[k].g < FEEL.n[best].g) best = (u32)k;
                    for (u32 b = FEEL.nrest; b-- > 0 && found < 0;)
                        if (hypotf(q[0] - FEEL.rest[b][0], q[1] - FEEL.rest[b][1]) < 25.f && fabsf(q[2] - FEEL.rest[b][2]) < 20.f) found = k, back_on = b + 1u;
                    if (found >= 0) break;
                    if (hypotf(q[0] - goal[0], q[1] - goal[1]) < close && fabsf(q[2] - goal[2]) < (goal[2] > q[2] ? 170.f : 110.f)) found = k;
                    else if (!strict && !(++asked & 7u)) { /* (where the map leads on from) */
                        const u32 np = osk_nav_find_path(q, goal, pts, OSK_NAV_MAX_PATH);
                        if (np && !osk_nav_gated() && feel_dist(pts[np - 1], goal) < 150.f && feel_walks(q, pts, np)) found = k;
                    }
                }
            if (!jump) feel_push(e + 1);
          }
        }
    }
    static s32 back[4096];
    u32 n = 0;
    for (s32 i = found; i >= 0 && n < OSK_ARRAY_COUNT(back); i = FEEL.n[i].from) back[n++] = i;
    const u32 more = back_on ? FEEL.nrest - back_on : 0;
    const int ok = n > 1 && n + more <= OSK_ARRAY_COUNT(FEEL.way);
    for (u32 k = 0; ok && k < n; k++) memcpy(FEEL.way[k], FEEL.n[back[n - 1 - k]].p, 12), FEEL.jump[k] = FEEL.n[back[n - 1 - k]].jump;
    for (u32 k = 0; ok && k < more; k++) memcpy(FEEL.way[n + k], FEEL.rest[back_on + k], 12), FEEL.jump[n + k] = FEEL.rest_jump[back_on + k];
    n += ok ? more : 0u;
    for (u32 i = 0; ok && i < FEEL.nno && i < OSK_ARRAY_COUNT(FEEL.no); i++) /* (said before that there is none: there is) */
        if (feel_dist(FEEL.no[i].goal, goal) < 100.f) memset(&FEEL.no[i], 0, sizeof FEEL.no[i]);
    FEEL.nrest = 0;
    if (ok) FEEL.len = n, FEEL.at = 1, FEEL.t = 0.f, memcpy(FEEL.goal, goal, 12);
    const f32 *e = FEEL.nn ? FEEL.n[ok ? (u32)found : best].p : goal;
    OSK_LOGI("bot: feels his way from (%.0f %.0f %.0f) to (%.0f %.0f %.0f): %s, %u steps, %u places, %.1f s; as far as (%.0f %.0f %.0f)", (double)A.player.pos[0], (double)A.player.pos[1],
             (double)A.player.pos[2], (double)goal[0], (double)goal[1], (double)goal[2], ok ? "there is one" : "none", (unsigned)n, (unsigned)FEEL.nn, (double)(osk_time_us() - t0) / 1e6,
             (double)e[0], (double)e[1], (double)e[2]);
    if (!ok) {
        const u32 k = FEEL.nno++ % OSK_ARRAY_COUNT(FEEL.no);
        memcpy(FEEL.no[k].from, A.player.pos, 12), memcpy(FEEL.no[k].goal, goal, 12);
        FEEL.no[k].late = most <= FEEL_SECONDS && FEEL.nopen && (double)(osk_time_us() - t0) >= most * 1e6;
    }
    free(FEEL.n), free(FEEL.hash), free(FEEL.open);
    FEEL.n = NULL, FEEL.hash = FEEL.open = NULL;
    return ok;
}
/* Wedged on a leg of the map's way, and one step aside does not free him (Bloodlet Throne's cave: a gap narrower than he is beside
 * the wide one): out of there and round to a spot further along the leg. */
static int feel_round(const f32 to[3]) {
    static f32 next;
    const f32 *p = A.player.pos, l = hypotf(to[0] - p[0], to[1] - p[1]), k = l > 350.f ? 350.f / l : 1.f;
    f32 at[3], z;
    if (s_mq_clock < next || l < 60.f) return 0;
    next = s_mq_clock + 8.f;
    if (BOT.n <= 1 && BOT.have && !BOT.t.door && BOT.t.in_player_space && DR.interior && feel_dist(BOT.t.pos, to) > 300.f && feel_dist(BOT.t.pos, p) < 2500.f && feel_start(BOT.t.pos)) return 1; /* (the map ends here: down to the thing itself, Hob's Fall Cave) */
    for (int i = 0; i < 3; i++) at[i] = p[i] + (to[i] - p[i]) * k;
    if (osk_nav_locate(at, &z) && fabsf(z - at[2]) < 150.f) at[2] = z;
    s_feel_all = 1;
    const int ok = feel_start(at);
    s_feel_all = 0;
    return ok;
}
static void feel_straight(const f32 to[3]) { /* the last steps onto a spot that must be stood on */
    memcpy(FEEL.way[0], A.player.pos, 12), memcpy(FEEL.way[1], to, 12), memcpy(FEEL.goal, to, 12);
    FEEL.jump[0] = FEEL.jump[1] = 0, FEEL.len = 2, FEEL.at = 1, FEEL.t = 0.f, FEEL.again = 0;
}
/* He goes it: 1 = this frame's steps are his. */
static int feel_step(f32 dt) {
    if (!FEEL.len) return 0;
    f32 *p = A.player.pos;
    while (FEEL.at < FEEL.len && hypotf(FEEL.way[FEEL.at][0] - p[0], FEEL.way[FEEL.at][1] - p[1]) < 22.f && fabsf(FEEL.way[FEEL.at][2] - p[2]) < 60.f) FEEL.at++, FEEL.t = 0.f;
    if (FEEL.at >= FEEL.len) { OSK_LOGI("bot: at %.0f %.0f %.0f, the end of the way he felt", (double)p[0], (double)p[1], (double)p[2]); FEEL.len = 0, FEEL.again = 0, BOT.n = 0, BOT.plan_t = 0.f; return 0; }
    const f32 *to = FEEL.way[FEEL.at];
    if ((FEEL.t += dt) > 4.f || (A.player.grounded && to[2] - p[2] > 300.f)) { /* it went otherwise: again from here */
        OSK_LOGI("bot: at %.0f %.0f %.0f, not at step %u (%.0f %.0f %.0f) of the way he felt", (double)p[0], (double)p[1], (double)p[2], (unsigned)FEEL.at, (double)to[0], (double)to[1], (double)to[2]);
        if (FEEL.at) memcpy(FEEL.bar[FEEL.nbar % OSK_ARRAY_COUNT(FEEL.bar)].from, FEEL.way[FEEL.at - 1u], 12), memcpy(FEEL.bar[FEEL.nbar % OSK_ARRAY_COUNT(FEEL.bar)].to, to, 12), FEEL.nbar++;
        FEEL.nrest = FEEL.len - FEEL.at - 1u;
        memcpy(FEEL.rest, FEEL.way + FEEL.at + 1u, FEEL.nrest * sizeof FEEL.rest[0]), memcpy(FEEL.rest_jump, FEEL.jump + FEEL.at + 1u, FEEL.nrest);
        FEEL.len = 0;
        if (++FEEL.again < 12u) return feel_start(FEEL.goal);
        FEEL.again = 0;
        return 0;
    }
    const f32 dx = to[0] - p[0], dy = to[1] - p[1], yaw = atan2f(dx, dy);
    if (FEEL.jump[FEEL.at] && A.player.grounded && fmodf(FEEL.t, 1.5f) <= dt) s_bot_jump = 1;
    QG.walk = !FEEL.jump[FEEL.at] && A.player.grounded && hypotf(dx, dy) < 60.f ? 1 : 2, QG.walk_yaw = yaw;
    A.camera.yaw += wrapf_pi(yaw - A.camera.yaw) * fminf(dt * 8.f, 1.f), A.camera.pitch = 0.f;
    BOT.stuck_t = 0.f;
    if (FEEL.len > 3u) MQ.best_t = 0.f, s_bot_lost_t = s_mq_nearer_t = 0.f, s_bot_walk_t = 0.f; /* (a step aside is no way on) */
    return 1;
}
