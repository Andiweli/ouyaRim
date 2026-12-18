/* Rigid bodies of movable objects (osk/physics.h: clutter, props, weapons, debris) and loose rigid things (a severed
 * head). Position based, small substeps (like actor/ragdoll.c): contacts are found once a frame against the static
 * collision world (terrain + fixed shapes) as one plane per hull corner, other bodies and character capsules push.
 *
 * Cost: nothing for a body that sleeps; a body sleeps once it has lain still for SLEEP_S, and never more than
 * OSK_PHYS_AWAKE are awake at once (the oldest is put to sleep first). No allocation; main thread. */
#ifndef OSK_GAME_PHYSICS_H
#define OSK_GAME_PHYSICS_H

#include <osk/physics.h>
#include <osk/types.h>

#include "game/collision.h"

#define OSK_PHYS_SLOTS 96   /* bodies in the world at once (awake or asleep) */
#define OSK_PHYS_AWAKE 24   /* simulated at once */
#define OSK_PHYS_NONE 0u

/* The movable-body table (physics.osk), or NULL / 0 without it. */
int osk_phys_set_table(const void *payload, u32 size);
const OskPhysBody *osk_phys_def(u64 mesh_key);
u32 osk_phys_def_count(void);
/* Native Skyrim LE immovable overrides carried in physics.osk v3 (0 when absent / v2):
 * - fixed_base: STAT/SCOL base formIDs whose NIF has a dynamic body (TESV.exe 0x004e522c forces MOTION_FIXED).
 * - fixed_ref:  REFR formIDs with defaultDisableHavokOnLoad script (keyframed on load).
 * - char_can_push: whether a character capsule can push this body (TESV.exe 0x00d1a160 / 0x00d63540 / 0x00d313e0). */
int osk_phys_is_fixed_base(u32 base_form);
int osk_phys_is_fixed_ref(u32 ref_form);
int osk_phys_char_can_push(const OskPhysBody *def);

/* A body of `def` placed by `world` (3x4, uniform scale), asleep unless `wake`. user: the caller's (e.g. ref).
 * Returns a handle, OSK_PHYS_NONE when every slot is taken by an awake body. */
u32 osk_phys_add(const OskPhysBody *def, const f32 world[12], u64 user, int wake);
/* A loose sphere (e.g. a severed head): radius, mass in kg, its centre placed at world[3,7,11]. */
u32 osk_phys_add_sphere(f32 radius, f32 mass, const f32 world[12], u64 user);
void osk_phys_remove(u32 h);
void osk_phys_clear(void);
u32 osk_phys_find(u64 user);
u64 osk_phys_user(u32 h);
/* Speed (units/s) at `at` more; wakes it. at NULL: through the centre of mass. */
void osk_phys_push(u32 h, const f32 at[3], const f32 vel[3]);
void osk_phys_spin(u32 h, const f32 w[3]); /* rad/s more */
/* Havok's damping (1/s) of a body (a ball that is no ball, e.g. a head, rolls only a little: high angular damping). */
void osk_phys_set_damping(u32 h, f32 lin, f32 ang);
/* Object -> world now (the mesh's own space, as placed). 0: no such body. */
int osk_phys_matrix(u32 h, f32 world[12]);
int osk_phys_awake(u32 h);
/* Switch a body's motion type between dynamic (keyframed == 0) and keyframed/fixed (keyframed != 0),
 * matching Papyrus ObjectReference.SetMotionType (e.g. MQ101 cart stopping, DisableHavokOnLoad).
 * Looks up by ref_form_id (matching body->user); returns 1 if a matching body was updated. */
int osk_phys_set_motion_type(u32 ref_form_id, int keyframed);
int osk_phys_is_keyframed(u32 h);
/* Centre of mass and bounding radius (scaled). */
int osk_phys_sphere(u32 h, f32 c[3], f32 *r);

/* Characters push bodies about (not the other way round). */
typedef struct OskPhysChar {
    f32 feet[3], radius, height, vel[3];
} OskPhysChar;

typedef struct OskPhysStats {
    u32 bodies, awake, contacts, tris, woke, slept;
    u32 kept;                /* triangles near enough to test corners against */
    u32 reused;              /* bodies that kept last frame's contact planes (they hardly moved) */
    u32 held;                /* bodies that waited a frame for their triangles (gather budget) */
    u32 stale;               /* bodies that kept triangles they had outgrown a frame longer (gather budget) */
    f32 us;                  /* last step */
    f32 gather_us, find_us;  /* of which: triangles gathered, contact planes found */
} OskPhysStats;

/* Steps the awake bodies by dt (s). Impacts (a body hitting something faster than ~150 units/s) are reported. */
typedef void (*OskPhysImpactFn)(void *user, u32 h, u64 body_user, const f32 at[3], f32 speed, u32 material);
void osk_phys_set_impact_fn(OskPhysImpactFn fn, void *user);
void osk_phys_step(const OskCollisionWorld *col, f32 dt, const OskPhysChar *chars, u32 nchar);
const OskPhysStats *osk_phys_stats(void);
/* Handles of the bodies awake or asleep (for drawing), returns count. */
u32 osk_phys_list(u32 *out, u32 max);

#endif
