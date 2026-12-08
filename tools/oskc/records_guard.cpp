// See records_guard.h. Owner: P2 (T-P2).
#include "records_guard.h"

#include <osk/pak.h>
#include <osk/records.h>

#include <cstdio>
#include <cstring>

namespace osk::rec {

std::vector<DroppedEntry> entries_dropped(const std::string &existing_pak, const std::function<bool(u64)> &will_write,
                                          std::string *error) {
    std::vector<DroppedEntry> out;
    FILE *f = std::fopen(existing_pak.c_str(), "rb");
    if (!f) return out;  // first run: nothing to protect
    OskPakHeader h{};
    std::vector<OskPakEntry> toc;
    bool ok = std::fread(&h, sizeof h, 1, f) == 1 && h.magic == OSK_PAK_MAGIC;
    if (ok) {
        toc.resize(h.entry_count);
        ok = std::fseek(f, (long)h.toc_offset, SEEK_SET) == 0 &&
             std::fread(toc.data(), sizeof(OskPakEntry), toc.size(), f) == toc.size();
    }
    if (!ok) {
        if (error) *error = existing_pak + ": not a readable OSKP pak";
        std::fclose(f);
        return out;
    }
    for (const OskPakEntry &e : toc) {
        if (will_write(e.key)) continue;
        DroppedEntry d{e.key, e.type, 0, {}};
        OskRecTableHeader th{};
        if (e.type == OSK_ASSET_RECORDS && e.raw_size == e.size && e.size >= sizeof th &&
            std::fseek(f, (long)e.offset, SEEK_SET) == 0 && std::fread(&th, sizeof th, 1, f) == 1 &&
            th.magic == OSK_RECORDS_MAGIC)
            d.fourcc = th.rec_type;
        if (d.fourcc) {
            char n[5];
            std::memcpy(n, &d.fourcc, 4);
            n[4] = 0;
            d.name = n;
        } else {
            char n[40];
            std::snprintf(n, sizeof n, "key 0x%016llx", (unsigned long long)e.key);
            d.name = n;
        }
        out.push_back(std::move(d));
    }
    std::fclose(f);
    return out;
}

std::string describe_dropped(const std::vector<DroppedEntry> &d, size_t max_names) {
    std::string s;
    for (size_t i = 0; i < d.size() && i < max_names; i++) s += (i ? ", " : "") + d[i].name;
    if (d.size() > max_names) s += ", ... (" + std::to_string(d.size()) + " total)";
    return s;
}

}  // namespace osk::rec
