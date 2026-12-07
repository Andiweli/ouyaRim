// Batch texture conversion (shared by osk-tex and osk-mesh --textures): BSA -> textures.osk + reports.
#pragma once

#include "bsa.h"
#include "texture.h"

#include <string>
#include <vector>

namespace oska {

struct TexBatchSummary {
    size_t requested = 0, converted = 0, missing = 0, failed = 0;
    u64 src_bytes = 0, out_bytes = 0;
    double seconds = 0;
};

// Converts `paths` (normalised "textures/..." paths) into `out_pak`. Writes <report_prefix>.json and
// <report_prefix>.txt. Missing textures are listed (not fatal).
TexBatchSummary convert_textures(const BsaSet &bsa, std::vector<std::string> paths, const std::string &out_pak,
                                 const std::string &report_prefix, const TexOptions &opt, unsigned threads);

// Common CLI helpers (also used by osk-mesh).
std::string default_skyrim_data_dir();
std::string default_out_dir();

}  // namespace oska
