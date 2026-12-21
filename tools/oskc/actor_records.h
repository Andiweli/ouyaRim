// Actor placements (ACHR) + resolved NPC appearance + ARMA/HDPT -> OSKR tables (shared/include/osk/actors.h).
// Owner: F3. Called from records_convert (B3) so everything lands in records.osk.
#pragma once

#include "esm_reader.h"
#include "strings_table.h"
#include "world_convert.h"

#include <osk/actors.h>

#include <map>
#include <set>
#include <string>
#include <vector>

namespace osk {
namespace actors {

struct Stats {
    int achr = 0, achr_deleted = 0, achr_unresolved = 0, achr_levelled = 0, achr_disabled = 0, achr_enabled = 0;
    int looks = 0, looks_facegen = 0, looks_head_parts = 0, looks_no_skeleton = 0, looks_no_meshes = 0;
    int looks_skin_color = 0, looks_hair_color = 0;  // T-CHARS: QNAM / HCLF resolved
    int arma = 0, hdpt = 0, cell_tables = 0;
    int mesh_refs = 0, mesh_paths_missing = 0;
};

struct Result {
    std::vector<world::Payload> payloads;
    std::set<u64> payload_keys;              // keys of the payloads above (filled when moved into records.osk)
    std::vector<std::string> meshes_needed;  // every skinned .nif referenced by an 'NPCA' row (sorted, unique)
    std::vector<std::string> static_meshes_needed;  // F4: rigid attachments ('ATTA' weapons), static .nif
    std::string placements_csv;              // ref,base,npc,world,gx,gy,x,y,z,flags,edid,meshes
    std::string report;
    Stats stats;
};

// archive_files: normalised BSA listing (optional) used to pick FaceGen files and _0/_1 weight variants.
// pc_level: the player's level levelled lists are picked at (osk/actors.h 'ALVL'); 1 = a new game.
bool convert_actors(const esm::LoadOrder &lo, const esm::StringTables *st, const std::vector<std::string> &archive_files,
                    Result &out, u32 pc_level = 1);

}  // namespace actors
}  // namespace osk
