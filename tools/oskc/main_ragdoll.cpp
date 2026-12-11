// osk-ragdoll: the ragdolls of the actor skeletons (osk/ragdoll.h) from their skeleton .nif files.
//
//   osk-ragdoll [--data SKYRIM_DATA_DIR] --out ragdoll.osk
#include "bsa.h"
#include "nif.h"
#include "texture_driver.h"
#include "util.h"

#include <common/pak_writer.h>
#include <osk/anim_sets.h>
#include <osk/hash.h>
#include <osk/pak.h>
#include <osk/ragdoll.h>

#include "anim_format_inc.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>

using namespace oska;

namespace {

constexpr f32 kUnit = 69.99125f; // havok metres -> game units

struct Body {
    std::string name;
    OskRagdollBody d;
    s32 block, parent_block = -1;
};

void vec(Reader &r, f32 *o, f32 k) {
    for (int i = 0; i < 3; i++) o[i] = r.f32_() * k;
    r.f32_();
}

// The skeleton's bodies, unordered; what could not be read goes to `odd`.
std::vector<Body> read_bodies(const NifFile &nif, const std::vector<u8> &d, std::map<std::string, u32> &odd) {
    const NifBlockTable &bt = nif.blocks;
    auto block = [&](s32 b) { return Reader(d.data() + bt.offs[(size_t)b], bt.sizes[(size_t)b]); };
    std::vector<Body> out;
    std::map<s32, size_t> of;
    for (const NifCollisionRef &c : nif.collisions) {
        if (!bt.valid(c.block) || bt.type(c.block) != "bhkBlendCollisionObject") continue;
        Reader r = block(c.block);
        r.s32_(), r.u16_();
        const s32 bb = r.s32_();
        if (!bt.valid(bb) || bt.type(bb).compare(0, 12, "bhkRigidBody") || of.count(bb)) continue;
        Reader b = block(bb);
        if (b.size() < 250) { odd["short body"]++; continue; }
        Body o;
        std::memset(&o.d, 0, sizeof o.d);
        o.name = c.owner_name;
        o.block = bb;
        o.d.bone = osk_anim_name_hash(c.owner_name.c_str());
        o.d.parent = -1;
        s32 sh = b.s32_();
        b.seek(164);
        vec(b, o.d.com, kUnit);
        o.d.mass = b.f32_();
        while (bt.valid(sh) && (bt.type(sh) == "bhkTransformShape" || bt.type(sh) == "bhkConvexTransformShape" || bt.type(sh) == "bhkListShape")) {
            odd[bt.type(sh)]++;
            Reader s = block(sh);
            if (bt.type(sh) == "bhkListShape" && !s.u32_()) { sh = -1; break; }
            sh = s.s32_();
        }
        if (!bt.valid(sh)) { odd["no shape"]++; continue; }
        Reader s = block(sh);
        if (bt.type(sh) == "bhkCapsuleShape") {
            s.u32_();
            o.d.radius = s.f32_() * kUnit;
            s.skip(8);
            vec(s, o.d.a, kUnit);
            vec(s, o.d.b, kUnit);
        } else if (bt.type(sh) == "bhkSphereShape") {
            s.u32_();
            o.d.radius = s.f32_() * kUnit;
        } else if (bt.type(sh) == "bhkBoxShape" || bt.type(sh) == "bhkConvexVerticesShape") {
            f32 lo[3] = {1e9f, 1e9f, 1e9f}, hi[3] = {-1e9f, -1e9f, -1e9f};
            s.u32_(), s.f32_();
            if (bt.type(sh) == "bhkBoxShape") {
                s.skip(8);
                f32 h[3];
                vec(s, h, kUnit);
                for (int k = 0; k < 3; k++) lo[k] = -h[k], hi[k] = h[k];
            } else {
                s.skip(24);
                for (u32 n = s.u32_(); n; n--) {
                    f32 v[3];
                    vec(s, v, kUnit);
                    for (int k = 0; k < 3; k++) lo[k] = std::min(lo[k], v[k]), hi[k] = std::max(hi[k], v[k]);
                }
            }
            int l = 0;
            for (int k = 1; k < 3; k++) if (hi[k] - lo[k] > hi[l] - lo[l]) l = k;
            f32 rad = 1e9f;
            for (int k = 0; k < 3; k++) if (k != l) rad = std::min(rad, (hi[k] - lo[k]) * 0.5f);
            for (int k = 0; k < 3; k++) o.d.a[k] = o.d.b[k] = (lo[k] + hi[k]) * 0.5f;
            const f32 half = std::max(0.f, (hi[l] - lo[l]) * 0.5f - rad);
            o.d.a[l] -= half, o.d.b[l] += half;
            o.d.radius = rad;
        } else {
            odd[bt.type(sh)]++;
            continue;
        }
        if (!(o.d.mass > 0.f)) o.d.mass = 1.f;
        of[bb] = out.size();
        out.push_back(o);
    }
    for (size_t i = 0; i < bt.type_of.size(); i++) {
        std::string t = bt.type((s32)i);
        if (t.compare(0, 3, "bhk") || t.find("Constraint") == std::string::npos) continue;
        Reader r = block((s32)i);
        r.u32_();
        const s32 ea = r.s32_(), eb = r.s32_();
        r.u32_();
        if (t == "bhkMalleableConstraint") {
            static const char *const kinds[] = {"bhkBallAndSocketConstraint", "bhkHingeConstraint", "bhkLimitedHingeConstraint", "", "", "", "", "bhkRagdollConstraint"};
            const u32 k = r.u32_();
            t = k < 8 ? kinds[k] : "";
            r.skip(16);
        }
        if (!of.count(ea) || !of.count(eb)) { odd["loose joint"]++; continue; }
        Body &c = out[of[ea]];
        if (c.parent_block >= 0) { odd["second joint"]++; continue; }
        f32 v[8][3];
        if (t == "bhkRagdollConstraint") {
            for (auto &x : v) vec(r, x, 1.f);
            std::memcpy(c.d.axis_child, v[0], 12), std::memcpy(c.d.perp_child, v[1], 12);
            std::memcpy(c.d.axis_parent, v[4], 12), std::memcpy(c.d.perp_parent, v[5], 12);
            for (int k = 0; k < 3; k++) c.d.joint_child[k] = v[3][k] * kUnit, c.d.joint_parent[k] = v[7][k] * kUnit;
            for (f32 &l : c.d.limit) l = r.f32_();
            c.d.joint = OSK_RAGJ_LIMITED;
        } else if (t == "bhkLimitedHingeConstraint") {
            for (auto &x : v) vec(r, x, 1.f);
            std::memcpy(c.d.axis_child, v[0], 12), std::memcpy(c.d.perp_child, v[1], 12);
            std::memcpy(c.d.axis_parent, v[4], 12), std::memcpy(c.d.perp_parent, v[5], 12);
            for (int k = 0; k < 3; k++) c.d.joint_child[k] = v[3][k] * kUnit, c.d.joint_parent[k] = v[7][k] * kUnit;
            c.d.limit[0] = r.f32_(), c.d.limit[1] = r.f32_();
            c.d.joint = OSK_RAGJ_HINGE;
        } else if (t == "bhkBallAndSocketConstraint") {
            vec(r, c.d.joint_child, kUnit);
            vec(r, c.d.joint_parent, kUnit);
            c.d.joint = OSK_RAGJ_BALL;
        } else {
            odd[t]++;
            continue;
        }
        c.parent_block = eb;
    }
    return out;
}

// Parents first, one root (the one with the most bodies under it); the rest is left out.
std::vector<Body> ordered(const std::vector<Body> &in) {
    std::vector<Body> best;
    for (const Body &root : in) {
        if (root.parent_block >= 0) continue;
        std::vector<Body> o{root};
        for (size_t i = 0; i < o.size() && o.size() <= in.size(); i++)
            for (const Body &b : in)
                if (b.parent_block == o[i].block) o.push_back(b), o.back().d.parent = (s16)i;
        if (o.size() > best.size()) best = o;
    }
    return best;
}

} // namespace

int main(int argc, char **argv) {
    std::string data = default_skyrim_data_dir(), out, err;
    for (int i = 1; i < argc; i++) {
        const std::string a = argv[i];
        if (a == "--data" && i + 1 < argc) data = argv[++i];
        else if (a == "--out" && i + 1 < argc) out = argv[++i];
        else { std::fprintf(stderr, "usage: osk-ragdoll [--data DIR] --out ragdoll.osk\n"); return 2; }
    }
    if (out.empty()) { std::fprintf(stderr, "usage: osk-ragdoll [--data DIR] --out ragdoll.osk\n"); return 2; }
    BsaSet set;
    if (!set.open_data_dir(data, {"Meshes"}, &err)) { std::fprintf(stderr, "error: %s\n", err.c_str()); return 1; }
    std::map<u64, std::vector<OskRagdollBody>> defs;
    for (const OskAnimSetDesc &a : kOskAnimSets) {
        std::string hkx = a.skeleton, nif_path = a.ext_nif ? a.ext_nif : hkx.substr(0, hkx.size() - 4) + ".nif";
        std::vector<u8> d;
        NifFile nif;
        NifParseOptions po;
        po.collision = true;
        std::map<std::string, u32> odd;
        if (!set.extract(nif_path, d, &err) || !nif_parse(d.data(), d.size(), po, nif, err)) { std::printf("%s: %s\n", nif_path.c_str(), err.c_str()); continue; }
        std::vector<Body> b;
        try {
            b = ordered(read_bodies(nif, d, odd));
        } catch (const ParseError &e) {
            std::printf("%s: %s\n", nif_path.c_str(), e.what());
            continue;
        }
        std::printf("%-70s %zu bodies", nif_path.c_str(), b.size());
        for (const auto &o : odd) std::printf(", %s x%u", o.first.c_str(), o.second);
        std::printf("\n");
        if (b.size() < 2 || b.size() > OSK_RAGDOLL_MAX_BODIES) continue;
        std::vector<OskRagdollBody> &v = defs[osk_path_key(hkx.c_str())];
        for (const Body &x : b) v.push_back(x.d);
    }
    OskRagdollHeader h{OSK_RAGDOLL_MAGIC, OSK_RAGDOLL_VERSION, (u32)defs.size(), 0};
    std::vector<OskRagdollDef> dd;
    std::vector<OskRagdollBody> bb;
    for (const auto &p : defs) {
        dd.push_back({p.first, (u32)bb.size(), (u32)p.second.size()});
        bb.insert(bb.end(), p.second.begin(), p.second.end());
    }
    h.body_count = (u32)bb.size();
    std::vector<u8> pl((const u8 *)&h, (const u8 *)&h + sizeof h);
    pl.insert(pl.end(), (const u8 *)dd.data(), (const u8 *)(dd.data() + dd.size()));
    pl.insert(pl.end(), (const u8 *)bb.data(), (const u8 *)(bb.data() + bb.size()));
    osk::PakWriter pw;
    if (!pw.open(out) || !pw.add(osk_path_key(OSK_RAGDOLL_KEY_PATH), OSK_ASSET_RAW, pl.data(), pl.size(), OSK_RAGDOLL_KEY_PATH) || !pw.finish()) {
        std::fprintf(stderr, "error: cannot write %s\n", out.c_str());
        return 1;
    }
    std::printf("wrote %s: %zu skeletons, %zu bodies, %zu B\n", out.c_str(), dd.size(), bb.size(), pl.size());
    return 0;
}
