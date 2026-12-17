/* Arrows in flight, and stuck where they struck. A loosed arrow flies by itself (its speed, and PROJ gravity), is swept
 * against the capsules of those about and against the world's collision, and stays in what it hit for a while. */
#ifndef OSK_APP_ARROWS_H
#define OSK_APP_ARROWS_H

#include "combat/combat.h"
#include "common/draw.h"
#include "game/collision.h"

#define OSK_ARROWS_MAX 24
#define OSK_ARROW_SPEED 3600.f   /* PROJ speed of every arrow, units/s */
#define OSK_ARROW_FALL 240.f     /* its gravity (PROJ 0.35 of the world's 9.81 m/s2, 70 units to the metre) */
#define OSK_ARROW_PLAYER 0x14u

typedef struct OskArrowHit {
    u32 shooter, victim;  /* refs; OSK_ARROW_PLAYER is the player */
    u32 cap;              /* index of the victim's capsule, ~0 for the player */
    f32 damage, pos[3], dir[3];
    u32 ammo;             /* AMMO form (0 unknown) */
    const OskRayHit *wall; /* it struck the world instead (victim 0) */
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

/* An arrow leaves `from` along `dir` (unit length) at `speed`. `mesh`: what flies (path key). */
void osk_arrow_loose(u32 shooter, u32 ammo, u64 mesh, const f32 from[3], const f32 dir[3], f32 speed, f32 damage, u64 place);
void osk_arrows_update(const OskArrowWorld *w, f32 dt, OskArrowHitFn fn, void *user);
void osk_arrows_draw(const OskFrameView *v, OskDrawList *out);
void osk_arrows_clear(void);
u32 osk_arrows_flying(void);
/* The way to aim from `from` so that an arrow of that speed comes down on `at` (unit length). */
void osk_arrow_aim(const f32 from[3], const f32 at[3], f32 speed, f32 out[3]);

#endif
