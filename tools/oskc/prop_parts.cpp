#include "prop_parts.h"

#include "collision.h"
#include "hkx.h"
#include "mesh.h"
#include "nif_seq.h"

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

enum { FORTH, BACK, FIRST, LAST }; // the clip, the clip backwards, how it stands at its beginning / end
struct Word { const char *folder, *event, *clip; int how; };
const Word kWords[] = {
    {"levers/ruinslever", "PullDown", "pulldown", FORTH}, {"levers/ruinslever", "PushDown", "pushdown", FORTH},
    {"levers/ruinslever", "PullUp", "pullup", FORTH}, {"levers/ruinslever", "PushUp", "pushup", FORTH},
    {"levers/ruinslever", "FullPull", "fullpulldown", FORTH}, {"levers/ruinslever", "FullPush", "fullpushdown", FORTH},
    {"levers/ruinslever", "NPCPull", "fullpulldown", FORTH}, {"levers/ruinslever", "NPCPush", "fullpushdown", FORTH},
    {"levers/ruinslever", "PulledPosition", "pullup", FIRST}, {"levers/ruinslever", "PullPosition", "pullup", FIRST},
    {"levers/ruinslever", "PushedPosition", "pushup", FIRST}, {"levers/ruinslever", "PushPosition", "pushup", FIRST},
    {"levers/ruinslever", "MidPosition", "pulldown", FIRST},
    {"leveranimating/", "LeverPushStart", "leverpush", FORTH}, {"leveranimating/", "Lever_PlayerPush", "leverpush", FORTH},
    {"dwebutton/", "Open", "seq00", FORTH}, {"dwebutton/", "Close", "seq00", BACK}, {"dwebutton/", "StartOpen", "seq00", LAST},
    {"dwebutton/", "Trigger01", "seq01", FORTH},
    {"bowtrap/", "Trigger01", "firebolt01", FORTH}, {"bowtrap/", "Trigger02", "firebolt02", FORTH}, {"bowtrap/", "Trigger03", "firebolt03", FORTH},
    {"bowtrap/", "TriggerAll", "fire", FORTH}, {"bowtrap/", "Reset01", "reload01", FORTH}, {"bowtrap/", "Reset02", "reload02", FORTH},
    {"bowtrap/", "Reset03", "reload03", FORTH}, {"bowtrap/", "ResetAll", "reload", FORTH},
    {"civilwar/catapult/", "Fire", "fire01", FORTH}, {"civilwar/catapult/", "Reload", "reload", FORTH}, {"civilwar/catapult/", "StartFired", "fire01", LAST},
};

std::string base_name(const std::string &p) { return p.substr(p.rfind('/') + 1); }

// The clip of that name ("norlever01_pulldown" too) and what each bone does in it.
bool clip_of(const BsaSet &bsa, const std::vector<std::string> &files, const std::string &name, const oskanim::HkxSkeleton &sk, Sequence &q, std::string &err) {
    std::string path;
    for (const std::string &f : files) {
        const std::string b = base_name(f);
        if (b == name + ".hkx" || (b.size() > name.size() + 5 && b.compare(b.size() - name.size() - 5, std::string::npos, "_" + name + ".hkx") == 0)) path = f;
    }
    std::vector<u8> d;
    oskanim::HkxPack ap;
    oskanim::HkxSplineAnim an;
    oskanim::HkxBinding bind;
    if (path.empty()) { err = "no clip " + name; return false; }
    if (!bsa.extract(path, d, &err) || !ap.parse(d, &err) || !oskanim::hkx_read_animation(ap, an, bind, &err)) return false;
    q = Sequence();
    q.stop = an.duration;
    const u32 n = std::max(2u, an.num_frames);
    for (u32 k = 0; k < an.num_tracks; k++) {
        const size_t bone = k < bind.track_to_bone.size() ? (size_t)bind.track_to_bone[k] : k;
        if (bone >= sk.bones.size() || (sk.parents[bone] < 0 && sk.bones.size() > 1)) continue;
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
void thin(const std::vector<OskPropKey> &k, size_t a, size_t b, std::vector<bool> &keep) { // none further than 0.05 from its place
    f32 worst = 0.05f;
    size_t at = 0;
    for (size_t i = a + 1; i < b; i++)
        if (const f32 d = apart(k[i], between(k[a], k[b], k[i].t)); d > worst) worst = d, at = i;
    if (!at) return;
    keep[at] = true;
    thin(k, a, at, keep), thin(k, at, b, keep);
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

}  // namespace

bool prop_nodes(const std::string &path, const std::string &model, const std::vector<u8> &nd, const PropModel &m, bool container,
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
    po.collision = true, po.moving = &names, po.moving_nearest = true;
    NifFile nif;
    if (!nif_parse(nd.data(), nd.size(), po, nif, report)) return false;
    std::set<std::string> drawn;
    for (const NifGeom &g : nif.geoms) if (!g.moving.empty() && classify_shape(g) == ShapeClass::Render) drawn.insert(g.moving);
    if (drawn.empty()) return false;
    if (drawn.size() >= OSK_PROP_TRACKS) { report = std::to_string(drawn.size()) + " parts are too many"; return false; }
    for (NifGeom &g : nif.geoms) if (!drawn.count(g.moving)) g.moving.clear();
    for (NifCollisionRef &c : nif.collisions) if (!drawn.count(c.moving)) c.moving.clear();
    if (swaps) apply_variant(nif, *swaps);
    drawn.insert("");
    for (auto n = drawn.rbegin(); n != drawn.rend(); ++n) { // what stands still last
        PropNodePart p{*n, {0, 0}, {0, 0, 0, 0}, ""};
        const int got = emit(nif, nd, *n, model, path + (n->empty() ? "#nf" : "#n" + std::to_string(out.size())), w, p.mesh, p.sphere, report);
        if (got < 0) return false;
        if (got) out.push_back(p);
    }
    report = std::to_string(drawn.size() - 1) + " parts";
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
            if (!names.count(g.moving)) g.moving.clear();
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
    for (const Lit &x : clips) for (const NifGeom &g : x.nif.geoms) all.insert(g.moving);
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
    if (words.empty()) return false;
    const std::string dir = project.substr(0, project.rfind('/') + 1);
    const std::vector<std::string> files = bsa.list(dir + "animations/"), skels = bsa.list(dir + "characterassets/");
    std::string err;
    std::vector<u8> d, nd;
    oskanim::HkxPack sp;
    std::vector<oskanim::HkxSkeleton> sks;
    if (skels.empty() || !bsa.extract(skels[0], d, &err) || !sp.parse(d, &err) || !oskanim::hkx_read_skeletons(sp, sks, &err) || sks.empty()) { out.report = "no skeleton " + err; return false; }
    NifFile nif;
    NifParseOptions po;
    po.collision = true;
    if (!bsa.extract(model, nd, &err) || !nif_parse(nd.data(), nd.size(), po, nif, err)) { out.report = err; return false; }
    std::map<std::string, Sequence> clips;
    for (const Word *x : words) {
        if (clips.count(x->clip)) continue;
        Sequence q;
        if (!clip_of(bsa, files, x->clip, sks[0], q, err)) { out.report = err; return false; }
        clips[x->clip] = q;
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
    std::set<std::string> names; // what some clip moves
    for (const auto &c : clips)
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
    if (names.empty()) { out.report = "nothing of the model moves"; return false; }
    po.moving = &names;
    po.moving_nearest = true;
    nif = NifFile();
    if (!nif_parse(nd.data(), nd.size(), po, nif, err)) { out.report = err; return false; }
    auto chain_at = [&](const Sequence *q, const std::string &node, f32 t) {
        std::vector<std::string> up;
        for (std::string n = node; !n.empty() && up.size() < 64;) {
            up.push_back(n);
            const auto p = nif.node_parent_by_name.find(n);
            n = p != nif.node_parent_by_name.end() ? p->second : std::string();
        }
        M m = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
        for (size_t i = up.size(); i-- > 0;) {
            const bool root = i + 1 == up.size() && po.ref_root && !names.count(up[i]); // the reference's place
            if (!root) m = mul(m, q && names.count(up[i]) ? local_at(*q, up[i], t) : rest_of(up[i]));
        }
        return m;
    };
    // the meshes: what stands still first, then each part
    std::vector<std::string> nodes{""};
    for (const auto &m : nif.moving) nodes.push_back(m.first);
    std::vector<std::string> node;
    std::vector<OskPropTrack> track;
    for (const std::string &n : nodes) {
        OskPropTrack t{};
        const int got = emit(nif, nd, n, model, model + (n.empty() ? "#hf" : "#h" + std::to_string(node.size())), w, t.mesh, t.sphere, out.report);
        if (got < 0) return false;
        if (got) node.push_back(n), track.push_back(t);
    }
    if (track.size() < 2 || track.size() > OSK_PROP_TRACKS || !node[0].empty()) {
        out.report = track.size() > OSK_PROP_TRACKS ? "too many parts" : "moves as a whole";
        return false;
    }
    // the sequences
    std::vector<OskPropSeq> seqs;
    std::vector<OskPropTrack> tracks;
    std::vector<OskPropKey> keys;
    std::string pool(1, '\0');
    for (const Word *x : words) {
        const Sequence &q = clips[x->clip];
        OskPropSeq s{};
        s.name = (u32)pool.size(), pool += x->event, pool += '\0';
        s.duration = x->how <= BACK ? q.stop : 0.f;
        s.track_first = (u32)tracks.size(), s.track_count = (u16)track.size();
        const int n = x->how <= BACK ? std::max(2, (int)std::lround(q.stop * 30.f) + 1) : 1;
        for (size_t p = 0; p < track.size(); p++) {
            OskPropTrack t = track[p];
            t.key_first = (u32)keys.size();
            if (!node[p].empty()) {
                const M back = inverse(chain_at(nullptr, node[p], 0));
                std::vector<OskPropKey> all;
                for (int k = 0; k < n; k++) {
                    const f32 u = n > 1 ? (f32)k / (f32)(n - 1) : 0.f;
                    const M rel = mul(chain_at(&q, node[p], q.stop * (x->how == FORTH ? u : x->how == BACK ? 1.f - u : x->how == LAST ? 1.f : 0.f)), back);
                    double r[4];
                    get_quat(rel, r);
                    OskPropKey e{};
                    e.t = s.duration * u, e.scale = 1.f;
                    for (int i = 0; i < 3; i++) e.pos[i] = (f32)rel[(size_t)i * 4 + 3];
                    for (int i = 0; i < 4; i++) e.rot[i] = (f32)r[i];
                    if (!all.empty()) {
                        f32 dot = 0;
                        for (int i = 0; i < 4; i++) dot += e.rot[i] * all.back().rot[i];
                        if (dot < 0) for (f32 &v : e.rot) v = -v;
                    }
                    all.push_back(e);
                }
                std::vector<bool> keep(all.size(), false);
                keep.front() = keep.back() = true;
                thin(all, 0, all.size() - 1, keep);
                for (size_t k = 0; k < all.size(); k++) if (keep[k]) keys.push_back(all[k]);
                t.key_count = (u32)keys.size() - t.key_first;
            }
            tracks.push_back(t);
        }
        seqs.push_back(s);
    }
    while (pool.size() % 4) pool += '\0';
    OskPropAnimHeader h{};
    h.magic = OSK_PROP_ANIM_MAGIC, h.version = OSK_PROP_ANIM_VERSION;
    h.seq_count = (u32)seqs.size(), h.track_count = (u32)tracks.size(), h.key_count = (u32)keys.size(), h.names_size = (u32)pool.size();
    h.seq_offset = (u32)sizeof h;
    h.track_offset = h.seq_offset + h.seq_count * (u32)sizeof(OskPropSeq);
    h.key_offset = h.track_offset + h.track_count * (u32)sizeof(OskPropTrack);
    h.text_offset = h.names_offset = h.key_offset + h.key_count * (u32)sizeof(OskPropKey);
    h.total_size = h.names_offset + h.names_size;
    out.ospa.resize(h.total_size);
    std::memcpy(out.ospa.data(), &h, sizeof h);
    std::memcpy(out.ospa.data() + h.seq_offset, seqs.data(), seqs.size() * sizeof(OskPropSeq));
    std::memcpy(out.ospa.data() + h.track_offset, tracks.data(), tracks.size() * sizeof(OskPropTrack));
    std::memcpy(out.ospa.data() + h.key_offset, keys.data(), keys.size() * sizeof(OskPropKey));
    std::memcpy(out.ospa.data() + h.names_offset, pool.data(), pool.size());
    out.report = std::to_string(track.size() - 1) + " parts, " + std::to_string(seqs.size()) + " sequences, " + std::to_string(keys.size()) + " keys";
    return true;
}

}  // namespace oska
