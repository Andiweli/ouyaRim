/* What a mesh hides: its opaque, one-sided surface with few triangles, a little inside the real one, for the software
 * occlusion test (world/occ_neon.h). Taken from the mesh when it arrives (IO thread), made simple later on a thread that only
 * gets what the others leave: 6 ms a mesh on the Vita, 50 for the worst, which loading must not wait for. */
#ifndef OSK_ASSET_MESH_OCCLUDER_H
#define OSK_ASSET_MESH_OCCLUDER_H

#include <osk/mesh.h>
#include <osk/types.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Some neighbouring triangles of the shape (at most OSK_MESH_OCCLUDER_PART) with points of their own: of the wall of a cave, which is
 * one mesh all around whoever is in it, three quarters were not in the picture and used up what there is time for. */
#define OSK_MESH_OCCLUDER_PART 40u
typedef struct OskMeshOccluderPart {
    f32 mid[3], radius;
    f32 facing[3], area; /* the sum of its triangles' normals, each as long as its triangle is large */
    u16 vert_first, vert_count, tri_first, tri_count;
} OskMeshOccluderPart;

typedef struct OskMeshOccluder {
    u16 vert_count, tri_count, part_count, pad;
    f32 area_score;
    /* followed by f32 verts[vert_count * 3], OskMeshOccluderPart parts[part_count], u16 tris[tri_count * 3] (points of the shape) */
} OskMeshOccluder;

/* What it is made of: the opaque triangles of a mesh, vertices at one place joined. One block, freed with oskshim_free. */
typedef struct OskMeshOccluderInput {
    struct OskMeshOccluderInput *next; /* for whoever holds it, like the next two */
    u32 owner;
    OskMeshOccluder *made;
    u32 bytes, point_count, tri_count;
    f32 size, lod_err;
    int late;  /* the one there is already will do for now */
    /* followed by f32 points[point_count * 3], then u16 tris[tri_count * 3] */
} OskMeshOccluderInput;

/* Working memory of the two steps: one step at a time in each. */
typedef struct OskMeshOccluderReader OskMeshOccluderReader;
typedef struct OskMeshOccluderWork OskMeshOccluderWork;
size_t osk_mesh_occluder_reader_size(void);
size_t osk_mesh_occluder_work_size(void);

/* payload: a mesh payload of the pak (osk/mesh.h); have: the area of a shape there is for it already (occmesh.osk), 0 = none.
 * NULL = it hides nothing worth asking. */
OskMeshOccluderInput *osk_mesh_occluder_read(OskMeshOccluderReader *r, const u8 *payload, u32 size, f32 have);
/* NULL = cannot be made simple enough. Freed with oskshim_free. */
OskMeshOccluder *osk_mesh_occluder_build(OskMeshOccluderWork *w, const OskMeshOccluderInput *in);
static inline const f32 *osk_mesh_occluder_verts(const OskMeshOccluder *o) { return (const f32 *)(const void *)(o + 1); }
static inline const OskMeshOccluderPart *osk_mesh_occluder_parts(const OskMeshOccluder *o) {
    return (const OskMeshOccluderPart *)(const void *)(osk_mesh_occluder_verts(o) + (u32)o->vert_count * 3u);
}
static inline const u16 *osk_mesh_occluder_tris(const OskMeshOccluder *o) { return (const u16 *)(const void *)(osk_mesh_occluder_parts(o) + o->part_count); }

#ifdef __cplusplus
}
#endif
#endif
