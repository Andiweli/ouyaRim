// AnimObjects per clip. See anim_props.h and shared/include/osk/packages.h ('AOBJ').
#include "anim_props.h"

#include "hkx_bsa.h"
#include "nif.h"

#include <osk/anim.h>
#include <osk/hash.h>
#include <osk/packages.h>
#include <osk/pak.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <set>
#include <unordered_map>

namespace osk {
namespace props {

using oskanim::HkxPack;

namespace {

std::string lower(std::string s) {
    for (char &c : s) c = (char)std::tolower((unsigned char)c);
    return s;
}
bool ends_with(const std::string &s, const char *e) {
    const size_t n = std::strlen(e);
    return s.size() >= n && s.compare(s.size() - n, n, e) == 0;
}
bool has(const std::vector<std::string> &v, const std::string &s) { return std::find(v.begin(), v.end(), s) != v.end(); }
void add(std::vector<std::string> &v, const std::string &s) { if (!s.empty() && !has(v, s)) v.push_back(s); }

// The events a graph's states and clips raise, 32-bit and 64-bit layouts.
struct Graph {
    const HkxPack &pk;
    std::vector<std::string> events;
    explicit Graph(const HkxPack &p) : pk(p) {}

    u32 al(u32 v) const { return (v + pk.ptr_size() - 1) & ~(pk.ptr_size() - 1); }
    u32 body() const { return al(pk.refobj_size()); } // what follows hkReferencedObject
    bool is(u32 o, const char *cls) const { const char *c = pk.class_of(o); return c && std::strcmp(c, cls) == 0; }
    bool names() {
        for (u32 o : pk.of_class("hkbBehaviorGraphStringData")) {
            u32 d = 0, n = 0;
            if (!pk.array(o + body(), d, n)) return false;
            for (u32 i = 0; i < n; i++) events.push_back(pk.str(d + i * pk.ptr_size()));
            return true;
        }
        return false;
    }
    std::string event(s32 id) const { return id >= 0 && (size_t)id < events.size() ? lower(events[(size_t)id]) : std::string(); }
    std::string payload(u32 at) const {
        const u32 p = pk.ptr(at);
        return p && is(p, "hkbStringEventPayload") ? pk.str(p + body()) : std::string();
    }
    std::vector<u32> kids(u32 o) const {
        std::vector<u32> r;
        for (u32 at = o, e = pk.object_end(o); at + pk.ptr_size() <= e; at += pk.ptr_size())
            if (const u32 k = pk.ptr(at)) r.push_back(k);
        return r;
    }
    // Objects a state's events load and draw as it begins (only its enter events do).
    void state(u32 o, std::vector<std::string> &load, std::vector<std::string> &draw) const {
        for (u32 k : kids(o)) {
            u32 d = 0, n = 0;
            if (!is(k, "hkbStateMachineEventPropertyArray") || !pk.array(k + body(), d, n)) continue;
            for (u32 i = 0; i < n; i++) {
                const u32 at = d + i * 2 * pk.ptr_size();
                const std::string ev = event(pk.s32_at(at));
                if (ev == "animobjload") add(load, payload(at + pk.ptr_size()));
                else if (ev == "animobjdraw") add(draw, payload(at + pk.ptr_size()));
            }
        }
    }
    struct Trigger { f32 t; std::string event, object; };
    std::vector<Trigger> triggers(u32 clip) const {
        std::vector<Trigger> r;
        const u32 stride = al(8) + 2 * pk.ptr_size();
        for (u32 k : kids(clip)) {
            u32 d = 0, n = 0;
            if (!is(k, "hkbClipTriggerArray") || !pk.array(k + body(), d, n)) continue;
            for (u32 i = 0; i < n; i++) {
                const u32 at = d + i * stride;
                Trigger t{pk.f32_at(at), event(pk.s32_at(at + 4)), payload(at + 8)};
                const bool from_end = pk.u8_at(at + 8 + pk.ptr_size()) != 0;
                if (from_end) t.t = std::min(-std::fabs(t.t), -1e-3f);
                r.push_back(std::move(t));
            }
        }
        return r;
    }
};

struct Clip {
    GraphClip out;
    std::vector<std::string> load, draw;  // by the states it is in
};

struct Walk {
    const Graph &g;
    std::map<u32, Clip> &clips;
    // Generators below `o`, the objects of the states on the way there in hand; a generator shared by states gets both.
    void below(u32 o, std::vector<std::string> load, std::vector<std::string> draw, std::set<u32> &seen) {
        if (!seen.insert(o).second) return;
        if (g.is(o, "hkbStateMachineStateInfo")) g.state(o, load, draw);
        if (g.is(o, "hkbClipGenerator")) {
            Clip &c = clips[o];
            for (const auto &s : load) add(c.load, s);
            for (const auto &s : draw) add(c.draw, s);
            return;
        }
        for (u32 k : g.kids(o)) {
            const char *c = g.pk.class_of(k);
            if (!c || std::strstr(c, "Transition") || std::strstr(c, "EventProperty") || std::strstr(c, "Trigger") || std::strstr(c, "Variable")) continue;
            below(k, load, draw, seen);
        }
    }
};

}  // namespace

bool graph_props(const HkxPack &pk, std::vector<GraphClip> &out) {
    Graph g(pk);
    if (!g.names()) return false;
    std::map<u32, Clip> clips;
    for (u32 o : pk.of_class("hkbClipGenerator")) {
        Clip &c = clips[o];
        for (const auto &s : pk.strings_in(o, pk.object_end(o))) {
            const std::string low = lower(s.second);
            if (ends_with(low, ".hkx")) {
                if (c.out.anim.empty()) c.out.anim = s.second;
                else if (c.out.name.empty()) c.out.name = c.out.anim, c.out.anim = s.second; // a node called like its file
            } else if (c.out.name.empty() && !s.second.empty()) c.out.name = s.second;
        }
    }
    Walk w{g, clips};
    for (u32 o : pk.of_class("hkbStateMachineStateInfo")) {
        std::vector<std::string> load, draw;
        g.state(o, load, draw);
        if (load.empty() && draw.empty()) continue;
        std::set<u32> seen;
        w.below(o, {}, {}, seen);
    }
    std::set<std::string> by_clip;  // objects some clip draws by itself
    std::map<u32, std::vector<Graph::Trigger>> trig;
    for (auto &kv : clips) {
        trig[kv.first] = g.triggers(kv.first);
        for (const auto &t : trig[kv.first])
            if (t.event == "animobjdraw") by_clip.insert(t.object);
    }
    for (auto &kv : clips) {
        Clip &c = kv.second;
        std::map<std::string, f32> shown;
        std::vector<std::string> order;
        f32 until = 0.f;
        bool none = false;
        for (const auto &s : c.draw) shown[s] = 0.f, add(order, s);
        for (const auto &t : trig[kv.first]) {
            if (t.event == "animobjdraw" && !t.object.empty() && !shown.count(t.object)) shown[t.object] = t.t, add(order, t.object);
            if (t.event == "animobjectunequip") until = t.t, none = t.t == 0.f;
        }
        for (const auto &s : c.load)
            if (by_clip.count(s) && !shown.count(s)) shown[s] = 0.f, add(order, s);
        if (none) continue; // put away as it begins
        for (const auto &s : order) c.out.props.push_back({s, shown[s], until});
    }
    // a file several generators play: the one called like it, else one with props
    auto stem = [](std::string a) {
        a = lower(a);
        for (char &ch : a) if (ch == '\\') ch = '/';
        const size_t p = a.rfind('/');
        return p == std::string::npos ? a : a.substr(p + 1);
    };
    auto named = [&](const std::string &name, const std::string &anim) {
        const std::string n = lower(name), f = stem(anim);
        return n == f || n + ".hkx" == f;
    };
    std::map<std::string, std::pair<u32, int>> best;
    for (auto &kv : clips) {
        if (kv.second.out.anim.empty()) continue;
        std::string a = lower(kv.second.out.anim);
        for (char &ch : a) if (ch == '\\') ch = '/';
        const int n = (named(kv.second.out.name, a) ? 2 : 0) + (kv.second.out.props.empty() ? 0 : 1);
        auto it = best.find(a);
        if (it == best.end() || n > it->second.second) best[a] = {kv.first, n};
    }
    for (const auto &b : best) {
        const GraphClip &c = clips[b.second.first].out;
        if (!c.props.empty()) out.push_back({c.name, b.first, c.props});
    }
    return true;
}

std::string prop_node(const std::vector<u8> &nif) {
    oska::NifFile f;
    std::string err;
    if (!oska::nif_parse(nif.data(), nif.size(), f, err)) return std::string();
    const auto &b = f.blocks;
    for (size_t i = 0; i < b.type_of.size(); i++) {
        if (b.type((s32)i) != "NiStringExtraData" || b.offs[i] + 8 > nif.size()) continue;
        u32 name = 0, value = 0;
        std::memcpy(&name, nif.data() + b.offs[i], 4);
        std::memcpy(&value, nif.data() + b.offs[i] + 4, 4);
        if (name < b.strings.size() && value < b.strings.size() && b.strings[name] == "Prn") return b.strings[value];
    }
    return std::string();
}

void convert_props(const std::vector<std::string> &files, const ReadFile &read, const std::map<std::string, std::string> &anio,
                   actors::Result &A) {
    if (!read) return;
    std::set<std::string> have;
    for (const auto &f : files) have.insert(oskanim::hkx_norm_path(f));
    std::map<std::string, std::string> model;  // lower-case editor id -> NIF path
    for (const auto &kv : anio) {
        std::string p = oskanim::hkx_norm_path(kv.second);
        if (!p.empty()) model[lower(kv.first)] = p.compare(0, 7, "meshes/") == 0 ? p : "meshes/" + p;
    }
    struct Prop { std::string mesh; f32 from, until; std::string node; };
    std::map<std::string, std::vector<Prop>> rows;
    std::map<std::string, std::string> node_of;
    std::set<std::string> meshes, unknown;
    int graphs = 0, bad = 0;
    for (const auto &f : have) {
        // meshes/actors/<folder>/behaviors.../<graph>.hkx; the first person's has the same clips for the arms alone
        const size_t b = f.find("/behaviors");
        if (f.compare(0, 14, "meshes/actors/") != 0 || b == std::string::npos || !ends_with(f, ".hkx") || f.find("/_1stperson/") != std::string::npos) continue;
        std::vector<u8> d;
        HkxPack pk;
        std::string err;
        std::vector<GraphClip> gc;
        if (!read(f, d) || !pk.parse(std::move(d), &err) || !graph_props(pk, gc)) { bad++; continue; }
        graphs++;
        for (const auto &c : gc) {
            const std::string anim = oskanim::hkx_norm_path(f.substr(0, b) + "/" + c.anim);
            std::vector<std::string> paths{anim};
            for (int sex = 0; sex < 2; sex++) {  // both sexes play the graph, each from its own folder
                const char *x = sex ? "/female/" : "/male/", *y = sex ? "/male/" : "/female/";
                if (const size_t p = anim.find(x); p != std::string::npos) paths.push_back(std::string(anim).replace(p, std::strlen(x), y));
            }
            for (const auto &path : paths) {
                if (!have.count(path) || rows.count(path)) continue;
                std::vector<Prop> ps;
                for (const auto &p : c.props) {
                    auto m = model.find(lower(p.object));
                    if (m == model.end()) { unknown.insert(p.object); continue; }
                    auto n = node_of.find(m->second);
                    if (n == node_of.end()) {
                        std::vector<u8> nif;
                        n = node_of.emplace(m->second, read(m->second, nif) ? prop_node(nif) : std::string()).first;
                    }
                    if (n->second.empty()) { unknown.insert(p.object); continue; }
                    ps.push_back({m->second, p.from, p.until, n->second});
                }
                if (!ps.empty()) rows.emplace(path, ps);
            }
        }
    }
    // OSKR table, key = the low half of the clip's path key (the high half is in the entries)
    std::map<u32, std::vector<OskClipProp>> table;
    for (const auto &kv : rows) {
        const u64 k = osk_path_key(kv.first.c_str());
        for (const auto &p : kv.second) {
            const u64 m = osk_path_key(p.mesh.c_str());
            OskClipProp e{};
            e.clip_hi = (u32)(k >> 32);
            e.mesh_lo = (u32)m, e.mesh_hi = (u32)(m >> 32);
            e.bone = osk_anim_name_hash(p.node.c_str());
            e.from = p.from, e.until = p.until;
            table[(u32)k].push_back(e);
            meshes.insert(p.mesh);
        }
    }
    auto align = [](size_t v) { return (v + 15) & ~(size_t)15; };
    OskRecTableHeader h{};
    h.magic = OSK_RECORDS_MAGIC;
    h.version = OSK_RECORDS_VERSION;
    h.rec_type = OSK_FOURCC('A', 'O', 'B', 'J');
    h.count = (u32)table.size();
    h.row_size = sizeof(OskRecList);
    size_t n = 0, i = 0;
    for (const auto &kv : table) n += kv.second.size();
    h.keys_offset = (u32)align(sizeof h);
    h.rows_offset = (u32)align(h.keys_offset + table.size() * 4);
    h.lists_offset = (u32)align(h.rows_offset + table.size() * sizeof(OskRecList));
    h.lists_count = (u32)(n * sizeof(OskClipProp) / 4);
    world::Payload p;
    p.key = osk_synth_key(OSK_ASSET_RECORDS, OSK_REC_KIND_TABLE, h.rec_type, 0);
    p.type = OSK_ASSET_RECORDS;
    p.name = "records:AOBJ";
    p.bytes.assign(align(h.lists_offset + n * sizeof(OskClipProp)), 0);
    std::memcpy(p.bytes.data(), &h, sizeof h);
    n = 0;
    for (const auto &kv : table) {
        OskRecList l{};
        l.first = (u32)n, l.count = (u32)kv.second.size();
        std::memcpy(p.bytes.data() + h.keys_offset + i * 4, &kv.first, 4);
        std::memcpy(p.bytes.data() + h.rows_offset + i * sizeof l, &l, sizeof l);
        std::memcpy(p.bytes.data() + h.lists_offset + n * sizeof(OskClipProp), kv.second.data(), kv.second.size() * sizeof(OskClipProp));
        n += kv.second.size(), i++;
    }
    A.payloads.push_back(std::move(p));
    std::set<std::string> need(A.static_meshes_needed.begin(), A.static_meshes_needed.end());
    need.insert(meshes.begin(), meshes.end());
    A.static_meshes_needed.assign(need.begin(), need.end());
    char line[512];
    std::snprintf(line, sizeof line, "\nAnimObjects (AOBJ): %zu clips show %zu props, %zu meshes, out of %d behaviour graphs (%d unreadable)\n", rows.size(), n,
                  meshes.size(), graphs, bad);
    A.report += line;
    for (const auto &kv : rows)
        for (const auto &x : kv.second) {
            std::snprintf(line, sizeof line, "  %s: %s on %s from %.2f until %.2f\n", kv.first.c_str(), x.mesh.c_str(), x.node.c_str(), (double)x.from, (double)x.until);
            A.report += line;
        }
    for (const auto &u : unknown) A.report += "  not found or without a node: " + u + "\n";
}

}  // namespace props
}  // namespace osk
