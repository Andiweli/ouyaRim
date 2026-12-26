// A font of the computer the conversion runs on (TrueType or OpenType, also in a collection), for letters that the game's own
// font files have not got.
#pragma once
#include <memory>
#include <string>
#include <vector>

#include "swf.h"

namespace oska {

class SystemFont {
public:
    SystemFont();
    ~SystemFont();
    bool open(const std::string &path);
    bool has(u32 code) const;
    // The outline as a movie's font has it: font3 units (20480 to the em), y down.
    bool glyph(u32 code, SwfGlyph &out) const;

private:
    struct Impl;
    std::unique_ptr<Impl> m;
};

// Where fonts with Chinese and Japanese letters usually lie, those for `lang` first; $OSK_FONT before them all.
std::vector<std::string> system_font_paths(const std::string &lang);

}  // namespace oska
