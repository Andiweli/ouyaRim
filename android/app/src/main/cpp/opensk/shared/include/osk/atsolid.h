/* OSAS "alpha test never discards" sidecar v1 (T-ALPHA, 2026-12-09). CONTRACT FILE (additive: no existing payload
 * changes).
 *
 * Purpose: many converted materials carry an NiAlphaProperty alpha test whose texture alpha x vertex alpha x material
 * alpha is above the reference everywhere the mesh samples it (e.g. walkways, thatch, plank floors: the texture is
 * solid, the alpha test is an authoring leftover). On the Vita's TBDR such a surface still pays the punch-through cost
 * (every fragment shaded, opaque surfaces behind it shaded too) and loses its normal map (alpha-tested materials use
 * the lit_at_f family). This table lists those materials so the runtime can draw them as opaque.
 *
 * File: an ordinary OSKP pak (pak.h), normally `atsolid.osk`, holding ONE entry:
 *   key  = osk_synth_key(OSK_ASSET_ATSOLID, 0, 0, 0), type = OSK_ASSET_ATSOLID
 * Payload layout (offsets from the payload start, little-endian):
 *   OskAtSolidHeader (32 B)
 *   OskAtSolidEntry[entry_count] @ entry_offset, sorted by mesh_key ascending (binary search), one per mesh
 *
 * Built offline from already-converted mesh + texture paks (`osk-view --atsolid-scan OUT`, tools/oskview); derived
 * data, never committed. A material is listed only when, for EVERY submesh that uses it and every triangle, the
 * minimum texture alpha over the triangle's UV bounding box (+1 texel, every mip level, wrap and clamp covered) times
 * the minimum runtime vertex opacity is above alpha_ref + OSK_ATSOLID_MARGIN / 255. Bilinear / trilinear filtering
 * only blends texels inside that box, so the GPU's alpha test can never fail. Excluded (alpha can change at
 * runtime or the material is not a plain lit surface): ALPHA_BLEND, EFFECT, WATER, SKY, REFRACTION, DECAL, NO_ZWRITE,
 * SHADER_ANIM (UV scroll / alpha / alpha-ref tracks), skinned meshes (actor fades, hair), and materials beyond index 31.
 * Runtime vertex opacity follows the shader ABI: FOLIAGE / TREE_ANIM and LOD materials ignore vertex alpha (EMIT.a
 * only); others use vertex alpha x EMIT.a.
 *
 * Staleness: each entry records the source pak entry's offset and size; the runtime ignores an entry whose currently
 * mounted mesh entry differs (rebuild the sidecar after republishing a mesh pak).
 */
#ifndef OSK_ATSOLID_H
#define OSK_ATSOLID_H

#include "types.h"

#define OSK_ATSOLID_MAGIC OSK_FOURCC('O', 'S', 'A', 'S')
#define OSK_ATSOLID_VERSION 1
#define OSK_ATSOLID_MARGIN 2 /* alpha units (of 255) kept above alpha_ref: half precision + UBC decode rounding */

typedef struct OskAtSolidHeader {
    u32 magic;        /* OSK_ATSOLID_MAGIC */
    u16 version;      /* OSK_ATSOLID_VERSION */
    u16 header_size;  /* sizeof(OskAtSolidHeader) */
    u32 entry_count;
    u32 entry_offset; /* OskAtSolidEntry[entry_count] */
    u32 materials;    /* total listed materials (informational) */
    u32 reserved[3];
} OskAtSolidHeader;
OSK_STATIC_ASSERT(sizeof(OskAtSolidHeader) == 32, "OskAtSolidHeader size");

typedef struct OskAtSolidEntry {
    u64 mesh_key;      /* mesh key (same as the OSKM pak entry) */
    u64 src_offset;    /* source OskPakEntry.offset (staleness check) */
    u32 src_size;      /* source OskPakEntry.size */
    u32 material_mask; /* bit i: material i's alpha test never discards */
} OskAtSolidEntry;
OSK_STATIC_ASSERT(sizeof(OskAtSolidEntry) == 24, "OskAtSolidEntry size");

#endif
