/* OSKY: the rigid bodies of movable objects (Havok bodies with a dynamic motion type: clutter, props, weapons,
 * debris). CONTRACT FILE (additive: no existing payload changes).
 *
 * File: an ordinary OSKP pak, `physics.osk` in the data root (optional: without it nothing moves), holding ONE entry:
 *   key = osk_path_key(OSK_PHYSICS_KEY_PATH), type = OSK_ASSET_RAW
 * Payload (little-endian): OskPhysHeader, OskPhysBody[body_count] (ascending mesh_key), f32 vert[vert_count][3],
 * f32 plane[plane_count][4].
 *
 * Built offline by osk-physics from the meshes the world places: one body per mesh whose collision is ONE dynamic
 * rigid body (meshes with several bodies, or a fixed body beside a dynamic one, are left out and stay where they are
 * placed). Its shape is the convex hull of the body's havok shape (at most OSK_PHYS_MAX_VERTS corners), in the mesh's
 * object space (Skyrim units, the same space as the OSKM mesh, so the REFR world matrix places both): planes are
 * n.p <= d inside, n unit length (corners: the whole shape's hull; planes: the hull's, or a hollow shape's pieces). Mass and inertia come from the havok body (kg, kg * unit^2 about the centre of mass,
 * in the frame `rot` turns to object space). */
#ifndef OSK_PHYSICS_FORMAT_H
#define OSK_PHYSICS_FORMAT_H

#include <osk/types.h>

#define OSK_PHYSICS_KEY_PATH "physics/bodies.bin"
#define OSK_PHYSICS_MAGIC OSK_FOURCC('O', 'S', 'K', 'Y')
#define OSK_PHYSICS_VERSION 2u /* 2: compound bodies (pieces) */
#define OSK_PHYS_MAX_VERTS 32u
#define OSK_PHYS_MAX_PLANES 48u

typedef struct OskPhysHeader {
    u32 magic, version, body_count, vert_count, plane_count, reserved[3];
} OskPhysHeader;
OSK_STATIC_ASSERT(sizeof(OskPhysHeader) == 32, "OskPhysHeader size");

typedef struct OskPhysBody {
    u64 mesh_key;            /* osk_path_key("meshes/....nif") */
    f32 mass;                /* kg (havok) */
    f32 friction, restitution, lin_damp, ang_damp;
    f32 com[3];              /* centre of mass, object space */
    f32 inertia[3];          /* principal moments about the centre of mass, kg * unit^2, in the `rot` frame */
    f32 rot[9];              /* inertia frame -> object space, row major */
    f32 radius;              /* of the bounding sphere about com */
    u32 vert_first, plane_first;
    u16 vert_count, plane_count;
    u32 material;            /* SkyrimHavokMaterial CRC (impact sounds) */
    u8 layer, motion, quality;
    u8 pieces;               /* 0: the planes are the hull's. N > 1: a hollow shape of N convex pieces (an open crate, a
                              * bucket): its planes are N groups, each a marker {0, 0, 0, count} and then count planes */
} OskPhysBody;
OSK_STATIC_ASSERT(sizeof(OskPhysBody) == 112, "OskPhysBody size");

#endif
