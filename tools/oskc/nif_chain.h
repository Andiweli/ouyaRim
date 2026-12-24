// Where the nodes of a NIF stand in it while a sequence plays, by name. Owner: lead.
#pragma once
#include "nif_seq.h"

#include <functional>
#include <set>

namespace oska {
namespace seq {

struct Chain {
    struct Node { std::string parent; M local; bool billboard; s32 body; }; // body: its loose rigid body's block, -1 = none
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
            const s32 body = root || !node ? -1 : loose(f, (s32)rd32(p + 52));
            p += 52 + 4;
            if (root) l = M{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0}; // (it stands where the game puts it)
            nodes.emplace(name, Node{parent, l, ty == "NiBillboardNode", body});
            if (!node || e - p < 4) return;
            const u32 n = rd32(p);
            p += 4;
            for (u32 i = 0; i < n && p + 4 <= e; i++, p += 4) walk((s32)rd32(p), name, false);
        };
        walk(0, "", true);
    }
    // The rigid body of a collision object when it is debris that goes where it is thrown (layers 19, 20; an explosion's also 4), else -1.
    static s32 loose(const File &f, s32 collision) {
        const NifBlockTable &t = f.nif.blocks;
        if (!t.valid(collision) || t.type(collision) != "bhkCollisionObject" || t.sizes[(size_t)collision] < 10) return -1;
        const s32 b = (s32)rd32(f.block(collision) + 6);
        if (!t.valid(b) || t.type(b).compare(0, 12, "bhkRigidBody") || t.sizes[(size_t)b] < 212) return -1;
        const u8 layer = f.block(b)[4];
        Sequence area;
        std::string no;
        return (layer == 19 || layer == 20 || (layer == 4 && f.sequence("SpecialIdle_AreaEffect", area, no))) && rdf(f.block(b) + 45 * 4) > 0.f ? b : -1;
    }
    // The ball `name` rides on, numbered by `known` (their blocks).
    NifBall ball(const File &f, const std::string &name, std::vector<s32> &known) const {
        NifBall r;
        int guard = 0;
        for (auto n = nodes.find(name); n != nodes.end() && guard++ < 64; n = nodes.find(n->second.parent)) {
            const s32 b = n->second.body;
            if (b < 0) continue;
            const u8 *p = f.block(b);
            const s32 sh = (s32)rd32(p);
            const f32 kUnits = 69.99125f; // a metre
            if (!f.nif.blocks.valid(sh) || f.nif.blocks.sizes[(size_t)sh] < 8) return r;
            const u8 *q = f.block(sh), *e = f.end(sh);
            r.radius = rdf(q + 4) * kUnits;
            if (f.nif.blocks.type(sh) == "bhkConvexVerticesShape" && e - q >= 36) { // (its farthest corner)
                f32 far2 = 0.f;
                const u32 nv = rd32(q + 32);
                for (u32 i = 0; i < nv && q + 36 + i * 16 + 12 <= e; i++) {
                    const f32 x = rdf(q + 36 + i * 16), y = rdf(q + 40 + i * 16), z = rdf(q + 44 + i * 16);
                    far2 = std::max(far2, x * x + y * y + z * z);
                }
                r.radius += std::sqrt(far2) * kUnits;
            } else if (f.nif.blocks.type(sh) == "bhkBoxShape" && e - q >= 28) { // (shards: its middle side, or they would hover)
                f32 half[3] = {rdf(q + 16), rdf(q + 20), rdf(q + 24)};
                std::sort(half, half + 3);
                r.radius += half[1] * kUnits;
            } else if (f.nif.blocks.type(sh) != "bhkSphereShape") return r;
            size_t k = 0;
            while (k < known.size() && known[k] != b) k++;
            if (k == known.size()) known.push_back(b);
            const M w = world(n->first, nullptr, 0);
            for (int i = 0; i < 3; i++) r.at[i] = (f32)w[(size_t)i * 4 + 3];
            r.mass = rdf(p + 45 * 4), r.lin_damp = rdf(p + 46 * 4), r.ang_damp = rdf(p + 47 * 4);
            r.friction = rdf(p + 50 * 4), r.restitution = rdf(p + 52 * 4);
            r.number = (int)k;
            return r;
        }
        return r;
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

// NifGeom.ball of every shape.
inline void geom_balls(const std::vector<u8> &d, NifFile &nif) {
    const File f{d, nif};
    const Chain c(d, nif);
    std::vector<s32> balls;
    for (NifGeom &g : nif.geoms) g.ball = c.ball(f, g.parent_name, balls);
}

// NifParticleSystem::Clip.place and .seen of every system: where its emitter goes and when it is not shown at all. The same
// of every add-on node (NifValueNode.clips: only the sequences that do something to it).
inline void psys_places(const std::vector<u8> &d, NifFile &nif) {
    const File f{d, nif};
    std::vector<std::string> names; // of the model's sequences
    for (size_t b = 0; !nif.value_nodes.empty() && b < nif.blocks.sizes.size(); b++)
        if (f.is_sequence(b)) names.push_back(f.sequence_name(b));
    Sequence area;
    std::string no;
    if (f.sequence("SpecialIdle_AreaEffect", area, no)) nif.area_effect_s = (f32)area.stop;
    bool any = !nif.value_nodes.empty();
    for (const NifParticleSystem &ps : nif.psys) any |= !ps.clips.empty();
    if (!any) return;
    const Chain c(d, nif);
    auto follow = [&](NifParticleSystem::Clip &cl, const std::string &node, const std::string &drawn) {
        Sequence q;
        std::string why;
        if (!f.sequence(cl.name.c_str(), q, why)) return;
        const int n = std::min(600, (int)std::ceil((q.stop - q.start) * 30.f) + 1);
        const M rest = c.world(node, nullptr, 0);
        bool moves = false, hides = false;
        std::vector<std::array<f32, 13>> place;
        const double grown = rest[0] * rest[0] + rest[4] * rest[4] + rest[8] * rest[8];
        const M back = grown > 1e-9 ? inverse(rest) : M{1, 0, 0, -rest[3], 0, 1, 0, -rest[7], 0, 0, 1, -rest[11]};
        std::vector<std::pair<f32, u8>> seen;
        for (int i = 0; i < n; i++) {
            const f32 t = n > 1 ? q.start + (q.stop - q.start) * (f32)i / (f32)(n - 1) : q.start;
            const M w = c.world(node, &q, t);
            const M by = grown > 1e-9 ? mul(w, back) : M{1, 0, 0, w[3] - rest[3], 0, 1, 0, w[7] - rest[7], 0, 0, 1, w[11] - rest[11]};
            std::array<f32, 13> at{t};
            for (int k = 0; k < 12; k++) {
                at[(size_t)k + 1] = (f32)by[(size_t)k];
                moves |= k % 4 == 3 ? std::fabs(w[(size_t)k] - rest[(size_t)k]) > 0.05 : std::fabs(by[(size_t)k] - (k % 5 ? 0. : 1.)) > 0.01;
            }
            place.push_back(at);
            const u8 on = c.shown(drawn, q, t);
            hides |= !on;
            if (seen.empty() || seen.back().second != on) seen.emplace_back(t, on);
        }
        cl.seq_cycle = std::min<u32>(q.cycle, 2), cl.seq_frequency = q.frequency > 0.f ? q.frequency : 1.f, cl.seq_start = q.start, cl.seq_stop = q.stop;
        if (moves && !node.empty()) cl.place = place;
        if (hides) cl.seen = seen;
    };
    for (NifParticleSystem &ps : nif.psys)
        for (NifParticleSystem::Clip &cl : ps.clips) follow(cl, ps.emitter_node, ps.name);
    std::vector<s32> balls;
    for (NifParticleSystem &ps : nif.psys) ps.ball = c.ball(f, ps.emitter_node, balls);
    for (NifValueNode &vn : nif.value_nodes) vn.ball = c.ball(f, vn.name, balls);
    for (NifValueNode &vn : nif.value_nodes)
        for (const std::string &name : names) {
            NifParticleSystem::Clip cl;
            cl.name = name;
            follow(cl, vn.name, vn.name);
            if (!cl.place.empty() || !cl.seen.empty()) vn.clips.push_back(std::move(cl));
        }
}

}  // namespace seq
}  // namespace oska
