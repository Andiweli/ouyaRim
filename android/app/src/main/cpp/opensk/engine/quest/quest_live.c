/* What is going on with references at the moment (OskQuestSys.live): doors on their way, people knocked down, bumped into,
 * struck, under arrest, where they should not be; and who comes upon a body. The condition functions and natives that ask
 * for it read it here; the game tells what only it knows (quest.h, "live state"). */
#include "quest/quest_internal.h"

#include <osk/records_door.h>

#include <math.h>
#include <string.h>

#define KNOCK_S 2.f    /* [ASSUMED] how long somebody lies there when the game says nothing */
#define GET_UP_S 1.f   /* [ASSUMED] */
#define BODY_LOOK_S 1.f
#define BODY_SEEN 1024.f /* [ASSUMED] how near a body is noticed */

QLive *osk_q_live(OskQuestSys *qs, u32 ref, int kind) {
    for (u32 i = 0; ref && i < qs->nlive; i++)
        if (qs->live[i].ref == ref && qs->live[i].kind == (u32)kind && qs->live[i].until > qs->fx_clock) return &qs->live[i];
    return NULL;
}
QLive *osk_q_live_set(OskQuestSys *qs, u32 ref, int kind, f32 seconds) {
    if (!qs || !ref) return NULL;
    u32 at = 0;
    while (at < qs->nlive && !(qs->live[at].ref == ref && qs->live[at].kind == (u32)kind)) at++;
    if (at == qs->nlive) {
        if (qs->nlive < OSK_Q_LIVE) qs->nlive++;
        else {
            at = 0;
            for (u32 i = 1; i < qs->nlive; i++) if (qs->live[i].until < qs->live[at].until) at = i;
        }
        memset(&qs->live[at], 0, sizeof qs->live[at]);
        qs->live[at].ref = ref;
        qs->live[at].kind = (u32)kind;
    }
    qs->live[at].until = seconds >= OSK_Q_LIVE_STAYS ? OSK_Q_LIVE_STAYS : qs->fx_clock + seconds;
    return &qs->live[at];
}
void osk_q_live_clear(OskQuestSys *qs, u32 ref, int kind) {
    for (u32 i = 0; i < qs->nlive;) {
        if (qs->live[i].ref == ref && (!kind || qs->live[i].kind == (u32)kind)) qs->live[i] = qs->live[--qs->nlive];
        else i++;
    }
}

/* ---- doors ---- */
int osk_quest_door_state(const OskQuestSys *qs, u32 ref) {
    if (!qs || !ref || ref == OSK_PLAYER_REF) return OSK_QDOOR_NONE;
    const QLive *l = osk_q_live((OskQuestSys *)qs, ref, OSK_QLIVE_DOOR);
    if (l) return (int)l->v;
    const u32 base = osk_q_ref_base(qs, ref), type = osk_q_fdir(qs, base); /* what does not open has no such state */
    if (type && type != OSK_FOURCC('D', 'O', 'O', 'R') && !(qs->t.dran && osk_rec_find(qs->t.dran, base))) return OSK_QDOOR_NONE;
    return osk_quest_door_open(qs, ref) ? OSK_QDOOR_OPEN : OSK_QDOOR_CLOSED;
}
/* It starts to open or shut now: its record says how long it takes. One nobody sees is there at once. */
void osk_q_live_door(OskQuestSys *qs, u32 ref, int open) {
    const u32 base = qs->t.dran && osk_q_ref_loaded(qs, ref) ? osk_q_ref_base(qs, ref) : 0;
    const OskRecDoorAnim *a = base ? (const OskRecDoorAnim *)osk_rec_find(qs->t.dran, base) : NULL;
    const f32 s = a ? (open ? a->open_s : a->close_s) : 0.f;
    if (s <= 0.f) { osk_q_live_clear(qs, ref, OSK_QLIVE_DOOR); return; }
    QLive *l = osk_q_live_set(qs, ref, OSK_QLIVE_DOOR, s);
    if (l) l->v = open ? OSK_QDOOR_OPENING : OSK_QDOOR_CLOSING;
}

/* ---- people ---- */
void osk_quest_actor_knocked(OskQuestSys *qs, u32 actor, int state, f32 seconds) {
    if (!qs || !actor) return;
    if (state == OSK_QKNOCK_NORMAL) { osk_q_live_clear(qs, actor, OSK_QLIVE_KNOCK); return; }
    QLive *l = osk_q_live_set(qs, actor, OSK_QLIVE_KNOCK, seconds > 0.f ? seconds : KNOCK_S);
    if (l) l->v = (f32)state;
}
int osk_q_knock_state(OskQuestSys *qs, u32 actor) {
    f32 v = 0.f;
    if (qs->cb.query && qs->cb.query(qs->cb.user, OSK_QASK_KNOCK_STATE, actor, 0, 0, NULL, &v)) return (int)v;
    const QLive *l = osk_q_live(qs, actor, OSK_QLIVE_KNOCK);
    return l ? (int)l->v : OSK_QKNOCK_NORMAL;
}
void osk_q_live_knock_area(OskQuestSys *qs, u32 from, f32 radius) { /* ObjectReference.KnockAreaEffect */
    f32 p[3], q[3];
    u32 w = 0, c = 0, w2 = 0, c2 = 0;
    if (!from || radius <= 0.f || !osk_q_ref_loc(qs, from, p, NULL, &w, &c)) return;
    for (u32 i = 0; i < OSK_Q_AI_MAX; i++) {
        const u32 a = qs->ai_ref[i];
        if (!a || a == from || osk_q_ref_dead(qs, a) || !osk_q_ref_loaded(qs, a) || !osk_q_ref_loc(qs, a, q, NULL, &w2, &c2) || c2 != c || (!c && w2 != w)) continue;
        const f32 dx = p[0] - q[0], dy = p[1] - q[1], dz = p[2] - q[2];
        if (dx * dx + dy * dy + dz * dz <= radius * radius) osk_quest_actor_knocked(qs, a, OSK_QKNOCK_EXPLODE, 0.f);
    }
}
void osk_quest_actor_bumped(OskQuestSys *qs, u32 actor, u32 by, int small, f32 direction) {
    QLive *l = osk_q_live_set(qs, actor, OSK_QLIVE_BUMP, 5.f); /* [ASSUMED] long enough for what they say to it */
    if (!l) return;
    l->a = by;
    l->b = small != 0;
    l->v = direction;
}
void osk_quest_actor_bump_noted(OskQuestSys *qs, u32 actor, u32 by) {
    if (qs && !osk_q_live(qs, actor, OSK_QLIVE_BUMP)) osk_quest_actor_bumped(qs, actor, by, 1, 0.f);
}
void osk_quest_actor_motion(OskQuestSys *qs, u32 actor, u32 motion) {
    if (!qs || !actor) return;
    if (!motion) { osk_q_live_clear(qs, actor, OSK_QLIVE_MOTION); return; }
    QLive *l = osk_q_live_set(qs, actor, OSK_QLIVE_MOTION, OSK_Q_LIVE_STAYS);
    if (l) l->b = motion;
}
/* One blow: until the fight is over (osk_q_combat_over) the victim remembers the last, and how many came from friends. */
void osk_q_live_hit(OskQuestSys *qs, u32 victim, u32 aggressor, u32 source, u32 flags) {
    if (!victim || !aggressor || victim == aggressor) return;
    QLive *l = osk_q_live_set(qs, victim, OSK_QLIVE_HIT, OSK_Q_LIVE_STAYS);
    if (!l) return;
    l->a = aggressor;
    l->b = flags;
    l->src = source;
    const u32 *mate = osk_q_kv(qs, KV_TEAMMATE, aggressor == OSK_PLAYER_REF ? victim : aggressor, 0, 0);
    const int friendly = (mate && *mate && (aggressor == OSK_PLAYER_REF || victim == OSK_PLAYER_REF)) || osk_q_actor_relation(qs, victim, aggressor) >= 2;
    if (friendly && (l = osk_q_live_set(qs, victim, OSK_QLIVE_FRIEND_HIT, OSK_Q_LIVE_STAYS)) != NULL) l->v += 1.f;
}
/* [ASSUMED] as long as the shouting lasts: the game runs its "alarm" package for it */
#define ALARM_S 10.f
void osk_q_live_alarm(OskQuestSys *qs, u32 who, u32 criminal) {
    QLive *l = who && who != OSK_PLAYER_REF ? osk_q_live_set(qs, who, OSK_QLIVE_ALARMED, ALARM_S) : NULL;
    if (l) l->a = criminal;
}
void osk_quest_set_alarmed(OskQuestSys *qs, u32 actor, u32 criminal) {
    if (qs) osk_q_live_alarm(qs, actor, criminal);
}
#define WARN_S 60.f /* [ASSUMED] a warning older than that is forgotten */
int osk_quest_trespass_level(OskQuestSys *qs, u32 warner) {
    const QLive *l = qs ? osk_q_live(qs, warner, OSK_QLIVE_WARNS) : NULL;
    return l ? (int)l->v : -1;
}
void osk_quest_trespass_warned(OskQuestSys *qs, u32 warner, u32 who) {
    if (!qs || !warner || !who) return;
    const QLive *had = osk_q_live(qs, warner, OSK_QLIVE_WARNS);
    const f32 level = had && had->a == who ? (had->v < 2.f ? had->v + 1.f : 2.f) : 0.f;
    QLive *l = osk_q_live_set(qs, warner, OSK_QLIVE_WARNS, WARN_S);
    if (l) { l->a = who; l->v = level; }
    u32 cell = 0;
    osk_q_ref_loc(qs, who, NULL, NULL, NULL, &cell);
    l = osk_q_live_set(qs, who, OSK_QLIVE_TRESPASS, OSK_Q_LIVE_STAYS); /* while they stay (IsTrespassing) */
    if (l) l->a = cell;
}
void osk_q_live_reported(OskQuestSys *qs, u32 victim, u32 trespasser) { /* no more warnings: they call the guards */
    osk_quest_trespass_warned(qs, victim, trespasser);
    QLive *l = victim ? osk_q_live(qs, victim, OSK_QLIVE_WARNS) : NULL;
    if (l) l->v = 2.f;
    osk_q_live_alarm(qs, victim, trespasser);
}
void osk_q_live_combat_over(OskQuestSys *qs, u32 actor) {
    osk_q_live_clear(qs, actor, OSK_QLIVE_HIT);
    osk_q_live_clear(qs, actor, OSK_QLIVE_FRIEND_HIT);
}

void osk_q_live_arrest_over(OskQuestSys *qs, u32 who) { /* the guard's, or the prisoner's */
    for (u32 i = 0; i < qs->nlive;) {
        if (qs->live[i].kind == OSK_QLIVE_ARRESTING && (qs->live[i].ref == who || qs->live[i].a == who)) qs->live[i] = qs->live[--qs->nlive];
        else i++;
    }
}

/* ---- 'DEAD': somebody comes upon a body ---- */
static void look_for_bodies(OskQuestSys *qs) {
    for (u32 i = 0; i < qs->nlive;) {
        const QLive body = qs->live[i];
        if (body.kind != OSK_QLIVE_BODY) { i++; continue; }
        if (!osk_q_ref_dead(qs, body.ref) || osk_quest_ref_disabled(qs, body.ref)) { osk_q_live_clear(qs, body.ref, OSK_QLIVE_BODY); continue; }
        f32 p[3], q[3];
        u32 w = 0, c = 0, w2 = 0, c2 = 0, finder = 0;
        if (!osk_q_ref_loaded(qs, body.ref) || !osk_q_ref_loc(qs, body.ref, p, NULL, &w, &c)) { i++; continue; }
        for (u32 k = 0; k < OSK_Q_AI_MAX && !finder; k++) {
            const u32 a = qs->ai_ref[k];
            if (!a || a == body.ref || a == body.a || osk_q_ref_dead(qs, a) || osk_quest_ref_disabled(qs, a) || !osk_q_ref_loaded(qs, a)) continue;
            if (!osk_q_ref_loc(qs, a, q, NULL, &w2, &c2) || c2 != c || (!c && w2 != w)) continue;
            const f32 dx = p[0] - q[0], dy = p[1] - q[1], dz = p[2] - q[2];
            if (dx * dx + dy * dy + dz * dz > BODY_SEEN * BODY_SEEN) continue;
            const u32 *fight = osk_q_kv(qs, KV_COMBAT, a, 0, 0); /* not while they fight for their own life */
            if ((!fight || !*fight) && osk_q_los(qs, a, body.ref)) finder = a;
        }
        if (!finder) { i++; continue; }
        osk_q_live_clear(qs, body.ref, OSK_QLIVE_BODY);
        osk_quest_story_dead_body(qs, finder, body.ref);
    }
}
void osk_q_live_step(OskQuestSys *qs, f32 dt) {
    qs->last_dt = dt;
    if (dt > 0.f) { /* the player's speed, and whether a door just took them somewhere else */
        const int same = qs->player_seen && qs->player_was_cell == qs->player_cell && (qs->player_cell || qs->player_was_world == qs->player_world);
        f32 d2 = 0.f;
        for (int i = 0; i < 3; i++) {
            const f32 d = qs->player_pos[i] - qs->player_was[i];
            d2 += d * d;
            qs->player_vel[i] = d / dt;
            qs->player_was[i] = qs->player_pos[i];
        }
        if (!same || d2 > 512.f * 512.f) memset(qs->player_vel, 0, sizeof qs->player_vel); /* that was no walk */
        qs->player_new_space = qs->player_seen && !same;
        qs->player_was_world = qs->player_world;
        qs->player_was_cell = qs->player_cell;
        qs->player_seen = 1;
    }
    for (u32 i = 0; i < qs->nlive;) {
        QLive *l = &qs->live[i];
        if (l->until > qs->fx_clock) { i++; continue; }
        if (l->kind == OSK_QLIVE_KNOCK && l->v != OSK_QKNOCK_GET_UP && !osk_q_ref_dead(qs, l->ref)) {
            l->v = OSK_QKNOCK_GET_UP;
            l->until = qs->fx_clock + GET_UP_S;
            i++;
            continue;
        }
        *l = qs->live[--qs->nlive];
    }
    if ((qs->body_t += dt) < BODY_LOOK_S) return;
    qs->body_t = 0.f;
    look_for_bodies(qs);
}
