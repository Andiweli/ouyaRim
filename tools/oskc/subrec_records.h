// Subrecords no older table carries -> OSKR tables 'PLCD' 'DSTR' 'OBND' 'ALTX' 'COED' 'FSUB' 'RSUB' + pool 'STRX'
// (shared/include/osk/records_subrec.h, records contract v1.8). Called from rec::convert_records through the same
// QuestSink as quest_records (localized strings, form refs); appends payloads and never touches the older ones.
#pragma once

#include "quest_records.h"

#include <osk/records_subrec.h>

namespace osk {
namespace rec {

void convert_subrecord_tables(const esm::LoadOrder &lo, QuestSink &sink, std::vector<world::Payload> &out,
                              std::map<std::string, int> &counts, std::string &report);

}  // namespace rec
}  // namespace osk
