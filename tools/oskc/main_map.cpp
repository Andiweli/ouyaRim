// osk-map: the map's places -> map.osk (shared/include/osk/map.h), from the world's map markers (REFR with XMRK).
//
//   osk-map --data <Skyrim/Data> --out DIR/map.osk [--world Tamriel] [--plugins Skyrim.esm,Update.esm]
//
// Opens the install READ-ONLY.
#include "plugin_list.h"
#include "esm_reader.h"
#include "strings_table.h"
#include "world_convert.h"

#include <osk/map.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>
#include <strings.h>
#include <unordered_map>
#include <vector>

using namespace osk::esm;

namespace {
u32 rd32(const u8 *p) {
    u32 v;
    std::memcpy(&v, p, 4);
    return v;
}
}  // namespace

int main(int argc, char **argv) {
    std::string data_dir, out, world_name = "Tamriel", plugins = "Skyrim.esm,Update.esm", lang = "English";
    for (int i = 1; i + 1 < argc; i += 2) {
        const std::string a = argv[i];
        if (a == "--data") data_dir = argv[i + 1];
        if (a == "--out") out = argv[i + 1];
        if (a == "--world") world_name = argv[i + 1];
        if (a == "--plugins") plugins = argv[i + 1];
        if (a == "--lang") lang = argv[i + 1];
    }
    if (data_dir.empty() || out.empty()) {
        std::fprintf(stderr, "usage: osk-map --data <Skyrim/Data> --out map.osk [--world Tamriel] [--plugins a.esm,b.esm] [--lang English]\n");
        return 2;
    }
    LoadOrder lo;
    StringTables strings;
    std::string err;
    plugins = osk::esm::resolve_plugins_or_die(data_dir, plugins);  // auto / @plugins.txt / masters first
    for (size_t p = 0; p <= plugins.size();) {
        size_t c = std::min(plugins.find(',', p), plugins.size());
        const std::string name = plugins.substr(p, c - p);
        p = c + 1;
        if (!name.empty() && !lo.add_file(data_dir + "/" + name, &err)) {
            std::fprintf(stderr, "osk-map: %s\n", err.c_str());
            return 1;
        }
        strings.load_for_plugin(data_dir, name, lang);
    }
    lo.set_strings(&strings);
    if (!lo.build(&err)) {
        std::fprintf(stderr, "osk-map: %s\n", err.c_str());
        return 1;
    }
    OskMapHeader h{OSK_MAP_MAGIC, OSK_MAP_VERSION, 0, 0, 0};
    const auto worlds = osk::world::list_worlds(lo);
    for (const auto &w : worlds)
        if (strcasecmp(w.edid.c_str(), world_name.c_str()) == 0) h.world = w.form_id;
    if (!h.world) {
        std::fprintf(stderr, "osk-map: no world '%s'\n", world_name.c_str());
        return 1;
    }
    std::vector<u32> children;
    for (const auto &w : worlds)
        if (w.parent == h.world) children.push_back(w.form_id);

    std::unordered_map<u32, u32> location; // world location marker -> LCTN
    std::vector<OskMapMarker> markers;
    std::vector<f32> radii;
    for (const auto &r : lo.records()) {
        RecordData d;
        u32 local;
        if (r.type == tag("LCTN") && lo.winner(r.form_id) == &r && lo.read(r, d) && d.get(tag("MNAM"), local))
            location[lo.resolve(r.plugin, local)] = r.form_id;
    }
    for (const auto &r : lo.records()) {
        if (r.type != tag("REFR") || r.deleted() || lo.winner(r.form_id) != &r) continue;
        if (r.parent_world != h.world && std::find(children.begin(), children.end(), r.parent_world) == children.end()) continue;
        RecordData d;
        f32 at[6];
        if (!lo.read(r, d) || !d.find(tag("XMRK")) || !d.get(tag("DATA"), at)) continue;
        OskMapMarker m{};
        m.ref = r.form_id;
        if (auto it = location.find(m.ref); it != location.end()) m.location = it->second;
        m.world = r.parent_world;
        if (const Subrecord *s = d.find(tag("TNAM")); s && s->size) m.type = s->data[0];
        if (const Subrecord *s = d.find(tag("FNAM")); s && s->size) m.flags = s->data[0];
        std::snprintf(m.name, sizeof m.name, "%s", lo.lstring(r, d, tag("FULL")).c_str());
        if (!m.type || !m.name[0]) continue;
        std::memcpy(m.pos, at, sizeof m.pos);
        if (const Subrecord *s = d.find(tag("XLKR")); s && s->size >= 4) { // (keyword,) ref
            const Record *to = lo.winner(lo.resolve(r.plugin, rd32(s->data + (s->size >= 8 ? 4 : 0))));
            RecordData td;
            f32 there[6];
            if (to && to->parent_world == m.world && lo.read(*to, td) && td.get(tag("DATA"), there)) std::memcpy(at, there, sizeof at);
        }
        std::memcpy(m.arrive, at, sizeof m.arrive);
        m.heading = at[5];
        markers.push_back(m);
        f32 reveal = 0.f;
        if (const Subrecord *s = d.find(tag("XRDS")); s && s->size >= 4) std::memcpy(&reveal, s->data, 4);
        radii.push_back(reveal > 0.f ? reveal : 0.f);
    }
    h.marker_count = (u32)markers.size();
    h.child_count = (u32)children.size();
    const std::string tmp = out + ".tmp";
    FILE *f = std::fopen(tmp.c_str(), "wb");
    const bool ok = f && std::fwrite(&h, sizeof h, 1, f) == 1 && std::fwrite(markers.data(), sizeof markers[0], markers.size(), f) == markers.size() &&
                    std::fwrite(children.data(), 4, children.size(), f) == children.size() &&
                    std::fwrite(radii.data(), sizeof radii[0], radii.size(), f) == radii.size();
    if (!f || std::fclose(f) != 0 || !ok || std::rename(tmp.c_str(), out.c_str()) != 0) {
        std::fprintf(stderr, "osk-map: cannot write %s\n", out.c_str());
        return 1;
    }
    std::printf("osk-map: %s: %zu markers, %zu child worlds\n", out.c_str(), markers.size(), children.size());
    return 0;
}
