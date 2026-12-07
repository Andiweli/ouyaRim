/* OSKH collision payload v1 -- PROPOSED CONTRACT (Agent B4). Lead: move to shared/include/osk/collision.h
 * (or merge into engine/game/collision.h) when accepted.
 *
 * One payload per mesh that has player-solid Havok collision, stored in collision.osk:
 *   key  = osk_collision_key(mesh_key) = osk_synth_key(OSK_ASSET_COLLISION, (u32)mesh_key, (u32)(mesh_key >> 32), 0)
 *          with mesh_key = osk_path_key("meshes/....nif") (the same key the OSKM render mesh uses)
 *   type = OSK_ASSET_COLLISION
 * Meshes without (solid) collision have NO entry: the runtime treats a missing key as "no collision".
 *
 * Payload = 1..N "parts" (N > 1 only when a mesh has more than 65535 welded vertices). Each part is:
 *   OskColShape blob exactly as produced by engine/game/collision.c osk_colshape_build() (magic 'OSKH',
 *   node/vert/index offsets relative to the PART start), followed (4-aligned) by an OskColShapeExt, the
 *   material table and the per-triangle material indices; the next part starts 16-aligned.
 *   OskColShape.reserved = offset of OskColShapeExt from the part start (0 = no extension; F's runtime
 *   currently ignores the field, so parts are usable with osk_collision_add_instance() as-is).
 * Everything is offsets, u32/f32/u16/u8 only, no pointers, no size_t: identical on 64-bit hosts and
 * 32-bit ARM (static asserts below). The payload must be 4-byte aligned (pak payloads are 64-aligned).
 *
 * Coordinates: mesh object space, Skyrim units (Havok units * 69.99124), the same space as the OSKM mesh
 * of the same NIF, so one REFR world matrix places both.
 */
#ifndef OSK_COLLISION_FORMAT_H
#define OSK_COLLISION_FORMAT_H

#include <osk/hash.h>
#include <osk/pak.h>
#include <osk/types.h>

#define OSK_COLEXT_MAGIC OSK_FOURCC('O', 'S', 'K', 'X')
#define OSK_COLEXT_VERSION 1

/* OskColShapeExt.flags */
enum {
    OSK_COLX_HAS_ANIMSTATIC = 1u << 0, /* some triangles came from L_ANIMSTATIC bodies (doors, gates:
                                          baked in the NIF's bind pose) */
    OSK_COLX_HAS_STAIRHELPER = 1u << 1 /* invisible L_STAIRHELPER ramps present (character-only) */
};

typedef struct OskColShapeExt {
    u32 magic;               /* OSK_COLEXT_MAGIC */
    u16 version;             /* OSK_COLEXT_VERSION */
    u16 part_index;          /* 0..part_count-1 */
    u16 part_count;          /* total parts in this payload */
    u16 material_count;      /* entries in the material table */
    u32 next_part_offset;    /* from THIS part's start to the next part's OskColShape, 0 = last part */
    u32 material_offset;     /* from part start: u32 havok_material[material_count] (SkyrimHavokMaterial CRC,
                                e.g. MATT record "Havok ID"; for footstep / impact sets) */
    u32 tri_material_offset; /* from part start: u8 tri_material[tri_count], index into the material table,
                                in the shape's BVH leaf triangle order (same order as its u16 index array) */
    u32 flags;               /* OSK_COLX_* */
    u32 layer_mask_lo;       /* SkyrimLayers that contributed triangles to the whole payload (bits 0..31) */
    u32 layer_mask_hi;       /* (bits 32..63) */
    u32 total_tri_count;     /* sum over all parts */
    f32 total_min[3];        /* AABB over all parts (object space) */
    f32 total_max[3];
} OskColShapeExt;            /* 64 B */
OSK_STATIC_ASSERT(sizeof(OskColShapeExt) == 64, "OskColShapeExt size");

static inline u64 osk_collision_key(u64 mesh_key) {
    return osk_synth_key(OSK_ASSET_COLLISION, (u32)mesh_key, (u32)(mesh_key >> 32), 0);
}

#endif
