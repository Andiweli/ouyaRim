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
    if (!a) return done(c);
    /* Clear dynamically added KV_FACTION entries as well as base NPC_ factions */
    for (u32 i = 0; i < qs->kv_cap; i++) {
        u32 fac = 0;
        if (qs->kv[i].kind && osk_q_kv_slot_ab(&qs->kv[i], KV_FACTION, a, &fac))
            qs->kv[i].val = 999u; /* rank -1: no member */
    }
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
    osk_q_set_restrained(QS(u), self_of(QS(u), c), !ab(c, 0, 1));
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

/* ---------------------------------------------------------------- Skyrim parity natives (bound after kMore) */
/* ---- math ---- */
static int m_d2r(OskScriptCall *c, void *u) { (void)u; return ret_f(c, af(c, 0, 0.f) / DEG); }
static int m_r2d(OskScriptCall *c, void *u) { (void)u; return ret_f(c, af(c, 0, 0.f) * DEG); }
static u32 au(const OskScriptCall *c, u32 i) { return (u32)ai(c, i, 0); }
static int m_lsh(OskScriptCall *c, void *u) { (void)u; const u32 n = au(c, 1); return ret_i(c, n >= 32 ? 0 : (s32)(au(c, 0) << n)); }
static int m_rsh(OskScriptCall *c, void *u) { (void)u; const u32 n = au(c, 1); return ret_i(c, n >= 32 ? 0 : (s32)(au(c, 0) >> n)); }
static int m_and(OskScriptCall *c, void *u) { (void)u; return ret_i(c, (s32)(au(c, 0) & au(c, 1))); }
static int m_or(OskScriptCall *c, void *u) { (void)u; return ret_i(c, (s32)(au(c, 0) | au(c, 1))); }
static int m_xor(OskScriptCall *c, void *u) { (void)u; return ret_i(c, (s32)(au(c, 0) ^ au(c, 1))); }
static int m_not(OskScriptCall *c, void *u) { (void)u; return ret_i(c, (s32)~au(c, 0)); }

/* ---- animation graph variables: what scripts set is what they read back (the graph itself is the game's) ---- */
static u32 *anim_var(OskQuestSys *qs, OskScriptCall *c, int create) {
    const u32 ref = self_of(qs, c);
    const char *name = c->argc ? osk_script_string_get(c->vm, c->args[0]) : "";
    return ref && name[0] ? osk_q_kv(qs, KV_ANIMVAR, ref, osk_rec_edid_hash(name), create) : NULL;
}
static int r_anim_get_f(OskScriptCall *c, void *u) {
    const u32 *k = anim_var(QS(u), c, 0);
    f32 f = 0.f;
    if (k) memcpy(&f, k, 4);
    return ret_f(c, f);
}
static int r_anim_get_i(OskScriptCall *c, void *u) {
    const u32 *k = anim_var(QS(u), c, 0);
    f32 f = 0.f;
    if (k) memcpy(&f, k, 4);
    return ret_i(c, (s32)f);
}
static int r_anim_get_b(OskScriptCall *c, void *u) {
    const u32 *k = anim_var(QS(u), c, 0);
    f32 f = 0.f;
    if (k) memcpy(&f, k, 4);
    return ret_b(c, f != 0.f);
}
static int r_anim_set(OskScriptCall *c, void *u) {
    u32 *k = anim_var(QS(u), c, 1);
    if (k) {
        const OskScriptValue v = c->argc > 1 ? c->args[1] : osk_script_float(0.f);
        const f32 f = v.type == OSK_SCR_T_FLOAT ? v.v.f : (f32)v.v.i;
        memcpy(k, &f, 4);
    }
    return done(c);
}

/* ---- WaitForAnimationEvent: the caller waits for the event (true), or gives up after a moment (false) ---- */
#define ANIM_WAITERS 16
#define ANIM_WAIT_S 1.f /* as before: the graphs that would send most events are not ours */
static struct { u32 stack, sender, name, loads; f32 left; } s_anim_wait[ANIM_WAITERS];
static int anim_wait_ev(OskScriptCall *c, void *u) {
    OskQuestSys *qs = QS(u);
    const u32 ref = self_of(qs, c);
    const char *name = c->argc ? osk_script_string_get(c->vm, c->args[0]) : "";
    for (u32 i = 0; ref && name[0] && i < ANIM_WAITERS; i++)
        if (!s_anim_wait[i].stack || s_anim_wait[i].loads != qs->q3.loads) {
            s_anim_wait[i].stack = c->stack;
            s_anim_wait[i].sender = ref;
            s_anim_wait[i].name = osk_rec_edid_hash(name);
            s_anim_wait[i].loads = qs->q3.loads; /* a load drops the waits (the VM completes the stacks itself) */
            s_anim_wait[i].left = ANIM_WAIT_S;
            return OSK_SCRIPT_LATENT;
        }
    return osk_script_call_wait(c, ANIM_WAIT_S); /* no room: a moment, as before */
}
void osk_q_anim_waiters(OskQuestSys *qs, u32 sender, const char *name) {
    const u32 h = name ? osk_rec_edid_hash(name) : 0;
    for (u32 i = 0; i < ANIM_WAITERS; i++) {
        if (!s_anim_wait[i].stack || s_anim_wait[i].loads != qs->q3.loads || s_anim_wait[i].sender != sender || s_anim_wait[i].name != h)
            continue;
        const u32 st = s_anim_wait[i].stack;
        s_anim_wait[i].stack = 0;
        osk_script_resume(qs->vm, st, osk_script_bool(1));
    }
}
static void anim_waiters_step(OskQuestSys *qs, f32 dt) {
    for (u32 i = 0; i < ANIM_WAITERS; i++) {
        if (!s_anim_wait[i].stack) continue;
        if (s_anim_wait[i].loads != qs->q3.loads) { s_anim_wait[i].stack = 0; continue; }
        if ((s_anim_wait[i].left -= dt) > 0.f) continue;
        const u32 st = s_anim_wait[i].stack;
        s_anim_wait[i].stack = 0;
        osk_script_resume(qs->vm, st, osk_script_bool(0));
    }
}

/* ---- Game.FindClosest* / FindRandom*: references in the player's space (loaded area) ---- */
enum { FIND_ACTOR = 0, FIND_BASE = 1, FIND_LIST = 2 };
static int find_match(OskQuestSys *qs, u32 ref, int what, u32 form, const u32 *list, u32 nlist) {
    if (!ref || osk_quest_ref_disabled(qs, ref)) return 0;
    if (what == FIND_ACTOR) return ref == OSK_PLAYER_REF || osk_q_form_type(qs, ref) == OSK_FOURCC('A', 'C', 'H', 'R');
    const u32 base = osk_q_ref_base(qs, ref);
    if (what == FIND_BASE) return base == form;
    for (u32 i = 0; i < nlist; i++) if (list[i] == base) return 1;
    return 0;
}
static u32 find_ref(OskQuestSys *qs, int what, u32 form, const f32 at[3], f32 radius, int random) {
    u32 nlist = 0;
    const u32 *list = what == FIND_LIST ? osk_q_flst_entries(qs, form, &nlist) : NULL;
    if (what == FIND_LIST && !list) return 0;
    u32 best = 0, seen = 0;
    f32 best_d2 = radius * radius;
    const u32 world = qs->player_world, cell = qs->player_cell;
#define FIND_TRY(ref)                                                                                              \
    do {                                                                                                           \
        f32 p_[3];                                                                                                 \
        u32 w_ = 0, c_ = 0;                                                                                        \
        if (!find_match(qs, (ref), what, form, list, nlist) || !osk_q_ref_loc(qs, (ref), p_, NULL, &w_, &c_)) break; \
        if (c_ != cell || (!c_ && w_ != world)) break;                                                             \
        const f32 dx_ = p_[0] - at[0], dy_ = p_[1] - at[1], dz_ = p_[2] - at[2], d2_ = dx_ * dx_ + dy_ * dy_ + dz_ * dz_; \
        if (d2_ > radius * radius) break;                                                                          \
        if (random) { /* reservoir: each one found as likely */                                                    \
            qs->rng = qs->rng * 1664525u + 1013904223u;                                                            \
            if ((qs->rng >> 8) % ++seen == 0) best = (ref);                                                        \
        } else if (d2_ <= best_d2) { best = (ref); best_d2 = d2_; }                                                \
    } while (0)
    FIND_TRY(OSK_PLAYER_REF);
    for (u32 i = 0; i < OSK_Q_AI_MAX; i++)
        if (qs->ai_ref[i] && qs->ai_ref[i] != OSK_PLAYER_REF) FIND_TRY(qs->ai_ref[i]);
    for (u32 i = 0; i < qs->ref_cap; i++) {
        u32 rf = qs->refs[i].form;
        if (!rf || rf == OSK_PLAYER_REF) continue;
        int tracked = 0;
        for (u32 k = 0; k < OSK_Q_AI_MAX && !tracked; k++) tracked = qs->ai_ref[k] == rf;
        if (!tracked) FIND_TRY(rf);
    }
    if (qs->t.refl) {
        const OskRecTableHeader *h = (const OskRecTableHeader *)qs->t.refl;
        const u32 *keys = (const u32 *)((const u8 *)qs->t.refl + h->keys_offset);
        const OskRecRefLoc *rows = (const OskRecRefLoc *)((const u8 *)qs->t.refl + h->rows_offset);
        for (u32 i = 0; i < h->count; i++) {
            if (rows[i].cell != cell || (!cell && rows[i].world != world)) continue; /* placed elsewhere (moved refs: their RefState) */
            if (what == FIND_ACTOR && !(rows[i].flags & OSK_REFL_ACTOR)) continue;
            if (keys[i] == OSK_PLAYER_REF || osk_q_ref(qs, keys[i], 0) != NULL) continue; /* already scanned above */
            int tracked = 0;
            for (u32 k = 0; what == FIND_ACTOR && k < OSK_Q_AI_MAX && !tracked; k++) tracked = qs->ai_ref[k] == keys[i];
            if (!tracked) FIND_TRY(keys[i]);
        }
    }
#undef FIND_TRY
    return best;
}
static int find_at(OskScriptCall *c, OskQuestSys *qs, int what, u32 first, int random, u32 form) {
    const f32 at[3] = {af(c, first, 0.f), af(c, first + 1, 0.f), af(c, first + 2, 0.f)};
    return ret_o(c, find_ref(qs, what, form, at, af(c, first + 3, 0.f), random));
}
static int find_from(OskScriptCall *c, OskQuestSys *qs, int what, u32 ref_arg, int random, u32 form) {
    f32 at[3];
    const u32 from = arg_of(qs, c, ref_arg);
    if (!from || !osk_q_ref_loc(qs, from, at, NULL, NULL, NULL)) return ret_o(c, 0);
    return ret_o(c, find_ref(qs, what, form, at, af(c, ref_arg + 1, 0.f), random));
}
static int g_closest_actor(OskScriptCall *c, void *u) { return find_at(c, QS(u), FIND_ACTOR, 0, 0, 0); }
static int g_random_actor(OskScriptCall *c, void *u) { return find_at(c, QS(u), FIND_ACTOR, 0, 1, 0); }
static int g_closest_actor_ref(OskScriptCall *c, void *u) { return find_from(c, QS(u), FIND_ACTOR, 0, 0, 0); }
static int g_random_actor_ref(OskScriptCall *c, void *u) { return find_from(c, QS(u), FIND_ACTOR, 0, 1, 0); }
static int g_closest_type(OskScriptCall *c, void *u) { return find_at(c, QS(u), FIND_BASE, 1, 0, arg_of(QS(u), c, 0)); }
static int g_random_type(OskScriptCall *c, void *u) { return find_at(c, QS(u), FIND_BASE, 1, 1, arg_of(QS(u), c, 0)); }
static int g_closest_type_ref(OskScriptCall *c, void *u) { return find_from(c, QS(u), FIND_BASE, 1, 0, arg_of(QS(u), c, 0)); }
static int g_random_type_ref(OskScriptCall *c, void *u) { return find_from(c, QS(u), FIND_BASE, 1, 1, arg_of(QS(u), c, 0)); }
static int g_closest_list(OskScriptCall *c, void *u) { return find_at(c, QS(u), FIND_LIST, 1, 0, arg_of(QS(u), c, 0)); }
static int g_random_list(OskScriptCall *c, void *u) { return find_at(c, QS(u), FIND_LIST, 1, 1, arg_of(QS(u), c, 0)); }
static int g_closest_list_ref(OskScriptCall *c, void *u) { return find_from(c, QS(u), FIND_LIST, 1, 0, arg_of(QS(u), c, 0)); }
static int g_random_list_ref(OskScriptCall *c, void *u) { return find_from(c, QS(u), FIND_LIST, 1, 1, arg_of(QS(u), c, 0)); }

/* ---- actors ---- */
static int a_cond(OskQuestSys *qs, u32 ref, u32 func) {
    f32 v = 0.f;
    return qs->wf.condition && qs->wf.condition(qs->wf.user, func, ref, 0, 0, &v) && v != 0.f;
}
static int a_sneaking(OskScriptCall *c, void *u) { return ret_b(c, a_cond(QS(u), self_of(QS(u), c), OSK_CF_IS_SNEAKING)); }
static int a_hostile_to(OskScriptCall *c, void *u) {
    OskQuestSys *qs = QS(u);
    const u32 a = self_of(qs, c), b = arg_of(qs, c, 0);
    if (!a || !b) return ret_b(c, 0);
    if (b == OSK_PLAYER_REF) return ret_b(c, osk_quest_actor_hostile(qs, a));
    if (a == OSK_PLAYER_REF) return ret_b(c, osk_quest_actor_hostile(qs, b));
    return ret_b(c, osk_quest_actors_hostile(qs, a, 0, b, 0) || osk_q_actor_relation(qs, a, b) == 1);
}
static int a_is_guard(OskScriptCall *c, void *u) { return ret_b(c, osk_q_faction_rank(QS(u), self_of(QS(u), c), 0x86EEEu) >= 0); }
static u32 equipped_of_type(OskQuestSys *qs, u32 actor, u32 type, int left_hand) {
    if (!actor) return 0;
    if (type == OSK_FOURCC('W', 'E', 'A', 'P') && qs->itf.equipped_weapon) {
        u32 w = qs->itf.equipped_weapon(qs->itf.user, actor, left_hand);
        if (w) return w;
    }
    for (u32 i = 0; i < qs->kv_cap; i++) {
        u32 item = 0;
        if (!qs->kv[i].kind || !osk_q_kv_slot_ab(&qs->kv[i], KV_EQUIP, actor, &item) || !item || !qs->kv[i].val) continue;
        if (osk_q_form_type(qs, item) != type) continue;
        if (qs->itf.equipped && qs->itf.equipped(qs->itf.user, actor, item) == 0) continue;
        return item;
    }
    /* Player (or hook-backed actor): check real equipped inventory when equipped via UI (not in KV_EQUIP) */
    if (qs->itf.equipped) {
        if (type == OSK_FOURCC('W', 'E', 'A', 'P') && qs->itf.equipped_type) {
            int et = qs->itf.equipped_type(qs->itf.user, actor, left_hand ? 0 : 1);
            if (et == 0 || et == 9 || et == 10 || et == 11) return 0; /* fists / spell / shield / torch */
        }
        if (qs->t.fdir) {
            const OskRecTableHeader *h = (const OskRecTableHeader *)qs->t.fdir;
            const u32 *keys = (const u32 *)((const u8 *)qs->t.fdir + h->keys_offset);
            const u32 *rows = (const u32 *)((const u8 *)qs->t.fdir + h->rows_offset);
            for (u32 i = 0; i < h->count; i++) {
                if (rows[i] != type) continue;
                if (qs->itf.equipped(qs->itf.user, actor, keys[i]) > 0) return keys[i];
            }
        }
        for (u32 i = 0; i < qs->kv_cap; i++) {
            u32 item = 0;
            if (!qs->kv[i].kind || !osk_q_kv_slot_ab(&qs->kv[i], KV_ITEM, actor, &item) || !item) continue;
            if ((!qs->t.fdir || osk_q_form_type(qs, item) == type) && qs->itf.equipped(qs->itf.user, actor, item) > 0)
                return item;
        }
    }
    return 0;
}
static int a_eq_weapon(OskScriptCall *c, void *u) {
    return ret_o(c, equipped_of_type(QS(u), self_of(QS(u), c), OSK_FOURCC('W', 'E', 'A', 'P'), ab(c, 0, 0)));
}
static int a_eq_spell(OskScriptCall *c, void *u) { /* GetEquippedSpell(source 0 left, 1 right, 2 other, 3 instant) */
    const u32 *k = osk_q_kv(QS(u), KV_EQSPELL, self_of(QS(u), c), (u32)ai(c, 0, 0) + 1u, 0);
    return ret_o(c, k ? *k : 0);
}
static int a_equip_spell(OskScriptCall *c, void *u) {
    OskQuestSys *qs = QS(u);
    const u32 a = self_of(qs, c), sp = arg_of(qs, c, 0);
    u32 *k = a ? osk_q_kv(qs, KV_EQSPELL, a, (u32)ai(c, 1, 0) + 1u, 1) : NULL;
    if (k) *k = sp;
    return done(c);
}
static int a_unequip_spell(OskScriptCall *c, void *u) {
    OskQuestSys *qs = QS(u);
    const u32 a = self_of(qs, c), sp = arg_of(qs, c, 0), src = (u32)ai(c, 1, 0) + 1u;
    const u32 *k = a ? osk_q_kv(qs, KV_EQSPELL, a, src, 0) : NULL;
    if (k && (!sp || *k == sp)) osk_q_kv_remove(qs, KV_EQSPELL, a, src);
    return done(c);
}
static int a_set_race(OskScriptCall *c, void *u) { /* SetRace(race): None = back to its own; OnRaceSwitchComplete */
    OskQuestSys *qs = QS(u);
    const u32 a = self_of(qs, c), race = arg_of(qs, c, 0);
    if (!a) return done(c);
    if (race) {
        u32 *k = osk_q_kv(qs, KV_RACE, a, 0, 1);
        if (k) *k = race;
    } else osk_q_kv_remove(qs, KV_RACE, a, 0);
    const u32 name = osk_script_name(qs->vm, "onraceswitchcomplete");
    if (name != OSK_SCR_NONE) osk_q_ref_event(qs, a, name, NULL, 0);
    return done(c);
}
static int sc_action_done(OskScriptCall *c, void *u) {
    OskQuestSys *qs = QS(u);
    const u32 sc = c->self.type == OSK_SCR_T_OBJECT ? c->self.v.u : 0;
    return ret_b(c, sc && osk_quest_scene_action_done(qs, sc, (u32)ai(c, 0, 0)));
}
static int fa_pay_bounty_ex(OskScriptCall *c, void *u) { /* PlayerPayCrimeGold(abRemoveStolenItems = true, abGoToJail = true) */
    OskQuestSys *qs = QS(u);
    const u32 f = self_of(qs, c);
    fa_pay_bounty(c, u);
    /* stolen items are not told apart from the rest here: abRemoveStolenItems takes nothing */
    if (ab(c, 1, 1)) {
        const OskRecFact *r = qs->t.fact ? (const OskRecFact *)osk_rec_find(qs->t.fact, f) : NULL;
        if (r) place_at(qs, OSK_PLAYER_REF, r->jail_marker);
    }
    return done(c);
}
/* ---- weather: what scripts forced (the sky itself is the game's) ---- */
static int w_current(OskScriptCall *c, void *u) {
    const u32 *k = osk_q_kv(QS(u), KV_GLOBAL_EXTRA, 0, WEATHER_KEY, 0);
    return ret_o(c, k ? *k : 0);
}
static int w_note(OskScriptCall *c, void *u, int on) {
    OskQuestSys *qs = QS(u);
    const u32 w = c->self.type == OSK_SCR_T_OBJECT ? c->self.v.u : 0;
    if (on && w) {
        u32 *k = osk_q_kv(qs, KV_GLOBAL_EXTRA, 0, WEATHER_KEY, 1);
        if (k) *k = w;
    } else if (!on) osk_q_kv_remove(qs, KV_GLOBAL_EXTRA, 0, WEATHER_KEY);
    return OSK_SCRIPT_DONE;
}
static int w_classification(OskScriptCall *c, void *u) { (void)u; return ret_i(c, -1); } /* no WTHR data: none */
static int n_tracked_on(OskScriptCall *c, void *u) { osk_q_tracked_register(QS(u), c->self, 1); return done(c); }
static int n_tracked_off(OskScriptCall *c, void *u) { osk_q_tracked_register(QS(u), c->self, 0); return done(c); }

static const struct { const char *cls, *fn; OskScriptNativeFn f; } kParity[] = {
    {"Math", "DegreesToRadians", m_d2r}, {"Math", "RadiansToDegrees", m_r2d}, {"Math", "LeftShift", m_lsh},
    {"Math", "RightShift", m_rsh}, {"Math", "LogicalAnd", m_and}, {"Math", "LogicalOr", m_or}, {"Math", "LogicalXor", m_xor},
    {"Math", "LogicalNot", m_not},
    {"ObjectReference", "GetAnimationVariableFloat", r_anim_get_f}, {"ObjectReference", "GetAnimationVariableInt", r_anim_get_i},
    {"ObjectReference", "GetAnimationVariableBool", r_anim_get_b}, {"ObjectReference", "SetAnimationVariableFloat", r_anim_set},
    {"ObjectReference", "SetAnimationVariableInt", r_anim_set}, {"ObjectReference", "SetAnimationVariableBool", r_anim_set},
    {"ObjectReference", "WaitForAnimationEvent", anim_wait_ev},
    {"Game", "FindClosestActor", g_closest_actor}, {"Game", "FindRandomActor", g_random_actor},
    {"Game", "FindClosestActorFromRef", g_closest_actor_ref}, {"Game", "FindRandomActorFromRef", g_random_actor_ref},
    {"Game", "FindClosestReferenceOfType", g_closest_type}, {"Game", "FindRandomReferenceOfType", g_random_type},
    {"Game", "FindClosestReferenceOfTypeFromRef", g_closest_type_ref}, {"Game", "FindRandomReferenceOfTypeFromRef", g_random_type_ref},
    {"Game", "FindClosestReferenceOfAnyTypeInList", g_closest_list}, {"Game", "FindRandomReferenceOfAnyTypeInList", g_random_list},
    {"Game", "FindClosestReferenceOfAnyTypeInListFromRef", g_closest_list_ref},
    {"Game", "FindRandomReferenceOfAnyTypeInListFromRef", g_random_list_ref},
    {"Actor", "IsSneaking", a_sneaking}, {"Actor", "IsHostileToActor", a_hostile_to}, {"Actor", "IsGuard", a_is_guard},
    {"Actor", "GetEquippedWeapon", a_eq_weapon}, {"Actor", "GetEquippedSpell", a_eq_spell}, {"Actor", "EquipSpell", a_equip_spell},
    {"Actor", "UnequipSpell", a_unequip_spell}, {"Actor", "SetRace", a_set_race},
    {"Scene", "IsActionComplete", sc_action_done}, {"Faction", "PlayerPayCrimeGold", fa_pay_bounty_ex},
    {"Weather", "GetCurrentWeather", w_current}, {"Weather", "GetClassification", w_classification},
    {"Form", "RegisterForTrackedStatsEvent", n_tracked_on}, {"Form", "UnregisterForTrackedStatsEvent", n_tracked_off},
    {"Alias", "RegisterForTrackedStatsEvent", n_tracked_on}, {"Alias", "UnregisterForTrackedStatsEvent", n_tracked_off},
    {"ActiveMagicEffect", "RegisterForTrackedStatsEvent", n_tracked_on},
    {"ActiveMagicEffect", "UnregisterForTrackedStatsEvent", n_tracked_off},
};
/* Weather.ForceActive / SetActive / ReleaseOverride also remember the weather for GetCurrentWeather */
void osk_q_weather_note(OskQuestSys *qs, OskScriptCall *c, int mode) { (void)w_note(c, qs, mode != 0); }
void osk_q_more_step(OskQuestSys *qs, f32 dt) { anim_waiters_step(qs, dt); }

void osk_q_more_natives(OskQuestSys *qs) {
    u32 bound = 0;
    for (u32 i = 0; i < OSK_ARRAY_COUNT(kMore); i++)
        bound += osk_script_bind_native(qs->vm, kMore[i].cls, kMore[i].fn, kMore[i].f, qs) == OSK_OK;
    for (u32 i = 0; i < OSK_ARRAY_COUNT(kParity); i++)
        bound += osk_script_bind_native(qs->vm, kParity[i].cls, kParity[i].fn, kParity[i].f, qs) == OSK_OK;
    OSK_LOGI("quest: %u more natives", bound);
}
