/* Papyrus natives the quests need beyond quest_natives.c / quest_ai.c: bounties, teleports to a package's place, objects
 * that glide (TranslateTo), spoken lines, what scripts ask of actors, weather and math. Receivers as in quest_natives.c. */
#include "quest/quest_internal.h"

#include <math.h>
#include <string.h>

#include "core/log.h"

#include <osk/actor_values.h>

#define QS(u) ((OskQuestSys *)(u))
#define DEG 57.29578f
#define BOUNTY(violent) (violent ? 2u : 1u) /* KV_GLOBAL_EXTRA second keys (0: the extra globals) */
#define WEATHER_KEY 3u
#define CRIME_FACTION 4u

static s32 ai(const OskScriptCall *c, u32 i, s32 def) {
    if (i >= c->argc) return def;
    const OskScriptValue v = c->args[i];
    return v.type == OSK_SCR_T_FLOAT ? (s32)v.v.f : v.v.i;
}
static f32 af(const OskScriptCall *c, u32 i, f32 def) {
    if (i >= c->argc) return def;
    const OskScriptValue v = c->args[i];
    return v.type == OSK_SCR_T_FLOAT ? v.v.f : (f32)v.v.i;
}
static int ab(const OskScriptCall *c, u32 i, int def) { return i < c->argc ? c->args[i].v.i != 0 : def; }
static u32 resolve(OskQuestSys *qs, OskScriptValue v) {
    if (v.type != OSK_SCR_T_OBJECT) return 0;
    return v.aux ? osk_quest_alias_ref(qs, v.v.u, (u32)v.aux - 1) : v.v.u;
}
static u32 self_of(OskQuestSys *qs, const OskScriptCall *c) { return resolve(qs, c->self); }
static u32 arg_of(OskQuestSys *qs, const OskScriptCall *c, u32 i) { return i < c->argc ? resolve(qs, c->args[i]) : 0; }
static int done(OskScriptCall *c) { (void)c; return OSK_SCRIPT_DONE; }
static int ret_b(OskScriptCall *c, int b) { c->ret = osk_script_bool(b); return OSK_SCRIPT_DONE; }
static int ret_i(OskScriptCall *c, s32 i) { c->ret = osk_script_int(i); return OSK_SCRIPT_DONE; }
static int ret_f(OskScriptCall *c, f32 f) { c->ret = osk_script_float(f); return OSK_SCRIPT_DONE; }
static int ret_o(OskScriptCall *c, u32 f) { c->ret = f ? osk_script_obj(f, 0) : osk_script_none(); return OSK_SCRIPT_DONE; }
static int nothing(OskScriptCall *c, void *u) { (void)u; return done(c); } /* shows or sounds like something we do not do */
static int yes(OskScriptCall *c, void *u) { (void)u; return ret_b(c, 1); }

/* ---- math ---- */
static int m_sin(OskScriptCall *c, void *u) { (void)u; return ret_f(c, sinf(af(c, 0, 0.f) / DEG)); }
static int m_cos(OskScriptCall *c, void *u) { (void)u; return ret_f(c, cosf(af(c, 0, 0.f) / DEG)); }
static int m_tan(OskScriptCall *c, void *u) { (void)u; return ret_f(c, tanf(af(c, 0, 0.f) / DEG)); }
static int m_asin(OskScriptCall *c, void *u) { (void)u; return ret_f(c, asinf(fmaxf(-1.f, fminf(1.f, af(c, 0, 0.f)))) * DEG); }
static int m_acos(OskScriptCall *c, void *u) { (void)u; return ret_f(c, acosf(fmaxf(-1.f, fminf(1.f, af(c, 0, 0.f)))) * DEG); }
static int m_atan(OskScriptCall *c, void *u) { (void)u; return ret_f(c, atanf(af(c, 0, 0.f)) * DEG); }

/* ---- bounties ---- */
static u32 *bounty(OskQuestSys *qs, u32 faction, int violent, int create) {
    return faction ? osk_q_kv(qs, KV_GLOBAL_EXTRA, faction, BOUNTY(violent), create) : NULL;
}
static s32 bounty_of(OskQuestSys *qs, u32 faction, int violent) {
    const u32 *v = bounty(qs, faction, violent, 0);
    return v ? (s32)*v : 0;
}
s32 osk_q_bounty(OskQuestSys *qs, u32 faction, int violent) { return bounty_of(qs, faction, violent); }
static void bounty_set(OskQuestSys *qs, u32 faction, int violent, s32 gold) {
    u32 *v = bounty(qs, faction, violent, 1);
    if (v) *v = gold > 0 ? (u32)gold : 0u;
}
static int fa_bounty(OskScriptCall *c, void *u) { const u32 f = self_of(QS(u), c); return ret_i(c, bounty_of(QS(u), f, 0) + bounty_of(QS(u), f, 1)); }
static int fa_bounty_quiet(OskScriptCall *c, void *u) { return ret_i(c, bounty_of(QS(u), self_of(QS(u), c), 0)); }
static int fa_bounty_violent(OskScriptCall *c, void *u) { return ret_i(c, bounty_of(QS(u), self_of(QS(u), c), 1)); }
static int fa_set_bounty(OskScriptCall *c, void *u) { bounty_set(QS(u), self_of(QS(u), c), 0, ai(c, 0, 0)); return done(c); }
static int fa_set_bounty_violent(OskScriptCall *c, void *u) { bounty_set(QS(u), self_of(QS(u), c), 1, ai(c, 0, 0)); return done(c); }
static int fa_mod_bounty(OskScriptCall *c, void *u) {
    const u32 f = self_of(QS(u), c);
    const int violent = ab(c, 1, 0);
    bounty_set(QS(u), f, violent, bounty_of(QS(u), f, violent) + ai(c, 0, 0));
    return done(c);
}
#define GOLD 0xFu
static void bounty_clear(OskQuestSys *qs, u32 faction) { bounty_set(qs, faction, 0, 0); bounty_set(qs, faction, 1, 0); }
static int fa_pay_bounty(OskScriptCall *c, void *u) {
    OskQuestSys *qs = QS(u);
    const u32 f = self_of(qs, c);
    const s32 have = osk_q_item_count(qs, OSK_PLAYER_REF, GOLD), owe = bounty_of(qs, f, 0) + bounty_of(qs, f, 1);
    if (owe > 0 && have > 0) osk_q_item_add(qs, OSK_PLAYER_REF, GOLD, owe < have ? -owe : -have);
    bounty_clear(qs, f);
    return done(c);
}
static void place(OskQuestSys *qs, u32 ref, const f32 pos[3], const f32 rot[3], u32 world, u32 cell) {
    if (!ref) return;
    if (ref == OSK_PLAYER_REF) {
        if (qs->cfg.hooks.player_moved) qs->cfg.hooks.player_moved(qs->cfg.hooks.user, pos, rot ? rot[2] : 0.f, world, cell);
        memcpy(qs->player_pos, pos, 12);
        qs->player_world = world;
        qs->player_cell = cell;
        qs->player_move_pending = 900;
        return;
    }
    RefState *r = osk_q_ref(qs, ref, 1);
    if (!r) return;
    if (!rot && !(r->flags & RS_MOVED)) osk_q_ref_loc(qs, ref, NULL, r->rot, NULL, NULL);
    memcpy(r->pos, pos, 12);
    if (rot) memcpy(r->rot, rot, 12);
    r->world = world;
    r->cell = cell;
    r->flags = RS_PLACE_NEXT(r->flags | RS_MOVED);
}
static int place_at(OskQuestSys *qs, u32 ref, u32 at) {
    f32 p[3], rot[3];
    u32 w = 0, cl = 0;
    if (!at || !osk_q_ref_loc(qs, at, p, rot, &w, &cl)) return 0;
    place(qs, ref, p, rot, w, cl);
    return 1;
}
static int fa_jail(OskScriptCall *c, void *u) {
    OskQuestSys *qs = QS(u);
    const u32 f = self_of(qs, c);
    const OskRecFact *r = qs->t.fact ? (const OskRecFact *)osk_rec_find(qs->t.fact, f) : NULL;
    bounty_clear(qs, f);
    if (r) place_at(qs, OSK_PLAYER_REF, r->jail_marker);
    return done(c);
}
static int fa_player_enemy(OskScriptCall *c, void *u) {
    const u32 f = self_of(QS(u), c), r = ab(c, 0, 1) ? 1u : 0u;
    u32 *a = osk_q_kv(QS(u), KV_REACTION, f, OSK_PLAYER_FACTION, 1);
    if (a) *a = r + 1;
    a = osk_q_kv(QS(u), KV_REACTION, OSK_PLAYER_FACTION, f, 1);
    if (a) *a = r + 1;
    return done(c);
}

/* ---- actors ---- */
static const OskRecNpc *npc_of(OskQuestSys *qs, u32 ref) { return osk_q_traits_npc(qs, ref); }
u32 osk_q_crime_faction(OskQuestSys *qs, u32 actor) {
    const u32 *k = osk_q_kv(qs, KV_GLOBAL_EXTRA, actor, CRIME_FACTION, 0);
    const OskRecNpc *n = npc_of(qs, actor);
    return k ? *k : n ? n->crime_faction : 0;
}
static int a_crime_faction(OskScriptCall *c, void *u) {
    const u32 a = self_of(QS(u), c);
    const u32 *k = osk_q_kv(QS(u), KV_GLOBAL_EXTRA, a, CRIME_FACTION, 0);
    const OskRecNpc *n = k ? NULL : osk_q_actor_npc_part(QS(u), a, OSK_TPL_FACTIONS);
    return ret_o(c, k ? *k : n ? n->crime_faction : 0);
}
static int a_set_crime_faction(OskScriptCall *c, void *u) {
    u32 *k = osk_q_kv(QS(u), KV_GLOBAL_EXTRA, self_of(QS(u), c), CRIME_FACTION, 1);
    if (k) *k = arg_of(QS(u), c, 0);
    return done(c);
}
static int a_leave_factions(OskScriptCall *c, void *u) {
    OskQuestSys *qs = QS(u);
    const u32 a = self_of(qs, c);
    const OskRecNpc *n = osk_q_actor_npc_part(qs, a, OSK_TPL_FACTIONS);
    const u32 *e = n ? osk_q_list(qs->t.npc, n->factions, 2) : NULL;
    for (u32 i = 0; e && i < n->factions.count; i++) {
        u32 *v = osk_q_kv(qs, KV_FACTION, a, e[2 * i], 1);
        if (v) *v = 999u; /* rank -1: no member */
    }
    return done(c);
}
static int ab_sex(OskScriptCall *c, void *u) {
    const OskRecNpc *n = osk_q_npc_part(QS(u), self_of(QS(u), c), OSK_TPL_TRAITS);
    return ret_i(c, self_of(QS(u), c) == 7u ? QS(u)->cfg.player_female : n ? (s32)(n->acbs_flags & 1u) : -1);
}
static int ab_unique(OskScriptCall *c, void *u) {
    const OskRecNpc *n = osk_q_npc_part(QS(u), self_of(QS(u), c), OSK_TPL_BASE_DATA);
    return ret_b(c, n && (n->acbs_flags & 0x20u));
}
static int a_to_package(OskScriptCall *c, void *u) {
    OskQuestSys *qs = QS(u);
    const u32 a = self_of(qs, c);
    f32 p[3];
    u32 w = 0, cl = 0;
    if (osk_q_ai_package_place(qs, a, p, &w, &cl)) place(qs, a, p, NULL, w, cl);
    return done(c);
}
static int a_enable_ai(OskScriptCall *c, void *u) {
    RefState *r = osk_q_ref(QS(u), self_of(QS(u), c), 1);
    if (r) r->flags = ab(c, 0, 1) ? r->flags & ~(u32)RS_RESTRAINED : r->flags | RS_RESTRAINED;
    return done(c);
}
static int a_heal(OskScriptCall *c, void *u) {
    const u32 a = self_of(QS(u), c);
    f32 is = 0.f, full = 0.f;
    if (osk_quest_actor_value(QS(u), a, OSK_AV_IDX_HEALTH, 0, &is) && osk_quest_actor_value(QS(u), a, OSK_AV_IDX_HEALTH, 1, &full) && full > is)
        osk_q_av_mod(QS(u), a, OSK_AV_IDX_HEALTH, full - is);
    return done(c);
}
static int r_trap_hit(OskScriptCall *c, void *u) { osk_q_av_mod(QS(u), self_of(QS(u), c), OSK_AV_IDX_HEALTH, -af(c, 1, 0.f)); return done(c); }
static int a_detected(OskScriptCall *c, void *u) { /* near enough to notice: how well anyone hides is not asked */
    OskQuestSys *qs = QS(u);
    f32 a[3], b[3];
    u32 wa = 0, wb = 0, ca = 0, cb = 0;
    const u32 by = arg_of(qs, c, 0);
    if (osk_q_ref_dead(qs, by) || !osk_q_ref_loc(qs, self_of(qs, c), a, NULL, &wa, &ca) || !osk_q_ref_loc(qs, by, b, NULL, &wb, &cb) ||
        wa != wb || ca != cb)
        return ret_b(c, 0);
    const f32 x = a[0] - b[0], y = a[1] - b[1], z = a[2] - b[2];
    return ret_b(c, x * x + y * y + z * z < 1200.f * 1200.f);
}
static int a_talks_to(OskScriptCall *c, void *u) {
    const u32 a = self_of(QS(u), c), t = QS(u)->talking;
    return ret_o(c, !t ? 0u : a == t ? OSK_PLAYER_REF : a == OSK_PLAYER_REF ? t : 0u);
}
static int r_in_dialogue(OskScriptCall *c, void *u) { const u32 a = self_of(QS(u), c); return ret_b(c, a && a == QS(u)->talking); }
static int r_current_scene(OskScriptCall *c, void *u) { return ret_o(c, osk_q_scene_of(QS(u), self_of(QS(u), c))); }
static int r_say(OskScriptCall *c, void *u) { /* Say(topic, speak as, in the player's head) */
    const u32 as = arg_of(QS(u), c, 1);
    osk_q_say(QS(u), as ? as : self_of(QS(u), c), arg_of(QS(u), c, 0));
    return done(c);
}
static int r_player_level(OskScriptCall *c, void *u) { return ret_i(c, osk_q_actor_level(QS(u), OSK_PLAYER_REF)); }

/* ---- objects ---- */
static int r_reset(OskScriptCall *c, void *u) { /* back where and how it was placed */
    OskQuestSys *qs = QS(u);
    const u32 ref = self_of(qs, c), to = arg_of(qs, c, 0);
    RefState *r = osk_q_ref(qs, ref, 0);
    if (r && !(r->flags & RS_DYNAMIC)) {
        if (r->flags & RS_OPEN_SET) qs->door_gen++;
        r->flags = RS_PLACE_NEXT(r->flags & ~(u32)(RS_MOVED | RS_OPEN | RS_OPEN_SET | RS_LOCKED | RS_LOCKED_SET));
    }
    osk_q_clear_destruction(qs, ref);
    if (to) place_at(qs, ref, to);
    return done(c);
}
static int r_to_node(OskScriptCall *c, void *u) { place_at(QS(u), self_of(QS(u), c), arg_of(QS(u), c, 0)); return done(c); }
static int r_heading(OskScriptCall *c, void *u) { /* how far to turn to face the other: -180..180, right is more */
    OskQuestSys *qs = QS(u);
    f32 a[3], b[3], rot[3];
    if (!osk_q_ref_loc(qs, self_of(qs, c), a, rot, NULL, NULL) || !osk_q_ref_loc(qs, arg_of(qs, c, 0), b, NULL, NULL, NULL)) return ret_f(c, 0.f);
    f32 d = (atan2f(b[0] - a[0], b[1] - a[1]) - rot[2]) * DEG;
    while (d > 180.f) d -= 360.f;
    while (d < -180.f) d += 360.f;
    return ret_f(c, d);
}
static int r_scale(OskScriptCall *c, void *u) {
    const OskRecRefLoc *l = osk_q_refl(QS(u), self_of(QS(u), c));
    return ret_f(c, l && l->scale > 0.f ? l->scale : 1.f);
}
static int r_actor_owner(OskScriptCall *c, void *u) {
    OskQuestSys *qs = QS(u);
    u32 o = 0;
    osk_quest_owner(qs, self_of(qs, c), &o);
    return ret_o(c, o && !(qs->t.fact && osk_rec_find(qs->t.fact, o)) ? o : 0);
}
static int r_faction_owner(OskScriptCall *c, void *u) {
    OskQuestSys *qs = QS(u);
    u32 o = 0;
    osk_quest_owner(qs, self_of(qs, c), &o);
    return ret_o(c, o && qs->t.fact && osk_rec_find(qs->t.fact, o) ? o : 0);
}
static int r_drop(OskScriptCall *c, void *u) {
    OskQuestSys *qs = QS(u);
    const u32 a = self_of(qs, c), item = arg_of(qs, c, 0);
    const s32 n = ai(c, 1, 1), have = osk_q_item_count(qs, a, item);
    if (!item || n <= 0 || have <= 0) return ret_o(c, 0);
    osk_q_item_add(qs, a, item, n < have ? -n : -have);
    return ret_o(c, osk_q_is_objref(qs, item) ? (osk_q_set_disabled(qs, item, 0), place_at(qs, item, a), item) : osk_q_place(qs, item, a));
}
static int r_furniture_busy(OskScriptCall *c, void *u) {
    OskQuestSys *qs = QS(u);
    const u32 f = self_of(qs, c);
    int busy = f && qs->player_seat == f;
    for (u32 i = 0; f && i < OSK_Q_AI_MAX && !busy; i++) busy = qs->ai[i].ref && qs->ai[i].target == f && qs->ai[i].used;
    return ret_b(c, busy);
}
static int r_to_map(OskScriptCall *c, void *u) {
    if (QS(u)->cfg.hooks.map_marker) QS(u)->cfg.hooks.map_marker(QS(u)->cfg.hooks.user, self_of(QS(u), c));
    return done(c);
}
static int c_public(OskScriptCall *c, void *u) {
    u32 *k = osk_q_kv(QS(u), KV_OWNER, self_of(QS(u), c), 0, 1);
    if (k) *k = 0;
    return done(c);
}
static int g_fast_travel(OskScriptCall *c, void *u) { place_at(QS(u), OSK_PLAYER_REF, arg_of(QS(u), c, 0)); return done(c); }
static int g_controls(OskScriptCall *c, u32 bit, OskQuestSys *qs) { return ret_b(c, !(qs->player_controls & (1u << bit))); }
static int g_can_move(OskScriptCall *c, void *u) { return g_controls(c, 0, QS(u)); }
static int g_can_fight(OskScriptCall *c, void *u) { return g_controls(c, 1, QS(u)); }
static int anim_wait(OskScriptCall *c, void *u) { (void)u; return osk_script_call_wait(c, 1.f); } /* its events are not ours: a moment */
static int loc_common_parent(OskScriptCall *c, void *u) { /* HasCommonParent(other, keyword) */
    OskQuestSys *qs = QS(u);
    const u32 other = arg_of(qs, c, 0), kw = arg_of(qs, c, 1);
    for (u32 l = self_of(qs, c), d = 0; l && d < 8; d++) {
        const OskRecLctn *r = qs->t.lctn ? (const OskRecLctn *)osk_rec_find(qs->t.lctn, l) : NULL;
        if (!r) break;
        const u32 *k = osk_q_list(qs->t.lctn, r->keywords, 1);
        int has = !kw;
        for (u32 i = 0; i < r->keywords.count; i++) has |= k[i] == kw;
        if (has && osk_q_loc_within(qs, other, l)) return ret_b(c, 1);
        l = r->parent;
    }
    return ret_b(c, 0);
}

/* ---- things that glide: TranslateTo(x, y, z, turn x, y, z, speed), SplineTranslateTo(.., bend, speed): OnTranslationComplete ---- */
static int slide_start(OskScriptCall *c, void *u, f32 speed) {
    OskQuestSys *qs = QS(u);
    const u32 ref = self_of(qs, c);
    if (!ref || ref == OSK_PLAYER_REF) return done(c);
    f32 p[3], rot[3];
    u32 w = 0, cl = 0;
    if (!osk_q_ref_loc(qs, ref, p, rot, &w, &cl)) return done(c);
    u32 at = OSK_Q_SLIDES;
    for (u32 i = 0; i < OSK_Q_SLIDES; i++) {
        if (qs->slides[i].ref == ref) { at = i; break; }
        if (!qs->slides[i].ref && at == OSK_Q_SLIDES) at = i;
    }
    f32 to[3], turn[3];
    for (u32 i = 0; i < 3; i++) {
        to[i] = af(c, i, p[i]);
        turn[i] = af(c, 3 + i, rot[i] * DEG) / DEG;
    }
    if (at == OSK_Q_SLIDES) { place(qs, ref, to, turn, w, cl); return done(c); }
    memcpy(qs->slides[at].to, to, 12);
    memcpy(qs->slides[at].turn, turn, 12);
    qs->slides[at].ref = ref;
    qs->slides[at].speed = speed;
    return done(c);
}
static int r_slide(OskScriptCall *c, void *u) { return slide_start(c, u, af(c, 6, 100.f)); }
static int r_slide_bend(OskScriptCall *c, void *u) { return slide_start(c, u, af(c, 7, 100.f)); }
static int r_slide_stop(OskScriptCall *c, void *u) {
    const u32 ref = self_of(QS(u), c);
    for (u32 i = 0; i < OSK_Q_SLIDES; i++) if (QS(u)->slides[i].ref == ref) QS(u)->slides[i].ref = 0;
    return done(c);
}
void osk_q_slides_step(OskQuestSys *qs, f32 dt) {
    for (u32 i = 0; i < OSK_Q_SLIDES; i++) {
        const u32 ref = qs->slides[i].ref;
        if (!ref) continue;
        f32 p[3], rot[3], d[3], len = 0.f;
        u32 w = 0, cl = 0;
        if (!osk_q_ref_loc(qs, ref, p, rot, &w, &cl)) { qs->slides[i].ref = 0; continue; }
        for (u32 k = 0; k < 3; k++) { d[k] = qs->slides[i].to[k] - p[k]; len += d[k] * d[k]; }
        len = sqrtf(len);
        const f32 step = qs->slides[i].speed * dt;
        const f32 t = step >= len || len < 0.01f ? 1.f : step / len;
        for (u32 k = 0; k < 3; k++) {
            f32 a = qs->slides[i].turn[k] - rot[k];
            a -= 6.2831853f * floorf((a + 3.14159265f) / 6.2831853f);
            p[k] = t >= 1.f ? qs->slides[i].to[k] : p[k] + d[k] * t;
            rot[k] = t >= 1.f ? qs->slides[i].turn[k] : rot[k] + a * t;
        }
        place(qs, ref, p, rot, w, cl);
        if (t < 1.f) continue;
        qs->slides[i].ref = 0;
        const u32 name = osk_script_name(qs->vm, "ontranslationcomplete");
        if (name != OSK_SCR_NONE) osk_script_send_event(qs->vm, osk_script_obj(ref, 0), name, NULL, 0);
    }
}

/* ---- who sees what: RegisterForLOS(viewer, target): OnGainLOS / OnLostLOS ---- */
static int los_add(OskScriptCall *c, void *u, u8 once) {
    OskQuestSys *qs = QS(u);
    const u32 who = arg_of(qs, c, 0), what = arg_of(qs, c, 1);
    u32 at = OSK_Q_LOS;
    if (!who || !what) return done(c);
    for (u32 i = 0; i < OSK_Q_LOS; i++) {
        const int same = qs->los[i].self.v.u == c->self.v.u && qs->los[i].self.aux == c->self.aux && qs->los[i].what == what;
        if (qs->los[i].who && same) { at = i; break; }
        if (!qs->los[i].who && at == OSK_Q_LOS) at = i;
    }
    if (at == OSK_Q_LOS) return done(c);
    qs->los[at].self = c->self;
    qs->los[at].who = who;
    qs->los[at].what = what;
    qs->los[at].once = once; /* 1 gain, 2 loss */
    qs->los[at].sees = once == 2;
    return done(c);
}
static int n_los(OskScriptCall *c, void *u) { return los_add(c, u, 0); }
static int n_los_gain(OskScriptCall *c, void *u) { return los_add(c, u, 1); }
static int n_los_lost(OskScriptCall *c, void *u) { return los_add(c, u, 2); }
static int n_los_end(OskScriptCall *c, void *u) {
    OskQuestSys *qs = QS(u);
    const u32 what = arg_of(qs, c, 1);
    for (u32 i = 0; i < OSK_Q_LOS; i++)
        if (qs->los[i].self.v.u == c->self.v.u && qs->los[i].self.aux == c->self.aux && qs->los[i].what == what) qs->los[i].who = 0;
    return done(c);
}
#define LOS_FAR 3000.f
void osk_q_los_step(OskQuestSys *qs, f32 dt) {
    if ((qs->los_t -= dt) > 0.f) return;
    qs->los_t = 0.5f;
    for (u32 i = 0; i < OSK_Q_LOS; i++) {
        if (!qs->los[i].who) continue;
        f32 a[3], b[3];
        u32 wa = 0, wb = 0, ca = 0, cb = 0;
        int sees = !osk_quest_ref_disabled(qs, qs->los[i].what);
        if (sees && qs->wf.has_los) {
            int r = qs->wf.has_los(qs->wf.user, qs->los[i].who, qs->los[i].what);
            if (r >= 0) sees = r;
            else sees = osk_q_ref_loc(qs, qs->los[i].who, a, NULL, &wa, &ca) &&
                        osk_q_ref_loc(qs, qs->los[i].what, b, NULL, &wb, &cb) && wa == wb && ca == cb &&
                        (a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) + (a[2] - b[2]) * (a[2] - b[2]) < LOS_FAR * LOS_FAR;
        } else if (sees) {
            sees = osk_q_ref_loc(qs, qs->los[i].who, a, NULL, &wa, &ca) &&
                   osk_q_ref_loc(qs, qs->los[i].what, b, NULL, &wb, &cb) && wa == wb && ca == cb &&
                   (a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) + (a[2] - b[2]) * (a[2] - b[2]) < LOS_FAR * LOS_FAR;
        }
        if (sees == qs->los[i].sees) continue;
        qs->los[i].sees = (u8)sees;
        if (qs->los[i].once == (sees ? 2 : 1)) continue;
        const u32 name = osk_script_name(qs->vm, sees ? "ongainlos" : "onlostlos");
        const OskScriptValue v[2] = {osk_script_obj(qs->los[i].who, 0), osk_script_obj(qs->los[i].what, 0)};
        if (name != OSK_SCR_NONE) osk_script_send_event(qs->vm, qs->los[i].self, name, v, 2);
        if (qs->los[i].once) qs->los[i].who = 0;
    }
}

void osk_quest_set_talking(OskQuestSys *qs, u32 actor) { if (qs) qs->talking = actor; }

static const struct { const char *cls, *fn; OskScriptNativeFn f; } kMore[] = {
    {"Math", "sin", m_sin}, {"Math", "cos", m_cos}, {"Math", "tan", m_tan}, {"Math", "asin", m_asin}, {"Math", "acos", m_acos},
    {"Math", "atan", m_atan},
    {"Faction", "GetCrimeGold", fa_bounty}, {"Faction", "GetCrimeGoldNonViolent", fa_bounty_quiet},
    {"Faction", "GetCrimeGoldViolent", fa_bounty_violent}, {"Faction", "SetCrimeGold", fa_set_bounty},
    {"Faction", "SetCrimeGoldViolent", fa_set_bounty_violent}, {"Faction", "ModCrimeGold", fa_mod_bounty},
    {"Faction", "PlayerPayCrimeGold", fa_pay_bounty}, {"Faction", "SendPlayerToJail", fa_jail},
    {"Faction", "SetPlayerEnemy", fa_player_enemy},
    {"Actor", "GetCrimeFaction", a_crime_faction}, {"Actor", "SetCrimeFaction", a_set_crime_faction},
    {"Actor", "RemoveFromAllFactions", a_leave_factions}, {"ActorBase", "GetSex", ab_sex}, {"ActorBase", "IsUnique", ab_unique},
    {"Actor", "MoveToPackageLocation", a_to_package}, {"Actor", "EnableAI", a_enable_ai},
    {"Actor", "ResetHealthAndLimbs", a_heal}, {"ObjectReference", "ProcessTrapHit", r_trap_hit},
    {"Actor", "IsDetectedBy", a_detected}, {"Actor", "GetDialogueTarget", a_talks_to},
    {"ObjectReference", "IsInDialogueWithPlayer", r_in_dialogue}, {"ObjectReference", "GetCurrentScene", r_current_scene},
    {"ObjectReference", "Say", r_say}, {"ObjectReference", "CalculateEncounterLevel", r_player_level},
    {"ObjectReference", "Reset", r_reset}, {"ObjectReference", "MoveToNode", r_to_node},
    {"ObjectReference", "GetHeadingAngle", r_heading}, {"ObjectReference", "GetScale", r_scale},
    {"ObjectReference", "GetActorOwner", r_actor_owner}, {"ObjectReference", "GetFactionOwner", r_faction_owner},
    {"ObjectReference", "DropObject", r_drop}, {"ObjectReference", "IsFurnitureInUse", r_furniture_busy},
    {"ObjectReference", "AddToMap", r_to_map}, {"Cell", "SetPublic", c_public}, {"Game", "FastTravel", g_fast_travel},
    {"Game", "IsMovementControlsEnabled", g_can_move}, {"Game", "IsFightingControlsEnabled", g_can_fight},
    {"Location", "HasCommonParent", loc_common_parent},
    {"ObjectReference", "TranslateTo", r_slide}, {"ObjectReference", "SplineTranslateTo", r_slide_bend},
    {"ObjectReference", "StopTranslation", r_slide_stop},
    {"Form", "RegisterForLOS", n_los}, {"Form", "UnregisterForLOS", n_los_end}, {"Form", "RegisterForSingleLOSGain", n_los_gain},
    {"Form", "RegisterForSingleLOSLost", n_los_lost}, {"Alias", "RegisterForLOS", n_los}, {"Alias", "UnregisterForLOS", n_los_end},
    {"Alias", "RegisterForSingleLOSGain", n_los_gain}, {"Alias", "RegisterForSingleLOSLost", n_los_lost},
    {"ObjectReference", "WaitForAnimationEvent", anim_wait}, {"ObjectReference", "HasNode", yes},
    {"ObjectReference", "PlayImpactEffect", yes}, {"Actor", "PathToReference", yes}, {"Actor", "PlaySubGraphAnimation", nothing},
    {"Actor", "IsAllowedToFly", yes},
    /* seen or heard, or of things we have none of: nothing to do */
    {"Actor", "SetAlpha", nothing}, {"ObjectReference", "SetAnimationVariableFloat", nothing},
    {"ObjectReference", "SetAnimationVariableBool", nothing}, {"ObjectReference", "CreateDetectionEvent", nothing},
    {"Actor", "SetAlert", nothing}, {"ObjectReference", "SetNoFavorAllowed", nothing}, {"Actor", "SetDoingFavor", nothing},
    {"ObjectReference", "ApplyHavokImpulse", nothing}, {"Game", "EnableFastTravel", nothing},
    {"ObjectReference", "KnockAreaEffect", nothing}, {"Cell", "Reset", nothing}, {"Actor", "SetCriticalStage", nothing},
    {"Actor", "SetNotShowOnStealthMeter", nothing}, {"Actor", "SetVoiceRecoveryTime", nothing},
    {"Actor", "AttachAshPile", nothing}, {"Actor", "SetPlayerResistingArrest", nothing}, {"Actor", "SetNoBleedoutRecovery", nothing},
    {"ObjectReference", "SendStealAlarm", nothing}, {"Actor", "SendAssaultAlarm", nothing}, {"Actor", "AllowPCDialogue", nothing},
    {"Actor", "AllowBleedoutDialogue", nothing}, {"Actor", "SetAttackActorOnSight", nothing},
    {"ShaderParticleGeometry", "Apply", nothing}, {"ShaderParticleGeometry", "Remove", nothing},
    {"Actor", "DispelAllSpells", nothing}, {"Actor", "DispelSpell", nothing}, {"ObjectReference", "SetActorCause", nothing},
    {"Game", "SetPlayerReportCrime", nothing}, {"Sound", "SetInstanceVolume", nothing},
};

void osk_q_more_natives(OskQuestSys *qs) {
    u32 bound = 0;
    for (u32 i = 0; i < OSK_ARRAY_COUNT(kMore); i++)
        bound += osk_script_bind_native(qs->vm, kMore[i].cls, kMore[i].fn, kMore[i].f, qs) == OSK_OK;
    OSK_LOGI("quest: %u more natives", bound);
}
