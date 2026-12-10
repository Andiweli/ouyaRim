// Landscape data (contract v1.4, osk/landscape.h): tree LOD .btt/.lst -> OSKB, WATR -> OSKQ, GRAS/LTEX -> OSKG.
// Owner: B6. Pure functions over bytes/records so the tests can feed synthetic data.
#pragma once

#include "esm_reader.h"

#include <osk/landscape.h>

#include <map>
#include <string>
#include <vector>

namespace osk {
namespace landscape {

// ---------------- tree LOD ----------------
struct LstEntry {           // one 32-byte .lst record
    u32 index = 0;
    f32 width = 0, height = 0;
    f32 uv_min[2] = {}, uv_max[2] = {};
    u32 unknown = 0;
};
struct BttInstance {        // one 32-byte .btt instance
    u32 type = 0;           // .lst index of the enclosing type group
    f32 pos[3] = {};
    f32 rot = 0;            // radians about Z
    f32 scale = 1;
    u32 ref_form_id = 0;    // TREE reference (load-order form id as written by the LOD generator)
};

// .lst: u32 count, count x {u32 index, f32 width, f32 height, f32 u0, v0, u1, v1, u32 0}
bool parse_lst(const u8 *p, size_t n, std::vector<LstEntry> &out, std::string *err = nullptr);
// .btt: u32 type_count, per type {u32 lst_index, u32 count, count x {f32 x, y, z, rot, scale, u32 ref, u32, u32}}
bool parse_btt(const u8 *p, size_t n, std::vector<BttInstance> &out, std::string *err = nullptr);

struct TreeLodStats {
    int instances = 0, types = 0, unknown_type = 0, cells = 0;
};
// Build one OSKB payload. Instances whose type is not in `lst` are dropped (counted).
bool build_treelod_payload(const std::vector<LstEntry> &lst, const std::vector<BttInstance> &inst, u32 lod_world,
                           u32 level, int grid_x, int grid_y, u64 atlas_key, std::vector<u8> &out, TreeLodStats &st);

// ---------------- water ----------------
// Decode one WATR record into an OskWaterType (paths normalised under textures/; returned in `noise_paths`).
void decode_watr(const esm::LoadOrder &lo, const esm::Record &r, const esm::RecordData &d, OskWaterType &out,
                 std::vector<std::string> &noise_paths);
struct WaterWorld {
    u32 world_form_id = 0;
    u16 wrld_flags = 0;
    u32 default_water = 0, lod_water = 0;
    f32 lod_water_height = 0, default_water_height = 0;
};
// WATR form id of a water activator (ACTI WNAM), 0 = none.
u32 activator_water(const esm::LoadOrder &lo, const esm::Record &r, const esm::RecordData &d);
void build_water_payload(const WaterWorld &w, std::vector<OskWaterType> types, std::vector<u8> &out);

// ---------------- grass ----------------
void decode_gras(const esm::LoadOrder &lo, const esm::Record &r, const esm::RecordData &d, OskGrassType &out,
                 std::string &model_path);

struct GrassBuilder {
    std::vector<OskGrassType> types;
    std::vector<std::string> models;         // parallel to types
    std::map<u32, u16> type_by_form;         // GRAS form -> index
    std::vector<OskGrassSet> sets;
    std::map<u32, u16> set_by_ltex;          // LTEX form -> set index (OSK_GRASS_NONE cached for "no grass")
    std::vector<u16> list;
    std::vector<OskGrassCell> cells;
    int gras_missing = 0;
    // Grass set of an LTEX (reads LTEX GNAM list, decodes the GRAS records on first use). 0 = default texture.
    u16 set_for_ltex(const esm::LoadOrder &lo, u32 ltex);
    void build(u32 world, u32 terrain_world, f32 spacing, f32 radius, std::vector<u8> &out) const;
};

u32 grass_cell_seed(u32 world, int gx, int gy);

}  // namespace landscape
}  // namespace osk
