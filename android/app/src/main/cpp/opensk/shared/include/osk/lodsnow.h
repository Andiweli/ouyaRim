/* OSLS distant-object snow table v1 (T-LODSNOW, 2026-12-10). CONTRACT FILE (additive: no existing payload changes).
 *
 * Purpose: two facts about the object LOD blocks (.bto) which the converted meshes lost:
 *  - their normal maps are tangent-space (only the .btr terrain's are model-space), but the converter marked them
 *    OSK_MAT_MODEL_SPACE_NORMALS: every distant rock was lit as if it faced the same way;
 *  - the shapes named "objsnow" / "objsnowHD" are drawn by the game with its LOD snow material. They share their texture
 *    with the bare ones ("Obj" / "objHD"), so the converter merged them into one submesh.
 * This side table names the meshes and the vertices, so the 261 MB block pak does not have to be rebuilt.
 *
 * File: an ordinary OSKP pak (pak.h), normally `lodsnow.osk` in the data root (optional), holding ONE entry:
 *   key = osk_path_key(OSK_LODSNOW_KEY_PATH), type = OSK_ASSET_RAW
 * Payload (little-endian, offsets from the payload start):
 *   OskLodSnowHeader (32 B)
 *   OskLodSnowEntry[entry_count] @ entry_offset, sorted by mesh_key ascending (binary search), one per .bto mesh
 *   run data @ data_offset
 *
 * Runs of one entry: LEB128 vertex counts, alternately bare and snow, starting with bare (which may be 0), covering
 * exactly vertex_count vertices. data_size 0 = no snow vertex.
 *
 * Runtime: an entry matches a mesh only when payload size and header hash are the same. The residency layer then clears
 * the material's model-space flag (and the normal map, unless the per-pixel snow below uses it) and, with snow, sets
 * OSK_MAT_LOD_SNOW and zeroes the vertex colour ALPHA of the bare vertices (the snow ones keep theirs: the HD shapes'
 * alpha is part of the rule, the others store 255). Per vertex (lod_snow.txt 2) lodsnow_v.cg blends the snow in by
 *   w = clamp(1.1 * n.z + 2.9 * alpha - 1.26, 0, 0.88)                (0 for alpha 0)
 *
 * The original decides per pixel, hard edge (n = normal-mapped, noise = projectednoise.dds, va = vertex alpha):
 *   objsnow    n.z * va - cos(100 deg)                 > 0.25 * noise    (SnowLODMaterial)
 *   objsnowHD  n.z - cos(87 deg) + 2.5 * (va - 0.5)    > 0.45 * noise    (SnowLODMaterialHD)
 * w is the covered part of the surface for a vertex normal, computed by sampling that rule over the game's own normal map
 * (mountainslab02_n for the HD shapes, the object atlas for the others) and noise texture. HD shapes, alpha 0.42:
 *   n.z      1.0   0.9   0.8   0.7   0.6   0.5   0.4   0.3   0.2   0.1   0
 *   covered  0.96  0.91  0.83  0.72  0.59  0.47  0.36  0.26  0.18  0.13  0.08
 * The plain ones are 0.86 covered down to n.z = 0.5 and 0.63 at 0. */
#ifndef OSK_LODSNOW_H
#define OSK_LODSNOW_H

#include <osk/types.h>

#define OSK_LODSNOW_KEY_PATH "env/lodsnow.bin"
#define OSK_LODSNOW_MAGIC OSK_FOURCC('O', 'S', 'L', 'S')
#define OSK_LODSNOW_VERSION 1u

typedef struct OskLodSnowHeader {
    u32 magic;        /* OSK_LODSNOW_MAGIC */
    u16 version;      /* OSK_LODSNOW_VERSION */
    u16 header_size;  /* sizeof(OskLodSnowHeader) */
    u32 entry_count;
    u32 entry_offset;
    u32 data_offset;
    u32 data_size;
    u32 reserved[2];
} OskLodSnowHeader;   /* 32 B */
OSK_STATIC_ASSERT(sizeof(OskLodSnowHeader) == 32, "OskLodSnowHeader size");

/* The plain snow shapes follow the HD rule and colour: the level 8 blocks, which the app draws from 5 cells on where the
 * original (at its High settings) still draws level 4 and its HD shapes. */
#define OSK_LODSNOW_AS_HD 1u

typedef struct OskLodSnowEntry {
    u64 mesh_key;
    u32 src_size;     /* pak entry size of the mesh this was made from (staleness check) */
    u32 header_hash;  /* osk_lodsnow_hash() of its OskMeshHeader (staleness check) */
    u32 vertex_count;
    u32 data_first;   /* byte offset into the run data */
    u32 data_size;    /* bytes; 0 = no snow vertex */
    u32 flags;        /* OSK_LODSNOW_* */
} OskLodSnowEntry;    /* 32 B */
OSK_STATIC_ASSERT(sizeof(OskLodSnowEntry) == 32, "OskLodSnowEntry size");

/* The snow colour (display space, as the textures): [0] plain = SnowLODMaterial 00050372, [1] HD = SnowLODMaterialHD
 * 0006AE38: the shapes whose material has vertex colours. */
static const f32 k_osk_lodsnow_color[2][3] = {{0.369f, 0.412f, 0.459f}, {0.475f, 0.518f, 0.569f}};

/* Per-pixel mode (lod_snow.txt 3, lodsnowpx_v/f): the HD rule runs on the normal map's texel with the noise at its mean
 * (0.415), w = saturate(4 * (n.z + 2.5 * alpha - 1.489) + 0.5). The plain shapes' rule, n.z + 0.070 > 0, is the same rule
 * at alpha (1.489 + 0.070) / 2.5 = 0.624. */
#define OSK_LODSNOW_PLAIN_ALPHA 159
#define OSK_LODSNOW_HD_ALPHA 112 /* 0.44, the HD snow shapes' mean */

static inline u32 osk_lodsnow_hash(const void *mesh_header, u32 bytes) {
    const u8 *p = (const u8 *)mesh_header;
    u32 h = 2166136261u;
    for (u32 i = 0; i < bytes; i++) h = (h ^ p[i]) * 16777619u;
    return h;
}

#endif
