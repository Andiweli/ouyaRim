// LAND record -> OSKL terrain payload (world.h). Owner: B2.
#pragma once

#include "esm_reader.h"

#include <osk/world.h>

#include <functional>
#include <string>
#include <vector>

namespace osk {
namespace world {

constexpr int kLandGrid = 33;
constexpr int kQuadGrid = 17;
constexpr int kQuadVerts = kQuadGrid * kQuadGrid;  // 289

struct LandLayer {
    u32 ltex = 0;          // resolved LTEX form id (0 = default texture)
    u16 layer = 0;         // ATXT layer index (draw order)
    f32 opacity[kQuadVerts] = {};
};

struct LandQuad {
    bool has_base = false;
    u32 base_ltex = 0;     // resolved LTEX (0 = default)
    std::vector<LandLayer> layers;
};

struct LandData {
    u32 data_flags = 0;
    bool has_heights = false, has_normals = false, has_colors = false;
    f32 heights[kLandGrid * kLandGrid] = {};   // world Z, row-major (row 0 = south, col 0 = west)
    s8 normals[kLandGrid * kLandGrid * 3] = {};
    u8 colors[kLandGrid * kLandGrid * 3] = {};
    LandQuad quad[4];
};

// Decode VHGT: z = 8 * (offset + cumulative deltas); first column accumulates down rows, each row across.
void decode_vhgt(const u8 *vhgt, u32 size, f32 out[kLandGrid * kLandGrid]);

// Parse a LAND record body (already split into subrecords). Form ids are resolved via `lo`/`plugin`.
bool parse_land(const esm::LoadOrder &lo, const esm::Record &rec, const esm::RecordData &d, LandData &out,
                std::string *err = nullptr);

struct TerrainBuildStats {
    f32 z_min = 0, z_max = 0;
    int layer_count[4] = {};     // including base
    int dropped_layers[4] = {};
    int source_layers[4] = {};   // additional layers in source (before dropping)
    std::vector<std::string> textures;  // normalised diffuse paths referenced
    // [B6] LTEX form id per stored layer slot (0 = base, 1..4 = layer_keys[1..4]); 0 = default texture / unused.
    u32 slot_ltex[4][OSK_TERRAIN_QUAD_LAYERS] = {};
    std::vector<u32> dropped_ltex[4];   // LTEX ids of the layers that were dropped (beyond the 4 strongest)
};

// Map an LTEX form id (0 = default) to a normalised diffuse texture path ("textures/landscape/dirt02.dds").
using LtexResolver = std::function<std::string(u32 ltex)>;

// Build the OSKL payload. `default_height` is used when the LAND has no VHGT.
bool build_terrain_payload(const LandData &land, u32 world_form_id, int grid_x, int grid_y, f32 default_height,
                           const LtexResolver &resolve, std::vector<u8> &payload, TerrainBuildStats &stats);

// Shared 17x17 index topology (16*16*2 triangles = 1536 indices), CCW seen from +Z.
void terrain_quad_indices(std::vector<u16> &out);

}  // namespace world
}  // namespace osk
