/* The detail levels of a static mesh with what they lack at its open edges.
 *
 * Walls, floors and ceilings are built of pieces that meet edge to edge. The converter simplifies each piece on its own, its
 * open edges too: a level leaves out some of an edge's corners and goes straight across, the piece beside it still has them
 * (or left out others), and the background shines through between the two. A brim is the thin area between the level's edge
 * and the full one, made of vertices the mesh has: drawn with the level, the piece reaches as far as it does in full.
 *
 * osk_mesh_levels_build gives the index lists of all levels anew, each with its brim right behind it, so that the two go out
 * in one draw. */
#ifndef OSK_ASSET_MESH_BRIM_H
#define OSK_ASSET_MESH_BRIM_H

#include <osk/mesh.h>
#include <osk/types.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct OskMeshLevels {
    u32 index_count;       /* of all */
    u16 submeshes, levels; /* levels: the detail levels, without the full one */
    /* OskMeshLodRange range[levels * submeshes], as in the mesh's OskMeshLodTable but into the u16 indices that follow
     * (relative to OskSubmesh.vertex_first) */
} OskMeshLevels;

static inline const OskMeshLodRange *osk_mesh_levels_ranges(const OskMeshLevels *l) { return (const OskMeshLodRange *)(l + 1); }
static inline const u16 *osk_mesh_levels_indices(const OskMeshLevels *l) {
    return (const u16 *)(osk_mesh_levels_ranges(l) + (u32)l->levels * l->submeshes);
}

/* For a whole OSKM payload in cached memory (free() it); NULL = its levels lack nothing, or the mesh is not of that kind
 * (people, leaves, distant land). IO thread. */
OskMeshLevels *osk_mesh_levels_build(const void *payload, u32 size);

#ifdef __cplusplus
}
#endif
#endif
