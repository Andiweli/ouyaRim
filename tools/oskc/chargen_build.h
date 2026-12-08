// T-CHARGEN converter: playable races, head parts (HDPT), race presets, hair colours, tint layers and the FaceGen
// morphs (.tri) of every playable head part -> chargen.osk (shared/include/osk/chargen.h).
#pragma once

#include <osk/types.h>

#include <string>
#include <vector>

namespace oska {

struct ChargenOptions {
    std::string data_dir;
    std::string lang = "English";
    std::string anims_pak;  // OSKS skeletons for the skin palette binding (optional)
    std::string out_pak, report;
    unsigned threads = 4;
};

struct ChargenResult {
    std::vector<std::string> textures;  // normalised texture paths referenced by the head parts / face texture sets
    size_t races = 0, parts = 0, presets = 0, meshes = 0, morph_payloads = 0, failed = 0;
};

bool chargen_dump(const ChargenOptions &o);
bool chargen_build(const ChargenOptions &o, ChargenResult &out);

}  // namespace oska
