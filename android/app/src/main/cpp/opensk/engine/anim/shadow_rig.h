/* Capsules along a skeleton's bones, for the shadow a body throws (app/mover_shadows.c). */
#ifndef OSK_SHADOW_RIG_H
#define OSK_SHADOW_RIG_H

#include "anim/anim.h"

#include <math.h>

#define OSK_SHADOW_RIG_MAX 12u

typedef struct OskShadowCap {
    f32 a[3], b[3], r;
} OskShadowCap;

/* A limb, the head or the trunk as it throws a shadow: three joints in a row, each as thick as its r. */
typedef struct OskShadowPart {
    f32 p[3][3], r[3];
    f32 low; /* of the whole body's: its feet */
    u32 who; /* the same for all parts of a body */
    f32 much; /* 0..1: how much of the sun it takes; whoever asked for the parts sets it */
} OskShadowPart;
#define OSK_SHADOW_PARTS 6u /* a person's */

typedef struct OskShadowRig {
    u8 n;                   /* capsules */
    u8 state;               /* 0 = not made yet, 1 = a person, 2 = something else */
    u8 coarse[OSK_SHADOW_RIG_MAX]; /* drawn from afar too */
    s16 a[OSK_SHADOW_RIG_MAX], b[OSK_SHADOW_RIG_MAX];
    f32 r[OSK_SHADOW_RIG_MAX], past[OSK_SHADOW_RIG_MAX]; /* radius; how far it goes on beyond b */
    s16 joint[OSK_SHADOW_PARTS][3]; /* a person's parts */
} OskShadowRig;

/* The capsules (at most max) of a body whose bones are at model[] (model space) under `world` (3x4), in the world.
 * The first call makes the rig from the skeleton: a person's by the bones' names, else the longest bones. */
u32 osk_shadow_rig_caps(OskShadowRig *rig, const OskAnimSkeleton *skel, const f32 (*model)[12], const f32 world[12],
                        int coarse, OskShadowCap *out, u32 max);

/* The same body as parts that share their joints: half of what the capsules cost. coarse: a person without the arms. */
u32 osk_shadow_rig_parts(OskShadowRig *rig, const OskAnimSkeleton *skel, const f32 (*model)[12], const f32 world[12],
                         int coarse, u32 who, OskShadowPart *out, u32 max);

/* How far a body's shadow goes on under its feet (the ground may fall away behind it), and how long it gets at most. */
#define OSK_SHADOW_REACH 700.f
static inline f32 osk_shadow_floor(f32 feet, f32 sun_z) {
    const f32 far = 64.f * sqrtf(1.f - sun_z * sun_z) / (sun_z > 0.05f ? sun_z : 0.05f);
    return feet - 30.f - (far < 250.f ? far : 250.f);
}
/* In the shade of a house a body throws none: how much of one there is in so much sun (0..1). It comes and goes while the body
 * itself gets brighter or darker. */
static inline f32 osk_shadow_in_sun(f32 sun) { return sun > 0.8f ? 1.f : sun < 0.2f ? 0.f : (sun - 0.2f) * (1.f / 0.6f); }

#endif
