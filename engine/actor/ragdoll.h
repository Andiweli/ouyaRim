/* Ragdolls: an actor's body falling limp (osk/ragdoll.h). One OskRagdoll per body that is still moving; once it lies
 * still its bones are done and the object can go. No allocation; thread safe per object (animation jobs). */
#ifndef OSK_RAGDOLL_RUNTIME_H
#define OSK_RAGDOLL_RUNTIME_H

#include <osk/ragdoll.h>

#include "anim/anim.h"
#include "game/collision.h"

#define OSK_RAGDOLL_BONES 128

typedef struct OskRagBody {
    f32 x[3], q[4], v[3], w[3]; /* centre of mass, rotation (bone -> world), velocities */
    f32 px[3], pq[4];           /* at the start of the substep */
    f32 im, ii;                 /* 1 / mass, 1 / moment of inertia */
    f32 ball[2][3], r;          /* the capsule's ends from the centre of mass, its radius */
    u8 balls, has[2], touch;         /* how many ends count; which planes each has (bit 0 under it, bit 1 in its way) */
    f32 plane[2][2][4];         /* n . p >= d keeps it outside */
    f32 jc[3], jp[3];           /* joint from this body's / the parent's centre of mass */
    f32 com[3], scale;          /* centre of mass from the bone; the bone's scale */
    s16 bone, parent;
} OskRagBody;

typedef struct OskRagdoll {
    const OskRagdollBody *def;
    u32 n, bones, frame;
    f32 t, still, carry;
    f32 safe[3];                /* where the root was last known to be outside everything */
    OskRagBody b[OSK_RAGDOLL_MAX_BODIES];
    s8 body_of[OSK_RAGDOLL_BONES];
    OskAnimMat34 local[OSK_RAGDOLL_BONES]; /* the pose it died in, each bone in its parent */
} OskRagdoll;

/* Goes limp in the pose model[] (model space) at `world` (3x4, uniform scale), moving at vel and tipping over towards
 * fall (units/s at 100 units up; NULL none). 0 = bones missing. */
int osk_ragdoll_start(OskRagdoll *r, const OskRagdollBody *def, u32 count, const OskAnimSkeleton *skel,
                      const OskAnimMat34 *model, const f32 world[12], const f32 vel[3], const f32 fall[2]);
/* Returns 1 once it lies still. */
int osk_ragdoll_step(OskRagdoll *r, const OskCollisionWorld *col, f32 dt);
/* Where its root is now, above the lowest point of the body. */
void osk_ragdoll_place(const OskRagdoll *r, f32 pos[3]);
/* A shove: this much speed more. */
void osk_ragdoll_push(OskRagdoll *r, const f32 vel[3]);
/* model[] again, for an actor standing at `world`. */
void osk_ragdoll_pose(const OskRagdoll *r, const OskAnimSkeleton *skel, const f32 world[12], OskAnimMat34 *model);

#endif
