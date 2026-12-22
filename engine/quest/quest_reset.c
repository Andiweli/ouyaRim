/* Places fill up again: Cell.Reset, the cells' own reset after iHoursToRespawnCell (240 h; 720 h once cleared), and the
 * "cleared" mark of a location (all its bosses, location ref type Boss, are dead).
 * Radiant quests need it: they send the player to a place again (the Companions' CR05 resets its cell so that the leader
 * lives), and do not choose one that is cleared. The hours count from the death. */
#include "quest/quest_internal.h"

#include "core/log.h"

#include <math.h>

#define LCRT_BOSS 0x000130F7u
#define ACBS_RESPAWN 0x8u
#define ACBS_UNIQUE 0x20u

/* 1 = `ref` is a boss of location `loc`; *all: every boss of it is dead */
static int boss_of(OskQuestSys *qs, u32 loc, u32 ref, int *all) {
    const OskRecLctn *l = loc && qs->t.lctn ? (const OskRecLctn *)osk_rec_find(qs->t.lctn, loc) : NULL;
    const u32 *e = l ? osk_rec_list(qs->t.lctn, l->refs, 2) : NULL;
    int is = 0;
    *all = 1;
    for (u32 i = 0; e && i < l->refs.count; i++) {
        if (e[i * 2] != LCRT_BOSS) continue;
        is |= e[i * 2 + 1] == ref;
        if (!osk_q_ref_dead(qs, e[i * 2 + 1]) && !osk_quest_ref_disabled(qs, e[i * 2 + 1])) *all = 0;
    }
    return is;
}
/* The location a boss was placed in, up to its hold; 0 = no boss. */
static u32 boss_location(OskQuestSys *qs, u32 ref, int *all) {
    const OskRecRefLoc *r = osk_q_refl(qs, ref);
    u32 loc[2] = {r ? r->location : 0, osk_q_ref_location(qs, ref)};
    for (u32 k = 0; k < 2; k++)
        for (u32 d = 0; loc[k] && d < 6; d++) {
            if (boss_of(qs, loc[k], ref, all)) return loc[k];
            const OskRecLctn *l = qs->t.lctn ? (const OskRecLctn *)osk_rec_find(qs->t.lctn, loc[k]) : NULL;
            loc[k] = l ? l->parent : 0;
        }
    return 0;
}
void osk_q_boss_died(OskQuestSys *qs, u32 victim) {
    int all = 0;
    const u32 loc = boss_location(qs, victim, &all);
    u32 *k = loc && all ? osk_q_kv(qs, KV_CLEARED, loc, 0, 1) : NULL;
    if (!k || *k) return;
    *k = 1u;
    OSK_LOGI("quest: location %08x is cleared", (unsigned)loc);
}
/* One the game puts back when its cell resets: "Respawn" on its NPC_, or a place of a levelled list. */
static int comes_back(OskQuestSys *qs, const RefState *r) {
    const OskRecRefLoc *l = r->flags & (RS_DYNAMIC | RS_DELETED) ? NULL : osk_q_refl(qs, r->form);
    if (!l || !(l->flags & OSK_REFL_ACTOR)) return 0;
    const OskRecNpc *n = qs->t.npc ? (const OskRecNpc *)osk_rec_find(qs->t.npc, l->base) : NULL;
    return !n || ((n->acbs_flags & ACBS_RESPAWN) && !(n->acbs_flags & ACBS_UNIQUE));
}
static void put_back(OskQuestSys *qs, u32 ref) {
    int all = 0;
    const u32 loc = boss_location(qs, ref, &all);
    osk_quest_ref_resurrect(qs, ref);
    RefState *r = osk_q_ref(qs, ref, 0);
    const OskRecRefLoc *l = osk_q_refl(qs, ref);
    if (r) { /* where and as it was placed */
        r->flags = RS_PLACE_NEXT(r->flags & ~(u32)(RS_MOVED | RS_ALIVE_SET));
        if (l && l->flags & OSK_REFL_STARTS_DEAD) return; /* (a body that lay here) */
    }
    osk_q_x_set(qs, ref, OSK_QX_DEATH_MINUTE, 0);
    if (loc) osk_q_kv_remove(qs, KV_CLEARED, loc, 0);
    if (qs->cb.action) qs->cb.action(qs->cb.user, OSK_QDO_RESPAWN, ref, 0, 0, NULL, 0, NULL);
}
static u32 home_cell(OskQuestSys *qs, u32 ref) {
    const OskRecRefLoc *l = osk_q_refl(qs, ref);
    return !l ? 0 : l->cell || !l->world ? l->cell : qs->wf.exterior_cell ? qs->wf.exterior_cell(qs->wf.user, l->world, l->pos) : 0;
}
u32 osk_quest_ref_home_cell(OskQuestSys *qs, u32 ref) { return qs && ref ? home_cell(qs, ref) : 0; }
static u32 player_cell(OskQuestSys *qs) {
    f32 p[3];
    u32 w = 0, c = 0;
    if (!osk_q_ref_loc(qs, OSK_PLAYER_REF, p, NULL, &w, &c)) return 0;
    return c || !w ? c : qs->wf.exterior_cell ? qs->wf.exterior_cell(qs->wf.user, w, p) : 0;
}
u32 osk_q_cell_reset(OskQuestSys *qs, u32 cell) {
    if (!cell || cell == player_cell(qs)) return 0; /* (not around the player: the game waits until he is gone) */
    u32 n = 0;
    for (u32 i = 0; i < qs->ref_cap; i++) {
        const RefState r = qs->refs[i];
        if (!r.form || !(r.flags & RS_DEAD) || !comes_back(qs, &r) || home_cell(qs, r.form) != cell) continue;
        put_back(qs, r.form);
        n++;
    }
    OSK_LOGI("quest: cell %08x reset, %u of the dead are back", (unsigned)cell, (unsigned)n);
    return n;
}
/* Once in a game hour: who has been dead for long enough and is not where the player is. */
void osk_q_reset_step(OskQuestSys *qs) {
    const u32 hour = (u32)(qs->game_days * 24.0);
    if (hour == qs->reset_hour) return;
    const int first = !qs->reset_hour;
    qs->reset_hour = hour;
    if (first) return;
    const u32 now = (u32)(qs->game_days * 1440.0) + 1u;
    const f32 h0 = osk_quest_game_setting_f(qs, "iHoursToRespawnCell", 240.f), h1 = osk_quest_game_setting_f(qs, "iHoursToRespawnCellCleared", 720.f);
    const u32 here = player_cell(qs);
    u32 n = 0;
    for (u32 i = 0; i < qs->ref_cap; i++) {
        const RefState r = qs->refs[i];
        if (!r.form || !(r.flags & RS_DEAD)) continue;
        const u32 died = osk_q_x(qs, r.form, OSK_QX_DEATH_MINUTE);
        if (!died || now < died || (f32)(now - died) < h0 * 60.f || !comes_back(qs, &r)) continue;
        const OskRecRefLoc *l = osk_q_refl(qs, r.form);
        const int cleared = l && l->location && osk_q_kv(qs, KV_CLEARED, l->location, 0, 0) != NULL;
        if ((f32)(now - died) < (cleared ? h1 : h0) * 60.f || (here && home_cell(qs, r.form) == here)) continue;
        put_back(qs, r.form);
        n++;
    }
    if (n) OSK_LOGI("quest: %u of the dead are back in their cells", (unsigned)n);
}
