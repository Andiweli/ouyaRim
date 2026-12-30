/* What a body with its clothes and armour looks like from the sun: for the shadow it throws.
 *
 * Made once for what somebody wears, from the outermost points of the meshes (asset/mesh_cloud.h): each point stays with a bone,
 * and the bones are sorted into parts, the trunk, the head, the limbs. In each picture every part is the outline (at most eight
 * corners) of its points as they are now. Before, only the skeleton was known, and everybody threw a stick figure's shadow. */
#ifndef OSK_SHADOW_SHAPE_H
#define OSK_SHADOW_SHAPE_H

#include "anim/shadow_rig.h"

#include <osk/skin.h>

struct OskMeshCloud;

#define OSK_SHAPE_BONES 40u
#define OSK_SHAPE_POINTS 420u
#define OSK_SHAPE_PARTS 12u  /* at most, from near */
#define OSK_SHAPE_LEVELS 3u  /* 0 from near: the limbs in two; 1: in one; 2 from afar: a person's trunk with the upper arms, head, legs */

typedef struct OskShadowShape {
    u8 bones;                          /* 0: there is none */
    u8 parts[OSK_SHAPE_LEVELS];
    u8 part[OSK_SHAPE_LEVELS][OSK_SHAPE_BONES];
    s16 bone[OSK_SHAPE_BONES];         /* of the skeleton */
    u16 first[OSK_SHAPE_BONES + 1u];
    f32 point[OSK_SHAPE_POINTS][3];    /* in the bone's space */
} OskShadowShape;

typedef struct OskShadowMesh { /* one of the meshes that make up a body */
    const struct OskMeshCloud *cloud;
    const OskSkinSubmesh *subs;
    const u16 *entry_skel;
    const OskAnimMat34 *entry_inv;
    u32 submeshes, entries;
    u64 skip; /* submeshes that are not shown */
} OskShadowMesh;

/* model: the body as it stands now (what is small, fingers for example, stays as it is held now). */
void osk_shadow_shape_make(OskShadowShape *o, OskShadowRig *rig, const OskAnimSkeleton *skel, const f32 (*model)[12],
                           const OskShadowMesh *mesh, u32 count);
/* Its parts (0: it has none, or max is too small for them). */
u32 osk_shadow_shape_parts(const OskShadowShape *h, const f32 (*model)[12], const f32 world[12], const OskShadowSun *sun, u32 level,
                           u32 who, OskShadowPart *out, u32 max);
/* A thing that is carried, a shield or a blade, as large as its box; 0: too small to matter. place: of the mesh in the world. */
int osk_shadow_thing_part(const f32 mn[3], const f32 mx[3], const f32 place[12], const OskShadowSun *sun, f32 low, u32 who, OskShadowPart *out);

#endif
