// DDS reader (legacy DX9 header; DX10 header for BC1-5/RGBA8 only). Produces per-face, per-level
// views into the file in the source (linear, row-major) layout.
#pragma once

#include <osk/types.h>

#include <string>
#include <vector>

namespace oska {

enum class DdsFormat { Unknown, BC1, BC2, BC3, BC4, BC5, RGBA8 /* converted on load */ };

struct DdsLevel {
    u32 width = 0, height = 0;
    std::vector<u8> data;  // BCn: row-major 4x4 blocks; RGBA8: row-major pixels, R in byte 0
};

struct DdsImage {
    DdsFormat format = DdsFormat::Unknown;
    u32 width = 0, height = 0;
    u32 mip_count = 0;  // levels present per face
    bool cube = false;
    bool has_alpha = false;            // DXT3/5, DXT1 with punch-through is not detected, RGBA with alpha mask
    std::string src_format;            // e.g. "DXT1", "A8R8G8B8", for reports
    std::vector<std::vector<DdsLevel>> faces;  // [face][level]
};

u32 dds_block_bytes(DdsFormat f);  // 8 or 16 for BCn, 0 otherwise
// Size in bytes of one level in source layout.
size_t dds_level_size(DdsFormat f, u32 w, u32 h);
bool dds_parse(const u8 *data, size_t size, DdsImage &out, std::string &err);

}  // namespace oska
