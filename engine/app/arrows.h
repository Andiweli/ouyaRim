/* Arrows in flight, and stuck where they struck. A loosed arrow flies by itself (its speed, and PROJ gravity), is swept
 * against the capsules of those about and against the world's collision, and stays in what it hit for a while. */
#ifndef OSK_APP_ARROWS_H
#define OSK_APP_ARROWS_H

#include "combat/combat.h"
#include "common/draw.h"
#include "game/collision.h"

#define OSK_ARROWS_MAX 32
#define OSK_ARROW_SPEED 3600.f   /* default PROJ speed fallback when PROJ speed is 0, units/s */
#define OSK_ARROW_FALL 240.f     /* default PROJ gravity fallback (0.35 * 9.81 m/s2 * 70 u/m), units/s2 */
#define OSK_ARROW_GRAV_UNIT 686.7f /* 9.81 m/s2 * 70 units/m: converts PROJ gravity multiplier -> units/s2 */
#define OSK_ARROW_PLAYER 0x14u

typedef struct OskArrowHit {
    u32 shooter, victim;  /* refs; OSK_ARROW_PLAYER is the player */
    u32 cap;              /* index of the victim's capsule, ~0 for the player */
    f32 damage, pos[3], dir[3];
    u32 ammo;             /* AMMO form (0 unknown) */
    const OskRayHit *wall; /* it struck the world instead (victim 0) */
    f32 shooter_skill;    /* snapshotted Marksman skill at fire time (0 if unset) */
    f32 speed;            /* per-arrow projectile speed (units/s) */
} OskArrowHit;
/* Returns 0 to let it fly on through. */
typedef int (*OskArrowHitFn)(void *user, const OskArrowHit *h);

typedef struct OskArrowWorld {
    const OskCollisionWorld *col;
    const OskCombatCapsule *caps;
    const u32 *cap_ref;
    u32 cap_n;
    const OskCombatCapsule *player; /* NULL: cannot be hit */
    u64 place;                      /* where this is (worldspace or cell): arrows do not follow elsewhere */
    /* NULL, or told each frame of each arrow's flight from -> to (at vel): loose things on the way are knocked */
    void (*through)(const f32 from[3], const f32 to[3], const f32 vel[3]);
} OskArrowWorld;

typedef struct OskArrowFire {
    u32 shooter;
    u32 ammo;
    u64 mesh;
    f32 from[3];
    f32 dir[3];
    f32 speed;          /* 0 = read PROJ speed (fallback OSK_ARROW_SPEED = 3600) */
    f32 gravity;        /* 0 = read PROJ gravity (fallback OSK_ARROW_FALL = 240); <= 10 scaled by OSK_ARROW_GRAV_UNIT */
    f32 damage;         /* snapshotted fired damage (immune to mid-flight weapon swaps or archer eviction) */
    f32 shooter_skill;  /* snapshotted Marksman skill at release */
    u64 place;
} OskArrowFire;

typedef struct OskArrowPick {
    u32 slot;            /* internal slot handle passed to osk_arrows_take() */
    u32 ammo_form;       /* AMMO FormID */
    u32 stuck_actor_ref; /* 0 = wall/world, else hit actor/corpse ref */
    f32 pos[3];          /* world position of stuck arrow */
    f32 dist;            /* distance from query eye */
} OskArrowPick;

/* Resolves per-arrow speed (units/s) and gravity (units/s2) from AMMO -> PROJ record (fallback 3600 / 240). */
void osk_arrow_proj_params(u32 ammo_form, f32 *out_speed, f32 *out_gravity);
/* Fire an arrow with snapshotted damage, skill, and per-arrow PROJ speed/gravity. */
void osk_arrows_fire_ex(const OskArrowFire *p);
/* Backward-compatible wrappers (resolve PROJ speed/gravity from `ammo` when speed <= 0 / always for gravity). */
void osk_arrows_fire(u32 shooter, u32 ammo, u64 mesh, const f32 from[3], const f32 dir[3], f32 speed, f32 damage, u64 place);
void osk_arrow_loose(u32 shooter, u32 ammo, u64 mesh, const f32 from[3], const f32 dir[3], f32 speed, f32 damage, u64 place);
void osk_arrows_update(const OskArrowWorld *w, f32 dt, OskArrowHitFn fn, void *user);
void osk_arrows_draw(const OskFrameView *v, OskDrawList *out);
void osk_arrows_clear(void);
u32 osk_arrows_flying(void);
u32 osk_arrows_stuck(void);
/* Crosshair query for the nearest retrievable stuck arrow (wall or actor/corpse) within `reach` of `eye` along `fwd`. */
int osk_arrows_pick(const f32 eye[3], const f32 fwd[3], f32 reach, OskArrowPick *out);
/* Retrieve stuck arrow `slot`. Removes it and returns AMMO FormID (0 if invalid). *out_count = 1 (or 2 with Hunter's Discipline). */
u32 osk_arrows_take(u32 slot, int hunters_discipline, u32 *out_count);
/* Retrieve all stuck arrows embedded in `actor_ref` (e.g., looting a corpse). Writes (ammo, count) pairs up to `cap`. */
u32 osk_arrows_take_actor(u32 actor_ref, int hunters_discipline, u32 *out_ammo, u32 *out_counts, u32 cap);
/* The way to aim from `from` so that an arrow of that speed & gravity comes down on `at` (unit length). */
void osk_arrow_aim_ex(const f32 from[3], const f32 at[3], f32 speed, f32 gravity, f32 out[3]);
void osk_arrow_aim(const f32 from[3], const f32 at[3], f32 speed, f32 out[3]);

#endif
