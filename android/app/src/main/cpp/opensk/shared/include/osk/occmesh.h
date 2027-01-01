/* OSOM conservative triangle + terrain occluder table v1 (T-NEON2, Plan #8). CONTRACT FILE (additive).
 *
 * Purpose: fast NEON software occlusion culling (engine/world/occ_neon.c) for walled cities like Whiterun where
 * thin opaque retaining walls, towers, ramparts and house shells block 40-60% of static draws and hidden actors,
 * yet have no watertight interior for T-O1's solid box carving.
 *
 * File: an ordinary OSKP pak (`occmesh.osk`), holding ONE entry:
 *   key  = osk_synth_key(OSK_ASSET_OCCMESH, 0, 0, 0), type = OSK_ASSET_OCCMESH
 * Payload (offsets from payload start, little-endian):
 *   OskOccMeshHeader (64 B)
 *   OskOccMeshEntry[mesh_count]    @ mesh_offset, sorted by mesh_key ascending (binary search at cell load)
 *   f32[vert_count * 3]            @ vert_offset (object-space XYZ, pushed strictly inward along -normal)
 *   u16[tri_count * 3]             @ tri_offset  (CCW front-facing triangle indices relative to entry.first_vert)
 *   OskOccTerrainCell[cell_count]  @ cell_offset, sorted by (world_form_id, grid_y, grid_x) ascending
 *
 * Conservativity (0 false culls verified against 960x544 OSK_OCC_ORACLE):
 *  - Built offline by `osk-occmesh` (tools/oskc/main_occmesh.cpp) from converted world + mesh paks.
 *  - Only strictly opaque, single-sided, depth-writing static submeshes (no alpha test/blend, decal, two-sided,
 *    no-zwrite, foliage, water, effect, sky, animated, billboard, skinned) with sliver triangles filtered out.
 *  - Simplified with meshopt_SimplifyLockBorder (never bridges open windows/doorways), vertices pushed strictly
 *    inward along outward normals by (max_dev + margin), and open boundary vertices inset along the surface.
 *  - Terrain cells store a 5x5 coarse heightfield (32 tris/cell) lowered so every coarse triangle lies strictly
 *    below every fine terrain vertex.
 *  - Runtime rasterises at 128x72 with watertight top-left fill, applies a NEON 3x3 morphological min erosion
 *    (pulling every silhouette inward by >= 1 low-res px = 7.5 full-res px and guaranteeing pixel-square depth
 *    conservativity), builds an 8x8 tile-min Hi-Z buffer, and tests OBBs with a relative depth safety margin.
 */
#ifndef OSK_OCCMESH_H
#define OSK_OCCMESH_H

#include "types.h"
#include <osk/le_begin.h>

#define OSK_OCCMESH_MAGIC OSK_FOURCC('O', 'S', 'O', 'M')
#define OSK_OCCMESH_VERSION 1

typedef struct OskOccMeshHeader {
    u32 magic;       /* OSK_OCCMESH_MAGIC */
    u16 version;     /* OSK_OCCMESH_VERSION */
    u16 header_size; /* sizeof(OskOccMeshHeader) */
    u32 mesh_count;
    u32 mesh_offset; /* OskOccMeshEntry[mesh_count], sorted by mesh_key ascending */
    u32 vert_count;
    u32 vert_offset; /* f32[vert_count * 3] */
    u32 tri_count;
    u32 tri_offset;  /* u16[tri_count * 3] */
    u32 cell_count;
    u32 cell_offset; /* OskOccTerrainCell[cell_count], sorted by (world_form_id, grid_y, grid_x) */
    u32 reserved[6];
} OskOccMeshHeader;
OSK_STATIC_ASSERT(sizeof(OskOccMeshHeader) == 64, "OskOccMeshHeader size");

typedef struct OskOccMeshEntry {
    u64 mesh_key;      /* OSKM asset key */
    u32 first_vert;    /* vertex index offset (each vertex = 3 x f32) */
    u32 first_tri;     /* triangle index offset (each tri = 3 x u16, local to first_vert) */
    u16 vert_count;
    u16 tri_count;
    u16 flags;         /* reserved, 0 */
    u16 reserved;
    f32 area_score;    /* total opaque surface area (object units^2) for screen-footprint priority */
    f32 bounds_min[3]; /* object-space AABB of occluder verts */
    f32 bounds_max[3];
    u32 pad;           /* explicit 8-byte alignment parity between 32-bit Vita and 64-bit host */
} OskOccMeshEntry;
OSK_STATIC_ASSERT(sizeof(OskOccMeshEntry) == 56, "OskOccMeshEntry size");

typedef struct OskOccTerrainCell {
    u32 world_form_id;
    s16 grid_x, grid_y;
    f32 z_min, z_max;
    OSK_NATIVE_F32(h, 25); /* (world.c turns them once on a big-endian CPU)  5x5 coarse conservative heights h[iy * 5 + ix], strictly below fine terrain */
} OskOccTerrainCell;
OSK_STATIC_ASSERT(sizeof(OskOccTerrainCell) == 116, "OskOccTerrainCell size");

#include <osk/le_end.h>

#endif
