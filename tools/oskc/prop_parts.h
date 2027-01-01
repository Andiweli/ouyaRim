// The parts of what a Havok graph moves only a piece of (a lever in its block, the button of a Dwemer lectern): a mesh and a
// collision for each, and each part's way in every clip -> 'PHVC' of doors.osk. Owner: lead.
#pragma once
#include "bsa.h"
#include "mesh_variants.h"
#include "prop_clips.h"
#include "prop_graph.h"
#include "common/pak_writer.h"

#include <map>
#include <string>
#include <vector>

namespace oska {

// key = base form, row = OskRecList {first, count} in u32: an OSPA payload (osk/world_prop.h) whose sequences have the names of
// the graph's events. No text keys: the events and sounds are the engine's (engine/world/world_prop_havok.h).
struct PropParts {
    std::vector<u8> ospa;   // empty: nothing for this model
    std::string report;
    std::vector<PropGraphState> graph; // of a DLC's model: a sequence for each state, with its times and events (OSK_PROP_ANIM_OWN), and the graph for 'PGRF'
};
// `project`: the model's BSBehaviorGraphExtraData ("meshes/....hkx"). Meshes and collisions go to `w`.
bool prop_parts(const BsaSet &bsa, const std::string &model, const std::string &project, osk::PakWriter &w, PropParts &out);

// The nodes a model's own clips (NiControllerSequence) move, when that is not the whole model: a mesh and a collision each, named
// like the node, then what stands still (name ""). `path`: the model, or its variant with other textures. `blockers`: only when the
// clips move nothing one sees, but what stands in the way (Vaermina's statue fades, and its "ColHelper" sinks into the ground).
struct PropNodePart { std::string node; u32 mesh[2]; f32 sphere[4]; std::string clip; };
bool prop_nodes(const std::string &path, const std::string &model, const std::vector<u8> &nd, const PropModel &m, bool container, bool blockers,
                const oskv::Variant *swaps, osk::PakWriter &w, std::vector<PropNodePart> &out, std::string &report);

// A model whose own clips bend a skin (the roots of the Eldergleam curl up when Nettlebane cuts them): the whole of it as it
// stands at a few moments of them, one after the other, and what one bumps into on its own way (a node that carries nothing but
// that: "ColHelper"). OSPA as prop_parts, with the names of the clips.
bool prop_bends(const std::string &path, const std::string &model, const std::vector<u8> &nd, osk::PakWriter &w, PropParts &out);

// The clips in which the model's light changes (shader values, what is shown): such parts for each, with `clip` its name and the
// material animation of that clip. `moving`: the nodes that have a part of their own (prop_nodes). `beside`: the clips the graph
// runs along with each, `placed`: those it stands in (both prop_graph.h). A clip that shows or hides a shape has parts too.
bool prop_glows(const std::string &path, const std::string &model, const std::vector<u8> &nd, const PropModel &m, const std::vector<PropNodePart> &moving,
                const std::map<std::string, std::vector<std::string>> &beside, const std::vector<std::string> &placed,
                const oskv::Variant *swaps, osk::PakWriter &w, std::vector<PropNodePart> &out, std::string &report);

}  // namespace oska
