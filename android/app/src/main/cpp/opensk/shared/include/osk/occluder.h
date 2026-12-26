/* OSKO occluder table v1 (T-O1, 2026-12-08). CONTRACT FILE (additive: no existing payload changes).
 *
 * Purpose: CPU-side occlusion culling of exterior static refs (engine/world/occlusion.c). A large static ref carries a
 * few boxes, in its own object space, that lie INSIDE the opaque geometry of the ref and of the same-cell refs around
 * it (a house plus the door that fills its doorway): from every allowed camera position, a ray that reaches a box
 * point first crosses a drawn, depth-writing, front-facing (or two-sided) triangle of one of the box's contributor
 * refs. While those refs are drawn, the box can hide whatever lies behind it without hiding anything visible.
 *
 * File: an ordinary OSKP pak (pak.h), normally `occluders.osk`, holding ONE entry:
 *   key  = osk_synth_key(OSK_ASSET_OCCLUDER, 0, 0, 0), type = OSK_ASSET_OCCLUDER
 * Payload (offsets from the payload start, little-endian):
 *   OskOccluderHeader (64 B)
 *   OskOccluderCell[cell_count] @ cell_offset, sorted by cell_form_id ascending (binary search)
 *   OskOccluderBox[box_count]   @ box_offset, grouped by cell
 *   OskOccluderContrib[contrib_count] @ contrib_offset (contributor refs of each box)
 *
 * Built offline by `osk-occluders` (tools/oskc/main_occluders.cpp, occluder_build.cpp) from converted world + mesh
 * paks; no Skyrim data (the optional --data veto opens the ESMs read-only):
 *  - occluder refs: exterior refs without MARKER/FLORA/LIGHT/ACTIVATOR/CONTAINER/DISABLED/ENABLE_PARENT/BATCHED flags
 *    (doors only when the ESM says they are load doors, which never open); with --data also no ref/base script and
 *    no enable parent. Geometry = triangles of submeshes the renderer draws opaque with depth writes and no vertex
 *    motion (no alpha test/blend, decal, no-zwrite, effect, sky, water, refraction, tree-anim, animated, billboard);
 *  - per frame ref (a large occluder ref): the ref's triangles plus those of same-cell occluder refs overlapping its
 *    AABB, in the frame ref's object space; solid voxelisation + 6-connected flood fill from outside; the unreached,
 *    non-surface voxels are the interior; greedy largest axis-aligned boxes inside it, half a voxel (`inset`) away
 *    from every triangle;
 *  - the bottom of the grid may be sealed (meshes are open where they meet the ground) and the top cut (open roofs);
 *    every box is then validated by casting rays from sampled camera positions (rings around the geometry at three
 *    radii and exterior voxels inside it, at every voxel layer from cam_z_min up) to 4x4 points per box face. The
 *    highest height up to which every ray is blocked by a front-facing triangle becomes cam_z_max; a failing ray moves
 *    the box face it reached inward and the best volume x height-coverage variant is kept. The refs owning the
 *    blocking triangles are the box's contributors.
 *
 * Runtime rules (engine/world): a box is used only when
 *  - its cell is resident and the cell payload matches (OskOccluderCell.cell_src_size and ref_count, and the frame
 *    ref's form id), and the frame ref and every contributor are, this frame, either drawn at full scale (not hidden,
 *    not fading, mesh resident) or outside the view frustum (a ref outside the frustum blocks no ray inside it);
 *  - the camera, in the frame ref's object space, has z in [cam_z_min, cam_z_max] and lies outside keep_min/keep_max
 *    (the interior region holding the box plus its walls);
 *  - per-mesh LOD (T-E6) cannot draw a level of a contributor whose error exceeds the box inset: for every drawn
 *    contributor, lod_px * (|sphere centre - camera| + radius) / proj_scale <= OskOccluderContrib.lod_err (the
 *    renderer only draws level l when error[l] * scale * proj_scale / distance < lod_px, osk/mesh.h).
 * Validation is sampled, not a proof; the HOST oracle (osk-sim OSK_OCC_ORACLE) measures false culls against a
 * full-resolution depth reference.
 */
#ifndef OSK_OCCLUDER_H
#define OSK_OCCLUDER_H

#include "types.h"

#define OSK_OCCLUDER_MAGIC OSK_FOURCC('O', 'S', 'K', 'O')
#define OSK_OCCLUDER_VERSION 1

typedef struct OskOccluderHeader {
    u32 magic;          /* OSK_OCCLUDER_MAGIC */
    u16 version;        /* OSK_OCCLUDER_VERSION */
    u16 header_size;    /* sizeof(OskOccluderHeader) */
    u32 cell_count;
    u32 cell_offset;    /* OskOccluderCell[cell_count] */
    u32 box_count;
    u32 box_offset;     /* OskOccluderBox[box_count] */
    u32 contrib_count;
    u32 contrib_offset; /* OskOccluderContrib[contrib_count] */
    u32 reserved[8];
} OskOccluderHeader;
OSK_STATIC_ASSERT(sizeof(OskOccluderHeader) == 64, "OskOccluderHeader size");

typedef struct OskOccluderCell {
    u32 cell_form_id;   /* OskCellHeader.form_id */
    u32 cell_src_size;  /* source OSKC payload size (staleness check) */
    u32 ref_count;      /* OskCellHeader.ref_count (staleness check) */
    u32 first_box;      /* index into OskOccluderBox[] */
    u32 box_count;
    u32 reserved;
} OskOccluderCell;      /* 24 B */
OSK_STATIC_ASSERT(sizeof(OskOccluderCell) == 24, "OskOccluderCell size");

typedef struct OskOccluderBox {
    u32 ref_form_id;    /* frame ref form id (staleness check) */
    u16 ref_index;      /* frame ref: index into the cell's OskCellRef table; the box is in its object space */
    u16 contrib_count;  /* contributor refs (the frame ref is always listed) */
    u32 contrib_first;  /* index into OskOccluderContrib[] */
    f32 min[3];         /* object-space box */
    f32 max[3];
    f32 keep_min[3];    /* keep-out AABB (object space): the box is unusable while the camera is inside it */
    f32 keep_max[3];
    f32 cam_z_min;      /* the box occludes only for a camera whose object-space z is in [cam_z_min, cam_z_max] */
    f32 cam_z_max;      /* 3.4e38 = no upper limit */
    f32 inset;          /* minimum distance from the box to the occluder triangles (object units) */
    u32 flags;          /* reserved, 0 */
    u32 reserved;       /* 0 */
} OskOccluderBox;       /* 80 B */
OSK_STATIC_ASSERT(sizeof(OskOccluderBox) == 80, "OskOccluderBox size");

typedef struct OskOccluderContrib {
    u16 ref_index;      /* index into the cell's OskCellRef table */
    u16 reserved;       /* 0 */
    f32 lod_err;        /* world-space error (mesh LOD error x ref scale) of the contributor's finest LOD level whose
                           error exceeds the box inset in world units; 3.4e38 = no such level (no LODs or all finer) */
} OskOccluderContrib;   /* 8 B */
OSK_STATIC_ASSERT(sizeof(OskOccluderContrib) == 8, "OskOccluderContrib size");

#endif
