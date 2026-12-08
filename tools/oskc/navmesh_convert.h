// NAVM navmeshes + furniture markers -> per-cell OSKN payloads (shared/include/osk/navmesh.h). Owner: F5.
#pragma once

#include "esm_reader.h"

#include <string>
#include <vector>

namespace oska { class BsaSet; }

namespace osk {
namespace nav {

struct WorldRange {
    std::string edid;        // WRLD editor id ("Tamriel")
    s32 min_x, max_x, min_y, max_y;
};

struct Options {
    std::vector<WorldRange> worlds;
    std::vector<u32> interior_cells;    // CELL form ids
    const oska::BsaSet *meshes = nullptr; // furniture NIFs (markers); null = synthesise markers from the ref
    bool door_interiors = true;         // add interiors whose teleport doors lead out of the selected cells (2 hops)
};

struct Payload {
    u64 key;
    std::string name;
    std::vector<u8> bytes;
};

struct Stats {
    int cells = 0, navms = 0, navm_parse_fail = 0, tris = 0, verts = 0;
    int links_internal = 0, links_external = 0, links_unresolved = 0, doors = 0;
    int furn_refs = 0, furn_markers = 0, furn_nif = 0, furn_synth = 0, furn_no_tri = 0, furn_models_missing = 0;
    int kind_count[16] = {};
    int heading_front_on_mesh[2] = {};
    int heading_alt_on_mesh = 0;  // convention check: entry point in front of the marker lies on the navmesh
    int navi_entries = 0;
    size_t bytes = 0;
};

bool convert(const esm::LoadOrder &lo, const Options &opt, std::vector<Payload> &out, Stats &st, std::string &report,
             std::string *err);

}  // namespace nav
}  // namespace osk
