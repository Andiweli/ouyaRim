#include "prop_parts.h"

#include "collision.h"
#include "hkx.h"
#include "mesh.h"
#include "nif_seq.h"
#include "prop_graph.h"

#include <osk/hash.h>
#include <osk/world_prop.h>

#include <algorithm>
#include <cctype>
#include <iterator>
#include <set>

namespace oska {
namespace {

using namespace seq;
using osk::PakWriter;

// The clip, the clip backwards, how it stands at its beginning / end; and for a graph whose states each hold the clip at one moment
// and that blends from one to the other (a rising floor): to the sixth `step` of it from where the model lies, and back.
enum { FORTH, BACK, FIRST, LAST, REACH, LEAVE };
struct Word { const char *folder, *event, *clip; int how, step = 0; };
#define STEP(up, dn, n) \
    {"norplatformtrap/", up, "up", REACH, n}, {"norplatformtrap/", dn, "down", REACH, n}, \
    {"norplatformtrap/", "Mid@" up, "up", LEAVE, n}, {"norplatformtrap/", "Mid@" dn, "down", LEAVE, n}
#define TURN(event, clip, how) {"observatory/armillary/", event, clip, how}
#define DOME(event, clip) {"observatory/dome0", event, clip, FORTH}
#define RINGS(event, clip, how) {"astrolabe/armillary/", event, clip, how}
#define HUB(event, clip, how) {"astrolabe/hub/", event, clip, how}
const Word kWords[] = {
    {"levers/ruinslever", "PullDown", "pulldown", FORTH}, {"levers/ruinslever", "PushDown", "pushdown", FORTH},
    {"levers/ruinslever", "PullUp", "pullup", FORTH}, {"levers/ruinslever", "PushUp", "pushup", FORTH},
    {"levers/ruinslever", "FullPull", "fullpulldown", FORTH}, {"levers/ruinslever", "FullPush", "fullpushdown", FORTH},
    {"levers/ruinslever", "NPCPull", "fullpulldown", FORTH}, {"levers/ruinslever", "NPCPush", "fullpushdown", FORTH},
    {"levers/ruinslever", "PulledPosition", "pullup", FIRST}, {"levers/ruinslever", "PullPosition", "pullup", FIRST},
    {"levers/ruinslever", "PushedPosition", "pushup", FIRST}, {"levers/ruinslever", "PushPosition", "pushup", FIRST},
    {"levers/ruinslever", "MidPosition", "pulldown", FIRST},
    {"leveranimating/", "LeverPushStart", "leverpush", FORTH}, {"leveranimating/", "Lever_PlayerPush", "leverpush", FORTH},
    {"dwebutton/", "Open", "seq00", FORTH}, {"dwebutton/", "Close", "seq00", BACK}, {"dwebutton/", "StartOpen", "seq01", FIRST},
    {"dwebutton/", "Trigger01", "seq01", FORTH},
    {"bowtrap/", "Trigger01", "firebolt01", FORTH}, {"bowtrap/", "Trigger02", "firebolt02", FORTH}, {"bowtrap/", "Trigger03", "firebolt03", FORTH},
    {"bowtrap/", "TriggerAll", "fire", FORTH}, {"bowtrap/", "Reset01", "reload01", FORTH}, {"bowtrap/", "Reset02", "reload02", FORTH},
    {"bowtrap/", "Reset03", "reload03", FORTH}, {"bowtrap/", "ResetAll", "reload", FORTH},
    {"civilwar/catapult/", "Fire", "fire01", FORTH}, {"civilwar/catapult/", "Reload", "reload", FORTH}, {"civilwar/catapult/", "StartFired", "reload", FIRST},
    {"blackpoolchamber/", "Open", "seq00", FORTH}, {"blackpoolchamber/", "Reset", "seq00", FIRST},
    {"blackpoolsecretdoor/", "Open", "seq00", FORTH}, {"blackpoolsecretdoor/", "StartOpen", "seq00", LAST}, {"blackpoolsecretdoor/", "Reset", "seq00", FIRST},
    {"animated/mercerramp/", "Trigger01", "trigger01", FORTH}, {"animated/mercerramp/", "Reset01", "trigger01", FIRST},
    {"daedric/daedricreliquary/", "Open", "seq01", BACK}, {"daedric/daedricreliquary/", "Close", "seq01", FORTH},
    {"dragonpriestmaskaltar/altar/", "Open", "open", FORTH}, {"dragonpriestmaskaltar/altar/", "Close", "close", FORTH},
    {"dragonpriestmaskaltar/bust/", "On", "on", FORTH}, {"dragonpriestmaskaltar/bust/", "Off", "off", FORTH},
    {"animated/dwespherecenturionport01/", "Open", "openiris", FORTH}, {"animated/dwespherecenturionport01/", "Close", "closeiris", FORTH},
    {"animated/shafttrap/", "Trigger01", "anim01", FORTH}, {"animated/shafttrap/", "Trigger02", "anim02", FORTH}, {"animated/shafttrap/", "Reset", "anim01", FIRST},
    {"sarcophagusskulllock/", "Insert", "insert", FORTH}, {"sarcophagusskulllock/", "Unlock", "unlock", FORTH}, {"sarcophagusskulllock/", "Release", "release", FORTH},
    {"sarcophagusskulllock/", "Remove", "remove", FORTH},
    {"sarcophagusdeadbolt/", "Unlock01", "unlock01", FORTH}, {"sarcophagusdeadbolt/", "Unlock02", "unlock02", FORTH}, {"sarcophagusdeadbolt/", "Reset", "unlock01", FIRST},
    {"animated/dwerepository/", "Trigger01", "trigger01", FORTH}, {"animated/dwerepository/", "Reset01", "trigger01", FIRST},
    {"puzzledoor/puzzledoorkeyhole", "Trigger01", "keyhole01", FORTH}, {"puzzledoor/puzzledoorkeyhole", "Open", "keyholedown", FORTH},
    {"animated/norlabyrinthiandoor/", "Insert", "insert", FORTH}, {"animated/norlabyrinthiandoor/", "Open", "open", FORTH}, {"animated/norlabyrinthiandoor/", "Close", "close", FORTH},
    {"astrolabe/lexiconstand/", "SetDown", "setdown", FORTH}, {"astrolabe/lexiconstand/", "Open", "open", FORTH}, {"astrolabe/lexiconstand/", "Loop", "loop", FORTH},
    {"astrolabe/lexiconstand/", "Close", "close", FORTH}, {"astrolabe/lexiconstand/", "Pickup", "pickup", FORTH}, {"astrolabe/lexiconstand/", "StartPickup", "pickup", FORTH},
    {"astrolabe/lexiconstand/", "StartDown", "open", FIRST}, {"astrolabe/lexiconstand/", "StartOpen", "open", FORTH}, {"astrolabe/lexiconstand/", "StartLoop", "loop", FORTH},
    {"astrolabe/lexiconstand/", "StartClose", "close", FORTH},
    {"animated/blackreachlock/", "Unlock", "open", FORTH}, {"animated/blackreachlock/", "Lock", "open", BACK},
    {"animated/rmsmdoor02/", "Take", "take", FORTH}, {"animated/rmsmdoor02/", "Open", "open", FORTH}, {"animated/rmsmdoor02/", "Reset", "take", FIRST},
    {"astrolabe/lens/", "Open", "seq0", FORTH}, {"astrolabe/lens/", "Lower", "seq00", FORTH}, {"astrolabe/lens/", "Take", "seq01", FORTH},
    TURN("Engage", "seq00", FORTH), TURN("Ice01", "seq01", FORTH), TURN("Ice02", "seq02", FORTH), TURN("Ice03", "seq03", FORTH), TURN("Ice04", "seq04", FORTH),
    TURN("Ice05", "seq05", FORTH), TURN("Ice06", "seq06", FORTH), TURN("Fire01", "seq01", BACK), TURN("Fire02", "seq02", BACK), TURN("Fire03", "seq03", BACK),
    TURN("Fire04", "seq04", BACK), TURN("Fire05", "seq05", BACK), TURN("Fire06", "seq06", BACK),
    // (the domes' beams come down when they stand right: the first after five steps, the second after six, the third after one; only
    //  the sixth place of a dome has a way for its bones then, the other two stay as they are)
    DOME("Ice01", "seq01"), DOME("Ice02", "seq02"), DOME("Ice03", "seq03"), DOME("Ice04", "seq04"), DOME("Ice05", "seq05"), DOME("Ice06", "seq06"),
    DOME("Ice07", "seq07"), DOME("Ice08", "seq08"),
    {"observatory/dome01/", "LightRay", "seq00", FORTH}, {"observatory/dome02/", "LightRay", "seq07", FIRST}, {"observatory/dome03/", "LightRay", "seq02", FIRST},
    RINGS("Pos02", "seq01", FORTH), RINGS("Pos03", "seq02", FORTH), RINGS("Pos04", "seq03", FORTH), RINGS("Pos05", "seq04", FORTH), RINGS("Pos06", "seq05", FORTH),
    RINGS("Rev01", "seq01", BACK), RINGS("Rev02", "seq02", BACK), RINGS("Rev03", "seq03", BACK), RINGS("Rev04", "seq04", BACK), RINGS("Rev05", "seq05", BACK),
    HUB("Trigger01", "seq01", FORTH), HUB("Trigger02", "seq02", FORTH), HUB("Trigger03", "seq03", FORTH), HUB("Trigger04", "seq04", FORTH),
    {"traps/dwefirepillar/", "Trigger01", "trigger01", FORTH}, {"traps/dwefirepillar/", "Trans01", "loop01", FORTH}, {"traps/dwefirepillar/", "Reset01", "reset01", FORTH},
    {"traps/hingetrap/", "Trigger01", "trip01", FORTH}, {"traps/hingetrap/", "Disarm01", "disarm01", FORTH}, {"traps/hingetrap/", "Rearm01", "trip01", FIRST},
    HUB("Complete", "seq00", FORTH), HUB("HardReset", "seq01", FIRST),
    STEP("128Up", "128Dn", 1), STEP("256Up", "256Dn", 2), STEP("384Up", "384Dn", 3), STEP("512Up", "512Dn", 4), STEP("640Up", "640Dn", 5), STEP("768Up", "768Dn", 6),
};
#undef STEP
#undef TURN
#undef DOME
#undef RINGS
#undef HUB

const int kPoses = 9; // of a clip that bends a skin

std::string base_name(const std::string &p) { return p.substr(p.rfind('/') + 1); }

// The file of the clip of that name ("norlever01_pulldown" too).
bool is_clip(const std::string &file, const std::string &name) {
    const std::string b = base_name(file);
    return b == name + ".hkx" || (b.size() > name.size() + 5 && b.compare(b.size() - name.size() - 5, std::string::npos, "_" + name + ".hkx") == 0);
}
// What each bone does in it, and when it is seen: the skeleton's float slots "hkVis:<node>" say so.
bool clip_of(const BsaSet &bsa, const std::string &path, const oskanim::HkxSkeleton &sk, Sequence &q, std::string &err) {
    std::vector<u8> d;
    oskanim::HkxPack ap;
    oskanim::HkxSplineAnim an;
    oskanim::HkxBinding bind;
    if (!bsa.extract(path, d, &err) || !ap.parse(d, &err) || !oskanim::hkx_read_animation(ap, an, bind, &err)) return false;
    q = Sequence();
    q.stop = an.duration;
    const u32 n = std::max(2u, an.num_frames);
    for (u32 k = 0; k < an.num_tracks; k++) {
        const size_t bone = k < bind.track_to_bone.size() ? (size_t)bind.track_to_bone[k] : k;
        if (bone >= sk.bones.size()) continue;
        Track t;
        t.move.ncomp = 3, t.move.key_type = 1, t.move.key_count = n;
        for (u32 f = 0; f < n; f++) {
            const f32 at = an.duration * (f32)f / (f32)(n - 1);
            double p[3], r[4], s[3];
            an.eval(k, at, p, r, s);
            t.quat.push_back({at, (f32)r[3], (f32)r[0], (f32)r[1], (f32)r[2]});
            for (f32 v : {at, (f32)p[0], (f32)p[1], (f32)p[2]}) t.move.keys.push_back(v);
        }
        q.nodes.emplace(sk.bones[bone], t);
    }
    for (u32 k = 0; k < an.floats.size() * an.num_float_tracks && k < an.num_float_tracks; k++) {
        const size_t slot = k < bind.float_to_slot.size() ? (size_t)bind.float_to_slot[k] : k;
        if (slot >= sk.float_slots.size() || sk.float_slots[slot].compare(0, 6, "hkVis:")) continue;
        std::vector<std::pair<f32, u8>> on;
        for (u32 f = 0; f < n; f++) {
            const f32 at = an.duration * (f32)f / (f32)(n - 1);
            const u8 v = an.eval_float(k, at) > 0.5;
            if (on.empty() || on.back().second != v) on.emplace_back(at, v);
        }
        q.shown[sk.float_slots[slot].substr(6)] = on;
    }
    return true;
}
f32 apart(const OskPropKey &a, const OskPropKey &b) { // units, and a turn as at 60 units
    f32 d = 0, m = 0;
    for (int k = 0; k < 4; k++) d += a.rot[k] * b.rot[k];
    for (int k = 0; k < 3; k++) m = std::max(m, std::fabs(a.pos[k] - b.pos[k]));
    return m + 120.f * std::acos(std::min(1.f, std::fabs(d)));
}
OskPropKey between(const OskPropKey &a, const OskPropKey &b, f32 t) {
    const f32 u = b.t > a.t ? (t - a.t) / (b.t - a.t) : 0;
    f32 d = 0, n = 0;
    OskPropKey r = a;
    for (int k = 0; k < 4; k++) d += a.rot[k] * b.rot[k];
    for (int k = 0; k < 3; k++) r.pos[k] = a.pos[k] + (b.pos[k] - a.pos[k]) * u;
    for (int k = 0; k < 4; k++) r.rot[k] = a.rot[k] + ((d < 0 ? -b.rot[k] : b.rot[k]) - a.rot[k]) * u, n += r.rot[k] * r.rot[k];
    for (f32 &x : r.rot) x /= std::sqrt(n);
    r.t = t;
    return r;
}
void thin(const std::vector<OskPropKey> &k, size_t a, size_t b, std::vector<bool> &keep) { // none further than 0.1 from its place
    f32 worst = 0.1f;
    size_t at = 0;
    for (size_t i = a + 1; i < b; i++)
        if (const f32 d = apart(k[i], between(k[a], k[b], k[i].t)); d > worst) worst = d, at = i;
    if (!at) return;
    keep[at] = true;
    thin(k, a, at, keep), thin(k, at, b, keep);
}

std::vector<u8> ospa_of(const std::vector<OskPropSeq> &seqs, const std::vector<OskPropTrack> &tracks, const std::vector<OskPropKey> &keys, std::string pool,
                         const std::vector<OskPropTextKey> &texts = {}, u16 flags = 0) {
    std::vector<u8> o;
    while (pool.size() % 4) pool += '\0';
    OskPropAnimHeader h{};
    h.magic = OSK_PROP_ANIM_MAGIC, h.version = OSK_PROP_ANIM_VERSION, h.flags = flags;
    h.seq_count = (u32)seqs.size(), h.track_count = (u32)tracks.size(), h.key_count = (u32)keys.size(), h.text_count = (u32)texts.size(), h.names_size = (u32)pool.size();
    h.seq_offset = (u32)sizeof h;
    h.track_offset = h.seq_offset + h.seq_count * (u32)sizeof(OskPropSeq);
    h.key_offset = h.track_offset + h.track_count * (u32)sizeof(OskPropTrack);
    h.text_offset = h.key_offset + h.key_count * (u32)sizeof(OskPropKey);
    h.names_offset = h.text_offset + h.text_count * (u32)sizeof(OskPropTextKey);
    h.total_size = h.names_offset + h.names_size;
    o.resize(h.total_size);
    std::memcpy(o.data(), &h, sizeof h);
    std::memcpy(o.data() + h.seq_offset, seqs.data(), seqs.size() * sizeof(OskPropSeq));
    std::memcpy(o.data() + h.track_offset, tracks.data(), tracks.size() * sizeof(OskPropTrack));
    std::memcpy(o.data() + h.key_offset, keys.data(), keys.size() * sizeof(OskPropKey));
    if (!texts.empty()) std::memcpy(o.data() + h.text_offset, texts.data(), texts.size() * sizeof(OskPropTextKey));
    std::memcpy(o.data() + h.names_offset, pool.data(), pool.size());
    return o;
}

// The mesh and the collision of what hangs on `n` ("" = on nothing that moves). 1 = there is something, 0 = nothing, -1 = failed.
int emit(const NifFile &nif, const std::vector<u8> &nd, const std::string &n, const std::string &model, const std::string &name, PakWriter &w, u32 mesh[2],
         f32 sphere[4], std::string &report) {
    std::string err;
    NifFile part = nif;
    part.geoms.clear();
    for (const NifGeom &g : nif.geoms)
        if (g.moving == n && classify_shape(g) == ShapeClass::Render) part.geoms.push_back(g);
    const u64 k = osk_path_key(name.c_str());
    mesh[0] = (u32)k, mesh[1] = (u32)(k >> 32);
    sphere[0] = sphere[1] = sphere[2] = 0, sphere[3] = -1.f;
    if (!part.geoms.empty()) {
        MeshResult res;
        if (!build_mesh(part, model, MeshOptions(), res, report)) return -1;
        if (const std::string e = validate_oskm(res.payload.data(), res.payload.size()); !e.empty()) { report = e; return -1; }
        w.add(k, OSK_ASSET_MESH, res.payload.data(), res.payload.size(), name);
        std::memcpy(sphere, ((const OskMeshHeader *)(const void *)res.payload.data())->sphere, 16);
    }
    part = nif;
    part.collisions.erase(std::remove_if(part.collisions.begin(), part.collisions.end(), [&](const NifCollisionRef &c) { return c.moving != n; }), part.collisions.end());
    ColSoup soup;
    ColStats st;
    std::vector<u8> col;
    const bool solid = extract_collision(part, nd.data(), nd.size(), ColOptions(), soup, st, err) && build_collision_payload(soup, col, st, err) && !col.empty();
    if (solid) w.add(collision_key(k), OSK_ASSET_COLLISION, col.data(), col.size(), name);
    return sphere[3] > 0 || solid;
}

// What a graph runs of the NIF's own clips beside those of its bones: the light beams of the observatory's armillary come on when
// the key stone is in, and turn with its lenses. Each clip's shapes are parts of their own, seen while it runs.
struct Beams {
    enum How { LOOPS, RUNS, ENDED }; // over and over by the world's clock; from its beginning, `from` seconds into the sequence; at its end
    struct Clip { std::string clip; How how; f32 from; };
    struct Seg { size_t beam; f32 from, to; }; // seen meanwhile
    std::vector<PropGraphState> side;
    std::map<std::string, Sequence> seq;
    std::map<std::string, std::set<u32>> leads; // clip -> its shapes
    std::set<u32> shapes;                       // all of them
    std::vector<Clip> of;

    static std::string low(std::string s) { for (char &c : s) c = (char)std::tolower((unsigned char)c); return s; }
    int next(int s, const std::string &event) const {
        for (const auto &t : side[(size_t)s].to) if (low(t.first) == low(event)) return (int)t.second;
        return -1;
    }
    int ended(int s) const { // what follows it, if the NIF has a clip for that
        int e = next(s, "end");
        if (e < 0) e = next(s, "lastFrame");
        return e >= 0 && seq.count(side[(size_t)e].clip) ? e : -1;
    }
    f32 seconds(const std::string &clip) const { const Sequence &q = seq.at(clip); return std::max(0.f, q.stop - q.start) / (q.frequency > 0 ? q.frequency : 1.f); }
    bool read(const BsaSet &bsa, const std::string &project, const std::vector<u8> &nd, std::string &err) {
        std::string why;
        NifFile plain;
        if (!prop_graph(bsa, project, side, why)) { side.clear(); return true; }
        if (!nif_parse(nd.data(), nd.size(), plain, err)) return false;
        const File file{nd, plain};
        for (const PropGraphState &s : side) {
            Sequence q;
            if (seq.count(s.clip) || !file.sequence(s.clip.c_str(), q, why)) continue;
            seq.emplace(s.clip, q);
            NifFile f;
            if (!parse(s.clip, nd, f, err)) return false;
            for (const NifGeom &g : f.geoms)
                for (const NifShaderAnim &a : g.mat.anims) if (low(a.sequence) == low(s.clip)) leads[s.clip].insert(g.block_index), shapes.insert(g.block_index);
        }
        if (shapes.empty()) side.clear();
        for (const auto &q : seq) { // one without a curve (what holds them dark) is of the shapes it shows or hides
            if (leads.count(q.first)) continue;
            for (const NifGeom &g : plain.geoms) {
                if (!shapes.count(g.block_index)) continue;
                std::string n = g.parent_name;
                bool its = q.second.shown.count(g.name) != 0;
                for (int up = 0; !its && !n.empty() && up < 64; up++) {
                    its = q.second.shown.count(n) != 0;
                    const auto p = plain.node_parent_by_name.find(n);
                    n = p != plain.node_parent_by_name.end() ? p->second : std::string();
                }
                if (its) leads[q.first].insert(g.block_index);
            }
        }
        return true;
    }
    bool parse(const std::string &clip, const std::vector<u8> &nd, NifFile &f, std::string &err) const {
        const std::vector<std::string> plays{clip};
        std::map<std::string, bool> shown;
        for (const auto &v : seq.at(clip).shown) for (const auto &k : v.second) shown[v.first] |= k.second != 0;
        NifParseOptions po;
        po.sequences = &plays, po.shown = &shown, po.node_worlds = true;
        return nif_parse(nd.data(), nd.size(), po, f, err);
    }
    size_t use(const Clip &c) {
        for (size_t i = 0; i < of.size(); i++) if (of[i].clip == c.clip && of[i].how == c.how && of[i].from == c.from) return i;
        of.push_back(c);
        return of.size() - 1;
    }
    void enter(int s, f32 at, std::vector<Seg> &out) {
        const std::string &clip = side[(size_t)s].clip;
        const int e = ended(s);
        const bool stays = e < 0 && next(s, "end") < 0 && seq.at(clip).cycle == 0;
        const f32 over = e >= 0 ? at + seconds(clip) : 1e9f;
        out.push_back({use({clip, stays ? LOOPS : RUNS, stays ? 0.f : at}), at, over});
        if (e >= 0) enter(e, over, out);
    }
    // What is seen while the graph of the bones plays what `event` leads to ("@rest": before anything was played).
    std::vector<Seg> along(const HavokGraph &g, std::string event, int state = -1) { // state: that one, whatever leads to it
        std::vector<Seg> out;
        const int to = state >= 0 ? state : event == OSK_PROP_REST ? g.start() : g.hears(event);
        if (side.empty() || to < 0) return out;
        // the events on the shortest way there, which the machines beside it have heard too
        std::vector<int> from(g.state.size(), -1);
        std::vector<std::string> by(g.state.size());
        std::vector<int> todo{g.start()};
        from[(size_t)g.start()] = g.start();
        for (size_t i = 0; i < todo.size(); i++)
            for (const auto &t : g.state[(size_t)todo[i]].to) if (from[t.second] < 0) from[t.second] = todo[i], by[t.second] = t.first, todo.push_back((int)t.second);
        if (state >= 0) event = state == g.start() ? OSK_PROP_REST : by[(size_t)state];
        std::vector<std::string> heard;
        for (int s = to; s >= 0 && s != g.start(); s = from[(size_t)s]) heard.push_back(by[(size_t)s]);
        std::reverse(heard.begin(), heard.end());
        std::vector<std::pair<f32, std::string>> now;
        if (event != OSK_PROP_REST) {
            if (!heard.empty()) heard.pop_back();
            now.emplace_back(0.f, event);
            for (const HavokState::Says &x : g.state[(size_t)to].says) now.emplace_back(x.from_end ? -1.f : x.at, x.event);
        }
        for (size_t k = 0; k < side.size(); k++) {
            if (!side[k].start || !seq.count(side[k].clip)) continue;
            int s = (int)k;
            for (const std::string &e : heard)
                if (const int n = next(s, e); n >= 0 && seq.count(side[(size_t)n].clip)) for (s = n; ended(s) >= 0;) s = ended(s);
            const bool stays = next(s, "end") < 0 && seq.at(side[(size_t)s].clip).cycle == 0;
            std::vector<Seg> own{{use({side[(size_t)s].clip, stays ? LOOPS : ENDED, 0.f}), 0.f, 1e9f}};
            for (const auto &e : now)
                if (const int n = next(s, e.second); n >= 0 && seq.count(side[(size_t)n].clip)) {
                    const f32 at = e.first < 0 ? says_end : e.first;
                    own.back().to = at;
                    enter(n, at, own);
                    for (s = n; ended(s) >= 0;) s = ended(s);
                }
            for (const Seg &x : own) if (x.to > x.from) out.push_back(x);
        }
        return out;
    }
    f32 says_end = 0; // how long the clip of the bones lasts
    static bool on(const std::vector<Seg> &s, size_t beam, f32 t) {
        for (const Seg &x : s) if (x.beam == beam && x.from <= t + 1e-3f && t + 1e-3f < x.to) return true;
        return false;
    }
    // The shapes of one of them that are not dark all through it, on the nodes that move.
    bool lit(size_t b, const std::vector<u8> &nd, const std::set<std::string> &names, NifFile &f, std::string &err) const {
        const Clip &c = of[b];
        if (!parse(c.clip, nd, f, err)) return false;
        const std::set<u32> &own = leads.count(c.clip) ? leads.at(c.clip) : shapes;
        std::vector<NifGeom> keep;
        for (NifGeom &g : f.geoms) {
            bool dark = false;
            for (NifShaderAnim &a : g.mat.anims) {
                if (a.source == NifShaderAnim::EFFECT_FLOAT && a.variable == 5 && a.key_count) {
                    dark = true;
                    for (u32 i = 0; i < a.key_count; i++) dark &= std::fabs(a.keys[(size_t)i * a.key_floats() + 1]) < 1e-3f;
                }
                if (c.how == LOOPS) continue;
                a.flags = (u16)((a.flags & ~6u) | 4u);
                a.phase += c.how == RUNS ? -c.from * a.frequency : 1e4f;
            }
            if (dark || !own.count(g.block_index)) continue;
            g.moving.clear();
            for (std::string n = g.parent_name; !n.empty() && g.moving.empty();) {
                if (names.count(n)) g.moving = n;
                const auto p = f.node_parent_by_name.find(n);
                n = p != f.node_parent_by_name.end() ? p->second : std::string();
            }
            keep.push_back(g);
        }
        f.geoms = keep;
        return true;
    }
    std::string report() const {
        std::string r;
        for (const Clip &c : of) r += (r.empty() ? "; beside: " : " ") + c.clip + (c.how == LOOPS ? "" : c.how == ENDED ? "@end" : "@" + std::to_string(c.from).substr(0, 4));
        return r;
    }
};

}  // namespace

bool prop_nodes(const std::string &path, const std::string &model, const std::vector<u8> &nd, const PropModel &m, bool container, bool blockers,
                const oskv::Variant *swaps, PakWriter &w, std::vector<PropNodePart> &out, std::string &report) {
    out.clear();
    auto has = [](std::string s, const char *x) {
        for (char &c : s) c = (char)std::tolower((unsigned char)c);
        return s.find(x) != std::string::npos;
    };
    for (const char *x : {"/effects/", "/critters/", "/magic/"}) if (model.find(x) != std::string::npos) return false; // particles and birds: not these
    std::set<std::string> names;
    for (const PropClip &c : m.clips) {
        if (!container && (has(c.name, "idle") || has(c.name, "loop") || has(c.name, "glow"))) continue; // (what goes on by itself is drawn otherwise)
        for (const PropClip::Node &n : c.nodes) {
            if (n.flags & OSK_PROPN_WHOLE) return false;
            if (!(n.flags & OSK_PROPN_STILL)) names.insert(n.name);
        }
    }
    if (names.empty()) return false;
    NifParseOptions po;
    po.collision = true, po.moving = &names, po.moving_nearest = true, po.skinned = blockers;
    NifFile nif;
    if (!nif_parse(nd.data(), nd.size(), po, nif, report)) return false;
    std::set<std::string> drawn;
    for (const NifGeom &g : nif.geoms) if (!g.moving.empty() && classify_shape(g) == ShapeClass::Render) drawn.insert(g.moving);
    if (blockers) // (a skin its clips bend: prop_bends)
        for (const NifGeom &g : nif.geoms) if (g.skinned || drawn.size()) return false;
    for (const NifCollisionRef &c : nif.collisions) if (!c.moving.empty()) drawn.insert(c.moving); // (or only stands in the way)
    if (drawn.empty()) return false;
    if (drawn.size() >= OSK_PROP_TRACKS) { report = std::to_string(drawn.size()) + " parts are too many"; return false; }
    for (NifGeom &g : nif.geoms) if (!drawn.count(g.moving)) g.moving.clear();
    for (NifCollisionRef &c : nif.collisions) if (!drawn.count(c.moving)) c.moving.clear();
    if (swaps) apply_variant(nif, *swaps);
    drawn.insert("");
    bool goes = false;
    for (auto n = drawn.rbegin(); n != drawn.rend(); ++n) { // what stands still last
        PropNodePart p{*n, {0, 0}, {0, 0, 0, 0}, ""};
        const int got = emit(nif, nd, *n, model, path + (n->empty() ? "#nf" : "#n" + std::to_string(out.size())), w, p.mesh, p.sphere, report);
        if (got < 0) return false;
        if (got) out.push_back(p), goes |= !n->empty();
    }
    if (!goes) { out.clear(); return false; }
    report = std::to_string(drawn.size() - 1) + (blockers ? " that only stand in the way" : " parts");
    return true;
}

namespace {
bool changes(const NifShaderAnim &a) { // a curve that is one, not a value held
    const u32 kf = a.key_floats();
    for (u32 i = 1; i < a.key_count; i++)
        for (u32 c = 0; c < a.ncomp; c++) if (std::fabs(a.keys[(size_t)i * kf + 1 + c] - a.keys[1 + c]) > 1e-3f) return true;
    return false;
}
// Seen only for part of the clip: its opacity goes to nothing at those times.
void hide(NifMaterial &m, const std::vector<std::pair<f32, u8>> &seen, const Sequence &q, const std::string &clip) {
    NifShaderAnim *a = nullptr;
    for (NifShaderAnim &x : m.anims) if (x.source == NifShaderAnim::EFFECT_FLOAT && x.variable == 5) a = &x;
    if (!a) {
        m.anims.emplace_back();
        a = &m.anims.back();
        a->source = NifShaderAnim::EFFECT_FLOAT, a->variable = 5, a->ncomp = 1, a->value[0] = m.effect_emissive[3];
        a->sequence = clip, a->flags = (u16)((q.cycle & 3u) << 1), a->frequency = q.frequency, a->phase = a->start = q.start, a->stop = q.stop;
    }
    std::vector<f32> at{q.start, q.stop};
    for (u32 i = 0; i < a->key_count; i++) at.push_back(a->keys[(size_t)i * a->key_floats()]);
    if (a->key_type == 2 || a->key_type == 3) for (int i = 1; i < 16; i++) at.push_back(q.start + (q.stop - q.start) * (f32)i / 16.f);
    for (const auto &k : seen) at.push_back(k.first), at.push_back(k.first - 0.001f);
    std::sort(at.begin(), at.end());
    std::vector<f32> keys;
    for (f32 t : at) {
        if (t < q.start || t > q.stop || (!keys.empty() && t <= keys[keys.size() - 2])) continue;
        f32 v[3];
        nif_anim_value(*a, t, v);
        u8 on = seen.front().second;
        for (const auto &k : seen) if (k.first <= t) on = k.second;
        keys.push_back(t), keys.push_back(on ? v[0] : 0.f);
    }
    a->key_type = 1, a->key_count = (u32)keys.size() / 2, a->keys = keys;
}
}  // namespace

bool prop_glows(const std::string &path, const std::string &model, const std::vector<u8> &nd, const PropModel &m, const std::vector<PropNodePart> &moving,
                const std::map<std::string, std::vector<std::string>> &beside, const std::vector<std::string> &placed,
                const oskv::Variant *swaps, PakWriter &w, std::vector<PropNodePart> &out,
                std::string &report) {
    out.clear();
    for (const char *x : {"/effects/", "/critters/", "/magic/"}) if (model.find(x) != std::string::npos) return false; // (drawn as they always go)
    std::set<std::string> names, done;
    for (const PropNodePart &p : moving) if (!p.node.empty()) names.insert(p.node);
    NifFile plain;
    std::string err;
    if (m.clips.empty() || !nif_parse(nd.data(), nd.size(), plain, err)) return false;
    const seq::File file{nd, plain};
    struct Lit { const PropClip *clip; std::string whole; NifFile nif; };
    std::vector<Lit> clips;
    std::set<u32> bright; // the shapes (blocks) some clip lights, or that are not there in all of them
    const std::map<std::string, bool> at_rest = file.shown_in(placed);
    const auto drawn = [](const NifFile &f) {
        std::set<u32> r;
        for (const NifGeom &g : f.geoms) if (classify_shape(g) == ShapeClass::Render) r.insert(g.block_index);
        return r;
    };
    NifFile rests;
    NifParseOptions as_placed;
    if (!at_rest.empty()) as_placed.shown = &at_rest;
    if (!nif_parse(nd.data(), nd.size(), as_placed, rests, err)) return false;
    const std::set<u32> stands = drawn(rests);
    for (const PropClip &c : m.clips) {
        std::string low = c.name;
        for (char &ch : low) ch = (char)std::tolower((unsigned char)ch);
        if (!done.insert(low).second) continue;
        Sequence q;
        std::string why;
        if (!file.sequence(c.name.c_str(), q, why)) continue;
        std::map<std::string, bool> shown = at_rest;
        std::set<std::string> part = names;
        Lit x{&c, "", NifFile()};
        for (const PropClip::Node &n : c.nodes) if (n.flags & OSK_PROPN_WHOLE) x.whole = n.name;
        bool vis = false;
        for (const auto &v : q.shown) {
            bool on = false;
            for (const auto &k : v.second) on |= k.second != 0, vis |= k.second != v.second.front().second;
            shown[v.first] = on;
        }
        std::vector<std::string> plays{c.name};
        if (const auto b = beside.find(low); b != beside.end()) plays.insert(plays.end(), b->second.begin(), b->second.end());
        NifParseOptions po;
        po.collision = true, po.moving = &part, po.moving_nearest = true, po.shown = &shown, po.sequences = &plays;
        if (vis) for (const auto &v : q.shown) part.insert(v.first);
        if (!nif_parse(nd.data(), nd.size(), po, x.nif, err)) return false;
        bool lights = false;
        for (NifGeom &g : x.nif.geoms) {
            bool lit = false, both = false;
            const auto v = q.shown.find(g.moving);
            if (v != q.shown.end())
                for (const auto &k : v->second) both |= k.second != v->second.front().second;
            if (both && g.mat.kind == NifMaterial::EFFECT) hide(g.mat, v->second, q, c.name), lit = true;
            for (const NifShaderAnim &a : g.mat.anims) lit |= !a.sequence.empty() && matanim_target(a) >= 0 && changes(a);
            const bool goes = both && g.mat.kind != NifMaterial::EFFECT && classify_shape(g) == ShapeClass::Render &&
                              v->second.front().second != v->second.back().second; // (the razor taken from its altar: a part by itself, its node says when)
            if (!names.count(g.moving) && !goes) g.moving.clear();
            if (lit && classify_shape(g) == ShapeClass::Render) bright.insert(g.block_index), lights = true;
        }
        const std::set<u32> seen = drawn(x.nif);
        std::vector<u32> differ;
        std::set_symmetric_difference(seen.begin(), seen.end(), stands.begin(), stands.end(), std::back_inserter(differ));
        bright.insert(differ.begin(), differ.end());
        if (!lights && differ.empty()) continue;
        for (NifCollisionRef &o : x.nif.collisions) if (!names.count(o.moving)) o.moving.clear();
        if (swaps) apply_variant(x.nif, *swaps);
        clips.push_back(std::move(x));
    }
    // what no clip lights is there once for all of them, with the collision; what one lights once for each
    std::map<std::string, PropNodePart> dull;
    std::set<std::string> all{""};
    for (const Lit &x : clips) {
        for (const NifGeom &g : x.nif.geoms) all.insert(g.moving);
        for (const NifCollisionRef &c : x.nif.collisions) all.insert(c.moving);
    }
    for (Lit &x : clips) {
        NifFile lit = x.nif, rest = x.nif;
        auto drop = [&](NifFile &f, bool which) {
            f.geoms.erase(std::remove_if(f.geoms.begin(), f.geoms.end(), [&](const NifGeom &g) { return (bright.count(g.block_index) != 0) == which; }), f.geoms.end());
        };
        drop(lit, false), drop(rest, true);
        lit.collisions.clear();
        const size_t first = out.size();
        for (auto n = all.rbegin(); n != all.rend(); ++n) {
            PropNodePart p{n->empty() ? x.whole : *n, {0, 0}, {0, 0, 0, 0}, x.clip->name};
            int got = emit(lit, nd, *n, model, path + "#a" + std::to_string(out.size()), w, p.mesh, p.sphere, err);
            if (got > 0) out.push_back(p);
            if (got >= 0 && !dull.count(*n)) {
                PropNodePart d = p;
                got = emit(rest, nd, *n, model, path + "#d" + std::to_string(dull.size()), w, d.mesh, d.sphere, err);
                if (!got) d.mesh[0] = d.mesh[1] = 0;
                dull[*n] = d;
            }
            if (got < 0) { report = err; return false; }
            PropNodePart d = dull[*n];
            d.node = p.node, d.clip = p.clip;
            if (d.mesh[0] | d.mesh[1]) out.push_back(d);
        }
        report += (report.empty() ? "" : ", ") + x.clip->name + " (" + std::to_string(out.size() - first) + ")" + (x.whole.empty() ? "" : " whole");
    }
    return !out.empty();
}

bool prop_parts(const BsaSet &bsa, const std::string &model, const std::string &project, PakWriter &w, PropParts &out) {
    out = PropParts();
    std::vector<const Word *> words;
    for (const Word &x : kWords) if (project.find(x.folder) != std::string::npos) words.push_back(&x);
    std::string err;
    HavokGraph graph; // (read or not: some of these have words of the engine's own, too)
    const bool read = havok_graph(bsa, project, graph, err);
    const bool own = words.empty(); // a DLC's: every state of its graph is a sequence (the game's own models move by the engine's hand, world_prop_havok.h)
    if (own) {
        if (project.compare(0, 10, "meshes/dlc") || !read || graph.start() < 0) return false;
        for (const char *x : {"/effects/", "/critters/", "/magic/", "/weapons/", "/actors/", "/sky/"}) if (project.find(x) != std::string::npos) return false;
    }
    const std::string dir = project.substr(0, project.rfind('/') + 1);
    const std::vector<std::string> files = bsa.list(dir + "animations/"), skels = bsa.list(dir + "characterassets/");
    const std::string rig = !graph.rig.empty() ? graph.rig : skels.empty() ? std::string() : skels[0];
    std::vector<u8> d, nd;
    oskanim::HkxPack sp;
    std::vector<oskanim::HkxSkeleton> sks;
    if (rig.empty() || !bsa.extract(rig, d, &err) || !sp.parse(d, &err) || !oskanim::hkx_read_skeletons(sp, sks, &err) || sks.empty()) { out.report = "no skeleton " + err; return false; }
    NifFile nif;
    NifParseOptions po;
    po.collision = po.node_worlds = true; // (what a node hangs on: a claw turns with the lock it is in)
    if (!bsa.extract(model, nd, &err) || !nif_parse(nd.data(), nd.size(), po, nif, err)) { out.report = err; return false; }
    // each event: what it plays of which clip, and how it stands when that is over (the graph has gone on by itself)
    struct Play { std::string name, clip; int how, step; f32 at; std::string then; f32 then_at; f32 rate = 1.f, from = 0.f; int state = -1; }; // rate: how fast the graph plays it, from: seconds into the clip where it begins
    std::vector<Play> plays;
    auto stands = [&](int s, Play &p) {
        if (s < 0) return;
        const HavokState &h = graph.state[(size_t)graph.settles(s)];
        p.then = h.clip, p.then_at = h.held ? h.at : h.loops ? 0.f : h.speed < 0 ? 0.f : 1.f;
    };
    std::string other;
    for (const Word *x : words) {
        Play p{x->event, "", x->how, x->step, x->how == LAST ? 1.f : 0.f, "", 0.f};
        for (const std::string &f : files) if (is_clip(f, x->clip)) p.clip = f;
        const int s = x->how < REACH ? graph.hears(x->event) : -1;
        if (s >= 0) {
            const HavokState &h = graph.state[(size_t)s];
            const int how = h.held ? (h.at > 0.5f ? LAST : FIRST) : h.speed < 0 ? BACK : FORTH;
            if (p.clip.empty()) p.clip = h.clip;
            if (h.clip != p.clip || how != x->how) other += std::string(", ") + x->event + " is " + base_name(h.clip) + " " + std::to_string(how) + " (not " + x->clip + " " + std::to_string(x->how) + ")";
            if (h.clip == p.clip && h.speed != 0.f) p.rate = std::fabs(h.speed), p.from = how == FORTH && x->how == FORTH ? h.from : 0.f;
            if (h.clip == p.clip || h.held || x->how != FIRST) stands(s, p); // (else it is the way of another place, not of the one this stands in)
        }
        if (p.clip.empty()) { out.report = std::string("no clip ") + x->clip; return false; }
        plays.push_back(p);
    }
    for (size_t i = 0; own && i < graph.state.size(); i++) {
        const HavokState &h = graph.state[i];
        std::string name = base_name(h.clip);
        if (name.size() > 4) name.resize(name.size() - 4);
        name += "." + std::to_string(i);
        out.graph.push_back({name, h.sound, {}, h.start, h.to, h.blend, {}, {}});
        const int next = graph.settles((int)i); // (a save knows only the clip: where it has come to)
        if (next != (int)i && !h.loops) out.graph.back().to.emplace_back("end", (u32)next);
        if (!bsa.find(h.clip)) { other += ", no " + name; continue; }
        Play p{name, h.clip, h.held ? (h.at > 0.5f ? LAST : FIRST) : h.speed < 0 ? BACK : FORTH, 0, h.at, "", 0.f};
        if (h.speed != 0.f) p.rate = std::fabs(h.speed);
        if (p.how == FORTH) p.from = h.from;
        p.state = (int)i;
        plays.push_back(p);
    }
    if (const int s = graph.start(); s >= 0 && bsa.find(graph.state[(size_t)s].clip)) { // before anything was played
        const HavokState &h = graph.state[(size_t)s];
        plays.push_back({OSK_PROP_REST, h.clip, h.held && h.at > 0.5f ? LAST : FIRST, 0, h.held ? h.at : 0.f, "", 0.f});
    }
    std::map<std::string, Sequence> clips;
    for (const Play &p : plays)
        for (const std::string &c : {p.clip, p.then})
            if (!c.empty() && !clips.count(c) && !clip_of(bsa, c, sks[0], clips[c], err)) { out.report = c + ": " + err; return false; }
    // the model's own root node stays where it is placed; one below it goes its way (a keyhole's "DownRoot" sinks with the door)
    for (size_t b = 0; sks[0].bones.size() > 1 && b < sks[0].bones.size(); b++) {
        const auto up = nif.node_parent_by_name.find(sks[0].bones[b]);
        if (sks[0].parents[b] < 0 && (up == nif.node_parent_by_name.end() || up->second.empty()))
            for (auto &c : clips) c.second.nodes.erase(sks[0].bones[b]);
    }
    std::set<std::string> slots; // the nodes that are not always seen
    for (const std::string &f : sks[0].float_slots)
        if (!f.compare(0, 6, "hkVis:")) {
            if (nif.node_local.count(f.substr(6))) slots.insert(f.substr(6));
            else other += ", no node " + f.substr(6);
        }
    auto rest_of = [&](const std::string &node) {
        const auto nl = nif.node_local.find(node);
        return nl != nif.node_local.end() ? wide(nl->second) : M{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
    };
    auto local_at = [&](const Sequence &q, const std::string &node, f32 t) {
        M l = rest_of(node);
        const auto tr = q.nodes.find(node);
        if (tr == q.nodes.end()) return l;
        const double s = std::sqrt(l[0] * l[0] + l[4] * l[4] + l[8] * l[8]);
        tr->second.at(t, l);
        for (int i = 0; i < 12; i++) if (i % 4 != 3) l[i] *= s;
        return l;
    };
    std::set<std::string> names; // what some clip moves, shows or hides
    std::set<std::string> played;
    for (const Play &p : plays) played.insert(p.clip);
    for (const auto &c : clips) {
        if (!played.count(c.first)) continue; // (where one goes on to)
        for (const auto &n : c.second.nodes) {
            if (!nif.node_local.count(n.first)) continue;
            const M rest = rest_of(n.first);
            f32 most = 0;
            for (int k = 0; k <= 32; k++) {
                const M l = local_at(c.second, n.first, c.second.stop * (f32)k / 32.f);
                for (int i = 0; i < 12; i++) most = std::max(most, (f32)std::fabs(l[i] - rest[i]) * (i % 4 == 3 ? 1.f : 100.f));
            }
            if (most > 0.05f) names.insert(n.first);
        }
        for (const std::string &n : slots) {
            const auto v = c.second.shown.find(n);
            if (v == c.second.shown.end()) names.insert(n);
            else for (const auto &k : v->second) if (!k.second) names.insert(n);
        }
    }
    if (names.empty()) { out.report = "nothing of the model moves"; return false; }
    po.moving = &names;
    po.moving_nearest = true;
    nif = NifFile();
    if (!nif_parse(nd.data(), nd.size(), po, nif, err)) { out.report = err; return false; }
    auto up_of = [&](const std::string &node) { // itself, what it hangs on, and so on
        std::vector<std::string> up;
        for (std::string n = node; !n.empty() && up.size() < 64;) {
            up.push_back(n);
            const auto p = nif.node_parent_by_name.find(n);
            n = p != nif.node_parent_by_name.end() ? p->second : std::string();
        }
        return up;
    };
    auto chain_at = [&](const Sequence *q, const std::string &node, f32 t) {
        const std::vector<std::string> up = up_of(node);
        M m = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
        for (size_t i = up.size(); i-- > 0;) {
            const bool root = i + 1 == up.size() && po.ref_root && !names.count(up[i]); // the reference's place
            if (!root) m = mul(m, q && names.count(up[i]) ? local_at(*q, up[i], t) : rest_of(up[i]));
        }
        return m;
    };
    auto seen_at = [&](const Sequence &q, const std::string &node, f32 t) {
        for (const std::string &n : up_of(node)) {
            if (!slots.count(n)) continue;
            const auto v = q.shown.find(n);
            u8 on = 0; // (a slot without a track is 0, as the skeleton has it)
            if (v != q.shown.end()) for (const auto &k : v->second) if (k.first <= t + 1e-4f) on = k.second;
            if (!on) return false;
        }
        return true;
    };
    // the meshes: what stands still first, then each part
    std::vector<std::string> nodes{""};
    for (const auto &m : nif.moving) nodes.push_back(m.first);
    std::vector<std::string> node;
    std::vector<OskPropTrack> track;
    Beams beams;
    if (!beams.read(bsa, project, nd, err)) { out.report = err; return false; }
    std::vector<std::vector<Beams::Seg>> lights;
    for (const Play &p : plays) beams.says_end = (clips[p.clip].stop - p.from) / p.rate, lights.push_back(beams.along(graph, p.name, p.state));
    if (!beams.shapes.empty())
        nif.geoms.erase(std::remove_if(nif.geoms.begin(), nif.geoms.end(), [&](const NifGeom &g) { return beams.shapes.count(g.block_index) != 0; }), nif.geoms.end());
    for (const std::string &n : nodes) {
        OskPropTrack t{};
        const int got = emit(nif, nd, n, model, model + (n.empty() ? "#hf" : "#h" + std::to_string(node.size())), w, t.mesh, t.sphere, out.report);
        if (got < 0) return false;
        if (got) node.push_back(n), track.push_back(t);
    }
    std::vector<int> beam(track.size(), -1); // which of the lights a track is
    for (size_t b = 0; b < beams.of.size(); b++) {
        NifFile lit;
        if (!beams.lit(b, nd, names, lit, err)) { out.report = err; return false; }
        std::set<std::string> on;
        for (const NifGeom &g : lit.geoms) on.insert(g.moving);
        for (const std::string &n : on) {
            OskPropTrack t{};
            const int got = emit(lit, nd, n, model, model + "#hl" + std::to_string(track.size()), w, t.mesh, t.sphere, out.report);
            if (got < 0) return false;
            if (beams.of[b].how == Beams::RUNS) t.flags = OSK_PROP_TRACK_LIT;
            if (got) node.push_back(n), track.push_back(t), beam.push_back((int)b);
        }
    }
    if (own && track.size() == 1 && !node[0].empty()) track[0].mesh[0] = track[0].mesh[1] = 0; // it moves as a whole
    else if (track.size() < 2 || track.size() > OSK_PROP_TRACKS) {
        out.report = track.size() > OSK_PROP_TRACKS ? std::to_string(track.size()) + " parts are too many" : own ? "nothing of it stands" : "moves as a whole";
        return false;
    }
    std::vector<OskPropTextKey> texts;
    std::string words_pool; // (their names, after the sequences')
    // the sequences
    std::vector<OskPropSeq> seqs;
    std::vector<OskPropTrack> tracks;
    std::vector<OskPropKey> keys;
    std::string pool(1, '\0'), hides;
    for (size_t at_play = 0; at_play < plays.size(); at_play++) {
        const Play &x = plays[at_play];
        const Sequence &q = clips[x.clip];
        const bool blends = x.how >= REACH, waits = x.name == OSK_PROP_REST;
        f32 len = x.how <= BACK || blends ? (q.stop - x.from) / x.rate : 0.f; // as long as its clip, or the light that is still coming on then
        if (x.how <= BACK)
            for (const Beams::Seg &l : lights[at_play]) if (beams.of[l.beam].how == Beams::RUNS) len = std::max(len, l.from + beams.seconds(beams.of[l.beam].clip));
        const int n = len > 0.f ? std::max(2, (int)std::lround(len * 30.f) + 1) : 1;
        const size_t had = keys.size(), had_tracks = tracks.size();
        bool differs = false;
        std::string off;
        for (size_t p = 0; p < track.size(); p++) {
            OskPropTrack t = track[p];
            t.key_first = (u32)keys.size();
            if (!node[p].empty() || beam[p] >= 0) {
                const M back = inverse(chain_at(nullptr, node[p], 0));
                std::vector<OskPropKey> all;
                for (int k = 0; k < n; k++) {
                    const f32 u = n > 1 ? (f32)k / (f32)(n - 1) : 0.f;
                    const f32 v = x.how == LEAVE ? 1.f - u : u, part = blends ? v * v * (3.f - 2.f * v) : 1.f; // (hkbBlendingTransitionEffect, smooth)
                    const f32 way = q.stop > 0.f ? std::min(1.f, (x.from + len * u * x.rate) / q.stop) : 1.f;
                    const f32 at = blends ? (f32)x.step / 6.f : x.how == FORTH ? way : x.how == BACK ? 1.f - way : x.at;
                    const M rel = mul(chain_at(&q, node[p], q.stop * at), back);
                    double r[4];
                    get_quat(rel, r);
                    OskPropKey e{};
                    e.t = len * u, e.scale = seen_at(q, node[p], q.stop * at) ? 1.f : 0.f;
                    if (beam[p] >= 0 && !Beams::on(lights[at_play], (size_t)beam[p], e.t)) e.scale = 0.f;
                    for (int i = 0; i < 3; i++) e.pos[i] = (f32)rel[(size_t)i * 4 + 3] * part; // (what blends only moves)
                    for (int i = 0; i < 4; i++) e.rot[i] = (f32)r[i];
                    if (!all.empty()) {
                        f32 dot = 0;
                        for (int i = 0; i < 4; i++) dot += e.rot[i] * all.back().rot[i];
                        if (dot < 0) for (f32 &v : e.rot) v = -v;
                    }
                    all.push_back(e);
                }
                if (!x.then.empty() && beam[p] < 0) all.back().scale = seen_at(clips[x.then], node[p], clips[x.then].stop * x.then_at) ? 1.f : 0.f;
                std::vector<bool> keep(all.size(), false);
                for (size_t a = 0, b; a < all.size(); a = b + 1) { // as long as it stays seen, or not
                    for (b = a; b + 1 < all.size() && all[b + 1].scale == all[a].scale;) b++;
                    keep[a] = keep[b] = true;
                    if (all[a].scale > 0) thin(all, a, b, keep);
                }
                for (size_t k = 0; k < all.size(); k++) if (keep[k]) keys.push_back(all[k]);
                t.key_count = (u32)keys.size() - t.key_first;
                if (waits && beam[p] < 0) {
                    const f32 far = apart(all[0], OskPropKey{0, {0, 0, 0}, {0, 0, 0, 1}, 1});
                    if (far > 0.5f) off += " " + node[p] + " " + std::to_string((int)std::ceil(far));
                    differs |= all[0].scale == 0.f;
                    if (all[0].scale == 0.f) hides += (hides.empty() ? "; waits without " : " ") + node[p];
                }
            }
            tracks.push_back(t);
        }
        if (waits && !(own && !off.empty()) && !differs && model.find("levers/ruinslever") == std::string::npos) { // nothing is hidden: it lies as in its file (a lever hangs down)
            if (!off.empty()) other += ", waits otherwise than it lies:" + off;
            keys.resize(had), tracks.resize(had_tracks);
            continue;
        }
        if (!off.empty()) other += ", waits with" + off;
        OskPropSeq s{};
        s.name = (u32)pool.size(), pool += x.name, pool += '\0';
        s.duration = len;
        s.track_first = (u32)had_tracks, s.track_count = (u16)track.size();
        if (x.state >= 0) { // what it says, on the way it is played
            const HavokState &h = graph.state[(size_t)x.state];
            if (h.loops) s.flags = OSK_PROP_SEQ_LOOP;
            else s.duration = std::max({len, h.blend, 1.f / 30.f});
            s.flags = (u16)(s.flags | std::min(255, (int)std::lround(h.blend * 16.f)) << OSK_PROP_SEQ_BLEND_SHIFT);
            std::vector<std::pair<f32, std::string>> says;
            for (const std::string &e : h.hello) says.emplace_back(0.f, e);
            for (const HavokState::Says &e : h.says) {
                const f32 at = std::clamp(e.from_end ? q.stop + e.at : e.at, 0.f, q.stop); // in the clip
                says.emplace_back(x.how == BACK ? (q.stop - at) / x.rate : x.how == FORTH ? std::max(0.f, at - x.from) / x.rate : 0.f, e.event);
            }
            std::set<std::string> gone;
            for (const HavokState &g : graph.state)
                for (const auto &t : g.to) if (t.second == (u32)x.state) gone.insert(g.bye.begin(), g.bye.end());
            for (const std::string &e : gone) says.emplace_back(h.loops ? std::min(h.blend, s.duration) : h.blend, e);
            std::stable_sort(says.begin(), says.end(), [](const auto &a, const auto &b) { return a.first < b.first; });
            s.text_first = (u32)texts.size(), s.text_count = (u32)says.size();
            for (const auto &e : says) texts.push_back({std::min(e.first, s.duration), (u32)words_pool.size()}), words_pool += e.second, words_pool += '\0';
        }
        seqs.push_back(s);
    }
    for (OskPropTextKey &t : texts) t.name += (u32)pool.size();
    out.ospa = ospa_of(seqs, tracks, keys, pool + words_pool, texts, own ? OSK_PROP_ANIM_OWN : 0);
    out.report = std::to_string(track.size() - 1) + " parts, " + std::to_string(seqs.size()) + " sequences, " + std::to_string(keys.size()) + " keys" + beams.report() + hides + other;
    return true;
}

bool prop_bends(const std::string &path, const std::string &model, const std::vector<u8> &nd, PakWriter &w, PropParts &out) {
    out = PropParts();
    for (const char *x : {"/effects/", "/critters/", "/magic/"}) if (model.find(x) != std::string::npos) return false;
    std::string err;
    NifFile nif;
    NifParseOptions po;
    po.skinned = po.collision = po.node_worlds = true;
    if (!nif_parse(nd.data(), nd.size(), po, nif, err)) return false;
    std::set<std::string> bones;
    std::string holds; // the node the skin is on
    for (const NifGeom &g : nif.geoms)
        if (g.skinned && classify_shape(g) == ShapeClass::Render) bones.insert(g.skin.bone_names.begin(), g.skin.bone_names.end()), holds = g.parent_name;
    if (bones.size() < 2) return false;
    const File f{nd, nif};
    struct Clip { std::string name; Sequence q; bool bends = false; };
    std::vector<Clip> clips;
    bool any = false;
    for (size_t b = 0; b < nif.blocks.type_of.size(); b++) {
        if (!f.is_sequence(b)) continue;
        Clip c;
        std::string unread;
        f.read_sequence(b, c.q, unread);
        c.name = f.sequence_name(b);
        const auto a = pose_at(c.q, c.q.start, nif.node_local), z = pose_at(c.q, c.q.stop, nif.node_local);
        for (const auto &n : a)
            if (bones.count(n.first)) for (size_t i = 0; i < 12; i++) c.bends |= std::fabs(z.at(n.first)[i] - n.second[i]) > (i % 4 == 3 ? 1.f : .05f);
        any |= c.bends;
        clips.push_back(std::move(c));
    }
    if (!any) return false;
    // what one bumps into: a body on a node no shape hangs on goes that node's way; that of the skin's node is the skin at rest
    std::string helper;
    for (const NifCollisionRef &c : nif.collisions)
        for (const Clip &k : clips)
            if (c.owner_name != holds && !bones.count(c.owner_name) && k.q.nodes.count(c.owner_name) && helper.empty()) helper = c.owner_name;
    if (helper.empty()) return false; // (nothing says when one may pass: as it was)
    std::vector<OskPropTrack> track; // the poses, then the body
    std::vector<std::map<std::string, std::array<f32, 12>>> pose;
    auto pose_of = [&](const Sequence &q, f32 when, int *is) {
        const auto p = pose_at(q, when, nif.node_local);
        for (*is = 0; (size_t)*is < pose.size(); ++*is) {
            f32 most = 0;
            for (const auto &n : p) if (bones.count(n.first)) for (size_t i = 0; i < 12; i++) most = std::max(most, std::fabs(pose[(size_t)*is].at(n.first)[i] - n.second[i]) * (i % 4 == 3 ? 1.f : 20.f));
            if (most < 1.f) return true;
        }
        if (pose.size() + 2 > OSK_PROP_TRACKS) { err = "too many poses"; return false; }
        MeshOptions so;
        MeshResult res;
        so.pose = p, so.skinned_node_pose = true;
        const std::string name = path + "#b" + std::to_string(pose.size());
        if (!convert_nif(nd.data(), nd.size(), model, so, res, err)) return false;
        if (err = validate_oskm(res.payload.data(), res.payload.size()); !err.empty()) return false;
        const u64 k = osk_path_key(name.c_str());
        w.add(k, OSK_ASSET_MESH, res.payload.data(), res.payload.size(), name);
        OskPropTrack t{};
        t.mesh[0] = (u32)k, t.mesh[1] = (u32)(k >> 32);
        std::memcpy(t.sphere, ((const OskMeshHeader *)(const void *)res.payload.data())->sphere, 16);
        track.push_back(t), pose.push_back(p);
        return true;
    };
    struct At { f32 from; int pose; };
    std::vector<std::vector<At>> shown;
    for (const Clip &c : clips) {
        const f32 len = std::max(0.f, c.q.stop - c.q.start);
        const int n = c.bends ? kPoses : 1;
        std::vector<At> at;
        for (int k = 0; k < n; k++) {
            int is = 0;
            const f32 u = n > 1 ? (f32)k / (f32)(n - 1) : 0.f;
            if (!pose_of(c.q, c.q.start + len * u, &is)) { out.report = err; return false; }
            if (at.empty() || at.back().pose != is) at.push_back({k ? std::max(0.f, u - .5f / (f32)(n - 1)) * len : 0.f, is});
        }
        shown.push_back(at);
    }
    const size_t poses = track.size();
    {
        NifFile part = nif;
        part.collisions.erase(std::remove_if(part.collisions.begin(), part.collisions.end(), [&](const NifCollisionRef &c) { return c.owner_name != helper; }), part.collisions.end());
        ColSoup soup;
        ColStats st;
        std::vector<u8> col;
        const std::string name = path + "#bc";
        const u64 k = osk_path_key(name.c_str());
        if (!extract_collision(part, nd.data(), nd.size(), ColOptions(), soup, st, err) || !build_collision_payload(soup, col, st, err) || col.empty()) { out.report = "its body: " + err; return false; }
        w.add(collision_key(k), OSK_ASSET_COLLISION, col.data(), col.size(), name);
        OskPropTrack t{};
        t.mesh[0] = (u32)k, t.mesh[1] = (u32)(k >> 32), t.sphere[3] = -1.f;
        track.push_back(t);
    }
    std::vector<OskPropSeq> seqs;
    std::vector<OskPropTrack> tracks;
    std::vector<OskPropKey> keys;
    std::string pool(1, '\0');
    const f32 away = -100000.f; // where a pose waits that is not due
    for (size_t c = 0; c < clips.size(); c++) {
        const Sequence &q = clips[c].q;
        OskPropSeq s{};
        s.name = (u32)pool.size(), pool += clips[c].name, pool += '\0';
        s.duration = std::max(0.f, q.stop - q.start);
        s.track_first = (u32)tracks.size(), s.track_count = (u16)track.size();
        for (size_t p = 0; p < track.size(); p++) {
            OskPropTrack t = track[p];
            t.key_first = (u32)keys.size();
            auto key = [&](f32 at, const M &m) {
                double r[4];
                get_quat(m, r);
                OskPropKey e{};
                e.t = at, e.scale = 1.f;
                for (int i = 0; i < 3; i++) e.pos[i] = (f32)m[(size_t)i * 4 + 3];
                for (int i = 0; i < 4; i++) e.rot[i] = (f32)r[i];
                keys.push_back(e);
            };
            if (p < poses) {
                t.flags = OSK_PROP_TRACK_PASSABLE; // (a picture)
                const M here{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0}, gone{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, away};
                const std::vector<At> &at = shown[c];
                int was = -1;
                for (size_t k = 0; k < at.size(); k++) {
                    const int is = at[k].pose == (int)p;
                    if (is == was) continue;
                    if (was >= 0) key(std::max(0.f, at[k].from - 1e-4f), was ? here : gone);
                    key(at[k].from, is ? here : gone);
                    was = is;
                }
            } else {
                const M rest = wide(nif.node_world_by_name.at(helper));
                for (int k = 0; k <= 8; k++) {
                    const f32 u = (f32)k / 8.f;
                    const auto at = pose_at(q, q.start + s.duration * u, nif.node_local);
                    NifParseOptions no = po;
                    NifFile n;
                    no.node_local = &at;
                    if (!nif_parse(nd.data(), nd.size(), no, n, err)) return false;
                    key(s.duration * u, mul(wide(n.node_world_by_name.at(helper)), inverse(rest)));
                    if (s.duration <= 0) break;
                }
            }
            t.key_count = (u32)keys.size() - t.key_first;
            tracks.push_back(t);
        }
        seqs.push_back(s);
    }
    out.ospa = ospa_of(seqs, tracks, keys, pool);
    out.report = "bends: " + std::to_string(poses) + " poses, what stands in the way hangs on " + helper;
    return true;
}

}  // namespace oska
