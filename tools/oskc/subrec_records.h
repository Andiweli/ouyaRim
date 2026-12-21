// Subrecords no older table carries -> OSKR tables 'PLCD' 'DSTR' 'OBND' 'ALTX' 'COED' 'FSUB' 'RSUB' + pool 'STRX'
// (shared/include/osk/records_subrec.h, records contract v1.8). Called from rec::convert_records through the same
// QuestSink as quest_records (localized strings, form refs); appends payloads and never touches the older ones.
#pragma once

#include "quest_records.h"

#include <osk/records_subrec.h>

namespace osk {
namespace rec {

// The replacement models of destruction stages (DEST .. DSTD .. DMDL .. DSTF) of every winning base form, in load-order
// record order, each stage with a model once. stage = the DSTD's position among the base's stages (0-based), index = DSTD
// byte 1, flags = DSTD byte 3 (OSK_DSTS_*). model = "meshes/..." lower case. osk-records lists them for the meshes and
// collision stages (dmdl_meshes_needed.txt); osk-doors writes doors.osk 'DMDL' from them (osk/records_door.h).
struct DestModel {
    u32 base;
    u32 stage;
    u8 index, flags, damage_stage;
    std::string model;
};
std::vector<DestModel> destruction_models(const esm::LoadOrder &lo);

void convert_subrecord_tables(const esm::LoadOrder &lo, QuestSink &sink, std::vector<world::Payload> &out,
                              std::map<std::string, int> &counts, std::string &report);

}  // namespace rec
}  // namespace osk
