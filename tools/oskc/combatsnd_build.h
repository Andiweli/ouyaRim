// The sounds of blows, weapons and footsteps: one OCSN payload (osk/combatsnd.h) from WEAP, ARMO, RACE, ARMA, FSTS, FSTP,
// IPDS, IPCT, MATT and LTEX. Tool: osk-combatsnd (main_combatsnd.cpp).
#pragma once

#include "esm_reader.h"

#include <string>
#include <vector>

namespace osk {
namespace combatsnd {

std::vector<u8> build(const esm::LoadOrder &lo, std::string *report);

}  // namespace combatsnd
}  // namespace osk
