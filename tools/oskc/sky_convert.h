// T-SKY: meshes/sky/clouds.nif -> OSKY cloud-layer geometry payload (shared/include/osk/sky.h).
#pragma once

#include "nif.h"

#include <osk/sky.h>

#include <string>
#include <vector>

namespace oska {

struct SkyLayerStats {
    std::string name;
    u32 src_verts = 0, src_tris = 0, tris = 0, dropped_zero_alpha = 0;
    f32 el_min = 0, el_max = 0;   // degrees, over the layer's vertices
    f32 u_min = 0, u_max = 0, v_min = 0, v_max = 0;
    f32 solid_angle = 0, alpha_solid_angle = 0;
};

struct SkyBuildResult {
    std::vector<u8> payload;
    std::vector<SkyLayerStats> layers;
    u32 skipped_non_cloud = 0;    // shapes that are not BSSkyShaderProperty type 3 (none in Skyrim LE)
    std::vector<std::string> textures;  // star payloads: one normalised "textures/..." path per layer
};

// Builds the payload from a parsed clouds.nif: cloud shapes (BSSkyShaderProperty, sky object type 3) in scene-graph
// order become layers 0..n-1. Returns false with `err` on failure (no cloud shapes, > OSK_SKY_MAX_LAYERS, > 65535
// vertices in a layer).
bool sky_build(const NifFile &nif, u64 source_key, SkyBuildResult &out, std::string &err);

// The star dome from a parsed stars.nif: the star shapes (sky object type 5), plus their texture keys
// (OskSkyHeader.texture_offset). Also fails on a star shape without a texture or > OSK_SKY_MAX_STAR_LAYERS shapes.
bool sky_build_stars(const NifFile &nif, u64 source_key, SkyBuildResult &out, std::string &err);

// Screen coverage of each layer for a camera at the origin (yaw/pitch in radians as engine/game/camera.c, horizontal
// FOV at 4:3 `fov_4_3`, aspect w/h), sampled on a w x h grid. Only pixels looking above the horizon (dir.z > horizon_z)
// count as sky (terrain hides the rest). Per layer: covered pixel count and the sum of interpolated vertex alpha.
struct SkyCoverage {
    u32 width = 0, height = 0, sky_pixels = 0;
    std::vector<u32> covered;     // per layer
    std::vector<double> alpha_sum;
};
SkyCoverage sky_coverage(const std::vector<u8> &payload, f32 yaw, f32 pitch, f32 fov_4_3, u32 w, u32 h,
                         f32 horizon_z = 0.0f);

}  // namespace oska
