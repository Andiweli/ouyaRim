// Gameplay records -> OSKR tables (docs/records/records_format.h). Owner: B3.
#pragma once

#include "esm_reader.h"
#include "strings_table.h"
#include "world_convert.h"

#include "../../docs/records/records_format.h"

#include <osk/hash.h>
#include <osk/pak.h>

#include <map>
#include <set>
#include <string>
#include <vector>

namespace osk {
namespace rec {

struct Options {
    bool book_text = true;               // store BOOK DESC texts in 'STRL'
    std::vector<std::string> archive_files;  // normalised BSA listing (optional) to validate model/face/skeleton paths
};

struct Result {
    std::vector<world::Payload> payloads;
    std::string report;
    std::map<std::string, int> counts;   // rows per table
    int unresolved_refs = 0, string_failures = 0;
};

// `st` may be null (non-localized test plugins).
bool convert_records(const esm::LoadOrder &lo, const esm::StringTables *st, const Options &opt, Result &out, std::string *err);

inline u64 table_key(u32 fourcc) { return osk_synth_key(OSK_ASSET_RECORDS, OSK_REC_KIND_TABLE, fourcc, 0); }

}  // namespace rec
}  // namespace osk
