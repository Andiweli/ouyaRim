// osk-records output guard (T-P2): refuse to drop table kinds that the existing output pak already holds.
// Background (HANDOFF.md, data hazard 11:44): a converter build from an older base rewrote records.osk
// without the quest tables other agents had added. osk-records now keeps existing entries by default; this
// guard catches the remaining ways to lose a table (--no-keep-existing, or a pak written by a build that
// no longer produces a table) unless the caller passes --allow-drop.
#pragma once

#include <osk/types.h>

#include <functional>
#include <string>
#include <vector>

namespace osk::rec {

struct DroppedEntry {
    u64 key;
    u16 type;         // OskAssetType of the existing entry
    u32 fourcc;       // table fourcc (OskRecTableHeader.rec_type) when readable, else 0
    std::string name; // "QUST", or "key 0x..." when the payload is not a readable records table
};

// Entries of the existing pak at `existing_pak` whose key `will_write` rejects. Empty when the file does not
// exist or is not an OSKP pak (nothing to protect). `error` (optional) is set when the file exists but cannot
// be read as a pak.
std::vector<DroppedEntry> entries_dropped(const std::string &existing_pak, const std::function<bool(u64)> &will_write,
                                          std::string *error = nullptr);

// "QUST, DIAL, key 0x1234" (at most `max_names`, then ", ... (N total)").
std::string describe_dropped(const std::vector<DroppedEntry> &d, size_t max_names = 24);

}  // namespace osk::rec
