// Where the nodes are that a script puts things at (ObjectReference.MoveToNode): 'NODE', osk/records_ext.h.
#pragma once
#include "esm_reader.h"
#include "world_convert.h"

#include <functional>
#include <string>
#include <vector>

namespace osk {
namespace nodes {
int convert(const esm::LoadOrder &lo, const std::function<bool(const std::string &, std::vector<u8> &)> &read, world::Payload &out); // rows
}
} // namespace osk
