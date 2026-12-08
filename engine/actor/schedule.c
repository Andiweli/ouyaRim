/* engine/actor/schedule: see schedule.h. Owner: Agent F4. */
#include "actor/schedule.h"

#include <math.h>
#include <string.h>

int osk_sched_window_active(const OskRecPackage *p, f32 hour, int dow) {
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
    f32 len = p->duration > 0 ? (f32)p->duration / 60.f : 1.f;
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

int osk_sched_pick(const OskSchedTables *t, const OskRecActorSched *row, f32 hour, int dow, u32 allow) {
    if (!row || !t->pack || !t->asch) return -1;
    const OskRecSchedEntry *e = (const OskRecSchedEntry *)osk_rec_list(t->asch, row->entries, 8);
    for (u32 i = 0; i < row->entries.count; i++) {
        const OskRecPackage *p = osk_sched_package(t, e[i].package);
        if (!p) continue;
        if (p->flags & OSK_PACKF_COND_STATIC_FALSE) continue;
        if ((p->flags & OSK_PACKF_CONDITIONS) && !(allow & OSK_SCHED_ALLOW_CONDITIONAL)) continue;
        if (p->flags & OSK_PACKF_ALIAS) continue;
        if (!osk_sched_window_active(p, hour, dow)) continue;
        if (e[i].flags & OSK_SCHED_F_STAY) { /* no location: only "do it where you are" activities are runnable */
            u8 pr = p->proc;
            if (pr != OSK_PROC_SANDBOX && pr != OSK_PROC_WANDER && pr != OSK_PROC_WAIT && pr != OSK_PROC_EAT &&
                pr != OSK_PROC_SIT && pr != OSK_PROC_SLEEP && pr != OSK_PROC_IDLE_MARKER)
                continue; /* travel / carry / patrol whose destination lives in the procedure: not modelled */
        }
        return (int)i;
    }
    return -1;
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

u32 osk_sched_route(const OskSchedTables *t, OskSchedLoc from, const f32 pos[3], OskSchedLoc to, f32 approach[3],
                    OskSchedLoc *next, f32 exit_pos[3], f32 *exit_heading) {
    if (!t->ador || osk_sched_loc_eq(from, to)) return 0;
    const OskRecTableHeader *h = (const OskRecTableHeader *)t->ador;
    const u32 *keys = (const u32 *)((const u8 *)t->ador + h->keys_offset);
    const OskDoorLink *rows = (const OskDoorLink *)((const u8 *)t->ador + h->rows_offset);
    const OskDoorLink *best = 0, *best_partner = 0;
    int best_rank = 0;
    f32 best_d2 = 0.f;
    for (u32 i = 0; i < h->count; i++) {
        const OskDoorLink *l = &rows[i];
        if (l->flags & OSK_DOORLINK_DEST_UNRESOLVED) continue;
        OskSchedLoc own;
        const OskDoorLink *partner;
        if (!door_own_loc(t->ador, l, &own, &partner) || !osk_sched_loc_eq(own, from)) continue;
        OskSchedLoc dst = {l->dest_world_form_id, l->dest_world_form_id ? 0u : l->dest_cell_form_id};
        int rank = osk_sched_loc_eq(dst, to) ? 2 : (from.cell && dst.world) ? 1 : 0;
        if (!rank) continue;
        f32 dx = partner->dest_pos[0] - (pos ? pos[0] : 0.f), dy = partner->dest_pos[1] - (pos ? pos[1] : 0.f);
        f32 d2 = dx * dx + dy * dy;
        if (!best || rank > best_rank || (rank == best_rank && d2 < best_d2)) {
            best = l;
            best_partner = partner;
            best_rank = rank;
            best_d2 = d2;
        }
        (void)keys;
    }
    if (!best) return 0;
    memcpy(approach, best_partner->dest_pos, 12);
    memcpy(exit_pos, best->dest_pos, 12);
    if (exit_heading) *exit_heading = best->dest_rot[2];
    next->world = best->dest_world_form_id;
    next->cell = best->dest_world_form_id ? 0u : best->dest_cell_form_id;
    return best->ref_form_id;
}

int osk_sched_sim_step(const OskSchedTables *t, OskSimActor *s, f32 hour, int dow, u32 allow, OskSchedLoc current,
                       OskSchedVisibleFn visible, void *user) {
    if (s->slot) return 0;
    int i = osk_sched_pick(t, s->row, hour, dow, allow);
    if (i < 0) return 0;
    const OskRecSchedEntry *e = osk_sched_entry(t, s->row, (u32)i);
    if (!e) return 0;
    s->entry = (s16)i;
    if (e->flags & OSK_SCHED_F_STAY) { s->flags &= (u8)~OSK_SIM_F_DEFERRED; return 0; }
    OskSchedLoc dst = osk_sched_entry_loc(e);
    f32 dx = e->pos[0] - s->pos[0], dy = e->pos[1] - s->pos[1];
    f32 r = e->radius < 256.f ? e->radius : 256.f;
    if (osk_sched_loc_eq(dst, s->loc) && dx * dx + dy * dy <= r * r) { s->flags &= (u8)~OSK_SIM_F_DEFERRED; return 0; }
    /* Unloaded actors need no travel time in v1: they appear at the package location (a loaded actor walks to the
     * door and goes through, see engine/actor). */
    OskSchedLoc loc = dst;
    f32 pos[3] = {e->pos[0], e->pos[1], e->pos[2]}, heading = s->heading;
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
    s->flags &= (u8)~OSK_SIM_F_DEFERRED;
    return 1;
}
