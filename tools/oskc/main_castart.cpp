// osk-castart: the models spells hold in the hand, state by state (osk/castart.h). Owner: lead.
//
//   osk-castart [--data <Data>] --list models.txt --out castart.osk
//
// Of the list, the models with casting sequences (mIdle and mCharge or mCast) and those with mBegin and mLoop count.
#include "bsa.h"
#include "esm_reader.h"
#include "mesh.h"
#include "nif_chain.h"
#include "plugin_list.h"
#include "texture_driver.h"
#include "util.h"

#include "common/pak_writer.h"

#include <osk/castart.h>
#include <osk/hash.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>

using namespace oska;

namespace {

const struct { const char *name; u32 state; } kStates[] = {
    {"mIntro", OSK_CAST_INTRO}, {"mIdle", OSK_CAST_IDLE}, {"mCharge", OSK_CAST_CHARGE}, {"mReadyTrans", OSK_CAST_READY_TRANS},
    {"mReady", OSK_CAST_READY}, {"mCast", OSK_CAST_CAST}, {"mCastCon", OSK_CAST_CAST_CON}, {"mIdleStaff", OSK_CAST_IDLE_STAFF},
    {"mCastStart", OSK_CAST_WARD_START}, {"mCastEnd", OSK_CAST_WARD_END}, {"mBegin", OSK_CAST_BEGIN}, {"mLoop", OSK_CAST_LOOP}, {"mEnd", OSK_CAST_END},
};

struct Out {
    std::vector<OskCastModel> models;
    std::vector<OskCastClip> clips;
    std::vector<OskCastPart> parts;
    std::vector<OskCastCurve> curves;
    std::vector<OskCastKey> keys;
};
std::string lower(std::string s) { for (char &c : s) c = (char)std::tolower((unsigned char)c); return s; }
struct Said { std::string path, clip, text; f32 t; }; // a text key that does something

f32 apart(const OskCastKey &a, const OskCastKey &b, f32 u, const OskCastKey &x, const f32 s[4]) { // of the farthest of its corners
    f32 worst = 0;
    for (int c = 0; c < 7; c++) {
        f32 p[3] = {s[0], s[1], s[2]};
        if (c) p[(c - 1) / 2] += c & 1 ? s[3] : -s[3];
        f32 d2 = 0;
        for (int r = 0; r < 3; r++) {
            f32 d = a.at[r] + (b.at[r] - a.at[r]) * u - x.at[r];
            for (int k = 0; k < 4; k++) d += (a.m[r * 4 + k] + (b.m[r * 4 + k] - a.m[r * 4 + k]) * u - x.m[r * 4 + k]) * (k < 3 ? p[k] : 1.f);
            d2 += d * d;
        }
        worst = std::max(worst, d2);
    }
    return std::sqrt(worst);
}
void thin(const std::vector<OskCastKey> &k, size_t a, size_t b, const f32 s[4], std::vector<bool> &keep) {
    f32 worst = 0.03f;
    size_t at = 0;
    for (size_t i = a + 1; i < b; i++)
        if (const f32 d = apart(k[a], k[b], (k[i].t - k[a].t) / (k[b].t - k[a].t), k[i], s); d > worst) worst = d, at = i;
    if (!at) return;
    keep[at] = true;
    thin(k, a, at, s, keep), thin(k, at, b, s, keep);
}

seq::M spread(const seq::M &from, const seq::M &to) { // `from` as large as `to`
    const double a = std::sqrt(from[0] * from[0] + from[4] * from[4] + from[8] * from[8]), b = std::sqrt(to[0] * to[0] + to[4] * to[4] + to[8] * to[8]);
    seq::M r = from;
    for (int i = 0; i < 12; i++) if (i % 4 != 3 && a > 1e-9) r[(size_t)i] *= b / a;
    return r;
}

void words(const std::string &path, const std::vector<u8> &d, std::vector<Said> &out) {
    NifFile nif;
    std::string err;
    if (!nif_parse(d.data(), d.size(), nif, err)) return;
    const seq::File f{d, nif};
    std::set<std::string> done;
    for (size_t b = 0; b < nif.blocks.type_of.size(); b++) {
        seq::Sequence q;
        if (!f.is_sequence(b) || !done.insert(f.sequence_name(b)).second || !f.sequence(f.sequence_name(b).c_str(), q, err)) continue;
        for (const auto &k : q.text)
            if (!k.second.compare(0, 10, "SoundPlay.") || !k.second.compare(0, 5, "Imod.") || k.second == OSK_CAST_PLACE_ACTOR)
                out.push_back({path, f.sequence_name(b), k.second, (k.first - q.start) / (q.frequency > 0.f ? q.frequency : 1.f)});
    }
}

bool g_once; // the last model has but one sequence: what cannot be done to it is no fault

bool model(const std::string &path, const std::vector<u8> &d, Out &o, osk::PakWriter &pak, std::string &err) {
    NifFile nif;
    if (!nif_parse(d.data(), d.size(), nif, err)) return false;
    const seq::File f{d, nif};
    std::vector<std::pair<u32, std::string>> have;
    for (const auto &s : kStates)
        for (size_t b = 0; b < nif.blocks.type_of.size(); b++)
            if (f.is_sequence(b) && f.sequence_name(b) == s.name) { have.emplace_back(s.state, s.name); break; }
    auto has = [&](u32 st) { return std::any_of(have.begin(), have.end(), [&](const auto &h) { return h.first == st; }); };
    const bool loop = has(OSK_CAST_BEGIN) && has(OSK_CAST_LOOP);
    const bool once = !loop && (!has(OSK_CAST_IDLE) || !(has(OSK_CAST_CHARGE) || has(OSK_CAST_CAST)));
    g_once = once;
    if (once) {
        have.clear();
        for (const char *name : OSK_CAST_ONCE_NAMES)
            for (size_t b = 0; b < nif.blocks.type_of.size() && have.empty(); b++)
                if (f.is_sequence(b) && f.sequence_name(b) == name) have.emplace_back(OSK_CAST_BEGIN, name);
        if (have.empty()) { err.clear(); return false; }
    }
    OskCastModel m{};
    m.key = osk_path_key(path.c_str());
    m.graph = once ? OSK_CAST_GRAPH_ONCE : loop ? OSK_CAST_GRAPH_LOOP : has(OSK_CAST_WARD_START) ? OSK_CAST_GRAPH_WARD : has(OSK_CAST_READY_TRANS) ? OSK_CAST_GRAPH_RITUAL : OSK_CAST_GRAPH_INTRO;
    for (const std::string &s : nif.blocks.strings) {
        std::string l = s;
        for (char &c : l) c = (char)std::tolower((unsigned char)c);
        if (!once && l.find("castingbasic.hkx") != std::string::npos) m.graph = OSK_CAST_GRAPH_BASIC;
    }
    m.clip_first = (u32)o.clips.size(), m.part_first = (u32)o.parts.size();
    std::vector<std::vector<NifShaderAnim>> anims(nif.geoms.size()); // of every state
    for (const auto &h : have) {
        const std::vector<std::string> one = {h.second};
        NifParseOptions po;
        po.sequences = &one;
        NifFile in;
        if (!nif_parse(d.data(), d.size(), po, in, err)) return false;
        if (in.geoms.size() != nif.geoms.size()) { err = "shapes come and go"; return false; }
        for (size_t g = 0; g < in.geoms.size(); g++)
            for (NifShaderAnim a : in.geoms[g].mat.anims) {
                if (a.sequence != h.second) continue; // not of this one
                a.state = h.first;
                anims[g].push_back(std::move(a));
            }
    }
    seq::geom_balls(d, nif);
    const seq::Chain chain(d, nif);
    std::vector<size_t> drawn;
    std::vector<std::pair<std::string, MeshResult>> meshes;
    for (size_t g = 0; g < nif.geoms.size(); g++) {
        if (classify_shape(nif.geoms[g]) != ShapeClass::Render) continue;
        if (once && !std::isfinite(chain.world(nif.geoms[g].name, nullptr, 0)[0])) continue; // (some rays of light have no number for a turn: nobody sees them)
        NifFile part = nif;
        part.geoms.assign(1, nif.geoms[g]);
        part.geoms[0].mat.anims = anims[g];
        MeshOptions mo;
        mo.lod_levels = 0;
        MeshResult res;
        if (!build_mesh(part, path, mo, res, err)) return false;
        if (const std::string e = validate_oskm(res.payload.data(), res.payload.size()); !e.empty()) { err = nif.geoms[g].name + ": " + e; return false; }
        if (drawn.size() == OSK_CAST_PARTS && once) { std::printf("%s: too many parts to move\n", path.c_str()), err.clear(); return false; }
        if (drawn.size() == OSK_CAST_PARTS) { err = "more parts than the game takes"; return false; }
        const std::string name = path + "#" + std::to_string(g);
        OskCastPart p{};
        p.mesh = osk_path_key(name.c_str()) & ~3ull;
        std::memcpy(p.sphere, ((const OskMeshHeader *)(const void *)res.payload.data())->sphere, sizeof p.sphere);
        meshes.emplace_back(name, std::move(res));
        o.parts.push_back(p);
        drawn.push_back(g);
    }
    m.parts = (u16)drawn.size();
    for (const auto &h : have) {
        seq::Sequence q;
        std::string why;
        if (!f.sequence(h.second.c_str(), q, why)) continue;
        OskCastClip c{};
        c.state = h.first, c.name = (u32)osk_path_key(h.second.c_str()), c.cycle = std::min<u32>(q.cycle, 2);
        c.frequency = q.frequency > 0.f ? q.frequency : 1.f, c.start = q.start, c.stop = q.stop;
        c.curve_first = (u32)o.curves.size();
        o.clips.push_back(c), m.clips++;
        for (size_t i = 0; i < drawn.size(); i++) {
            const std::string &node = nif.geoms[drawn[i]].name, turned = chain.billboard(node);
            const seq::M rest = chain.world(node, nullptr, 0), back = seq::inverse(rest), at0 = turned.empty() ? rest : chain.world(turned, nullptr, 0);
            const int n = std::min(600, std::max(1, (int)std::ceil((q.stop - q.start) * 30.f) + 1));
            std::vector<OskCastKey> k;
            bool moves = false;
            for (int s = 0; s < n; s++) {
                OskCastKey x{};
                x.t = n > 1 ? q.start + (q.stop - q.start) * (f32)s / (f32)(n - 1) : q.start;
                seq::M w = chain.world(node, &q, x.t);
                if (!turned.empty()) { // which way that node faces is the camera's matter
                    const seq::M at = chain.world(turned, &q, x.t);
                    const seq::M under = std::fabs(at[0]) + std::fabs(at[4]) + std::fabs(at[8]) > 1e-9 ? seq::mul(seq::inverse(at), w) : seq::M{};
                    w = seq::mul(spread(at0, at), under);
                    for (int r = 0; r < 3; r++) x.at[r] = (f32)(at[(size_t)r * 4 + 3] - at0[(size_t)r * 4 + 3]);
                }
                const seq::M over = seq::mul(w, back);
                const bool on = chain.shown(node, q, x.t);
                for (int r = 0; r < 12; r++) x.m[r] = on ? (f32)over[(size_t)r] : 0.f;
                for (float v : x.m) if (!std::isfinite(v)) { err = node + " has no size at rest"; return false; }
                k.push_back(x);
            }
            OskCastKey still{};
            still.m[0] = still.m[5] = still.m[10] = 1.f;
            const f32 *sphere = o.parts[m.part_first + i].sphere;
            for (const OskCastKey &x : k) moves |= apart(still, still, 0, x, sphere) > 0.02f;
            OskCastCurve v{(u32)o.keys.size(), 0};
            if (moves) {
                std::vector<bool> keep(k.size(), false);
                keep.front() = keep.back() = true;
                if (k.size() > 2) thin(k, 0, k.size() - 1, sphere, keep);
                if (std::count(keep.begin(), keep.end(), true) == 2 && apart(k.front(), k.front(), 0, k.back(), sphere) < 0.01f) keep.back() = keep.size() == 1;
                for (size_t s = 0; s < k.size(); s++) if (keep[s]) o.keys.push_back(k[s]);
                v.key_count = (u32)o.keys.size() - v.key_first;
            }
            o.curves.push_back(v);
        }
    }
    bool any = false;
    for (u32 c = m.clip_first; c < o.clips.size(); c++)
        for (u32 i = 0; i < m.parts; i++) any |= o.curves[o.clips[c].curve_first + i].key_count > 0;
    if (once && !any) { err.clear(); return false; } // nothing in it moves: its mesh as it is
    for (size_t i = 0; i < meshes.size(); i++)
        for (u32 c = 0; c < OSK_CAST_COPIES; c++)
            pak.add(o.parts[m.part_first + i].mesh ^ c, OSK_ASSET_MESH, meshes[i].second.payload.data(), meshes[i].second.payload.size(), meshes[i].first + "." + std::to_string(c));
    o.models.push_back(m);
    return true;
}

}  // namespace

int main(int argc, char **argv) {
    std::string data = default_skyrim_data_dir(), list, out;
    for (int i = 1; i < argc; i++) {
        const std::string a = argv[i];
        if (i + 1 < argc && a == "--data") data = argv[++i];
        else if (i + 1 < argc && a == "--list") list = argv[++i];
        else if (i + 1 < argc && a == "--out") out = argv[++i];
        else { std::fprintf(stderr, "usage: osk-castart [--data <Data>] --list models.txt --out castart.osk\n"); return 2; }
    }
    BsaSet bsa;
    std::string err;
    if (!bsa.open_data_dir(data, {"Meshes"}, &err)) { std::fprintf(stderr, "error: %s\n", err.c_str()); return 1; }
    std::set<std::string> paths;
    for (const std::string &l : read_lines(list)) if (!l.empty()) paths.insert(osk::esm::normalize_asset_path(l, "meshes/"));
    osk::PakWriter pak;
    if (paths.empty() || !pak.open(out)) { std::fprintf(stderr, "error: nothing to do or cannot write\n"); return 1; }
    Out o;
    std::vector<Said> said;
    u32 failed = 0;
    for (const std::string &p : paths) {
        std::vector<u8> d;
        if (!bsa.find(p) || !bsa.extract(p, d, &err)) continue;
        words(p, d, said);
        const Out before = o;
        err.clear();
        if (model(p, d, o, pak, err)) {
            const OskCastModel &m = o.models.back();
            std::printf("%s: graph %u, %u states, %u parts\n", p.c_str(), m.graph, m.clips, m.parts);
        } else {
            o = before;
            if (!err.empty()) std::printf("%s: %s %s\n", p.c_str(), g_once ? "as it is:" : "FAILED", err.c_str()), failed += !g_once;
        }
    }
    std::sort(o.models.begin(), o.models.end(), [](const OskCastModel &a, const OskCastModel &b) { return a.key < b.key; });
    for (OskCastModel &m : o.models)
        std::sort(o.clips.begin() + m.clip_first, o.clips.begin() + m.clip_first + m.clips, [](const OskCastClip &a, const OskCastClip &b) { return a.state < b.state; });
    std::map<std::string, u32> imods; // by editor id
    if (std::any_of(said.begin(), said.end(), [](const Said &s) { return !s.text.compare(0, 5, "Imod."); })) {
        osk::esm::LoadOrder lo;
        std::string plugins = osk::esm::resolve_plugins_or_die(data, "auto");
        for (size_t p = 0; p <= plugins.size();) {
            const size_t c = std::min(plugins.find(',', p), plugins.size());
            if (c > p && !lo.add_file(data + "/" + plugins.substr(p, c - p), &err)) { std::fprintf(stderr, "error: %s\n", err.c_str()); return 1; }
            p = c + 1;
        }
        if (!lo.build(&err)) { std::fprintf(stderr, "error: %s\n", err.c_str()); return 1; }
        for (const auto &r : lo.records()) {
            osk::esm::RecordData d;
            if (r.type == osk::esm::tag("IMAD") && lo.winner(r.form_id) == &r && !r.deleted() && lo.read(r, d)) imods[lower(d.zstring(osk::esm::tag("EDID")))] = r.form_id;
        }
    }
    std::vector<OskCastEvent> events;
    for (const Said &s : said) {
        OskCastEvent e{};
        e.key = osk_path_key(s.path.c_str()), e.clip = (u32)osk_path_key(s.clip.c_str()), e.t = std::max(0.f, s.t);
        const std::string name = s.text.substr(s.text.find('.') + 1);
        if (!s.text.compare(0, 5, "Imod.")) e.form = imods.count(lower(name)) ? imods[lower(name)] : 0;
        if ((!s.text.compare(0, 5, "Imod.") && !e.form) || name.empty() || name.size() >= sizeof e.name) { std::printf("%s: nobody knows %s\n", s.path.c_str(), s.text.c_str()); continue; }
        std::memcpy(e.name, name.data(), name.size());
        events.push_back(e);
        std::printf("%s: %s %.3f %s\n", s.path.c_str(), s.clip.c_str(), (double)e.t, s.text.c_str());
    }
    std::stable_sort(events.begin(), events.end(), [](const OskCastEvent &a, const OskCastEvent &b) { return a.key != b.key ? a.key < b.key : a.clip != b.clip ? a.clip < b.clip : a.t < b.t; });
    std::vector<u8> b(sizeof(OskCastHeader));
    OskCastHeader h{};
    h.magic = OSK_CASTART_MAGIC, h.version = OSK_CASTART_VERSION;
    auto put = [&](const void *p, size_t n, size_t size, u32 &count, u32 &off) {
        while (b.size() & 15u) b.push_back(0);
        count = (u32)n, off = (u32)b.size();
        b.insert(b.end(), (const u8 *)p, (const u8 *)p + n * size);
    };
    put(o.models.data(), o.models.size(), sizeof(OskCastModel), h.model_count, h.model_offset);
    put(o.clips.data(), o.clips.size(), sizeof(OskCastClip), h.clip_count, h.clip_offset);
    put(o.parts.data(), o.parts.size(), sizeof(OskCastPart), h.part_count, h.part_offset);
    put(o.curves.data(), o.curves.size(), sizeof(OskCastCurve), h.curve_count, h.curve_offset);
    put(o.keys.data(), o.keys.size(), sizeof(OskCastKey), h.key_count, h.key_offset);
    put(events.data(), events.size(), sizeof(OskCastEvent), h.event_count, h.event_offset);
    std::memcpy(b.data(), &h, sizeof h);
    std::vector<u32> aligned((b.size() + 3) / 4);
    std::memcpy(aligned.data(), b.data(), b.size());
    if (const char *e = osk_castart_check(aligned.data(), (u32)b.size())) { std::fprintf(stderr, "error: %s\n", e); return 1; }
    pak.add(osk_path_key(OSK_CASTART_KEY_PATH), OSK_ASSET_RAW, b.data(), b.size(), OSK_CASTART_KEY_PATH);
    if (!pak.finish()) { std::fprintf(stderr, "error: cannot write %s\n", out.c_str()); return 1; }
    std::printf("castart: %u models, %u states, %u parts, %u keys, %u events, %zu KB, %u failed\n", h.model_count, h.clip_count, h.part_count, h.key_count, h.event_count, b.size() / 1024, failed);
    return failed != 0;
}
