// Skinned NIF (NiSkinInstance / BSDismemberSkinInstance + NiSkinData + NiSkinPartition) -> OSKM with
// OSK_VF_SKINNED vertices and the skin extension of docs/skin/skin_format.h.
#pragma once

#include "mesh.h"
#include "nif.h"
#include "tri.h"

#include <array>
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace oska {

// OSKS skeleton (anims.osk) bone lookup used to store skeleton bone indices per mesh bone (osk/skin.h v1.3).
struct SkelBinding {
    u64 skeleton_key = 0;                     // pak key of the OSKS
    std::map<u32, std::vector<u16>> by_hash;  // osk_anim_name_hash -> bone(s)
    std::vector<std::string> names;           // per bone, empty when the OSKS has no names
};
// Parses an OSKS payload. Returns false (and err) when malformed.
bool parse_osks(const u8 *p, size_t n, u64 key, SkelBinding &out, std::string &err);
// Resolves one mesh bone name; OSK_ANIM_NO_BONE (0xFFFF) when absent.
u16 resolve_skel_bone(const SkelBinding &b, const std::string &name);

struct SkinOptions {
    u32 max_palette = 64;   // bones per draw (<= OSK_SKIN_MAX_PALETTE)
    bool optimize = true;
    // Optional reference skeleton (node name -> bind-pose world, e.g. character assets/skeleton.nif): used only
    // for the skeleton bind check below.
    const std::map<std::string, std::array<f32, 12>> *skeleton = nullptr;
    // Optional OSKS binding: fills OskSkinHeader.skel_bone_offset / skeleton_key (v1.3).
    const SkelBinding *skel_binding = nullptr;
    bool matanim = false;    // write material animation tracks (--bows: the bound bow is only seen by its tracks' alpha)
    bool subsurface = true;  // T-CHARS2 [v1.8] MeshOptions::skin_subsurface (--no-subsurface)
    // Issue 4 lip sync (--lip): a shape's expression .tri by shape name (FaceGen shapes are named after their HDPT),
    // nullptr = none. Shapes whose .tri has a "BigAah" morph over the same vertices get a jaw bone (osk/skin.h).
    std::function<const TriFile *(const std::string &shape)> expression_tri;
    const oskv::Variant *variant = nullptr; // other textures (mesh_variants.h)
};

struct SkinStats {
    u32 skinned_geoms = 0, static_geoms_ignored = 0, partitions = 0, partitions_split = 0, no_partition_geoms = 0;
    u32 submeshes = 0, vertices = 0, indices = 0, bones = 0, max_palette = 0, src_max_partition_bones = 0;
    u32 src_vertices = 0, src_triangles = 0, max_weights_per_vertex = 0;
    u32 weights_truncated = 0;        // vertices with > 4 non-zero influences (kept the 4 largest)
    u32 unweighted_vertices = 0;      // vertices with no influence (bound to palette[0] with weight 255)
    u32 generated_normal_geoms = 0;   // T-CHARS: geoms without NIF vertex normals (model-space-normal heads/bodies)
                                      // that got smooth area-weighted normals (smooth_normals) instead of (0,0,1)
    u32 overall_not_identity = 0;     // NiSkinData overall transforms that are not identity
    u32 bones_without_node = 0;       // bone refs whose node world is unknown (no bind-pose check)
    u32 duplicate_bone_binds = 0;     // same bone name bound with different inverse-bind matrices
    f32 bind_check_max_err = 0;       // max |sum w * (BoneWorld * InvBind) * p - p| over vertices (units)
    f32 bind_check_mean_err = 0;
    f32 skel_check_max_err = -1;      // same check with the reference skeleton's bind pose (-1 = not run)
    f32 skel_check_mean_err = 0;
    u32 skel_missing_bones = 0;       // mesh bones absent from the reference skeleton
    u32 jaw_vertices = 0;             // issue 4: vertices weighted onto jaw bones (0 = no jaw)
    f32 jaw_angle = 0, jaw_hinge[2] = {0, 0};  // the BigAah fit: radians about x, hinge (y, z)
    f32 jaw_tri_err = 0;              // mean |shape vertex - .tri vertex| of the fitted shape (vertex order check)
    u32 osks_resolved = 0, osks_unresolved = 0;  // mesh bones mapped to OSKS skeleton indices (v1.3)
    std::vector<std::string> osks_unresolved_names;
    f32 invbind_vs_node_max_err = 0;  // max |InvBind - inverse(BoneWorld)| element difference
    f32 weight_quant_max_err = 0;     // max |w_u8/255 - w| after renormalisation
    f32 quant_max_err = 0;
    std::map<u32, u32> body_parts;    // body part id -> submeshes
    std::vector<std::string> bone_names;
    std::vector<std::string> warnings;
};

struct SkinResult {
    std::vector<u8> payload;
    std::set<std::string> textures;
    std::vector<OskMaterial> materials;
    SkinStats stats;
};

bool build_skinned_mesh(const NifFile &nif, const std::string &norm_path, const SkinOptions &opt, SkinResult &out,
                        std::string &err);
// The node the model hangs on: its "Prn" string ("" = none).
std::string hung_on(const NifFile &nif, const u8 *data, size_t size);
bool convert_skinned_nif(const u8 *data, size_t size, const std::string &norm_path, const SkinOptions &opt,
                         SkinResult &out, std::string &err);
// Structural validation of a skinned OSKM (validate_oskm + skin section). Empty string when valid.
std::string validate_skinned_oskm(const u8 *p, size_t n);
// Smooth vertex normals (area-weighted face normals summed over vertices that share a position, so UV seams stay
// smooth) for geometry without normals. pos xyz, tris = triangle list. Returns nv * 3 floats; a vertex without
// usable faces gets (0, 0, 1).
std::vector<f32> smooth_normals(const std::vector<f32> &pos, const std::vector<u32> &tris);
u64 bone_name_hash(const std::string &name);

}  // namespace oska
