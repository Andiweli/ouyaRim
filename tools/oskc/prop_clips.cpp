#include "prop_clips.h"

#include "mesh.h"
#include "nif_seq.h"
#include "util.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <set>

namespace oska {
namespace {

using seq::M;

std::array<f32, 7> key_of(const M &rel) {
    double q[4], n = 0;
    M r = rel;
    const double s = std::sqrt(r[0] * r[0] + r[4] * r[4] + r[8] * r[8]);  // a scaled parent: the turn alone
    if (s > 1e-9)
        for (int i = 0; i < 12; i++) if (i % 4 != 3) r[(size_t)i] /= s;
    seq::get_quat(r, q);
    for (double x : q) n += x * x;
    n = std::sqrt(n) * (q[3] < 0 ? -1 : 1);
    std::array<f32, 7> k{};
    for (size_t i = 0; i < 3; i++) k[i] = (f32)rel[i * 4 + 3];
    for (size_t i = 0; i < 4; i++) k[3 + i] = (f32)(q[i] / n);
    return k;
}

bool identity(const std::array<f32, 7> &k) {
    const f32 turn = std::fabs(k[3]) + std::fabs(k[4]) + std::fabs(k[5]);
    return std::fabs(k[0]) + std::fabs(k[1]) + std::fabs(k[2]) < 0.01f && turn < 1e-4f;
}

}  // namespace

bool read_prop_model(const std::vector<u8> &d, PropModel &out, std::string &err) {
    out = PropModel();
    NifFile nif;
    NifParseOptions po;
    po.skinned = po.collision = po.node_worlds = true;
    if (!nif_parse(d.data(), d.size(), po, nif, err)) return false;
    const seq::File f{d, nif};
    std::vector<size_t> seqs;
    for (size_t b = 0; b < nif.blocks.type_of.size(); b++) {
        if (nif.blocks.type((s32)b) == "BSBehaviorGraphExtraData" && nif.blocks.sizes[b] >= 8 && out.behavior.empty())
            out.behavior = f.str(seq::rd32(f.block((s32)b) + 4));
        if (f.is_sequence(b)) seqs.push_back(b);
    }
    if (!out.behavior.empty()) {
        out.behavior = norm_path(out.behavior);
        if (!starts_with(out.behavior, "meshes/")) out.behavior = "meshes/" + out.behavior;
    }
    const auto rest = nif.node_local;
    const auto world = nif.node_world_by_name;
    for (size_t b : seqs) {
        seq::Sequence q;
        PropClip c;
        f.read_sequence(b, q, c.unread);
        c.name = f.sequence_name(b);
        c.seconds = std::isfinite(q.stop - q.start) ? std::max(0.f, q.stop - q.start) : 0.f;
        c.frequency = q.frequency;
        c.cycle = std::min(q.cycle, (u32)OSK_PROPC_CLAMP);
        for (const auto &t : q.text) c.texts.emplace_back(std::max(0.f, t.first - q.start), t.second);
        std::stable_sort(c.texts.begin(), c.texts.end(), [](const auto &x, const auto &y) { return x.first < y.first; });

        std::set<std::string> names;
        for (const auto &n : q.nodes) names.insert(n.first);
        // what the model draws, and on which of the moving nodes it hangs
        NifParseOptions mo;
        mo.skinned = mo.collision = true;
        mo.moving = &names;
        NifFile m;
        if (!nif_parse(d.data(), d.size(), mo, m, err)) return false;
        std::set<std::string> carriers;
        for (const NifGeom &g : m.geoms)
            if (classify_shape(g) == ShapeClass::Render) carriers.insert(g.skinned ? std::string() : g.moving);

        std::map<std::string, PropClip::Node> nodes;
        for (u32 k = 0; k < OSK_PROP_KEYS && !q.nodes.empty(); k++) {
            const f32 t = q.start + c.seconds * (f32)k / (f32)(OSK_PROP_KEYS - 1);
            const auto pose = seq::pose_at(q, t, rest);
            NifParseOptions at = po;
            at.node_local = &pose;
            NifFile n;
            if (!nif_parse(d.data(), d.size(), at, n, err)) return false;
            for (const auto &tr : q.nodes) {
                M rel;
                const auto w0 = world.find(tr.first);
                const auto w = n.node_world_by_name.find(tr.first);
                if (w0 != world.end() && w != n.node_world_by_name.end()) {
                    rel = seq::mul(seq::wide(w->second), seq::inverse(seq::wide(w0->second)));
                } else if (const auto s = m.moving.find(tr.first); s != m.moving.end()) {  // a shape, not a node
                    const M parent = seq::wide(s->second.parent), local = seq::wide(s->second.local);
                    const auto p = seq::pose_at(q, t, {{tr.first, s->second.local}});
                    rel = seq::mul(seq::mul(parent, seq::wide(p.at(tr.first))), seq::inverse(seq::mul(parent, local)));
                } else {
                    continue;  // names nothing the model has
                }
                nodes[tr.first].key[k] = key_of(rel);
            }
        }
        for (auto &n : nodes) {
            if (std::all_of(n.second.key.begin(), n.second.key.end(), identity)) n.second.flags |= OSK_PROPN_STILL;
            if (carriers.size() == 1 && *carriers.begin() == n.first) n.second.flags |= OSK_PROPN_WHOLE;
        }
        const auto first = q.shown_at(q.start), last = q.shown_at(q.stop);
        for (const auto &v : q.shown) {
            auto it = nodes.find(v.first);
            if (it == nodes.end()) {
                PropClip::Node n;
                for (auto &k : n.key) k = {0, 0, 0, 0, 0, 0, 1};
                n.flags = OSK_PROPN_STILL;
                it = nodes.emplace(v.first, n).first;
            }
            it->second.flags |= OSK_PROPN_VISIBILITY | (first.at(v.first) ? OSK_PROPN_SHOWN_FIRST : 0u) |
                                (last.at(v.first) ? OSK_PROPN_SHOWN_LAST : 0u);
            f32 when = q.start; // (the last change)
            for (size_t i = 1; i < v.second.size(); i++) if (v.second[i].second != v.second[i - 1].second) when = v.second[i].first;
            if (first.at(v.first) != last.at(v.first) && q.stop > q.start)
                it->second.flags |= (u32)std::max(1L, std::lround(65535.f * std::clamp((when - q.start) / (q.stop - q.start), 0.f, 1.f))) << OSK_PROPN_WHEN;
        }
        for (auto &n : nodes) {
            if ((n.second.flags & OSK_PROPN_STILL) && !(n.second.flags & OSK_PROPN_VISIBILITY)) continue;
            n.second.name = n.first;
            c.nodes.push_back(n.second);
        }
        out.clips.push_back(std::move(c));
    }
    return true;
}

u32 PropClipTables::str(const std::string &s) {
    if (s.empty()) return 0;
    const auto it = at_.emplace(s, (u32)pool_.size());
    if (it.second) {
        pool_.insert(pool_.end(), s.begin(), s.end());
        pool_.push_back(0);
    }
    return it.first->second;
}

void PropClipTables::add(u32 form, const std::string &path, const PropModel &m) {
    if (const auto it = by_path_.find(path); it != by_path_.end()) {
        rows_[form] = it->second;
        return;
    }
    if (m.empty()) return;
    auto put = [&](const void *p, size_t bytes) {
        const size_t at = lists_.size();
        lists_.resize(at + bytes / 4);
        std::memcpy(&lists_[at], p, bytes);
        return (u32)at;
    };
    std::vector<OskRecPropClip> clips;
    for (const PropClip &c : m.clips) {
        OskRecPropClip x{};
        x.name = str(c.name);
        x.seconds = c.seconds;
        x.frequency = c.frequency;
        x.cycle = c.cycle;
        x.nodes = (u32)lists_.size();
        x.node_count = (u32)c.nodes.size();
        for (const PropClip::Node &n : c.nodes) {
            OskRecPropNode y{};
            y.name = str(n.name);
            y.flags = n.flags;
            for (size_t k = 0; k < OSK_PROP_KEYS; k++) std::memcpy(y.key[k], n.key[k].data(), sizeof y.key[k]);
            put(&y, sizeof y);
        }
        x.texts = (u32)lists_.size();
        x.text_count = (u32)c.texts.size();
        for (const auto &t : c.texts) {
            const OskRecPropText y{t.first, str(t.second)};
            put(&y, sizeof y);
        }
        clips.push_back(x);
    }
    OskRecPropModel r{};
    r.flags = m.behavior.empty() ? 0u : (u32)OSK_PROPM_BEHAVIOR;
    r.behavior = str(m.behavior);
    r.clips = (u32)lists_.size();
    r.clip_count = (u32)clips.size();
    if (!clips.empty()) put(clips.data(), clips.size() * sizeof clips[0]);
    by_path_[path] = rows_[form] = r;
}

static size_t up16(size_t v) { return (v + 15) & ~(size_t)15; }

std::vector<u8> PropClipTables::clips() const {
    OskRecTableHeader h{};
    h.magic = OSK_RECORDS_MAGIC;
    h.version = OSK_RECORDS_VERSION;
    h.rec_type = OSK_FOURCC('P', 'C', 'L', 'P');
    h.count = (u32)rows_.size();
    h.row_size = sizeof(OskRecPropModel);
    h.keys_offset = (u32)up16(sizeof h);
    h.rows_offset = (u32)up16(h.keys_offset + rows_.size() * 4);
    h.lists_offset = (u32)up16(h.rows_offset + rows_.size() * sizeof(OskRecPropModel));
    h.lists_count = (u32)lists_.size();
    std::vector<u8> b(up16(h.lists_offset + lists_.size() * 4), 0);
    std::memcpy(b.data(), &h, sizeof h);
    size_t i = 0;
    for (const auto &r : rows_) {
        std::memcpy(&b[h.keys_offset + i * 4], &r.first, 4);
        std::memcpy(&b[h.rows_offset + i * sizeof r.second], &r.second, sizeof r.second);
        i++;
    }
    if (!lists_.empty()) std::memcpy(&b[h.lists_offset], lists_.data(), lists_.size() * 4);
    return b;
}

std::vector<u8> PropClipTables::strings() const {
    OskRecTableHeader h{};
    h.magic = OSK_RECORDS_MAGIC;
    h.version = OSK_RECORDS_VERSION;
    h.rec_type = OSK_FOURCC('P', 'C', 'L', 'S');
    h.count = (u32)pool_.size();
    h.row_size = 1;
    h.rows_offset = (u32)up16(sizeof h);
    std::vector<u8> b(up16(h.rows_offset + pool_.size()), 0);
    std::memcpy(b.data(), &h, sizeof h);
    std::memcpy(&b[h.rows_offset], pool_.data(), pool_.size());
    return b;
}

}  // namespace oska
