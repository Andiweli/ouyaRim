// The sounds of blows, weapons and footsteps: one OCSN payload (osk/combatsnd.h) from WEAP, ARMO, RACE, ARMA, FSTS, FSTP,
// IPDS, IPCT, MATT and LTEX. Tool: osk-combatsnd (main_combatsnd.cpp).
#pragma once

#include "esm_reader.h"

#include <functional>
#include <string>
#include <vector>

namespace osk {
namespace combatsnd {

// meshes: the bytes of a model, for how long it is seen (impact_life.h); none: the records' own times.
std::vector<u8> build(const esm::LoadOrder &lo, std::string *report, const std::function<bool(const std::string &, std::vector<u8> &)> &meshes = {});

}  // namespace combatsnd
}  // namespace osk
