// DDS -> OSKT conversion: block copy (no recompression), GXM swizzle, per-class size caps by
// dropping top mips. See texture.cpp header comment for the exact GXM layout rule.
#pragma once

#include <osk/texture.h>

#include <string>
#include <vector>

namespace oska {

struct TexOptions {
    // Max level-0 dimension per OskTexClass (0 = unlimited).
    u32 cap[8] = {512 /*DEFAULT*/, 1024 /*HERO*/, 512 /*ARCH*/, 512 /*TERRAIN*/, 512 /*FOLIAGE*/,
                  256 /*LOD*/, 0 /*UI*/, 256 /*NORMAL*/};
    u32 lod_atlas_cap = 512;  // textures/lod/* object LOD atlases (class LOD)
    // textures/terrain/<ws>/objects/<ws>.objects{,_n}.dds: the one atlas shared by every .bto (E2 request 5)
    u32 lod_objects_atlas_cap = 1024;
    // textures/terrain/<ws>/trees/<ws>treelod.dds: the tree LOD billboard atlas (B6; LE source 1024 DXT3, 34 billboards)
    u32 tree_lod_atlas_cap = 512;
    bool generate_rgba_mips = true;  // box-filter mips for uncompressed POT sources without a chain
};

struct TexResult {
    std::vector<u8> payload;  // OskTextureHeader + data
    OskTextureHeader hdr{};
    std::string src_format;
    u32 src_mips = 0;
    u32 dropped_mips = 0;
    bool over_cap = false;    // could not reach the class cap (source had no mips to drop)
    bool npot = false;
    std::vector<std::string> warnings;
};

OskTexClass tex_class_for_path(const std::string &norm_path);
bool is_lod_objects_atlas(const std::string &norm_path);
const char *tex_class_name(u32 c);
bool is_tree_lod_atlas(const std::string &norm_path);
u32 tex_cap_for(const std::string &norm_path, OskTexClass c, const TexOptions &o);

// GXM swizzled element index of element (x, y) in a w x h POT grid (elements = texels, or 4x4
// blocks for UBC). Rule (vitaGL gpu_utils.c dxt_compress / texture_swizzler.cpp):
//   m = min(w, h), k = log2(m)
//   index = ((larger-dim coord >> k) << 2k) | morton(x mod m, y mod m)
//   morton: y bits go to EVEN bit positions (bit 0, 2, ...), x bits to ODD positions (1, 3, ...).
u32 gxm_swizzle_index(u32 x, u32 y, u32 w, u32 h);
// Swizzles a row-major element grid. w, h must be powers of two.
void gxm_swizzle(const u8 *src, u8 *dst, u32 elem_bytes, u32 w, u32 h);
void gxm_unswizzle(const u8 *src, u8 *dst, u32 elem_bytes, u32 w, u32 h);

// Size in bytes of one stored level (layout-aware: linear rows padded to 8 texels).
u32 osk_tex_level_size(u32 format, u32 layout, u32 w, u32 h);

bool convert_dds(const u8 *data, size_t size, const std::string &norm_path, const TexOptions &opt, TexResult &out,
                 std::string &err);

}  // namespace oska
