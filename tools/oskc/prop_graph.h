// What the behaviour graphs of placed things do with the clips of their NIF -> 'PGRF' of doors.osk. Owner: lead.
#pragma once
#include "bsa.h"

#include <string>
#include <vector>

namespace oska {

struct PropGraphState {
    std::string clip, sound;                       // "SoundPlay.<SNDR>" or ""
    std::vector<std::string> beside;               // clips that run all the while, in a state around it
    bool start = false;
    std::vector<std::pair<std::string, u32>> to;   // event -> state, the first that has it
};
// `project`: the model's BSBehaviorGraphExtraData ("meshes/....hkx"). Machines inside a state are laid flat; of several that run
// side by side each has a start of its own. False: no clip of a NIF is played (`report` says when it could not be read).
bool prop_graph(const BsaSet &bsa, const std::string &project, std::vector<PropGraphState> &out, std::string &report);

// The clips a model stands in until something happens to it, the graph's own first; empty: no graph, or one of an effect (those are
// drawn as they go, not as they wait).
std::vector<std::string> placed_clips(const BsaSet &bsa, const std::string &model, const std::vector<u8> &nif);

}  // namespace oska
