// Interior CELL conversion -> OSKC (key osk_synth_key(OSK_ASSET_CELL, 0, cell_form_id, 0)) + OSKX side table.
// Owner: B3.
#pragma once

#include "cell_build.h"
#include "world_convert.h"

#include <set>
#include <string>
#include <vector>

namespace osk {
namespace cell {

struct InteriorOptions {
    std::vector<std::string> edids;   // cells to convert by editor id (case-insensitive)
    std::vector<u32> form_ids;        // ... or by form id
    bool all = false;                 // every interior CELL in the load order
    std::string mesh_pak;             // meshes.osk for bounding spheres
    f32 placeholder_radius = 1024.f;  // per unit scale, when mesh bounds are unknown
};

struct InteriorCellInfo {
    u32 form_id = 0;
    std::string edid, name;
    int refs = 0, rendered = 0, markers = 0, lights = 0, doors = 0, door_links = 0, rooms = 0, portals = 0, planes = 0,
        multibounds = 0, actors = 0, meshes = 0, estimated = 0;
    f32 bmin[3] = {}, bmax[3] = {};
    OskCellLighting lighting{};
    std::vector<OskDoorLink> links;
    bool has_entry = false;            // arrival point of a door leading INTO this cell (from its door's partner)
    f32 entry_pos[3] = {}, entry_rot[3] = {};
    u32 entry_from_door = 0;
};

struct InteriorResult {
    std::vector<world::Payload> payloads;
    std::set<std::string> meshes;
    std::vector<InteriorCellInfo> cells;
    std::string report, refs_csv;
    int total_refs = 0, total_rendered = 0;
    std::vector<std::string> missing;  // requested editor ids / form ids that were not found
    std::set<std::string> extra_textures;  // [B6] water noise textures (OSKQ table, world 0)
    int water_types = 0, enable_parents = 0;
};

bool convert_interiors(const esm::LoadOrder &lo, const InteriorOptions &opt, InteriorResult &out, std::string *err);

// All interior cells (winning, not deleted): form id, editor id, FULL name.
struct InteriorListEntry {
    u32 form_id;
    std::string edid, name;
};
std::vector<InteriorListEntry> list_interiors(const esm::LoadOrder &lo);

}  // namespace cell
}  // namespace osk
