// The parts of what a Havok graph moves only a piece of (a lever in its block, the button of a Dwemer lectern): a mesh and a
// collision for each, and each part's way in every clip -> 'PHVC' of doors.osk. Owner: lead.
#pragma once
#include "bsa.h"
#include "mesh_variants.h"
#include "prop_clips.h"
#include "common/pak_writer.h"

#include <string>
#include <vector>

namespace oska {

// key = base form, row = OskRecList {first, count} in u32: an OSPA payload (osk/world_prop.h) whose sequences have the names of
// the graph's events. No text keys: the events and sounds are the engine's (engine/world/world_prop_havok.h).
struct PropParts {
    std::vector<u8> ospa;   // empty: nothing for this model
    std::string report;
};
// `project`: the model's BSBehaviorGraphExtraData ("meshes/....hkx"). Meshes and collisions go to `w`.
bool prop_parts(const BsaSet &bsa, const std::string &model, const std::string &project, osk::PakWriter &w, PropParts &out);

// The nodes a model's own clips (NiControllerSequence) move, when that is not the whole model: a mesh and a collision each, named
// like the node, then what stands still (name ""). `path`: the model, or its variant with other textures.
struct PropNodePart { std::string node; u32 mesh[2]; f32 sphere[4]; };
bool prop_nodes(const std::string &path, const std::string &model, const std::vector<u8> &nd, const PropModel &m, bool container,
                const oskv::Variant *swaps, osk::PakWriter &w, std::vector<PropNodePart> &out, std::string &report);

}  // namespace oska
