// Where the nodes of a NIF stand in it while a sequence plays, by name. Owner: lead.
#pragma once
#include "nif_seq.h"

#include <functional>
#include <set>

namespace oska {
namespace seq {

struct Chain {
    struct Node { std::string parent; M local; bool billboard; };
    std::map<std::string, Node> nodes;

    // `d`: the file, `nif`: parsed from it (its block table is used).
    Chain(const std::vector<u8> &d, const NifFile &nif) {
        const NifBlockTable &t = nif.blocks;
        const File f{d, nif};
        std::set<s32> seen;
        std::function<void(s32, const std::string &, bool)> walk = [&](s32 b, const std::string &parent, bool root) {
            if (!t.valid(b) || t.sizes[(size_t)b] < 4 || !seen.insert(b).second) return;
            const std::string &ty = t.type(b);
            const bool node = ty.find("Node") != std::string::npos;
            if (!node && ty.compare(0, 5, "NiTri") && ty != "BSLODTriShape" && ty.find("ParticleSystem") == std::string::npos) return;
            const u8 *p = f.block(b), *e = f.end(b);
            // NiAVObject: name, extra data, controller, flags, place, turn, scale, collision
            const std::string name = f.str(rd32(p));
            p += 4;
            const u32 extra = rd32(p);
            if (extra > 1024 || e - p < (ptrdiff_t)(4 + extra * 4 + 4 + 4 + 52 + 4)) return;
            p += 4 + extra * 4 + 4 + 4;
            M l{};
            const f32 s = rdf(p + 48);
            for (int i = 0; i < 3; i++) {
                l[(size_t)i * 4 + 3] = rdf(p + i * 4);
                for (int j = 0; j < 3; j++) l[(size_t)(i * 4 + j)] = rdf(p + 12 + (i * 3 + j) * 4) * s;
            }
            p += 52 + 4;
            if (root) l = M{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0}; // (it stands where the game puts it)
            nodes.emplace(name, Node{parent, l, ty == "NiBillboardNode"});
            if (!node || e - p < 4) return;
            const u32 n = rd32(p);
            p += 4;
            for (u32 i = 0; i < n && p + 4 <= e; i++, p += 4) walk((s32)rd32(p), name, false);
        };
        walk(0, "", true);
    }
    // `name` in its parent at time t of q (null: at rest).
    M local(const std::string &name, const Sequence *q, f32 t) const {
        const auto n = nodes.find(name);
        M l = n->second.local;
        const auto k = q ? q->nodes.find(name) : std::map<std::string, Track>::const_iterator();
        if (!q || k == q->nodes.end()) return l;
        const double own = std::sqrt(l[0] * l[0] + l[4] * l[4] + l[8] * l[8]);
        if (own > 1e-9) for (int i = 0; i < 12; i++) if (i % 4 != 3) l[(size_t)i] /= own;
        k->second.at(t, l);
        const double s = k->second.scale_at(t, own);
        for (int i = 0; i < 12; i++) if (i % 4 != 3) l[(size_t)i] *= s;
        return l;
    }
    M world(const std::string &name, const Sequence *q, f32 t) const {
        M w = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
        int guard = 0;
        for (std::string at = name; guard++ < 64;) {
            const auto n = nodes.find(at);
            if (n == nodes.end()) break;
            w = mul(local(at, q, t), w);
            if (n->second.parent.empty()) break;
            at = n->second.parent;
        }
        return w;
    }
    bool shown(const std::string &name, const Sequence &q, f32 t) const {
        const auto on = q.shown_at(t);
        int guard = 0;
        for (std::string at = name; guard++ < 64;) {
            const auto v = on.find(at);
            if (v != on.end() && !v->second) return false;
            const auto n = nodes.find(at);
            if (n == nodes.end() || n->second.parent.empty()) return true;
            at = n->second.parent;
        }
        return true;
    }
    std::string billboard(const std::string &name) const { // the node above it that faces the camera, "" = none
        int guard = 0;
        for (auto n = nodes.find(name); n != nodes.end() && guard++ < 64; n = nodes.find(n->second.parent))
            if (n->second.billboard) return n->first;
        return "";
    }
};

// NifParticleSystem::Clip.place and .seen of every system: where its emitter goes and when it is not shown at all.
inline void psys_places(const std::vector<u8> &d, NifFile &nif) {
    bool any = false;
    for (const NifParticleSystem &ps : nif.psys) any |= !ps.clips.empty();
    if (!any) return;
    const Chain c(d, nif);
    const File f{d, nif};
    for (NifParticleSystem &ps : nif.psys)
        for (NifParticleSystem::Clip &cl : ps.clips) {
            Sequence q;
            std::string why;
            if (!f.sequence(cl.name.c_str(), q, why)) continue;
            const int n = std::min(600, (int)std::ceil((q.stop - q.start) * 30.f) + 1);
            const M rest = c.world(ps.emitter_node, nullptr, 0);
            bool moves = false, hides = false;
            std::vector<std::array<f32, 4>> place;
            std::vector<std::pair<f32, u8>> seen;
            for (int i = 0; i < n; i++) {
                const f32 t = n > 1 ? q.start + (q.stop - q.start) * (f32)i / (f32)(n - 1) : q.start;
                const M w = c.world(ps.emitter_node, &q, t);
                place.push_back({t, (f32)(w[3] - rest[3]), (f32)(w[7] - rest[7]), (f32)(w[11] - rest[11])});
                for (int k = 1; k < 4; k++) moves |= std::fabs(place.back()[(size_t)k]) > 0.05f;
                const u8 on = c.shown(ps.name, q, t);
                hides |= !on;
                if (seen.empty() || seen.back().second != on) seen.emplace_back(t, on);
            }
            if (moves && !ps.emitter_node.empty()) cl.place = place;
            if (hides) cl.seen = seen;
        }
}

}  // namespace seq
}  // namespace oska
