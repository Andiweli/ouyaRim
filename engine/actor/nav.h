/* engine/actor/nav: navmesh pathfinding + furniture marker queries over navmesh.osk (osk/navmesh.h). Owner: Agent F5.
 *
 * Residency: the current location's cell payloads are kept in a small slot table. Interiors stream their one payload
 * from osk_nav_set_location (T-P4: no synchronous read on the game thread; ready a few frames later, queries before
 * that find no path, as with exterior cells still loading); exteriors stream the cells
 * within `ext_radius` grid cells of the focus point asynchronously (asset/stream), at most a few per update.
 *
 * Paths: A* over triangles (node = triangle entered through an edge midpoint, cost = segment length x flag factor:
 * preferred 0.8, water 3), crossing cells through the payloads' external edge links. Results are string-pulled with
 * the funnel algorithm over the corridor's portals (shrunk by the agent radius). Requests are tickets processed by
 * osk_nav_update under a per-frame expansion budget (one incremental search at a time, resumable across frames);
 * corridors are cached by (start triangle, goal triangle). osk_nav_find_path is the synchronous form (tests, bench).
 * Main thread only. */
#ifndef OSK_ACTOR_NAV_H
#define OSK_ACTOR_NAV_H

#include <osk/navmesh.h>

#ifdef __cplusplus
extern "C" {
#endif

#define OSK_NAV_MAX_PATH 32      /* points per path result */

typedef struct OskNavConfig {
    u32 max_cells;               /* payload slots (default 32, max 64) */
    s32 ext_radius;              /* exterior: load cells within this many grid cells of the focus (default 2 -> 5x5) */
    u32 expansions_per_frame;    /* A* node expansions per osk_nav_update (default 1024) */
    u32 max_expansions;          /* per query before giving up (default 4000, max 4096 = node pool) */
    f32 agent_radius;            /* portal shrink (default 24) */
    u32 loads_per_update;        /* exterior cell stream requests issued per update (default 2) */
} OskNavConfig;

typedef struct OskNavStats {
    u32 cells_loaded, cells_pending, tris_loaded;
    u32 queries, queries_failed, cache_hits;
    u32 expansions_last;         /* node expansions in the last update */
    u32 queue;                   /* tickets waiting or running */
    u32 update_us;               /* last osk_nav_update wall time (HOST or target) */
    u32 max_query_us;            /* worst single synchronous query since init */
    u64 bytes;                   /* payload bytes resident */
} OskNavStats;

typedef struct OskNavFurnView {  /* one furniture reference of a loaded cell */
    const OskNavFurn *furn;
    const OskNavMarker *markers; /* furn->marker_count entries */
    u32 cell_slot;
} OskNavFurnView;

void osk_nav_default_config(OskNavConfig *cfg);
OskResult osk_nav_init(const OskNavConfig *cfg);
void osk_nav_shutdown(void);

/* world != 0: exterior worldspace; else interior cell. Drops every resident payload of the old location. */
void osk_nav_set_location(u32 world, u32 cell);
/* Streams exterior cells around focus (NULL = keep), runs queued path searches within the budget. */
void osk_nav_update(const f32 focus[3]);
/* Has a navmesh triangle under/near p (within 128 u horizontally, 160 u vertically). out_z: navmesh height there. */
int osk_nav_locate(const f32 p[3], f32 *out_z);

/* Path tickets. request returns 0 when there is no navmesh at either end (caller falls back to a straight walk). */
u32 osk_nav_request(const f32 from[3], const f32 to[3]);
/* 0 pending, 1 done (pts/n filled; pts[0] = first waypoint after `from`, last = `to` projected), -1 failed/unknown. */
int osk_nav_poll(u32 ticket, f32 pts[][3], u32 max, u32 *n);
void osk_nav_cancel(u32 ticket);
/* Synchronous query (bypasses the budget). Returns the number of points (0 = no path). */
u32 osk_nav_find_path(const f32 from[3], const f32 to[3], f32 pts[][3], u32 max);

/* The way to somewhere far off in the current exterior world, over its whole navmesh (navroute.osk): up to `max` places
 * to walk to one after another, the last of them `to` when all fit. 0 = none known. */
u32 osk_nav_route(const f32 from[3], const f32 to[3], f32 pts[][3], u32 max);

/* Furniture of the resident cells within radius of p (kind_mask: bit per OSK_FURN_*; 0 = all). Returns count. */
u32 osk_nav_furniture(const f32 p[3], f32 radius, u32 kind_mask, OskNavFurnView *out, u32 max);
/* Live enable state of a furniture REFR for osk_nav_furniture: 1 disabled, 0 enabled, -1 unknown (the converter's
 * OSK_FURNF_DISABLED flag then decides). E.g. osk_world_ref_form_state. NULL (default) = flag only. */
typedef int (*OskNavRefStateFn)(void *user, u32 ref_form_id);
void osk_nav_set_ref_state_fn(OskNavRefStateFn fn, void *user);

const OskNavStats *osk_nav_stats(void);

/* Dynamic obstacles (closed / locked doors, barricades): A* does not cross a navmesh edge whose midpoint lies within
 * `radius` (horizontal) and `half_height` (vertical, <= 0: 128) of pos. Path cache entries are dropped on every change.
 * Returns a handle (0 = table full). Obstacles belong to the location: osk_nav_set_location clears them, so the app
 * registers a location's closed doors after entering it. */
#define OSK_NAV_MAX_OBSTACLES 32
u32 osk_nav_add_obstacle(const f32 pos[3], f32 radius, f32 half_height);
void osk_nav_remove_obstacle(u32 handle);
void osk_nav_clear_obstacles(void);
u32 osk_nav_obstacle_count(void);
int osk_nav_blocked(const f32 p[3]); /* p inside an obstacle */
/* Swimming: p (within 64 u horizontally, 512 u vertically) is over a water navmesh triangle (water navmesh lies on the
 * surface): 1 and the surface height. */
int osk_nav_water(const f32 p[3], f32 *surface_z);
/* Walkable (non-water) navmesh triangle area within `radius` horizontally (+-160 u vertically) of `p`.
 * Used by dragon landing search (fDragonLandingForPlayerNavMeshSize = 250.0). */
f32 osk_nav_area_near(const f32 p[3], f32 radius);
/* Tests: load a payload from memory as the only resident cell (copied). */
OskResult osk_nav_load_memory(const void *payload, u32 size);

#ifdef __cplusplus
}
#endif

#endif
