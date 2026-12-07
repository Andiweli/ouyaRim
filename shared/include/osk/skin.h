/* OSKM skinned-mesh extension, contract v1 (owner Agent B4, adopted by lead 2026-12-08; companion of mesh.h).
 *
 * A skinned mesh is a normal OSKM payload (mesh.h) with
 *   OskMeshHeader.vertex_format = OSK_VF_SKINNED (stride 32: STATIC_NM layout + u8 bone_idx[4] @24 + u8 bone_wt[4] @28)
 *   OskMeshHeader.flags        |= OSK_MESH_F_SKINNED
 *   OskMeshHeader.reserved[0]   = offset (from payload start, 16-aligned) of an OskSkinHeader; reserved[1] = 0.
 * Key: osk_path_key("meshes/actors/....nif"), type OSK_ASSET_MESH, stored in actors.osk (or meshes.osk).
 *
 * Vertex positions/normals/tangents are in mesh object space in the BIND pose (the NIF's own node transforms
 * baked, exactly like static meshes). Bone weights are u8 normalised so the 4 weights of a vertex sum to
 * exactly 255; unused slots have weight 0 and index 0. bone_idx indexes the SUBMESH palette.
 *
 * Skinning: for mesh bone b, skin matrix M_b = Pose_model[skeleton_bone(b)] * inv_bind[b]
 * (3x4 row-major, column vectors, like every OSK matrix), where Pose_model is the bone's transform relative to
 * the skeleton/actor root ("NPC Root [Root]" parent space = the NIF root space). For submesh s the renderer
 * uploads palette[s.palette_first + j] -> M_b for j < s.palette_count as uBones[j*3 + 0..2] (3 float4 rows) and
 * the vertex shader computes p' = sum_k (w_k / 255) * uBones[idx_k] * p.
 * Bone binding: bone_hash[b] = osk_fnv1a64(exact NIF node name bytes, strlen, OSK_FNV64_OFFSET), case-sensitive,
 * e.g. "NPC L Thigh [LThg]". The skeleton converter (F2, OSKS) must expose the same hash per skeleton bone.
 * Several mesh bones may share a hash if different shapes bound the same node with different bind matrices.
 *
 * Palette limit: OSK_SKIN_MAX_PALETTE bones per draw (see docs/skin/README.md for the GXM rationale);
 * Skyrim partitions larger than that are split by triangles.
 */
#ifndef OSK_SKIN_FORMAT_H
#define OSK_SKIN_FORMAT_H

#include <osk/types.h>

#define OSK_SKIN_MAGIC OSK_FOURCC('O', 'S', 'K', 'W')
#define OSK_SKIN_VERSION 1
#define OSK_SKIN_MAX_PALETTE 64
#define OSK_MESH_F_SKINNED 0x0001u /* OskMeshHeader.flags */

typedef struct OskSkinHeader {
    u32 magic;                /* OSK_SKIN_MAGIC */
    u16 version;              /* OSK_SKIN_VERSION */
    u16 bone_count;           /* mesh bones */
    u16 submesh_count;        /* == OskMeshHeader.submesh_count */
    u16 max_palette;          /* largest palette_count of any submesh (<= OSK_SKIN_MAX_PALETTE) */
    u32 bone_hash_offset;     /* u64 bone_hash[bone_count]        (16-aligned, from payload start) */
    u32 inv_bind_offset;      /* f32 inv_bind[bone_count][12]     mesh space -> bone space at bind, 3x4 row-major */
    u32 bone_name_offset;     /* u32 name_offset[bone_count] -> NUL-terminated names (from payload start; debug/tools) */
    u32 palette_offset;       /* OskSkinSubmesh[submesh_count], parallel to OskSubmesh[] */
    u32 palette_index_offset; /* u16 mesh_bone[palette_index_count] */
    u32 palette_index_count;
    u32 reserved[3];
} OskSkinHeader;              /* 48 B */
OSK_STATIC_ASSERT(sizeof(OskSkinHeader) == 48, "OskSkinHeader size");

typedef struct OskSkinSubmesh {
    u32 palette_first;        /* first entry in mesh_bone[] */
    u16 palette_count;        /* bones used by this draw */
    u16 body_part;            /* BSDismemberSkinInstance body part (SBP_30_HEAD=30, 32 BODY, 33 HANDS, 37 FEET,
                                 38 CALVES, 230 SBP_230_HEAD ...), 0xFFFF = none (plain NiSkinInstance) */
    u16 part_flags;           /* BSDismemberSkinInstance partition flags (bit0 editor visible, bit8 start net boneset) */
    u16 reserved;
} OskSkinSubmesh;             /* 12 B */
OSK_STATIC_ASSERT(sizeof(OskSkinSubmesh) == 12, "OskSkinSubmesh size");

#endif
