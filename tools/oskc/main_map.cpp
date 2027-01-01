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
    // every world with a map of its own: the one asked for, then those whose camera data (MNAM) says what is to be seen of them
    std::vector<OskMapWorld> maps(1);
    maps[0].world = h.world;
    std::unordered_map<u32, RecordData> world_data;
    for (const auto &r : lo.records()) {
        RecordData d;
        if (r.type == tag("WRLD") && !r.deleted() && lo.winner(r.form_id) == &r && lo.read(r, d)) world_data[r.form_id] = std::move(d);
    }
    const auto root = [&](u32 id) { // 0x4f02d0
        for (int guard = 0; guard < 8; guard++) {
            const auto it = std::find_if(worlds.begin(), worlds.end(), [&](const auto &w) { return w.form_id == id; });
            if (it == worlds.end() || !it->parent || !(it->use_parent & 4u)) break;
            id = it->parent;
        }
        return id;
    };
    const auto camera = [&](OskMapWorld &m) {
        const auto it = world_data.find(m.world);
        const Subrecord *s = it == world_data.end() ? nullptr : it->second.find(tag("MNAM"));
        if (!s || s->size < 28) return false;
        s16 c[4];
        std::memcpy(c, s->data + 8, sizeof c); // north-west, south-east cell
        if (c[0] >= c[2] || c[3] >= c[1]) return false;
        m.bounds[0] = c[0] * 4096.f, m.bounds[1] = c[3] * 4096.f, m.bounds[2] = c[2] * 4096.f, m.bounds[3] = c[1] * 4096.f;
        std::memcpy(m.height, s->data + 16, sizeof m.height);
        std::memcpy(&m.pitch, s->data + 24, 4);
        return true;
    };
    camera(maps[0]);
    for (const auto &w : worlds) {
        OskMapWorld m{};
        m.world = w.form_id;
        if (w.form_id != h.world && root(w.form_id) == w.form_id && camera(m)) maps.push_back(m);
    }
    std::vector<u32> children;        // of the first map
    std::vector<OskMapChild> placed;  // of every map, in turn
    for (auto &m : maps)
        for (const auto &w : worlds) {
            if (w.form_id == m.world || root(w.form_id) != m.world) continue;
            OskMapChild c{w.form_id, 1.f, {0.f, 0.f, 0.f}};
            const RecordData &d = world_data[w.form_id];
            f32 on[4] = {1.f, 0.f, 0.f, 0.f}, lo_at[2] = {0.f, 0.f}, hi_at[2] = {0.f, 0.f};
            if (const Subrecord *s = d.find(tag("ONAM")); s && s->size >= 16) std::memcpy(on, s->data, 16);
            if (const Subrecord *s = d.find(tag("NAM0")); s && s->size >= 8) std::memcpy(lo_at, s->data, 8);
            if (const Subrecord *s = d.find(tag("NAM9")); s && s->size >= 8) std::memcpy(hi_at, s->data, 8);
            f32 mid[2] = {0.5f * (lo_at[0] + hi_at[0]), 0.5f * (lo_at[1] + hi_at[1])};
            const Subrecord *flags = d.find(tag("DATA")), *centre = d.find(tag("WCTR"));
            if (flags && flags->size && (flags->data[0] & 0x40u)) { // a small one: about its middle cell
                s16 at[2] = {0, 0};
                if (centre && centre->size >= 4) std::memcpy(at, centre->data, 4);
                mid[0] = at[0] * 4096.f + 2048.f, mid[1] = at[1] * 4096.f + 2048.f;
            }
            if (on[0] == -1.f && on[1] == 0.f && on[2] == 0.f && on[3] == 0.f) c.scale = 0.f;
            else {
                if (on[0] != 0.f) c.scale = on[0];
                for (int k = 0; k < 2; k++) c.offset[k] = mid[k] * (1.f - c.scale) + on[1 + k];
                c.offset[2] = on[3];
            }
            placed.push_back(c);
            m.child_count++;
            if (&m == &maps[0]) children.push_back(w.form_id);
        }

    std::unordered_map<u32, u32> location; // world location marker -> LCTN
    std::vector<OskMapMarker> markers, more; // the first map's, the others'
    std::vector<f32> radii, more_radii;
    for (const auto &r : lo.records()) {
        RecordData d;
        u32 local;
        if (r.type == tag("LCTN") && lo.winner(r.form_id) == &r && lo.read(r, d) && d.get(tag("MNAM"), local))
            location[lo.resolve(r.plugin, local)] = r.form_id;
    }
    for (const auto &r : lo.records()) {
        if (r.type != tag("REFR") || r.deleted() || lo.winner(r.form_id) != &r) continue;
        if (!r.parent_world) continue;
        const u32 map = root(r.parent_world);
        const auto on = std::find_if(maps.begin(), maps.end(), [&](const OskMapWorld &w) { return w.world == map; });
        if (on == maps.end()) continue;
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
        const bool first = on == maps.begin();
        (first ? markers : more).push_back(m);
        f32 reveal = 0.f;
        if (const Subrecord *s = d.find(tag("XRDS")); s && s->size >= 4) std::memcpy(&reveal, s->data, 4);
        (first ? radii : more_radii).push_back(reveal > 0.f ? reveal : 0.f);
    }
    h.marker_count = (u32)markers.size();
    h.child_count = (u32)children.size();
    // a world nobody has a place in shows no map (test worlds)
    for (size_t i = maps.size(); i-- > 1;)
        if (std::none_of(more.begin(), more.end(), [&](const OskMapMarker &m) { return root(m.world) == maps[i].world; })) {
            size_t at = 0;
            for (size_t k = 0; k < i; k++) at += maps[k].child_count;
            placed.erase(placed.begin() + (long)at, placed.begin() + (long)(at + maps[i].child_count));
            maps.erase(maps.begin() + (long)i);
        }
    const OskMapTail tail{OSK_MAP_TAIL_MAGIC, (u32)maps.size(), (u32)placed.size(), (u32)more.size()};
    const std::string tmp = out + ".tmp";
    FILE *f = std::fopen(tmp.c_str(), "wb");
    const bool ok = f && std::fwrite(&h, sizeof h, 1, f) == 1 && std::fwrite(markers.data(), sizeof markers[0], markers.size(), f) == markers.size() &&
                    std::fwrite(children.data(), 4, children.size(), f) == children.size() &&
                    std::fwrite(radii.data(), sizeof radii[0], radii.size(), f) == radii.size() && std::fwrite(&tail, sizeof tail, 1, f) == 1 &&
                    std::fwrite(maps.data(), sizeof maps[0], maps.size(), f) == maps.size() &&
                    std::fwrite(placed.data(), sizeof placed[0], placed.size(), f) == placed.size() &&
                    std::fwrite(more.data(), sizeof(OskMapMarker), more.size(), f) == more.size() &&
                    std::fwrite(more_radii.data(), sizeof(f32), more_radii.size(), f) == more_radii.size();
    if (!f || std::fclose(f) != 0 || !ok || std::rename(tmp.c_str(), out.c_str()) != 0) {
        std::fprintf(stderr, "osk-map: cannot write %s\n", out.c_str());
        return 1;
    }
    std::printf("osk-map: %s: %zu markers, %zu child worlds; %zu more maps, %zu markers\n", out.c_str(), markers.size(), children.size(), maps.size() - 1, more.size());
    return 0;
}
