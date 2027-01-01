#include "node_places.h"

#include "nif.h"

#include <osk/anim.h>
#include <osk/hash.h>
#include <osk/pak.h>
#include <osk/records_ext.h>

#include <cstring>
#include <map>
#include <string_view>

namespace osk {
namespace nodes {

namespace {
// The names the game's scripts give: "SwordPivot01" .. of the weapon racks, "SpiderLoc01" .. of the exploding spiders' eggs.
bool named(std::string_view n) { return n.find("Pivot0") != n.npos || n.find("SpiderLoc") != n.npos; }
} // namespace

int convert(const esm::LoadOrder &lo, const std::function<bool(const std::string &, std::vector<u8> &)> &read, world::Payload &out) {
    std::map<std::string, std::vector<OskRecNodeAt>> models;
    std::map<u32, const std::vector<OskRecNodeAt> *> rows;
    for (const esm::Record &r : lo.records()) {
        if (r.type != esm::tag("ACTI") || lo.winner(r.form_id) != &r || r.deleted()) continue;
        esm::RecordData d;
        std::vector<u8> b;
        if (!lo.read(r, d)) continue;
        const std::string m = d.zstring(esm::tag("MODL"));
        if (m.empty()) continue;
        const auto it = models.emplace(esm::normalize_asset_path(m, "meshes/"), std::vector<OskRecNodeAt>());
        if (it.second && read && read(it.first->first, b) && named(std::string_view((const char *)b.data(), b.size()))) {
            oska::NifParseOptions po;
            oska::NifFile nf;
            std::string err;
            po.node_worlds = true;
            if (oska::nif_parse(b.data(), b.size(), po, nf, err))
                for (const auto &n : nf.node_world_by_name) {
                    if (!named(n.first)) continue;
                    OskRecNodeAt e;
                    e.name = osk_anim_name_hash(n.first.c_str());
                    std::memcpy(e.m, n.second.data(), sizeof e.m);
                    it.first->second.push_back(e);
                }
        }
        if (!it.first->second.empty()) rows[r.form_id] = &it.first->second;
    }
    OskRecTableHeader h{};
    const auto up = [](size_t v) { return (v + 15) & ~(size_t)15; };
    size_t n = 0;
    for (const auto &r : rows) n += r.second->size();
    h.magic = OSK_RECORDS_MAGIC, h.version = OSK_RECORDS_VERSION, h.key_kind = OSK_REC_KEY_FORM_ID, h.rec_type = OSK_FOURCC('N', 'O', 'D', 'E');
    h.count = (u32)rows.size(), h.row_size = sizeof(OskRecList);
    h.keys_offset = (u32)up(sizeof h);
    h.rows_offset = (u32)up(h.keys_offset + rows.size() * 4);
    h.lists_offset = (u32)up(h.rows_offset + rows.size() * sizeof(OskRecList));
    h.lists_count = (u32)(n * sizeof(OskRecNodeAt) / 4);
    out.key = osk_synth_key(OSK_ASSET_RECORDS, OSK_REC_KIND_TABLE, h.rec_type, 0);
    out.type = OSK_ASSET_RECORDS;
    out.name = "records:NODE";
    out.bytes.assign(up(h.lists_offset + n * sizeof(OskRecNodeAt)), 0);
    std::memcpy(out.bytes.data(), &h, sizeof h);
    size_t i = 0, at = 0;
    for (const auto &r : rows) {
        const OskRecList l = {(u32)at, (u32)r.second->size()};
        std::memcpy(out.bytes.data() + h.keys_offset + i * 4, &r.first, 4);
        std::memcpy(out.bytes.data() + h.rows_offset + i * sizeof l, &l, sizeof l);
        std::memcpy(out.bytes.data() + h.lists_offset + at * sizeof(OskRecNodeAt), r.second->data(), r.second->size() * sizeof(OskRecNodeAt));
        at += r.second->size(), i++;
    }
    return (int)rows.size();
}

} // namespace nodes
} // namespace osk
