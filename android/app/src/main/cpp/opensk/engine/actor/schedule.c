/* engine/actor/schedule: see schedule.h. Owner: Agent F4. */
#include "actor/schedule.h"
#include "core/log.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

/* The calendar date the PSDT month / date filters are matched against (osk_sched_set_date); unknown = not filtered. */
static int s_month = -1, s_date = 0;
void osk_sched_set_date(int month, int date) {
    s_month = month >= 0 && month <= 11 ? month : -1;
    s_date = date >= 1 && date <= 31 ? date : 0;
}

int osk_sched_window_active(const OskRecPackage *p, f32 hour, int dow) {
    /* PSDT month (-1 any) and date (0 any): a festival / once-a-month package runs only then */
    if (p->month >= 0 && s_month >= 0 && p->month != s_month) return 0;
    if (p->date != 0 && s_date > 0 && p->date != s_date) return 0;
    if (p->day_of_week >= 0 && dow >= 0) {
        int d = p->day_of_week, ok;
        switch (d) {
        case 7: ok = dow >= 1 && dow <= 5; break;                      /* weekdays */
        case 8: ok = dow == 0 || dow == 6; break;                      /* weekends */
        case 9: ok = dow == 1 || dow == 3 || dow == 5; break;          /* M/W/F */
        case 10: ok = dow == 2 || dow == 4; break;                     /* T/Th */
        default: ok = d == dow; break;
        }
        if (!ok) return 0;
    }
    if (p->hour < 0) return 1;
    f32 start = (f32)p->hour + (p->minute > 0 ? (f32)p->minute / 60.f : 0.f);
    /* duration 0 = open-ended ("until something else wins", as Skyrim's packages): from the start hour to the end of
     * that day, not a single hour (a 0-length package used to drop out an hour after it began) */
    if (p->duration <= 0) return hour >= start && hour < 24.f;
    f32 len = (f32)p->duration / 60.f;
    if (len >= 24.f) return 1;
    f32 rel = hour - start;
    while (rel < 0.f) rel += 24.f;
    while (rel >= 24.f) rel -= 24.f;
    return rel < len;
}

const OskRecPackage *osk_sched_package(const OskSchedTables *t, u32 form) {
    return t->pack ? (const OskRecPackage *)osk_rec_find(t->pack, form) : 0;
}

const OskRecSchedEntry *osk_sched_entry(const OskSchedTables *t, const OskRecActorSched *row, u32 i) {
    if (!row || i >= row->entries.count) return 0;
    return (const OskRecSchedEntry *)osk_rec_list(t->asch, row->entries, 8) + i;
}

static OskSchedHooks s_hooks;
static int s_hooks_on;

void osk_sched_set_hooks(const OskSchedHooks *h) {
    if (h) s_hooks = *h;
    else memset(&s_hooks, 0, sizeof s_hooks);
    s_hooks_on = s_hooks.cond || s_hooks.target;
}
const OskSchedHooks *osk_sched_hooks(void) { return s_hooks_on ? &s_hooks : 0; }
void osk_sched_set_cond_fn(int (*fn)(void *user, u32 pack_form, u32 actor_ref), void *user) {
    s_hooks.cond = fn;
    if (fn || !s_hooks.target) s_hooks.user = user;
    s_hooks_on = s_hooks.cond || s_hooks.target;
}

static int stay_proc(u8 pr) {
    return pr == OSK_PROC_SANDBOX || pr == OSK_PROC_WANDER || pr == OSK_PROC_WAIT || pr == OSK_PROC_EAT ||
           pr == OSK_PROC_SIT || pr == OSK_PROC_SLEEP || pr == OSK_PROC_IDLE_MARKER || pr == OSK_PROC_OTHER;
}

OskSimActivity osk_sched_activity_for_proc(u8 proc) {
    switch (proc) {
    case OSK_PROC_TRAVEL:
    case OSK_PROC_PATROL:
    case OSK_PROC_FOLLOW:
    case OSK_PROC_ESCORT:      return OSK_SIM_ACT_TRAVEL;
    case OSK_PROC_EAT:         return OSK_SIM_ACT_EAT;
    case OSK_PROC_SLEEP:       return OSK_SIM_ACT_SLEEP;
    case OSK_PROC_SIT:
    case OSK_PROC_IDLE_MARKER: return OSK_SIM_ACT_WORK;
    case OSK_PROC_SANDBOX:     return OSK_SIM_ACT_SANDBOX;
    case OSK_PROC_WANDER:      return OSK_SIM_ACT_WANDER;
    case OSK_PROC_OTHER:       return OSK_SIM_ACT_GUARD;
    case OSK_PROC_WAIT:        return OSK_SIM_ACT_WAIT;
    default:                   return OSK_SIM_ACT_NONE;
    }
}

OskProcessLevel osk_sched_classify_process_level(const OskSimActor *s, OskSchedLoc current, const f32 player_pos[3],
                                                 f32 high_radius) {
    if (!s) return OSK_PROC_LVL_LOW;
    if (s->slot) return OSK_PROC_LVL_HIGH;
    if (high_radius <= 0.f) high_radius = 6000.f;
    if (osk_sched_loc_eq(s->loc, current)) {
        if (current.cell != 0u) return OSK_PROC_LVL_MIDDLE_HIGH;
        if (!player_pos) return OSK_PROC_LVL_MIDDLE_HIGH;
        const f32 dx = s->pos[0] - player_pos[0], dy = s->pos[1] - player_pos[1];
        const f32 d2 = dx * dx + dy * dy;
        const f32 mh = high_radius * 1.5f;
        if (d2 <= mh * mh) return OSK_PROC_LVL_MIDDLE_HIGH;
        if (d2 <= 16384.f * 16384.f) return OSK_PROC_LVL_MIDDLE_LOW;
        return OSK_PROC_LVL_LOW;
    }
    return OSK_PROC_LVL_LOW;
}

void osk_sched_sim_set_respawn(OskSimActor *s, f32 hours_to_respawn) {
    if (!s) return;
    s->flags |= OSK_SIM_F_DEAD;
    s->respawn_hours = hours_to_respawn > 0.f ? hours_to_respawn : 240.f;
}

int osk_sched_sim_step_respawn(OskSimActor *s, f32 elapsed_hours) {
    if (!s || !(s->flags & OSK_SIM_F_DEAD)) return 0;
    if (s->respawn_hours <= 0.f) return 0; /* unique / no respawn armed */
    if (elapsed_hours > 0.f) s->respawn_hours -= elapsed_hours;
    if (s->respawn_hours <= 0.f) {
        s->respawn_hours = 0.f;
        s->flags &= (u8)~OSK_SIM_F_DEAD;
        return 1;
    }
    return 0;
}

/* Destination of a package through the target hook (alias / procedure-tree locations). */
static int hook_target(u32 pack, u32 ref, OskSchedLoc *loc, f32 pos[3]) {
    if (!s_hooks.target || !ref) return 0;
    OskSchedLoc l = {0, 0};
    f32 p[3] = {0, 0, 0};
    if (!s_hooks.target(s_hooks.user, pack, ref, &l, p)) return 0;
    if (!l.world && !l.cell) return 0;
    if (l.world) l.cell = 0;
    if (loc) *loc = l;
    if (pos) memcpy(pos, p, sizeof p);
    return 1;
}

int osk_sched_pick_ref(const OskSchedTables *t, const OskRecActorSched *row, f32 hour, int dow, u32 allow, u32 ref) {
    if (!row || !t->pack || !t->asch) return -1;
    const OskRecSchedEntry *e = (const OskRecSchedEntry *)osk_rec_list(t->asch, row->entries, 8);
    for (u32 i = 0; i < row->entries.count; i++) {
        const OskRecPackage *p = osk_sched_package(t, e[i].package);
        if (!p) continue;
        if (!osk_sched_window_active(p, hour, dow)) continue;
        const int cond_hook = s_hooks.cond && ref && (allow & OSK_SCHED_ALLOW_CONDITIONAL);
        if (p->flags & (OSK_PACKF_CONDITIONS | OSK_PACKF_COND_STATIC_FALSE)) {
            if (cond_hook) {
                /* issue #10: the conditions are evaluated now (a quest stage set since game start makes a "static false"
                 * one true); unknown = skipped */
                if (s_hooks.cond(s_hooks.user, e[i].package, ref) != 1) continue;
            } else {
                if (p->flags & OSK_PACKF_COND_STATIC_FALSE) continue;
                if (!(allow & OSK_SCHED_ALLOW_CONDITIONAL)) continue;
            }
        }
        const int need_dest = (p->flags & OSK_PACKF_ALIAS) || ((e[i].flags & OSK_SCHED_F_STAY) && !stay_proc(p->proc));
        if (need_dest) {
            /* alias locations and travel / carry / patrol whose destination lives in the procedure: runnable when the
             * target hook resolves them; an alias package that is a "do it here" activity runs where the actor is */
            const int here = (e[i].flags & OSK_SCHED_F_STAY) && stay_proc(p->proc);
            if (!here && !hook_target(e[i].package, ref, 0, 0)) continue;
        }
        return (int)i;
    }
    return -1;
}

int osk_sched_pick(const OskSchedTables *t, const OskRecActorSched *row, f32 hour, int dow, u32 allow) {
    return osk_sched_pick_ref(t, row, hour, dow, allow, 0);
}

int osk_sched_entry_dest(const OskSchedTables *t, const OskRecActorSched *row, u32 i, u32 ref, OskSchedLoc *loc, f32 pos[3]) {
    const OskRecSchedEntry *e = osk_sched_entry(t, row, i);
    if (!e) return 0;
    const OskRecPackage *p = osk_sched_package(t, e->package);
    if (p && ((p->flags & OSK_PACKF_ALIAS) || ((e->flags & OSK_SCHED_F_STAY) && !stay_proc(p->proc))) &&
        hook_target(e->package, ref, loc, pos))
        return 1;
    if (e->flags & OSK_SCHED_F_STAY) return 0;
    *loc = osk_sched_entry_loc(e);
    memcpy(pos, e->pos, 12);
    return 1;
}

f32 osk_sched_travel_hours(f32 dist, u32 doors) {
    if (dist < 0.f) dist = 0.f;
    const f32 secs = dist / OSK_SCHED_WALK_SPEED + (f32)doors * OSK_SCHED_DOOR_SECONDS;
    return secs * OSK_SCHED_TIMESCALE / 3600.f;
}

/* The location a door ref is in = where its partner leads. */
static int door_own_loc(const void *ador, const OskDoorLink *l, OskSchedLoc *out, const OskDoorLink **partner) {
    const OskDoorLink *p = (const OskDoorLink *)osk_rec_find(ador, l->dest_door_form_id);
    if (!p || (p->flags & OSK_DOORLINK_DEST_UNRESOLVED)) return 0;
    out->world = p->dest_world_form_id;
    out->cell = p->dest_world_form_id ? 0u : p->dest_cell_form_id;
    *partner = p;
    return 1;
}

/* Door rows of the 'ADOR' table. */
static const OskDoorLink *door_rows(const void *ador, u32 *n) {
    const OskRecTableHeader *h = (const OskRecTableHeader *)ador;
    *n = h->count;
    return (const OskDoorLink *)((const u8 *)ador + h->rows_offset);
}
static OskSchedLoc door_dest(const OskDoorLink *l) {
    OskSchedLoc d = {l->dest_world_form_id, l->dest_world_form_id ? 0u : l->dest_cell_form_id};
    return d;
}
/* Locations from which `to` is reachable through doors, by hop count (backwards search over the door links):
 * lv[k] = locations with a door into a location of lv[k - 1] (lv[0] = {to}). Small fixed sets: routing is rare. */
#define PRE_MAX 16
typedef struct PreSet { OskSchedLoc l[PRE_MAX]; u32 n; } PreSet;
static int pre_has(const PreSet *s, OskSchedLoc l) {
    for (u32 i = 0; i < s->n; i++) if (osk_sched_loc_eq(s->l[i], l)) return 1;
    return 0;
}
static void pre_levels(const void *ador, OskSchedLoc to, OskSchedLoc from, PreSet *lv, int levels) {
    u32 n;
    const OskDoorLink *rows = door_rows(ador, &n);
    lv[0].n = 1;
    lv[0].l[0] = to;
    for (int k = 1; k < levels; k++) {
        lv[k].n = 0;
        for (u32 i = 0; i < n && lv[k].n < PRE_MAX; i++) {
            const OskDoorLink *l = &rows[i];
            if (l->flags & OSK_DOORLINK_DEST_UNRESOLVED || !pre_has(&lv[k - 1], door_dest(l))) continue;
            OskSchedLoc own;
            const OskDoorLink *partner;
            if (!door_own_loc(ador, l, &own, &partner) || osk_sched_loc_eq(own, from)) continue;
            int seen = 0;
            for (int j = 0; j <= k && !seen; j++) seen = pre_has(&lv[j], own);
            if (!seen) lv[k].l[lv[k].n++] = own;
        }
    }
}

u32 osk_sched_route(const OskSchedTables *t, OskSchedLoc from, const f32 pos[3], OskSchedLoc to, f32 approach[3],
                    OskSchedLoc *next, f32 exit_pos[3], f32 *exit_heading) {
    if (!t->ador || osk_sched_loc_eq(from, to)) return 0;
    u32 n;
    const OskDoorLink *rows = door_rows(t->ador, &n);
    const OskDoorLink *best = 0, *best_partner = 0;
    int best_rank = 0;
    f32 best_d2 = 0.f;
    PreSet lv[3];
    lv[1].n = lv[2].n = 0;
    for (int pass = 0; pass < 2; pass++) {
        /* pass 0: direct doors and the interior -> exterior fallback; pass 1 (only when nothing leads straight there):
         * a door into a location from which `to` is reachable (issue #10: exterior -> interior A -> interior B) */
        if (pass == 1) {
            if (best_rank >= 4) break;
            pre_levels(t->ador, to, from, lv, 3);
            if (!lv[1].n) break;
        }
        for (u32 i = 0; i < n; i++) {
            const OskDoorLink *l = &rows[i];
            if (l->flags & OSK_DOORLINK_DEST_UNRESOLVED) continue;
            OskSchedLoc own;
            const OskDoorLink *partner;
            if (!door_own_loc(t->ador, l, &own, &partner) || !osk_sched_loc_eq(own, from)) continue;
            OskSchedLoc dst = door_dest(l);
            int rank;
            if (pass == 0) rank = osk_sched_loc_eq(dst, to) ? 4 : (from.cell && dst.world) ? 1 : 0;
            else rank = pre_has(&lv[1], dst) ? 3 : pre_has(&lv[2], dst) ? 2 : 0;
            if (!rank) continue;
            f32 dx = partner->dest_pos[0] - (pos ? pos[0] : 0.f), dy = partner->dest_pos[1] - (pos ? pos[1] : 0.f);
            f32 d2 = dx * dx + dy * dy;
            if (!best || rank > best_rank || (rank == best_rank && d2 < best_d2)) {
                best = l;
                best_partner = partner;
                best_rank = rank;
                best_d2 = d2;
            }
        }
    }
    if (!best) return 0;
    memcpy(approach, best_partner->dest_pos, 12);
    memcpy(exit_pos, best->dest_pos, 12);
    if (exit_heading) *exit_heading = best->dest_rot[2];
    *next = door_dest(best);
    return best->ref_form_id;
}

/* Road length from (loc, pos) to (to, to_pos) through door hops (straight lines between doors), and the hop count. */
static f32 road_length(const OskSchedTables *t, OskSchedLoc loc, const f32 pos[3], OskSchedLoc to, const f32 to_pos[3], u32 *doors) {
    f32 len = 0.f, at[3] = {pos[0], pos[1], pos[2]};
    *doors = 0;
    for (int hop = 0; hop < 4 && !osk_sched_loc_eq(loc, to); hop++) {
        f32 ap[3], ex[3], eh = 0.f;
        OskSchedLoc nx;
        if (!osk_sched_route(t, loc, at, to, ap, &nx, ex, &eh)) break;
        len += sqrtf((ap[0] - at[0]) * (ap[0] - at[0]) + (ap[1] - at[1]) * (ap[1] - at[1]));
        (*doors)++;
        loc = nx;
        memcpy(at, ex, sizeof at);
    }
    len += sqrtf((to_pos[0] - at[0]) * (to_pos[0] - at[0]) + (to_pos[1] - at[1]) * (to_pos[1] - at[1]));
    return len;
}

/* Arrive at (loc, pos): where the player is, at a visible spot, out of a door instead (or deferred). 1 = moved. */
static int sim_arrive(const OskSchedTables *t, OskSimActor *s, OskSchedLoc loc, const f32 dpos[3], OskSchedLoc current,
                      OskSchedVisibleFn visible, void *user) {
    f32 pos[3] = {dpos[0], dpos[1], dpos[2]}, heading = s->heading;
    if (osk_sched_loc_eq(loc, current) && !osk_sched_loc_eq(s->loc, current) && visible && visible(user, pos)) {
        /* Arriving where the player is, at a visible spot: come out of a door of this location instead (the loaded
         * actor then walks to the package location); without a door, wait until the spot is out of view. */
        f32 ap[3], ex[3], eh = heading;
        OskSchedLoc nx;
        OskSchedLoc from = s->loc;
        f32 fpos[3] = {s->pos[0], s->pos[1], s->pos[2]};
        int ok = 0;
        for (int hop = 0; hop < 3; hop++) {
            if (!osk_sched_route(t, from, fpos, current, ap, &nx, ex, &eh)) break;
            if (osk_sched_loc_eq(nx, current)) { ok = 1; break; }
            from = nx;
            memcpy(fpos, ex, sizeof fpos);
        }
        if (!ok) {
            s->flags |= OSK_SIM_F_DEFERRED;
            return 0;
        }
        memcpy(pos, ex, sizeof pos);
        heading = eh;
    }
    s->loc = loc;
    memcpy(s->pos, pos, sizeof pos);
    s->heading = heading;
    s->flags &= (u8)~(OSK_SIM_F_DEFERRED | OSK_SIM_F_TRAVEL);
    s->travel_left = 0.f;
    return 1;
}

int osk_sched_sim_step(const OskSchedTables *t, OskSimActor *s, f32 hour, int dow, u32 allow, OskSchedLoc current,
                       OskSchedVisibleFn visible, void *user) {
    if (s->slot) { s->last_hour = hour; return 0; }
    const int timed = (allow & OSK_SCHED_TRAVEL_TIME) != 0;
    f32 elapsed = 0.f;
    int jump = 1;
    if (timed && s->last_hour >= 0.f) {
        elapsed = hour - s->last_hour;
        while (elapsed < 0.f) elapsed += 24.f;
        jump = elapsed > 2.f; /* waited / slept / loaded: everyone is where they should be */
    }
    if (timed) s->last_hour = hour;
    int i = osk_sched_pick_ref(t, s->row, hour, dow, allow, s->ref);
    if (i < 0) return 0;
    OskSchedLoc dst;
    f32 dpos[3];
    s->entry = (s16)i;
    const OskRecSchedEntry *e = osk_sched_entry(t, s->row, (u32)i);
    const OskRecPackage *pkg = e ? osk_sched_package(t, e->package) : 0;
    const u8 next_act = (u8)osk_sched_activity_for_proc(pkg ? pkg->proc : OSK_PROC_NONE);
    if (!osk_sched_entry_dest(t, s->row, (u32)i, s->ref, &dst, dpos)) {
        s->flags &= (u8)~(OSK_SIM_F_DEFERRED | OSK_SIM_F_TRAVEL);
        s->travel_left = 0.f;
        s->road_hop = 0;
        if (s->activity != next_act) { s->activity = next_act; s->activity_hours = 0.f; }
        else if (elapsed > 0.f) s->activity_hours += elapsed;
        return 0;
    }
    f32 dx = dpos[0] - s->pos[0], dy = dpos[1] - s->pos[1];
    f32 r = e && e->radius < 256.f ? e->radius : 256.f;
    if (osk_sched_loc_eq(dst, s->loc) && dx * dx + dy * dy <= r * r) {
        s->flags &= (u8)~(OSK_SIM_F_DEFERRED | OSK_SIM_F_TRAVEL);
        s->travel_left = 0.f;
        s->road_hop = 0;
        if (s->activity != next_act) { s->activity = next_act; s->activity_hours = 0.f; }
        else if (elapsed > 0.f) s->activity_hours += elapsed;
        return 0;
    }
    if (!timed || jump) {
        s->road_hop = 0;
        s->activity = next_act;
        s->activity_hours = 0.f;
        return sim_arrive(t, s, dst, dpos, current, visible, user);
    }
    /* issue #10: walking time instead of appearing at the package location at once */
    if (!(s->flags & OSK_SIM_F_TRAVEL) || !osk_sched_loc_eq(s->to_loc, dst) || s->to_pos[0] != dpos[0] || s->to_pos[1] != dpos[1]) {
        u32 doors = 0;
        f32 len = road_length(t, s->loc, s->pos, dst, dpos, &doors);
        s->flags |= OSK_SIM_F_TRAVEL;
        s->travel_len = s->travel_left = osk_sched_travel_hours(len, doors);
        { static u32 watch = 1; /* OSK_AI_WATCH=<ref hex>: one actor's trips (logs) */
          if (watch == 1) { const char *e = getenv("OSK_AI_WATCH"); watch = e ? (u32)strtoul(e, NULL, 16) : 0; }
          if (watch && s->ref == watch) {
              f32 ap[3], ex[3], eh = 0.f;
              OskSchedLoc nx = {0};
              const u32 dr = osk_sched_route(t, s->loc, s->pos, dst, ap, &nx, ex, &eh);
              OSK_LOGI("sched: watch %08x trip %08x/%08x (%.0f %.0f) -> %08x/%08x (%.0f %.0f): %.0f units %u doors %.2f h, first door %08x to %08x/%08x",
                       (unsigned)s->ref, (unsigned)s->loc.world, (unsigned)s->loc.cell, (double)s->pos[0], (double)s->pos[1],
                       (unsigned)dst.world, (unsigned)dst.cell, (double)dpos[0], (double)dpos[1], (double)len, (unsigned)doors,
                       (double)s->travel_len, (unsigned)dr, (unsigned)nx.world, (unsigned)nx.cell);
          } }
        s->road_hop = 0;
        s->activity = OSK_SIM_ACT_TRAVEL;
        s->activity_hours = 0.f;
        memcpy(s->from, s->pos, sizeof s->from);
        s->to_loc = dst;
        memcpy(s->to_pos, dpos, sizeof s->to_pos);
    }
    s->travel_left -= elapsed;
    if (elapsed > 0.f) s->activity_hours += elapsed;
    if (s->travel_left > 0.f) {
        if (s->travel_len > 0.f) {
            const f32 k = 1.f - s->travel_left / s->travel_len;
            if (osk_sched_loc_eq(dst, s->loc)) {
                /* Cross-cell road travel waypoint progression in the same worldspace */
                for (int c = 0; c < 3; c++) s->pos[c] = s->from[c] + (dpos[c] - s->from[c]) * k;
                if (dx != 0.f || dy != 0.f) s->heading = atan2f(dx, dy);
                s->road_hop = (u16)(k * 16.f);
            } else if (k >= 0.35f && s->road_hop == 0u) {
                /* Cross-location travel: advance one intermediate ADOR door hop mid-journey */
                f32 ap[3], ex[3], eh = s->heading;
                OskSchedLoc nx;
                if (osk_sched_route(t, s->loc, s->pos, dst, ap, &nx, ex, &eh) && !osk_sched_loc_eq(nx, dst)) {
                    s->loc = nx;
                    memcpy(s->pos, ex, sizeof s->pos);
                    memcpy(s->from, ex, sizeof s->from);
                    s->heading = eh;
                    s->road_hop = 1u;
                }
            }
        }
        return 0;
    }
    s->road_hop = 0;
    s->activity = next_act;
    s->activity_hours = 0.f;
    return sim_arrive(t, s, dst, dpos, current, visible, user);
}

u32 osk_sched_sim_tick_batch(const OskSchedTables *t, OskSimActor *sims, u32 count, OskSchedBatchState *batch,
                             f32 hour, int day_of_week, f32 game_hours, u32 allow, OskSchedLoc current,
                             const f32 player_pos[3], f32 high_radius, u32 max_slice, OskSchedVisibleFn visible,
                             OskSchedSkipFn skip_fn, OskSchedRespawnFn respawn_fn, void *user) {
    if (!t || !sims || !count || !batch) return 0u;
    batch->frame++;
    const int first = batch->last_minute < 0;
    f32 dh = first ? 0.f : (hour - batch->last_hour);
    while (dh < -12.f) dh += 24.f;
    while (dh > 12.f) dh -= 24.f;
    const int jump = first || fabsf(dh) > 0.25f;
    s32 minute = (s32)floorf(hour * 60.f);
    if (minute < 0) minute = 0;
    if (minute >= 1440) minute %= 1440;
    const int minute_changed = minute != batch->last_minute;

    /* Fast path: on ordinary frames between 15-frame cadences and within the same game minute, do ZERO work! */
    if (!jump && !minute_changed && (batch->frame % 15u) != 0u) return 0u;

    const f32 elapsed_gh = (game_hours > 0.f && batch->last_game_hours > 0.f && game_hours > batch->last_game_hours)
                               ? (game_hours - batch->last_game_hours)
                               : 0.f;
    if (game_hours > 0.f) batch->last_game_hours = game_hours;
    batch->last_minute = minute;

    u32 transitions = 0u;
    if (jump) {
        batch->last_hour = hour;
        batch->tier_counts[0] = batch->tier_counts[1] = batch->tier_counts[2] = batch->tier_counts[3] = 0u;
        for (u32 i = 0; i < count; i++) {
            OskSimActor *sm = &sims[i];
            sm->process_level = (u8)osk_sched_classify_process_level(sm, current, player_pos, high_radius);
            batch->tier_counts[sm->process_level & 3u]++;
            if (sm->flags & OSK_SIM_F_DEAD) {
                if (elapsed_gh > 0.f && osk_sched_sim_step_respawn(sm, elapsed_gh) && respawn_fn)
                    respawn_fn(user, sm->ref);
                if (sm->flags & OSK_SIM_F_DEAD) continue;
            }
            if (!sm->row || sm->slot) continue;
            if (skip_fn && skip_fn(user, sm->ref)) continue;
            OskSchedLoc before = sm->loc;
            if (osk_sched_sim_step(t, sm, hour, day_of_week, allow, current, first ? NULL : visible, user) &&
                !osk_sched_loc_eq(before, sm->loc))
                transitions++;
        }
        return transitions;
    }

    /* Amortized fixed slice across tiers: MiddleHigh gets half the slice, MiddleLow a quarter, Low a quarter. */
    if (max_slice == 0u) max_slice = 8u;
    if (max_slice > count) max_slice = count;
    const u32 bud_mh = (max_slice + 1u) / 2u;
    const u32 bud_ml = (max_slice - bud_mh + 1u) / 2u;
    const u32 bud_lo = max_slice - bud_mh - bud_ml;
    u32 done_mh = 0u, done_ml = 0u, done_lo = 0u;

    /* Scan at most 4 * max_slice candidates per tick so worst-case cost stays strictly < 10 us! */
    const u32 scan_cap = (max_slice * 4u) < count ? (max_slice * 4u) : count;
    u32 cursor = batch->cursor_low % count;
    for (u32 step = 0; step < scan_cap && (done_mh < bud_mh || done_ml < bud_ml || done_lo < bud_lo); step++) {
        OskSimActor *sm = &sims[cursor];
        cursor = (cursor + 1u) % count;
        const u8 lvl = (u8)osk_sched_classify_process_level(sm, current, player_pos, high_radius);
        sm->process_level = lvl;
        if (lvl == OSK_PROC_LVL_HIGH) continue;
        if (lvl == OSK_PROC_LVL_MIDDLE_HIGH && done_mh >= bud_mh) continue;
        if (lvl == OSK_PROC_LVL_MIDDLE_LOW && done_ml >= bud_ml) continue;
        if (lvl == OSK_PROC_LVL_LOW && done_lo >= bud_lo) continue;

        if (sm->flags & OSK_SIM_F_DEAD) {
            if (elapsed_gh > 0.f && osk_sched_sim_step_respawn(sm, elapsed_gh) && respawn_fn)
                respawn_fn(user, sm->ref);
            if (sm->flags & OSK_SIM_F_DEAD) {
                if (lvl == OSK_PROC_LVL_MIDDLE_HIGH) done_mh++;
                else if (lvl == OSK_PROC_LVL_MIDDLE_LOW) done_ml++;
                else done_lo++;
                continue;
            }
        }
        if (!sm->row || (skip_fn && skip_fn(user, sm->ref))) continue;
        OskSchedLoc before = sm->loc;
        if (osk_sched_sim_step(t, sm, hour, day_of_week, allow, current, visible, user) &&
            !osk_sched_loc_eq(before, sm->loc))
            transitions++;
        if (lvl == OSK_PROC_LVL_MIDDLE_HIGH) done_mh++;
        else if (lvl == OSK_PROC_LVL_MIDDLE_LOW) done_ml++;
        else done_lo++;
    }
    if (cursor < batch->cursor_low) batch->last_hour = hour;
    batch->cursor_low = cursor;
    return transitions;
}
