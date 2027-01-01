/* Skyrim's loose clutter as rigid bodies (engine/game/physics.c with physics.osk): what the player or an NPC walks
 * into, a shout, a blast or a blow sends flying, falls, rolls and comes to rest where it lands, and is drawn, picked up
 * and remembered there. Game thread.
 *
 * Cost: bodies exist only for what was disturbed (at most OSK_PHYS_SLOTS, OSK_PHYS_AWAKE of them simulated); with all
 * of them at rest a frame costs a scan of the candidates near the characters. */
#ifndef OSK_APP_PHYSICS_H
#define OSK_APP_PHYSICS_H

#include <osk/types.h>
#include "game/collision.h"

struct OskWorldCell;
struct OskSaveWriter;
struct OskSaveImage;

void app_phys_init(void);   /* after the paks are mounted: loads physics.osk (absent: everything stays put) */
/* 1 when there are loose things about the player (else the characters need not be fed to it) */
/* A shot's flight this frame (an arrow): the first loose thing it goes through is knocked along it. */
void app_phys_through(const f32 from[3], const f32 to[3], const f32 vel[3]);
/* Refs a script moves this frame (MoveTo, the intro's cart props): they follow the script, not physics (their bodies go,
 * and none is made while they are listed). Replaces the list (max 16); call every frame. */
void app_phys_scripted(const u32 *ref_forms, u32 n);
int app_phys_near(void);
void app_phys_shutdown(void);
void app_phys_reset(void);  /* new game / load: every moved ref back to its placement */
/* 'PHYS' chunk: what no longer lies where it was placed, and the motion types scripts have set (docs/save/SAVE_FORMAT.md).
 * Load after app_phys_reset; what was falling when the save was made falls on once the player is near it. */
void app_phys_save(struct OskSaveWriter *w);
void app_phys_load(const struct OskSaveImage *img);
int app_phys_was_moved(u32 ref);
void app_phys_put_back(u32 ref); /* its cell is not attached: where it was placed */
void app_phys_cell_event(int event, const struct OskWorldCell *c);

/* A character for this frame: feet, capsule, velocity (units/s). Up to 16; cleared by app_phys_frame. */
void app_phys_char(const f32 feet[3], f32 radius, f32 height, const f32 vel[3], u32 who); /* who: his reference, 0 a limb of the dead */
void app_phys_frame(const OskCollisionWorld *col, f32 dt, const f32 player_pos[3]);

/* An explosion of that force (its record's) throws everything loose within `radius` of `c`. Returns how many things moved. */
u32 app_phys_blast(const f32 c[3], f32 radius, f32 force);
/* Something solid went (its sphere): the loose things within it with nothing under them any more fall. How many. */
u32 app_phys_floor_gone(const OskCollisionWorld *col, const f32 c[3], f32 radius);
#define APP_PHYS_BALL (1ull << 63) /* in a body's user: an effect's ball (app/fx_art.c), neither seen nor heard, which moves nothing */
/* The same for a body of its own (h of game/physics.h; what flies out of the explosion's model). */
void app_phys_explode_body(u32 h, const f32 c[3], f32 force, f32 mass);
/* A cone wave (Unrelenting Force) whose front went from `from_d` to `to_d` along unit `dir` from `origin` this frame:
 * whatever it passed inside the half angle `half` (radians) is thrown by the projectile's force (its record's). */
u32 app_phys_wave(const f32 origin[3], const f32 dir[3], f32 from_d, f32 to_d, f32 half, f32 force);
/* A projectile of that force (its record's) flying along unit `dir` strikes the nearest loose thing within `reach` of `at`.
 * whole: a script pushes it (ApplyHavokImpulse), through its middle, a light thing as hard. 1 when something was struck. */
int app_phys_struck(const f32 at[3], const f32 dir[3], f32 force, f32 reach, int whole);
/* A weapon's blow at `at` with velocity `vel` (the striking thing's): the nearest loose thing within
 * `reach` of it takes it, off-centre. Returns 1 when something was struck. */
int app_phys_hit(const f32 at[3], const f32 vel[3], f32 reach);

/* Sets river/water current velocity (units/s) for submerged clutter bodies (0 cost when dry). */
void app_phys_set_water_flow(const f32 flow_vel[3]);
/* 1: it no longer lies where it was placed, but there. */
int app_phys_pose(u32 ref_form, f32 world[12]); /* the same, as a matrix */
int app_phys_lies(u32 ref_form, f32 pos[3]);
/* The body of a loose placed thing, awake (osk_phys_hold takes it), 0: it is not loose or nothing is free for it. */
u32 app_phys_body(u32 ref_form);
/* The nearest loose placed thing the ray goes through within reach; *dist along the ray. 0: none. */
u32 app_phys_pick(const f32 eye[3], const f32 dir[3], f32 reach, f32 *dist);
/* The first loose thing near the player that stands between two points (dir a unit vector), as they are in the way of the original's
 * sight (COLL: LOS meets clutter, weapons and props). `gone` tells which are not there (disabled); NULL: all are. */
int app_phys_between(const f32 from[3], const f32 dir[3], f32 len, int (*gone)(u32 ref));

typedef struct AppPhysStats {
    u32 candidates, near, moved, bodies, awake;
    f32 us, step_us;
} AppPhysStats;
void app_phys_stats(AppPhysStats *out);

#endif
