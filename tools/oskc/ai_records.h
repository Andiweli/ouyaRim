// Quest AI tables (shared/include/osk/records_ai.h): AI package procedures + inputs, alias / scene / NPC package
// lists, trigger volumes, door teleports, AI references. Owner: T-QUEST. Tool: osk-questai (main_questai.cpp).
#pragma once

#include "esm_reader.h"
#include "world_convert.h"

#include <map>
#include <string>
#include <vector>

namespace osk {
namespace ai {

struct Result {
    std::vector<world::Payload> payloads;
    std::map<std::string, int> counts;
    std::string report;
};

bool convert_ai(const esm::LoadOrder &lo, Result &out, std::string *err);

}  // namespace ai
}  // namespace osk
