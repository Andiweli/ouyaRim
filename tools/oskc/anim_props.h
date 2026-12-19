// AnimObjects (ANIO: the ledger and quill of Hadvar's list, a smith's hammer, a cook's spoon ...): which clip has which
// prop in which hand, and when. The game's behaviour graphs load and draw them by event; the engine has no behaviour
// graphs, so the converter reads the events out of them -> 'AOBJ' (shared/include/osk/packages.h).
#pragma once

#include "actor_records.h"
#include "hkx.h"

#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace osk {
namespace props {

// An AnimObject a clip shows. Times in seconds; < 0 = before the clip's end; until 0 = to the end.
struct ClipProp {
    std::string object;  // editor id of the ANIO, as the graph spells it
    f32 from = 0, until = 0;
    bool operator==(const ClipProp &o) const { return object == o.object && from == o.from && until == o.until; }
};

// One clip generator of a graph: its name, its file ("animations/idlehoe.hkx", relative to the actor's folder) and props.
struct GraphClip {
    std::string name, anim;
    std::vector<ClipProp> props;
};

// What the generators of a behaviour graph show. A state's enter events load and draw an object for every clip below
// it (AnimObjLoad, AnimObjDraw; the payload is the editor id); a clip's own triggers draw it later or put everything
// away (AnimObjectUnequip). A loaded object that only a neighbouring clip's trigger draws is in hand in the others.
bool graph_props(const oskanim::HkxPack &pk, std::vector<GraphClip> &out);

using ReadFile = std::function<bool(const std::string &path, std::vector<u8> &out)>;

// The node an AnimObject hangs on: its NIF's "Prn" string ("" = none).
std::string prop_node(const std::vector<u8> &nif);

// Appends the 'AOBJ' payload and its report to `actors`, its meshes to static_meshes_needed. `files`: every path of the
// archives; `anio`: editor id -> model path (any case).
void convert_props(const std::vector<std::string> &files, const ReadFile &read,
                   const std::map<std::string, std::string> &anio, actors::Result &actors);

}  // namespace props
}  // namespace osk
