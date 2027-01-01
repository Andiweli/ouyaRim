// ESM/ESP (TES4 record format, Skyrim LE) reader. Owner: B2.
//
// - A Plugin is one .esm/.esp mapped into memory (mmap, read-only) or provided as a byte buffer (tests).
// - A LoadOrder indexes every record of every plugin (headers only; compressed bodies are inflated lazily),
//   remaps FormIDs to load-order space exactly like the game does (file-local master index -> load index,
//   indices >= master count -> the plugin's own load index) and resolves overrides (last plugin wins).
// - Each indexed record remembers its structural context (parent WRLD, parent CELL, persistent vs temporary
//   cell-children group) so references keep their cell and worldspace.
#pragma once

#include <osk/types.h>

#include <atomic>
#include <cstring>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace osk {
namespace esm {

constexpr u32 tag(const char (&s)[5]) { return (u32)s[0] | ((u32)s[1] << 8) | ((u32)s[2] << 16) | ((u32)s[3] << 24); }
std::string tag_str(u32 t);

// Record header flags (Skyrim).
enum : u32 {
    REC_MASTER = 0x00000001,       // TES4 only
    REC_DELETED = 0x00000020,
    REC_LOCALIZED = 0x00000080,    // TES4 only: lstrings via Strings/ files
    REC_STARTS_DEAD = 0x00000200,  // ACHR: placed dead at game start
    REC_PERSISTENT = 0x00000400,
    REC_INITIALLY_DISABLED = 0x00000800,
    REC_IGNORED = 0x00001000,
    REC_VISIBLE_DISTANT = 0x00008000,
    REC_COMPRESSED = 0x00040000,
    REC_STAT_MARKER = 0x00800000   // STAT "is marker"
};

// GRUP types.
enum : s32 {
    GRP_TOP = 0,
    GRP_WORLD_CHILDREN = 1,
    GRP_INTERIOR_BLOCK = 2,
    GRP_INTERIOR_SUBBLOCK = 3,
    GRP_EXTERIOR_BLOCK = 4,
    GRP_EXTERIOR_SUBBLOCK = 5,
    GRP_CELL_CHILDREN = 6,
    GRP_TOPIC_CHILDREN = 7,
    GRP_CELL_PERSISTENT = 8,
    GRP_CELL_TEMPORARY = 9,
    GRP_CELL_VISIBLE_DISTANT = 10
};

struct Plugin {
    std::string name;      // file name as in the master list, e.g. "Skyrim.esm"
    std::string path;
    const u8 *data = nullptr;
    size_t size = 0;
    u32 header_flags = 0;  // TES4 record flags
    std::vector<std::string> masters;
    u16 load_index = 0;
    std::vector<u16> master_load_index;  // master i -> load index
    bool special_edition = false;        // one of the game's own plugins, from the Special Edition

    bool localized() const { return (header_flags & REC_LOCALIZED) != 0; }
    ~Plugin();

    // Implementation detail: owned bytes (tests) or mmap.
    std::vector<u8> owned;
    void *map_base = nullptr;
    size_t map_size = 0;
};

// Indexed record (one per occurrence; overrides keep all occurrences, see LoadOrder::winner).
struct Record {
    u32 type = 0;
    u32 form_id = 0;          // load-order resolved
    u32 flags = 0;
    u32 parent_world = 0;     // resolved WRLD form id when inside a world-children group, else 0
    u32 parent_cell = 0;      // resolved CELL form id when inside a cell-children group, else 0
    const u8 *body = nullptr; // raw (possibly compressed) record body
    u32 body_size = 0;
    u16 plugin = 0;           // load index of the plugin providing this occurrence
    s8 group_kind = -1;       // GRP_CELL_PERSISTENT / GRP_CELL_TEMPORARY / -1
    u8 pad = 0;
    s16 block_x = 0, block_y = 0; // exterior sub-block label (informational)

    bool deleted() const { return (flags & REC_DELETED) != 0; }
    bool compressed() const { return (flags & REC_COMPRESSED) != 0; }
};

struct Subrecord {
    u32 type;
    const u8 *data;
    u32 size;
};

// Decoded (decompressed) record body with subrecord iteration.
class RecordData {
public:
    RecordData() = default;
    bool ok() const { return ok_; }
    const std::vector<Subrecord> &subs() const { return subs_; }
    const Subrecord *find(u32 type) const {
        for (const auto &s : subs_) if (s.type == type) return &s;
        return nullptr;
    }
    // Returns the n-th occurrence of `type` (0-based) or nullptr.
    const Subrecord *find_nth(u32 type, int n) const {
        for (const auto &s : subs_) if (s.type == type && n-- == 0) return &s;
        return nullptr;
    }
    std::string zstring(u32 type) const {
        const Subrecord *s = find(type);
        if (!s || !s->size) return {};
        return std::string((const char *)s->data, strnlen((const char *)s->data, s->size));
    }
    template <typename T> bool get(u32 type, T &out) const {
        const Subrecord *s = find(type);
        if (!s || s->size < sizeof(T)) return false;
        std::memcpy(&out, s->data, sizeof(T));
        return true;
    }

private:
    friend class LoadOrder;
    bool ok_ = false;
    std::vector<u8> inflated_;
    std::vector<Subrecord> subs_;
};

class StringTables;

class LoadOrder {
public:
    LoadOrder();
    ~LoadOrder();

    // Add a plugin from a file (mmap'd read-only) or from bytes (tests). Plugins must be added in load order.
    bool add_file(const std::string &path, std::string *err = nullptr);
    bool add_bytes(const std::string &name, std::vector<u8> bytes, std::string *err = nullptr);

    // Parse all plugins and build the index. Call once after adding plugins.
    bool build(std::string *err = nullptr);

    const std::vector<std::unique_ptr<Plugin>> &plugins() const { return plugins_; }
    const std::vector<Record> &records() const { return records_; }

    // Winning (last-loaded) occurrence of a form id, or nullptr.
    const Record *winner(u32 form_id) const {
        auto it = winner_.find(form_id);
        return it == winner_.end() ? nullptr : &records_[it->second];
    }
    // All occurrences (load order), for diagnostics.
    std::vector<const Record *> occurrences(u32 form_id) const;

    // Decompress (if needed) and split into subrecords. Handles XXXX large-size subrecords.
    bool read(const Record &r, RecordData &out, std::string *err = nullptr) const;

    // Resolve a file-local form id found inside a record of plugin `plugin_load_index`.
    u32 resolve(u16 plugin_load_index, u32 local_form_id) const;

    // Find a record by editor id among winners of a given type (linear scan of that type; cached per type).
    const Record *find_by_editor_id(u32 type, const std::string &edid) const;

    // Localized strings (optional). If set, lstring() resolves string ids for localized plugins.
    void set_strings(StringTables *st) { strings_ = st; }
    // Read an lstring subrecord (FULL etc.) from a record of plugin `plugin`.
    std::string lstring(const Record &r, const RecordData &d, u32 sub_type) const;

    u64 stats_records() const { return records_.size(); }
    u64 stats_groups() const { return groups_; }
    u64 stats_inflated_bytes() const { return inflated_bytes_; }

private:
    bool parse_plugin(Plugin &p, std::string *err);
    bool walk(Plugin &p, const u8 *beg, const u8 *end, u32 world, u32 cell, s8 kind, s16 bx, s16 by, int depth,
              std::string *err);

    std::vector<std::unique_ptr<Plugin>> plugins_;
    std::vector<Record> records_;
    std::unordered_map<u32, u32> winner_;
    StringTables *strings_ = nullptr;
    u64 groups_ = 0;
    mutable std::atomic<u64> inflated_bytes_{0};  // (records are read by several threads)
    mutable std::unordered_map<u32, std::unordered_map<std::string, u32>> edid_cache_;
};

// The Special Edition's own plugins (esm_se.cpp): ids the 2011 ones don't have; which records the reader passes over; the
// 2011 form for the few new ones that stand in for an old one.
bool special_edition_plugin(const std::string &plugin, u16 form_version);
bool special_edition_id(const std::string &plugin, u32 id);
bool special_edition_extra(const std::string &plugin, u32 id, u32 type);
u32 special_edition_old(u32 form_id);
bool special_edition_changed(u32 type);  // records of which some hold other values than in 2011
// Puts the 2011 values into such a record of `plugin`; the subrecords point into memory of the caller's own.
void special_edition_values(const std::string &plugin, u32 id, u32 type, std::vector<Subrecord> &subs);

// Normalise a data-relative asset path: lowercase, '/' separators, strip leading "data/" and '/',
// and prefix `root` ("meshes/" or "textures/") if not already present.
std::string normalize_asset_path(const std::string &in, const char *root);

}  // namespace esm
}  // namespace osk
