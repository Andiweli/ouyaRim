// Gameplay records -> OSKR tables (shared/include/osk/records.h). Owner: B3.
#pragma once

#include "actor_records.h"
#include "esm_reader.h"
#include "strings_table.h"
#include "world_convert.h"

#include <osk/records.h>

#include <osk/hash.h>
#include <osk/pak.h>

#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace osk {
namespace rec {

struct Options {
    bool book_text = true;               // store BOOK DESC texts in 'STRL'
    std::vector<std::string> archive_files;  // normalised BSA listing (optional) to validate model/face/skeleton paths
    std::function<bool(const std::string &, std::vector<u8> &)> read_file;
    u32 pc_level = 1;                    // player level levelled actors are picked at (actor_records.cpp, 'ALVL')  // a file of the archives ('AOBJ'; none: no such table)
};

struct Result {
    std::vector<world::Payload> payloads;
    std::string report;
    std::map<std::string, int> counts;   // rows per table
    int unresolved_refs = 0, string_failures = 0;
    actors::Result actors;               // F3: ACHR/NPCA/ARMA/HDPT/ACTC tables (already appended to payloads)
};

// `st` may be null (non-localized test plugins).
bool convert_records(const esm::LoadOrder &lo, const esm::StringTables *st, const Options &opt, Result &out, std::string *err);

inline u64 table_key(u32 fourcc) { return osk_synth_key(OSK_ASSET_RECORDS, OSK_REC_KIND_TABLE, fourcc, 0); }

}  // namespace rec
}  // namespace osk
