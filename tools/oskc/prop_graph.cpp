#include "prop_graph.h"

#include "hkx.h"
#include "prop_clips.h"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <map>
#include <set>

namespace oska {
namespace {

using oskanim::HkxPack;

std::string lower(std::string s) {
    for (char &c : s) c = c == '\\' ? '/' : (char)std::tolower((unsigned char)c);
    return s;
}

// Fields of the 32-bit layout (Skyrim's files of 2011).
enum : u32 { NODE_NAME = 32, GENERATOR = 40, SM_START = 56, ST_ENTER = 40, ST_TO = 48, ST_PLAYS = 52, ST_ID = 60, TO_EVENT = 40, TO_STATE = 44, TO_FLAGS = 58, TO_SIZE = 60 };
enum : u32 { ALLOW_SELF = 512 };

struct Graph {
    const HkxPack &pk;
    std::vector<PropGraphState> &out;
    std::vector<std::string> events;
    std::map<u32, u32> node; // state object -> its place in out
    struct To { std::string event; s32 state; u32 flags; };

    bool is(u32 o, const char *cls) const { const char *c = pk.class_of(o); return c && !std::strcmp(c, cls); }
    std::string event(s32 id) const { return id >= 0 && (size_t)id < events.size() ? events[(size_t)id] : std::string(); }
    std::vector<To> tos(u32 list) const {
        std::vector<To> r;
        u32 d = 0, n = 0;
        if (!list || !is(list, "hkbStateMachineTransitionInfoArray") || !pk.array(list + 8, d, n)) return r;
        for (u32 i = 0; i < n; i++) r.push_back({event(pk.s32_at(d + i * TO_SIZE + TO_EVENT)), pk.s32_at(d + i * TO_SIZE + TO_STATE), pk.u16_at(d + i * TO_SIZE + TO_FLAGS)});
        return r;
    }
    // The clips and machines a state plays (through blenders and the like), in the file's order.
    void plays(u32 o, std::vector<std::string> &clips, std::vector<u32> &machines, std::set<u32> &seen) const {
        if (!o || !seen.insert(o).second) return;
        if (is(o, "BGSGamebryoSequenceGenerator")) { clips.push_back(pk.str(o + GENERATOR)); return; }
        if (is(o, "hkbStateMachine")) { machines.push_back(o); return; }
        for (u32 at = o, e = pk.object_end(o); at + 4 <= e; at += 4) {
            const u32 k = pk.ptr(at);
            const char *c = k ? pk.class_of(k) : nullptr;
            if (c && !std::strstr(c, "Transition") && !std::strstr(c, "EventProperty") && !std::strstr(c, "VariableBinding")) plays(k, clips, machines, seen);
            u32 d = 0, n = 0; // the children of a blender: an array of pointers
            if (!k && at + 12 <= e && pk.array(at, d, n) && n && n < 256)
                for (u32 i = 0; i < n; i++) if (const u32 q = pk.ptr(d + i * 4)) if (const char *qc = pk.class_of(q); qc && !std::strstr(qc, "StateInfo")) plays(q, clips, machines, seen);
        }
    }
    struct Machine { std::map<s32, u32> states; std::vector<To> wild; s32 start; };
    Machine machine(u32 m) const {
        Machine r;
        r.start = pk.s32_at(m + SM_START);
        for (u32 at = m + GENERATOR, e = pk.object_end(m); at + 4 <= e; at += 4) {
            u32 d = 0, n = 0;
            if (const u32 k = pk.ptr(at); k && is(k, "hkbStateMachineTransitionInfoArray")) r.wild = tos(k);
            else if (!k && at + 12 <= e && pk.array(at, d, n) && n < 1024)
                for (u32 i = 0; i < n; i++) if (const u32 s = pk.ptr(d + i * 4); s && is(s, "hkbStateMachineStateInfo")) r.states.emplace(pk.s32_at(s + ST_ID), s);
        }
        return r;
    }
    void inside(u32 state, std::vector<std::string> &clips, std::vector<u32> &machines) const {
        std::set<u32> seen;
        plays(pk.ptr(state + ST_PLAYS), clips, machines, seen);
    }
    std::string sound(u32 list) const {
        u32 d = 0, n = 0;
        if (!list || !is(list, "hkbStateMachineEventPropertyArray") || !pk.array(list + 8, d, n)) return "";
        for (u32 i = 0; i < n; i++) {
            std::string e = event(pk.s32_at(d + i * 8));
            const u32 p = pk.ptr(d + i * 8 + 4);
            if (p && is(p, "hkbStringEventPayload")) e += "." + pk.str(p + 8);
            if (!lower(e).compare(0, 10, "soundplay.") && e.size() > 10) return e;
        }
        return "";
    }
    void collect(u32 m, int depth, bool first, const std::vector<std::string> &beside) { // the states that play a clip
        const Machine q = machine(m);
        for (int start = 1; start >= 0; start--)
            for (const auto &s : q.states) {
                if ((s.first == q.start) != (start == 1)) continue;
                std::vector<std::string> clips;
                std::vector<u32> machines;
                inside(s.second, clips, machines);
                std::vector<std::string> with = clips;
                with.insert(with.end(), beside.begin(), beside.end());
                if (depth < 8) for (u32 k : machines) collect(k, depth + 1, first && start, with);
                if (clips.empty() || clips[0].empty() || (!machines.empty() && has(machines)) || node.count(s.second)) continue;
                PropGraphState o;
                o.beside.assign(with.begin() + 1, with.end());
                o.clip = clips[0], o.sound = sound(pk.ptr(s.second + ST_ENTER)), o.start = first && start;
                node[s.second] = (u32)out.size();
                out.push_back(o);
            }
    }
    bool has(const std::vector<u32> &machines) const {
        for (u32 m : machines) if (entry_of(m, 0) >= 0) return true;
        return false;
    }
    int entry(u32 state, int depth) const { // where one comes into it
        const auto n = node.find(state);
        if (n != node.end()) return (int)n->second;
        std::vector<std::string> clips;
        std::vector<u32> machines;
        inside(state, clips, machines);
        for (u32 m : machines) if (const int e = depth < 8 ? entry_of(m, depth + 1) : -1; e >= 0) return e;
        return -1;
    }
    int entry_of(u32 m, int depth) const {
        const Machine q = machine(m);
        const auto s = q.states.find(q.start);
        return s != q.states.end() ? entry(s->second, depth) : -1;
    }
    typedef std::vector<std::pair<std::string, u32>> Way;
    static void add(Way &w, const std::string &e, int to) {
        if (to < 0 || e.empty()) return;
        for (const auto &x : w) if (lower(x.first) == lower(e)) return;
        w.emplace_back(e, (u32)to);
    }
    void link(u32 m, const Way &outer, int depth) {
        const Machine q = machine(m);
        for (const auto &s : q.states) {
            Way w;
            for (const To &t : tos(pk.ptr(s.second + ST_TO)))
                if (const auto x = q.states.find(t.state); x != q.states.end()) add(w, t.event, entry(x->second, 0));
            for (const To &t : q.wild)
                if (const auto x = q.states.find(t.state); x != q.states.end() && (t.state != s.first || t.flags & ALLOW_SELF)) add(w, t.event, entry(x->second, 0));
            for (const auto &x : outer) add(w, x.first, (int)x.second);
            const auto n = node.find(s.second);
            if (n != node.end()) { out[n->second].to = w; continue; }
            std::vector<std::string> clips;
            std::vector<u32> machines;
            inside(s.second, clips, machines);
            if (depth < 8) for (u32 k : machines) link(k, w, depth + 1);
        }
    }
};

}  // namespace

bool prop_graph(const BsaSet &bsa, const std::string &project, std::vector<PropGraphState> &out, std::string &report) {
    out.clear(), report.clear();
    const std::string dir = project.substr(0, project.rfind('/') + 1);
    std::vector<u8> d;
    std::string err;
    std::set<std::string> paths;
    // the project names its character, that names its graph
    auto named = [&](const std::string &file, std::vector<std::string> &to) {
        HkxPack p;
        if (!bsa.find(file) || !bsa.extract(file, d, &err) || !p.parse(d, &err)) return;
        for (const auto &s : p.strings_in(p.sections().empty() ? 0 : 64, (u32)p.data().size()))
            if (const std::string l = lower(s.second); l.size() > 4 && !l.compare(l.size() - 4, 4, ".hkx")) to.push_back(dir + l);
    };
    std::vector<std::string> chars, files;
    named(project, chars);
    for (const std::string &c : chars) named(c, files);
    for (const std::string &f : files) {
        if (!paths.insert(f).second || !bsa.find(f)) continue;
        HkxPack p;
        if (!bsa.extract(f, d, &err) || !p.parse(d, &err)) { report = f + ": " + err; continue; }
        const std::vector<u32> names = p.of_class("hkbBehaviorGraphStringData"), graph = p.of_class("hkbBehaviorGraph"), machines = p.of_class("hkbStateMachine");
        if (names.empty() || machines.empty()) continue;
        if (p.ptr_size() != 4) { report = f + ": not a 32-bit file"; continue; }
        Graph g{p, out, {}, {}};
        u32 at = 0, n = 0;
        if (p.array(names[0] + 8, at, n)) for (u32 i = 0; i < n; i++) g.events.push_back(p.str(at + i * 4));
        u32 root = 0; // the one no other holds
        if (!graph.empty())
            for (u32 o = graph[0], e = p.object_end(graph[0]); o + 4 <= e && !root; o += 4) if (const u32 k = p.ptr(o); k && g.is(k, "hkbStateMachine")) root = k;
        if (!root) { report = f + ": no root"; continue; }
        g.collect(root, 0, true, {});
        g.link(root, {}, 0);
        return !out.empty();
    }
    return false;
}

std::vector<std::string> placed_clips(const BsaSet &bsa, const std::string &model, const std::vector<u8> &nif) {
    std::vector<std::string> r;
    for (const char *x : {"/effects/", "/critters/", "/magic/", "/weapons/", "/actors/", "/sky/"}) if (model.find(x) != std::string::npos) return r;
    static const char word[] = "BSBehaviorGraphExtraData";
    if (std::search(nif.begin(), nif.begin() + (std::ptrdiff_t)std::min<size_t>(nif.size(), 4096), word, word + sizeof word - 1) == nif.begin() + (std::ptrdiff_t)std::min<size_t>(nif.size(), 4096)) return r;
    PropModel m;
    std::string err;
    std::vector<PropGraphState> st;
    if (!read_prop_model(nif, m, err) || m.behavior.empty() || m.clips.empty() || !prop_graph(bsa, m.behavior, st, err)) return r;
    for (int beside = 0; beside < 2; beside++)
        for (const PropGraphState &s : st) {
            if (!s.start) continue;
            if (!beside) r.push_back(s.clip);
            else r.insert(r.end(), s.beside.begin(), s.beside.end());
        }
    return r;
}

}  // namespace oska
