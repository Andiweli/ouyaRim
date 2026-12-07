// NIF reader for Skyrim LE static geometry (20.2.0.7, user 12, bsver 83; also tolerates FO3-era 34).
// Parses the header (block types + block size table, so unknown blocks are skipped safely), walks the
// scene graph from the roots, bakes node transforms into object space and returns flat geometry
// pieces with their material description.
#pragma once

#include <osk/types.h>

#include <map>
#include <string>
#include <vector>

namespace oska {

struct NifMaterial {
    enum Kind { NONE, LIGHTING, EFFECT, OTHER } kind = NONE;
    std::string shader_block;  // block type name of the shader property
    u32 shader_type = 0;       // BSLightingShaderProperty skyrim shader type
    u32 flags1 = 0, flags2 = 0;
    f32 uv_offset[2] = {0, 0}, uv_scale[2] = {1, 1};
    u32 clamp_mode = 3;        // TexClampMode: 0 clamp/clamp, 1 clamp/wrap, 2 wrap/clamp, 3 wrap/wrap
    std::string textures[9];   // texture set slots (raw strings as stored)
    f32 emissive[3] = {0, 0, 0};
    f32 emissive_mult = 1;
    f32 alpha = 1;
    f32 glossiness = 80;
    f32 specular[3] = {1, 1, 1};
    f32 specular_strength = 1;
    f32 env_scale = 1;
    // effect shader
    std::string effect_source, effect_greyscale;
    f32 effect_emissive[4] = {1, 1, 1, 1};
    // NiAlphaProperty
    bool has_alpha_prop = false;
    u16 alpha_flags = 0;
    u8 alpha_threshold = 0;
};

struct NifGeom {
    std::string name;
    std::string block_type;      // NiTriShape / NiTriStrips / BSLODTriShape ...
    u32 block_index = 0;
    std::vector<f32> pos;        // xyz, object space (transforms baked)
    std::vector<f32> nrm;        // xyz or empty
    std::vector<f32> tan;        // xyz (dP/du) from source data or empty
    std::vector<f32> bitan;      // xyz (dP/dv) from source data or empty
    std::vector<f32> uv;         // uv or empty
    std::vector<f32> col;        // rgba or empty
    std::vector<u32> tris;       // triangle list (degenerates removed)
    u32 degenerate_dropped = 0;  // from strips/lists
    bool from_strips = false;
    bool tangent_from_extra = false;
    NifMaterial mat;
};

struct NifStats {
    std::map<std::string, u32> block_types;  // every block type seen (count)
    std::map<std::string, u32> unhandled;    // block types the walker met in the graph but does not convert
    u32 skinned_skipped = 0;
    u32 collision_objects = 0;
    u32 hidden_skipped = 0;
    u32 particle_skipped = 0;
    u32 geom_no_data = 0;
    u32 size_mismatch = 0;       // parsed blocks whose consumed size != block size table entry
    std::vector<std::string> size_mismatch_types;
};

struct NifFile {
    u32 version = 0, user_version = 0, bs_version = 0;
    std::vector<NifGeom> geoms;
    NifStats stats;
};

bool nif_parse(const u8 *data, size_t size, NifFile &out, std::string &err);

// Skyrim shader flag bits used by the converter.
enum : u32 {
    SLSF1_SPECULAR = 1u << 0,
    SLSF1_SKINNED = 1u << 1,
    SLSF1_VERTEX_ALPHA = 1u << 3,
    SLSF1_ENVMAP = 1u << 7,
    SLSF1_MODEL_SPACE_NORMALS = 1u << 12,
    SLSF1_LANDSCAPE = 1u << 14,
    SLSF1_EYE_ENVMAP = 1u << 17,
    SLSF1_OWN_EMIT = 1u << 22,
    SLSF1_DECAL = 1u << 26,
    SLSF1_DYNAMIC_DECAL = 1u << 27,
    SLSF2_ZBUFFER_WRITE = 1u << 0,
    SLSF2_LOD_LANDSCAPE = 1u << 1,
    SLSF2_LOD_OBJECTS = 1u << 2,
    SLSF2_DOUBLE_SIDED = 1u << 4,
    SLSF2_VERTEX_COLORS = 1u << 5,
    SLSF2_GLOW_MAP = 1u << 6,
    SLSF2_TREE_ANIM = 1u << 29,
    SLSF2_HD_LOD_OBJECTS = 1u << 31,
};

}  // namespace oska
