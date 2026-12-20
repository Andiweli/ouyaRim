// Quest-side records (QUST, GLOB, REFL, LCTN) -> OSKR tables (shared/include/osk/records_quest.h). Owner: Q1.
// Called from rec::convert_records, which owns the string pools and the validation counters.
#pragma once

#include "esm_reader.h"
#include "world_convert.h"

#include <functional>
#include <map>
#include <string>
#include <vector>

namespace osk {
namespace rec {

struct QuestSink {
    std::function<u32(const std::string &)> strp;   // add to 'STRP'
    std::function<u32(const std::string &)> strl;   // add to 'STRL'
    // localized string from one specific subrecord occurrence (zstring for non-localized plugins)
    std::function<std::string(const esm::Record &, const esm::Subrecord &)> lstr;
    std::function<u32(const esm::Record &, u32 local, const char *field)> ref;  // resolve + validate a form ref
    std::function<void(u32 type, u32 form)> set_cur;  // current record (validation keys)
    std::function<void(const esm::Record &, const std::string &edid)> note;  // EDID/FDIR registration
};

// OskRecRefLoc.flags (REFL): REFR XAPD bit 0, "Parent Activate Only": using the ref itself does nothing, only its activate
// parents (XAPR) activate it. A free bit of the row (the record flag of that value is not stored there), so older readers
// are not affected. To be named OSK_REFL_PARENT_ACTIVATE_ONLY in osk/records_quest.h by the engine side.
constexpr u32 kReflParentActivateOnly = 0x00008000u;

struct QuestStats {
    int quests = 0, stages = 0, logs = 0, objectives = 0, targets = 0, aliases = 0, aliases_resolved = 0;
    int start_game_enabled = 0, globals = 0, refs = 0, locations = 0;
    int fill_kind[16] = {};
    int fill_resolved[16] = {};
    int unique_actor_ambiguous = 0, unique_actor_missing = 0;
    int fx_onload = 0;
};

// Appends 'QUST', 'GLOB', 'REFL', 'LCTN' payloads and a report section.
void convert_quest_tables(const esm::LoadOrder &lo, QuestSink &sink, std::vector<world::Payload> &out,
                          std::map<std::string, int> &counts, std::string &report, QuestStats *stats = nullptr);

}  // namespace rec
}  // namespace osk
