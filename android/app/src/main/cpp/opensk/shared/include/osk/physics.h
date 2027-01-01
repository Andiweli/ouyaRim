/* OSKY: the rigid bodies of movable objects (Havok bodies with a dynamic motion type: clutter, props, weapons,
 * debris). CONTRACT FILE (additive: no existing payload changes).
 *
 * File: an ordinary OSKP pak, `physics.osk` in the data root (optional: without it nothing moves), holding ONE entry:
 *   key = osk_path_key(OSK_PHYSICS_KEY_PATH), type = OSK_ASSET_RAW
 * Payload (little-endian): OskPhysHeader, OskPhysBody[body_count] (ascending mesh_key), f32 vert[vert_count][3],
 * f32 plane[plane_count][4], and (v3+) u32 fixed_base[fixed_base_count] (ascending STAT/SCOL base formIDs whose NIF
 * has a dynamic body — forced to MOTION_FIXED by TESV.exe 0x004e522c), u32 fixed_ref[fixed_ref_count] (ascending REFR
 * formIDs with defaultDisableHavokOnLoad script).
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
#include <osk/le_begin.h>

#define OSK_PHYSICS_KEY_PATH "physics/bodies.bin"
#define OSK_PHYSICS_MAGIC OSK_FOURCC('O', 'S', 'K', 'Y')
#define OSK_PHYSICS_VERSION 3u /* 2: compound bodies (pieces); 3: STAT/SCOL fixed_base + DisableHavokOnLoad fixed_ref */
#define OSK_PHYS_MAX_VERTS 32u
#define OSK_PHYS_MAX_PLANES 48u
#define OSK_PHYS_MAX_PIECES 24u /* of a hollow shape: a bucket has ten staves and a bottom, a kettle seventeen */

/* Native Skyrim LE Havok constants (TESV.exe):
 *   fMoveLimitMass:HAVOK = 95.0 kg (0x0123e34c -> 0x012d1c78, checked in 0x00d1a206 & 0x00d635c1)
 *   SkyrimLayer IDs referenced by bhkCollisionFilter (0x00d313e0) and bhkCharRigidBodyController (0x00d1a160) */
#define OSK_PHYS_MOVE_LIMIT_MASS 95.f
enum {
    OSK_PHYS_LAYER_CLUTTER = 4u,
    OSK_PHYS_LAYER_WEAPON = 5u,
    OSK_PHYS_LAYER_PROJECTILE = 6u,
    OSK_PHYS_LAYER_PROPS = 10u,
    OSK_PHYS_LAYER_TRAP = 14u,
    OSK_PHYS_LAYER_NONCOLLIDABLE = 15u,
    OSK_PHYS_LAYER_DEBRIS_SMALL = 19u,
    OSK_PHYS_LAYER_DEBRIS_LARGE = 20u
};

typedef struct OskPhysHeader {
    u32 magic, version, body_count, vert_count, plane_count;
    u32 fixed_base_count, fixed_ref_count, reserved; /* v3+: sorted u32 tables appended after planes (0 in v2) */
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

#include <osk/le_end.h>

#endif
