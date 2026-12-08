// NIF -> OSKM: material mapping, merge by material, 65535-vertex split, meshoptimizer vertex-cache +
// overdraw + fetch optimisation, s16 position quantisation, half UVs, tangents.
#pragma once

#include "nif.h"

#include <osk/mesh.h>

#include <map>
#include <set>
#include <string>
#include <vector>

namespace oska {

// Proposed flag (interface change request): material uses a model-space normal map (_msn).
// Kept in an OskMaterial.flags bit the v1 contract leaves unused.
// OSK_MAT_MODEL_SPACE_NORMALS now lives in shared/include/osk/mesh.h

enum class TangentSource { Auto, Computed, Source };

struct MeshOptions {
    bool optimize = true;
    TangentSource tangents = TangentSource::Auto;  // Auto: use NIF tangents when present, else compute
    // OSK_SHADER_LOD meshes: drop normal maps. Default (v1.3): keep them; LOD normal maps are model-space, so the
    // material gets OSK_MAT_MODEL_SPACE_NORMALS and the mesh stays STATIC (no tangents).
    bool lod_drop_normal_maps = false;
    bool skip_non_render = true;                   // drop EditorMarker / emitter shapes (ShapeClass::Skip*)
    // Skinned shapes in static meshes (pine trees, banners, cobwebs, dead animals) are baked with the NIF's own
    // node pose into static geometry (OSK_SUBMESH_SKIN_BAKED). Actors go through osk-skin instead.
    bool bake_skinned = true;
    bool skinned_node_pose = false;  // bake with the NIF node pose instead of the bind pose (unverified, see report)
};

struct MeshStats {
    u32 geoms = 0, submeshes = 0, materials = 0, vertices = 0, indices = 0, vertex_format = 0;
    u32 src_vertices = 0, src_triangles = 0;
    u32 degenerate_dropped = 0;   // degenerate triangles removed (strips/lists)
    u32 zero_area_tris = 0;       // non-degenerate-index triangles with ~0 area (kept)
    u32 index_errors = 0;         // indices >= submesh vertex_count (must be 0)
    u32 strips_geoms = 0;
    u32 uv_clamped = 0, nonfinite_fixed = 0;
    u32 uv_recentered = 0;        // submesh UV axes shifted by an integer (wrap addressing)
    double acmr_before_sum = 0, acmr_after_sum = 0;  // ACMR (32-entry FIFO) x triangles
    u32 skinned_skipped = 0, collision_objects = 0, hidden_skipped = 0, particle_skipped = 0;
    f32 uv_min[2] = {0, 0}, uv_max[2] = {0, 0};
    f32 uv_half_max_err = 0;      // max |f16(uv) - uv|
    f32 quant_max_err = 0;        // max |dequant(p) - p| (units)
    f32 quant_step[3] = {0, 0, 0};
    f32 src_min[3] = {0, 0, 0}, src_max[3] = {0, 0, 0};
    f32 out_min[3] = {0, 0, 0}, out_max[3] = {0, 0, 0};
    f32 bounds_err = 0;           // max |out bounds - src bounds|
    // tangent validation: mean dot of computed dP/du against NIF "Tangents"/"Bitangents" arrays
    u32 tangent_compared = 0;
    double dot_tan_sum = 0, dot_bitan_sum = 0;
    u32 tangents_from_source = 0, tangents_computed = 0;
    u32 model_space_normals = 0;
    u32 lod_normal_maps_dropped = 0;
    u32 lod_normal_maps_kept = 0;
    u32 skipped_editor_markers = 0, skipped_emitter_meshes = 0;  // shapes dropped (never drawn in game)
    u32 refraction_materials = 0;     // OSK_MAT_REFRACTION
    u32 animated_shapes = 0;          // shapes in OSK_SUBMESH_ANIMATED submeshes
    u32 billboard_shapes = 0;
    u32 skinned_baked = 0;            // skinned shapes baked to static (convert_nif)
    f32 skinned_pose_max_offset = 0;  // max |posed - shape-space| of baked vertices (0 = bind pose)
    std::map<std::string, u32> shader_blocks;
    std::map<std::string, u32> unhandled_blocks;
    std::map<std::string, u32> block_types;
    std::vector<std::string> warnings;
};

struct MeshResult {
    std::vector<u8> payload;
    std::set<std::string> textures;  // normalised texture paths referenced by materials
    std::vector<OskMaterial> materials;
    MeshStats stats;
};

// Render classification of one NIF shape (E2 converter request 2). SKIP_* shapes are never drawn by Skyrim in
// game and are dropped by the converter (counted in MeshStats::skipped_*).
enum class ShapeClass {
    Render,
    SkipEditorMarker,  // under an "EditorMarker" node: Creation Kit-only preview geometry
    SkipEmitterMesh,   // source shape of a NiPSysMeshEmitter (particles spawn on it; never drawn itself)
};
ShapeClass classify_shape(const NifGeom &g);
const char *shape_class_name(ShapeClass c);

bool is_lod_mesh_path(const std::string &norm_path);
OskMaterial build_material(const NifMaterial &m, bool has_colors, bool lod, const MeshOptions &o,
                           std::vector<std::string> &tex_paths, MeshStats &st);
bool convert_nif(const u8 *data, size_t size, const std::string &norm_path, const MeshOptions &opt, MeshResult &out,
                 std::string &err);
// Converts already-parsed geometry (used by tests).
bool build_mesh(const NifFile &nif, const std::string &norm_path, const MeshOptions &opt, MeshResult &out,
                std::string &err);

// Validates an OSKM payload (structure, index ranges). Returns empty string when valid.
std::string validate_oskm(const u8 *p, size_t n);

}  // namespace oska
