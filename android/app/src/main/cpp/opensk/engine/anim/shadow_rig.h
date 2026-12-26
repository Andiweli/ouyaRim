/* Capsules along a skeleton's bones, for the shadow a body throws (app/mover_shadows.c). */
#ifndef OSK_SHADOW_RIG_H
#define OSK_SHADOW_RIG_H

#include "anim/anim.h"

#define OSK_SHADOW_RIG_MAX 12u

typedef struct OskShadowCap {
    f32 a[3], b[3], r;
} OskShadowCap;

typedef struct OskShadowRig {
    u8 n;                   /* capsules */
    u8 state;               /* 0 = not made yet, 1 = a person, 2 = something else */
    u8 coarse[OSK_SHADOW_RIG_MAX]; /* drawn from afar too */
    s16 a[OSK_SHADOW_RIG_MAX], b[OSK_SHADOW_RIG_MAX];
    f32 r[OSK_SHADOW_RIG_MAX], past[OSK_SHADOW_RIG_MAX]; /* radius; how far it goes on beyond b */
} OskShadowRig;

/* The capsules (at most max) of a body whose bones are at model[] (model space) under `world` (3x4), in the world.
 * The first call makes the rig from the skeleton: a person's by the bones' names, else the longest bones. */
u32 osk_shadow_rig_caps(OskShadowRig *rig, const OskAnimSkeleton *skel, const f32 (*model)[12], const f32 world[12],
                        int coarse, OskShadowCap *out, u32 max);

#endif
