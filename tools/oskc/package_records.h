// AI packages (PACK), per-actor schedules and the door links they need -> OSKR tables
// (shared/include/osk/packages.h), plus rigid attachments (weapons) per NPC look. Owner: F4.
// Called from records_convert right after actors::convert_actors; the payloads are appended to the actor Result so
// they land in records.osk AND in the standalone actor_records.osk.
#pragma once

#include "actor_records.h"

namespace osk {
namespace packages {

struct Stats {
    int packs = 0, templates = 0, with_conditions = 0, quest_owned = 0, alias = 0, static_false = 0;
    int proc_count[13] = {};
    int sched_actors = 0, sched_entries = 0, sched_moving = 0, entries_unresolved = 0, entries_stay = 0;
    int doors = 0, attach_npcs = 0, attach_own = 0, attach_shields = 0, attach_staffs = 0, attach_meshes = 0;
};

// Appends 'PACK', 'ASCH', 'ADOR', 'ATTA' payloads + report text to `actors` (which must already hold the ACHR
// table produced by actors::convert_actors). static_meshes_needed: rigid attachment NIFs (weapons) to convert.
bool convert_packages(const esm::LoadOrder &lo, actors::Result &actors, std::vector<std::string> &static_meshes_needed,
                      Stats *stats_out = nullptr);

}  // namespace packages
}  // namespace osk
