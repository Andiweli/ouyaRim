// The baked particles of effect shaders (osk/efsh_bake.h): one picture each, from the texture and its palette.
#pragma once
#include "bsa.h"

#include <osk/efsh_bake.h>

#include <string>
#include <vector>

namespace oska {
struct EfshBake { u64 key = 0; std::string name; std::vector<u8> payload; OskEfshSquares squares{}; };
// tex / palette: normalised paths. false = one of them is missing or cannot be read (err).
bool bake_efsh(const BsaSet &textures, const OskRecEfsh &e, const std::string &tex, const std::string &palette, EfshBake &out, std::string &err);
}
