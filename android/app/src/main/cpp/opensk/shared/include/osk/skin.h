/* OSKM skinned-mesh extension, contract v1 (owner Agent B4, adopted by lead 2026-12-08; companion of mesh.h).
 *
 * A skinned mesh is a normal OSKM payload (mesh.h) with
 *   OskMeshHeader.vertex_format = OSK_VF_SKINNED (stride 32: STATIC_NM layout + u8 bone_idx[4] @24 + u8 bone_wt[4] @28)
 *   OskMeshHeader.flags        |= OSK_MESH_F_SKINNED
 *   OskMeshHeader.reserved[0]   = offset (from payload start, 16-aligned) of an OskSkinHeader; reserved[1] = 0, or the
 *                                 material animation table (OSK_MESH_F_MATANIM: the bows').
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
 * Skeleton binding [v1.3, B5 2026-12-08] (F2/B4 request): when the converter knew the actor's skeleton, it also
 * stores the OSKS bone index of every mesh bone:
 *   skel_bone_offset  -> u16 skel_bone[bone_count] (16-aligned, from payload start); OSK_ANIM_NO_BONE (0xFFFF) when
 *                        the bone is absent from that skeleton (e.g. armour extra bones, weapon/shield nodes);
 *   skeleton_key_lo/hi = lo/hi 32 bits of the OSKS pak key (osk_path_key of the skeleton .hkx in anims.osk).
 * Resolution: osk_anim_name_hash(mesh bone name) (FNV-1a 32, ASCII-lowercased; anim.h) looked up in the OSKS
 * OskSkelNameLookup table, confirmed against the OSKS name when present. skel_bone_offset == 0: not resolved
 * (runtime falls back to the hash lookup). For submesh s, palette entry j uses skeleton bone
 * skel_bone[mesh_bone[s.palette_first + j]], so M_j = Pose_model[skel_bone[...]] * inv_bind[mesh_bone[...]].
 * A mesh shared between skeletons (armour on male/female) is resolved against ONE skeleton (the converter's
 * pick, see actors_report); the runtime must re-resolve by hash when it binds to a different skeleton_key.
 *
 * Jaw bones [issue 4, lip sync] (osk-skin --lip): FaceGen shapes whose head part's expression .tri has a "BigAah"
 * morph share each vertex's weight with a jaw bone: the share of its BigAah movement that one rotation of the jaw (fitted
 * on the face) explains. A jaw bone is a second mesh bone named "NPC Head [Head]" with that head bone's inv_bind (one
 * per distinct head bind in the mesh), so runtimes that know nothing of jaws skin it as the head (rest pose, closed
 * mouth). It is marked by 18 bytes after its name's NUL: "OSKJAW" + f32 {angle, hinge y, hinge z}: BigAah as a rotation
 * about the x axis of that bone's mesh space (heads face +y) about (y, z). While the actor speaks the runtime opens it:
 * M_jaw = M_head * T(h) * Rx(angle * open) * T(-h), open 0..1.
 *
 * Palette limit: OSK_SKIN_MAX_PALETTE bones per draw (see docs/skin/README.md for the GXM rationale);
 * Skyrim partitions larger than that are split by triangles.
 */
#ifndef OSK_SKIN_FORMAT_H
#define OSK_SKIN_FORMAT_H

#include <osk/types.h>
#include <osk/le_begin.h>

#define OSK_SKIN_MAGIC OSK_FOURCC('O', 'S', 'K', 'W')
#define OSK_SKIN_VERSION 1
#define OSK_SKIN_MAX_PALETTE 64
#define OSK_MESH_F_SKINNED 0x0001u /* OskMeshHeader.flags */

/* A bow is there twice: rigid under its path's key (on the back, on the ground, in the menus), and skinned to its own
 * little skeleton (meshes/weapons/bow/character assets/skeleton.hkx) in bows.osk under that key ^ this. */
#define OSK_BOW_SKIN_KEY 0x5EC0B0B0A5B0A57Bull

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
    u32 skel_bone_offset;     /* [v1.3] u16 skel_bone[bone_count] or 0 (was reserved[0]) */
    u32 skeleton_key_lo;      /* [v1.3] OSKS pak key, low 32 bits (was reserved[1]) */
    u32 skeleton_key_hi;      /* [v1.3] high 32 bits (was reserved[2]) */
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

#include <osk/le_end.h>

#endif
