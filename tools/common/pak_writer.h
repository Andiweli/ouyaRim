// Header-only OSKP writer (host tools, C++17). Shared by all converter stages and test-fixture
// generators. Usage:
//   osk::PakWriter w; w.open("meshes.osk");
//   w.add(key, OSK_ASSET_MESH, bytes.data(), bytes.size(), "meshes/foo.nif");
//   w.finish();
// Duplicate keys: the first add wins, later ones are reported via duplicate_count().
#pragma once

#include <osk/pak.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>
#include <unordered_set>
#include <vector>

namespace osk {

class PakWriter {
public:
    ~PakWriter() { if (f_) std::fclose(f_); }

    bool open(const std::string &path, u32 build_id = 0) {
        f_ = std::fopen(path.c_str(), "wb");
        if (!f_) return false;
        build_id_ = build_id;
        OskPakHeader h{};
        std::fwrite(&h, sizeof h, 1, f_);
        pos_ = sizeof h;
        return true;
    }

    // Returns false on duplicate key (not written) or IO error.
    bool add(u64 key, u16 type, const void *data, size_t size, const std::string &name = {}, u16 flags = 0,
             u32 raw_size = 0) {
        if (!f_) return false;
        if (!keys_.insert(key).second) { dups_++; return false; }
        pad_to(OSK_PAK_DATA_ALIGN);
        OskPakEntry e{};
        e.key = key;
        e.offset = pos_;
        e.size = (u32)size;
        e.raw_size = raw_size ? raw_size : (u32)size;
        e.type = type;
        e.flags = flags;
        if (name.empty()) {
            e.name_offset = 0xFFFFFFFFu;
        } else {
            e.name_offset = (u32)names_.size();
            names_.insert(names_.end(), name.begin(), name.end());
            names_.push_back('\0');
        }
        if (size && std::fwrite(data, 1, size, f_) != size) return false;
        pos_ += size;
        entries_.push_back(e);
        return true;
    }

    bool contains(u64 key) const { return keys_.count(key) != 0; }
    size_t duplicate_count() const { return dups_; }
    size_t entry_count() const { return entries_.size(); }

    bool finish() {
        if (!f_) return false;
        std::sort(entries_.begin(), entries_.end(),
                  [](const OskPakEntry &a, const OskPakEntry &b) { return a.key < b.key; });
        pad_to(16);
        OskPakHeader h{};
        h.magic = OSK_PAK_MAGIC;
        h.version = OSK_PAK_VERSION;
        h.header_size = sizeof(OskPakHeader);
        h.entry_count = (u32)entries_.size();
        h.build_id = build_id_;
        h.toc_offset = pos_;
        std::fwrite(entries_.data(), sizeof(OskPakEntry), entries_.size(), f_);
        pos_ += sizeof(OskPakEntry) * entries_.size();
        if (!names_.empty()) {
            h.names_offset = pos_;
            h.names_size = names_.size();
            std::fwrite(names_.data(), 1, names_.size(), f_);
            pos_ += names_.size();
        }
        std::fseek(f_, 0, SEEK_SET);
        std::fwrite(&h, sizeof h, 1, f_);
        bool ok = std::ferror(f_) == 0;
        std::fclose(f_);
        f_ = nullptr;
        return ok;
    }

private:
    void pad_to(u64 a) {
        static const char zeros[OSK_PAK_DATA_ALIGN] = {};
        u64 n = OSK_ALIGN_UP(pos_, a) - pos_;
        if (n) { std::fwrite(zeros, 1, n, f_); pos_ += n; }
    }

    FILE *f_ = nullptr;
    u64 pos_ = 0;
    u32 build_id_ = 0;
    size_t dups_ = 0;
    std::vector<OskPakEntry> entries_;
    std::vector<char> names_;
    std::unordered_set<u64> keys_;
};

}  // namespace osk
