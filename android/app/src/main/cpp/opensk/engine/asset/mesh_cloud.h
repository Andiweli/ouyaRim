/* The outermost points of a skinned mesh, bone by bone: enough to tell what a body with its clothes and armour looks like from
 * any side, for the shadow it throws (anim/shadow_shape.h). Made when the mesh arrives, in its bind pose; a vertex belongs to the
 * bone that moves it most. */
#ifndef OSK_ASSET_MESH_CLOUD_H
#define OSK_ASSET_MESH_CLOUD_H

#include <osk/types.h>

#define OSK_CLOUD_AXES 7 /* along x, y, z and the four diagonals, both ways */

typedef struct OskMeshCloud {
    u32 bytes; /* of the whole block */
    u32 submeshes, slots;
    f32 scale[3], bias[3]; /* of the points */
    /* then u32 slot[submeshes + 1]: where a submesh's bones (its palette) begin; u32 at[slots + 1]: where a bone's points do;
     * s16 point[][3] */
} OskMeshCloud;
static inline const u32 *osk_cloud_slot(const OskMeshCloud *c) { return (const u32 *)(const void *)(c + 1); }
static inline const u32 *osk_cloud_at(const OskMeshCloud *c) { return osk_cloud_slot(c) + c->submeshes + 1u; }
static inline const s16 *osk_cloud_points(const OskMeshCloud *c) { return (const s16 *)(const void *)(osk_cloud_at(c) + c->slots + 1u); }

/* From a whole, valid skinned OSKM payload in cached memory, NULL otherwise (free() it). Any thread. */
OskMeshCloud *osk_mesh_cloud_build(const void *payload, u32 size);

#endif
