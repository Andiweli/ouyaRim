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
/* Bolts [DLC, UESP: Dawnguard.esm is not available to check]: faster and so flatter than arrows (PROJ data wins). */
#define OSK_BOLT_SPEED 5400.f
/* iArrowInventoryChance 33 (Skyrim.esm): the chance that an arrow that strikes an actor can be taken from it again.
 * TESV.exe FUN_00799ab0 rolls it as the arrow lands, and Hunter's Discipline (PERK 0x00051B12) adds 66. */
#define OSK_ARROW_RECOVERY_PCT 33
#define OSK_ARROW_RECOVERY_PERK_PCT 66
#define OSK_MAX_ATTACHED_ARROWS 16 /* arrows standing in actors (oldest goes first) */
#define OSK_MAX_RECOVERED_ARROWS 64 /* (actor, ammo) pairs waiting to be looted */

typedef struct OskArrowHit {
    u32 shooter, victim;  /* refs; OSK_ARROW_PLAYER is the player */
    u32 cap;              /* index of the victim's capsule, ~0 for the player */
    f32 damage, pos[3], dir[3];
    u32 ammo;             /* AMMO form (0 unknown) */
    const OskRayHit *wall; /* it struck the world instead (victim 0) */
    f32 shooter_skill;    /* snapshotted Marksman skill at fire time (0 if unset) */
    f32 speed;            /* per-arrow projectile speed (units/s) */
    u8 bolt;              /* shot from a crossbow */
    u8 zone;              /* OskHitZone on the victim's capsule */
    u8 pad[2];
} OskArrowHit;
/* Returns 0 to let it fly on through. */
typedef int (*OskArrowHitFn)(void *user, const OskArrowHit *h);

typedef struct OskArrowWorld {
    const OskCollisionWorld *col;
    const OskCombatCapsule *caps;
    const u32 *cap_ref;
    u32 cap_n;
    const OskCombatCapsule *player; /* NULL: cannot be hit */
    u32 player_rides;               /* 0, or the horse he sits on: his own arrows pass it */
    u64 place;                      /* where this is (worldspace or cell): arrows do not follow elsewhere */
    /* NULL, or told each frame of each arrow's flight from -> to (at vel): loose things on the way are knocked */
    void (*through)(const f32 from[3], const f32 to[3], const f32 vel[3]);
    /* NULL, or asked what stands in the way that has no collision (dir is of unit length): 1 = it strikes that */
    int (*thing)(const f32 from[3], const f32 dir[3], f32 len, OskRayHit *out);
    /* NULL (it stays with the capsule), or osk_actors_limb_at and osk_actors_node_xform: the limb it went into, and where that is now */
    u32 (*limb)(u32 ref, f32 at[3], const f32 dir[3]);
    int (*limb_now)(u32 ref, u32 bone, f32 out[12]);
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
    u8 bolt;            /* 1 = a crossbow bolt: OSK_BOLT_SPEED when neither the caller nor PROJ gives a speed */
    u8 pad[3];
} OskArrowFire;

typedef struct OskArrowPick {
    u32 slot;            /* internal slot handle passed to osk_arrows_take() */
    u32 ammo_form;       /* AMMO FormID */
    f32 pos[3];          /* where on its shaft one looks */
    f32 dist;            /* along the view */
} OskArrowPick;

/* Resolves per-arrow speed (units/s) and gravity (units/s2) from AMMO -> PROJ record (fallback 3600 / 240). */
void osk_arrow_proj_params(u32 ammo_form, f32 *out_speed, f32 *out_gravity);
/* How it leaves a bow drawn this far (fArrowMinPower..1) of this speed (WEAP speed x WeaponSpeedMult; 0 = a crossbow): a quick
 * bow is a light one, a weak shot is slow and drops sooner. */
void osk_arrow_launch(f32 power, f32 bow_speed, f32 *speed, f32 *gravity);
/* Moves the start of a shot back along the view to beside the eye or body it comes from: what is close by is not flown over. */
void osk_arrow_from_body(const f32 body[3], const f32 fwd[3], f32 from[3]);
/* Fire an arrow with snapshotted damage, skill, and per-arrow PROJ speed/gravity. */
u32 osk_arrows_fire_ex(const OskArrowFire *p); /* returns its number, 0 = none */
/* Where that one is and how it flies; 0 = it flies no more. */
int osk_arrow_flight(u32 number, f32 pos[3], f32 vel[3]);
/* Whom one loosed like this will meet if all stand still: an index into w->caps, ~0 = nobody. out: how far off. */
u32 osk_arrow_meets(const OskArrowWorld *w, u32 shooter, const f32 from[3], const f32 vel[3], f32 gravity, f32 *out);
/* Backward-compatible wrappers (resolve PROJ speed/gravity from `ammo` when speed <= 0 / always for gravity). */
void osk_arrows_fire(u32 shooter, u32 ammo, u64 mesh, const f32 from[3], const f32 dir[3], f32 speed, f32 damage, u64 place);
void osk_arrow_loose(u32 shooter, u32 ammo, u64 mesh, const f32 from[3], const f32 dir[3], f32 speed, f32 damage, u64 place);
void osk_arrows_update(const OskArrowWorld *w, f32 dt, OskArrowHitFn fn, void *user);
void osk_arrows_draw(const OskFrameView *v, OskDrawList *out);
void osk_arrows_clear(void);
u32 osk_arrows_flying(void);
u32 osk_arrows_stuck(void);
/* The arrow standing in the world (not in a body: those come with its loot) that the crosshair is on, nearer than `reach`
 * and not behind the wall at `occluder`. */
int osk_arrows_pick(const f32 eye[3], const f32 fwd[3], f32 reach, f32 occluder, OskArrowPick *out);
/* Retrieve stuck arrow `slot`. Removes it and returns AMMO FormID (0 if invalid). *out_count = 1 (or 2 with Hunter's Discipline). */
u32 osk_arrows_take(u32 slot, int hunters_discipline, u32 *out_count);
/* Retrieve all stuck arrows embedded in `actor_ref` (e.g., looting a corpse). Writes (ammo, count) pairs up to `cap`. */
u32 osk_arrows_take_actor(u32 actor_ref, int hunters_discipline, u32 *out_ammo, u32 *out_counts, u32 cap);
/* ---- arrow recovery. Rolled when the arrow lands in an actor; what was kept is given out when the body is looted.
 * Off until osk_arrows_set_recovery() is called (then osk_arrows_take* no longer double the count). */
typedef struct OskArrowRecovery {
    int chance_pct;      /* iArrowInventoryChance; < 0 = OSK_ARROW_RECOVERY_PCT */
    int perk_pct;        /* added for the player's arrows with Hunter's Discipline; < 0 = OSK_ARROW_RECOVERY_PERK_PCT */
    int hunters;         /* the player has Hunter's Discipline */
} OskArrowRecovery;
void osk_arrows_set_recovery(const OskArrowRecovery *r); /* NULL = off */
/* Percent, 0..100. */
int osk_arrow_recovery_chance(const OskArrowRecovery *r, int by_player);
/* Arrows of `actor_ref` that can be taken from the body: (ammo, count) pairs, and forgets them. Call it when the actor
 * dies (put them into its inventory) or when it is looted. The visible shafts go too. */
u32 osk_arrows_recover_actor(u32 actor_ref, u32 *out_ammo, u32 *out_counts, u32 cap);
/* Arrows standing in `actor_ref` now. */
u32 osk_arrows_attached(u32 actor_ref);
void osk_arrows_seed(u32 seed); /* of the recovery rolls */
/* The way to aim from `from` so that an arrow of that speed & gravity comes down on `at` (unit length). */
void osk_arrow_aim_ex(const f32 from[3], const f32 at[3], f32 speed, f32 gravity, f32 out[3]);
void osk_arrow_aim(const f32 from[3], const f32 at[3], f32 speed, f32 out[3]);

#endif
