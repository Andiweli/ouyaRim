/* engine/actor/schedule: AI package selection, door routing and the low ("unloaded") schedule simulation used by
 * engine/actor. Pure functions over the OSKR tables of osk/packages.h ('PACK', 'ASCH', 'ADOR'); no allocation, no
 * engine dependencies, so it is unit-tested with synthetic tables (tests/actor_schedule_test.c). Owner: Agent F4.
 *
 * Model (v1):
 *  - An actor's current package = the first entry of its 'ASCH' list (priority order) whose schedule covers the game
 *    time and which is runnable: packages with conditions are skipped unless allowed (conditions are not evaluated
 *    yet; quest-stage ones are false at game start anyway), so the NPC falls through to its unconditional routine.
 *  - Schedule window: hour -1 = always; else [hour:minute, + duration) wrapping at 24 h; duration 0 = 1 hour.
 *    Day of week / month / date filters as stored in PSDT.
 *  - A location is (world, cell): exterior = (world, 0), interior = (0, cell).
 *  - Travel between locations goes through 'ADOR' door links one hop at a time (interior -> exterior -> interior).
 */
#ifndef OSK_ACTOR_SCHEDULE_H
#define OSK_ACTOR_SCHEDULE_H

#include <osk/packages.h>
#include <osk/cell_ext.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct OskSchedTables {
    const void *pack;   /* 'PACK' payload (required) */
    const void *asch;   /* 'ASCH' payload (required) */
    const void *ador;   /* 'ADOR' payload (may be NULL: no door routing, actors teleport between locations) */
} OskSchedTables;

typedef struct OskSchedLoc {
    u32 world;          /* exterior worldspace, 0 = interior */
    u32 cell;           /* interior CELL, 0 = exterior */
} OskSchedLoc;

static inline int osk_sched_loc_eq(OskSchedLoc a, OskSchedLoc b) { return a.world == b.world && a.cell == b.cell; }

enum {
    OSK_SCHED_ALLOW_CONDITIONAL = 1u << 0, /* packages with CTDA conditions may run (evaluated by the hooks' cond when set) */
    OSK_SCHED_TRAVEL_TIME = 1u << 1        /* osk_sched_sim_step: unloaded actors take walking time between packages */
};

/* Issue #10: runtime hooks (engine/quest evaluates conditions and resolves alias / procedure-tree destinations). All
 * optional; with no hooks the v1 behaviour above is unchanged (conditional / alias / location-less travel packages are
 * skipped). Process-wide (one schedule system). */
typedef struct OskSchedHooks {
    /* The package's CTDA conditions for this actor: 1 true, 0 false, -1 unknown (the package is skipped). */
    int (*cond)(void *user, u32 pack_form, u32 actor_ref);
    /* Where a package goes that the tables cannot say (OSK_PACKF_ALIAS locations, Travel / Patrol / Carry destinations
     * inside the procedure tree): 1 and the location + position, 0 unknown (the package is skipped). */
    int (*target)(void *user, u32 pack_form, u32 actor_ref, OskSchedLoc *loc, f32 pos[3]);
    void *user;
} OskSchedHooks;
void osk_sched_set_hooks(const OskSchedHooks *h);  /* NULL clears */
const OskSchedHooks *osk_sched_hooks(void);       /* NULL when none */
/* Convenience: only the condition callback (keeps a registered target hook). NULL fn clears it. */
void osk_sched_set_cond_fn(int (*fn)(void *user, u32 pack_form, u32 actor_ref), void *user);

/* Day of week 0 = Sundas .. 6 = Loredas. Month / date filters (PSDT) apply once osk_sched_set_date has been given the
 * calendar; duration 0 = open-ended (from the start hour to the end of the day). */
int osk_sched_window_active(const OskRecPackage *p, f32 hour, int day_of_week);
/* Today's calendar date for the PSDT filters: month 0 (Morning Star) .. 11, date 1..31; out of range = unknown. */
void osk_sched_set_date(int month, int date);

/* Index of the active entry in row->entries, or -1 (no runnable package: keep doing what you do). */
int osk_sched_pick(const OskSchedTables *t, const OskRecActorSched *row, f32 hour, int day_of_week, u32 allow);
/* The same for a known actor (conditions and alias / procedure destinations are asked about `actor_ref`). */
int osk_sched_pick_ref(const OskSchedTables *t, const OskRecActorSched *row, f32 hour, int day_of_week, u32 allow,
                       u32 actor_ref);
/* Where entry i sends `actor_ref`: the table location, or (location-less / alias entries) what the target hook says.
 * Returns 0 when the entry is a "stay where you are" activity with no destination. */
int osk_sched_entry_dest(const OskSchedTables *t, const OskRecActorSched *row, u32 i, u32 actor_ref, OskSchedLoc *loc,
                         f32 pos[3]);

const OskRecSchedEntry *osk_sched_entry(const OskSchedTables *t, const OskRecActorSched *row, u32 i);
const OskRecPackage *osk_sched_package(const OskSchedTables *t, u32 pack_form);
static inline OskSchedLoc osk_sched_entry_loc(const OskRecSchedEntry *e) {
    OskSchedLoc l = {e->world, e->world ? 0u : e->cell};
    return l;
}

/* One door hop from `from` (actor at pos) toward `to`. Prefers a door leading straight to `to` (nearest to pos); then
 * a door into a location from which `to` is reachable (multi-hop: exterior -> interior A -> interior B, up to 3 hops);
 * otherwise, from an interior, any door to an exterior. Fills the approach point in `from` (walk here), the exit
 * point/heading in `*next` (where the actor appears). Returns the door ref form id, 0 when there is no route. */
u32 osk_sched_route(const OskSchedTables *t, OskSchedLoc from, const f32 pos[3], OskSchedLoc to, f32 approach[3],
                    OskSchedLoc *next, f32 exit_pos[3], f32 *exit_heading);

/* Low simulation state of a scheduled actor while it is not in the loaded pool. */
typedef struct OskSimActor {
    u32 ref;            /* ACHR form id */
    const OskRecActorSched *row;
    OskSchedLoc loc;
    f32 pos[3];
    f32 heading;
    s16 entry;          /* active entry index, -1 none */
    u8 slot;            /* pool slot + 1 while loaded (the loaded actor owns pos/loc), 0 = low */
    u8 flags;           /* OSK_SIM_F_* */
    /* OSK_SCHED_TRAVEL_TIME (issue #10): walking between packages while unloaded instead of appearing at once */
    f32 last_hour;      /* game hour of the last step (< 0: none yet: the first step places at once) */
    f32 travel_left;    /* game hours still on the road (0 = not travelling) */
    f32 travel_len;     /* game hours of the whole trip */
    f32 from[3];        /* where the trip started (same location: position is interpolated) */
    OskSchedLoc to_loc; /* where it ends */
    f32 to_pos[3];
} OskSimActor;

enum { OSK_SIM_F_DEFERRED = 1u << 0,    /* arrival was hidden-arrival deferred (destination visible) */
       OSK_SIM_F_TRAVEL = 1u << 1 };    /* on the road (OSK_SCHED_TRAVEL_TIME) */

/* Off-screen walking: 1 game hour = 3 real minutes (timescale 20), NPC walk ~ 90 units/s, each door ~ 6 s. */
#define OSK_SCHED_WALK_SPEED 90.f
#define OSK_SCHED_TIMESCALE 20.f
#define OSK_SCHED_DOOR_SECONDS 6.f
/* Game hours an unloaded actor takes for `dist` units and `doors` door hops. */
f32 osk_sched_travel_hours(f32 dist, u32 doors);

/* Visibility probe for "teleport when out of view": returns 1 when `pos` in the player's current location would be
 * visible (the sim then does not make an actor pop in there). NULL = never visible. */
typedef int (*OskSchedVisibleFn)(void *user, const f32 pos[3]);

/* Low step for one unloaded actor: picks the package for the time and, if its location differs from where the actor
 * is, moves the actor there at once (with OSK_SCHED_TRAVEL_TIME in `allow`: it sets off, its position follows the road
 * in its own location, and it arrives after osk_sched_travel_hours; a jump of the clock over 2 hours arrives at once). Arriving inside `current` (the player's location) from elsewhere at a visible
 * point: the actor appears at the exit of the door leading into `current` instead (it then walks over once loaded);
 * with no door route the move is deferred until the point is out of view. Location-less packages are runnable only
 * for "here" activities (sandbox, wander, wait, eat, sit, sleep, idle marker). Returns 1 when the actor moved. */
int osk_sched_sim_step(const OskSchedTables *t, OskSimActor *s, f32 hour, int day_of_week, u32 allow, OskSchedLoc current,
                       OskSchedVisibleFn visible, void *user);

#ifdef __cplusplus
}
#endif

#endif
