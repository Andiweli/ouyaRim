// Conditions (CTDA), quest condition blocks, dialogue (DIAL/INFO), scenes (SCEN), story manager nodes (SMQN/SMBN/SMEN)
// and voice types -> OSKR tables (shared/include/osk/records_dialogue.h). Owner: Q2.
// Called from rec::convert_records through the same QuestSink as quest_records (strings, form refs, notes).
#pragma once

#include "quest_records.h"

#include <osk/records_dialogue.h>
#include <osk/records_subrec.h>

#include <string>
#include <vector>

namespace osk {
namespace rec {

struct DialogueOptions {
    const std::vector<std::string> *archive_files = nullptr;  // normalised BSA listing: voice file stems
};

// Appends 'CNDP', 'QCND', 'DIAL', 'INFO', 'SCEN', 'SMND', 'VTYP', 'STRD' payloads and a report section (with the
// condition census used to choose the runtime's function set).
void convert_dialogue_tables(const esm::LoadOrder &lo, QuestSink &sink, const DialogueOptions &opt,
                             std::vector<world::Payload> &out, std::map<std::string, int> &counts, std::string &report);

// 'DLVW' (osk/records_subrec.h): the branches and topics of the dialogue views. Apart from the tables above so that it can
// run last: its editor ids then leave every older string offset where it was.
void convert_dialogue_views(const esm::LoadOrder &lo, QuestSink &sink, std::vector<world::Payload> &out,
                            std::map<std::string, int> &counts, std::string &report);

// T-QUEST: one CTDA -> OskRecCond (same parameter resolution as the 'CNDP' pool).
bool ctda_to_cond(const esm::LoadOrder &lo, const esm::Record &r, const esm::Subrecord &s, OskRecCond &out);

}  // namespace rec
}  // namespace osk
