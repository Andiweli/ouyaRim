#include "nif_se.h"

#include "nif.h"
#include "util.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <set>

namespace oska {

namespace {

const char kHead[] = "Gamebryo File Format, Version 20.2.0.7\n";
constexpr size_t kHeadLen = sizeof kHead - 1;
constexpr size_t kStreamAt = kHeadLen + 4 + 1 + 4 + 4;  // version, endian, user version, block count
constexpr u32 SE_STREAM = 100, LE_STREAM = 83;

struct Out {
    std::vector<u8> b;
    template <class T> void put(T v) { const u8 *p = (const u8 *)&v; b.insert(b.end(), p, p + sizeof v); }
    void raw(const u8 *p, size_t n) { b.insert(b.end(), p, p + n); }
    void sized(const std::string &s) { put((u32)s.size()), raw((const u8 *)s.data(), s.size()); }
};

// BSVertexDesc: the vertex' size in 4-byte words in the lowest 4 bits, what it has from bit 44 on.
enum : u32 { VF_POS = 1, VF_UV = 2, VF_UV2 = 4, VF_NORMAL = 8, VF_TANGENT = 16, VF_COLOR = 32, VF_SKIN = 64, VF_LAND = 128, VF_EYE = 256 };
u32 desc_flags(u64 d) { return (u32)(d >> 44) & 0xFFF; }
u32 desc_size(u64 d) { return (u32)(d & 15) * 4; }

struct Verts {
    u32 n = 0;
    std::vector<f32> pos, nrm, tan, bitan, uv, col, weight;
    std::vector<u8> bone;  // 4 a vertex, as in the file
};

f32 unit(u8 b) { return (f32)b / 255.f * 2.f - 1.f; }

void read_verts(const u8 *p, size_t bytes, u64 desc, u32 n, Verts &v) {
    const u32 f = desc_flags(desc), size = desc_size(desc);
    if (!size || bytes < (size_t)n * size) throw ParseError("vertices past the end");
    v.n = n;
    if (f & VF_POS) v.pos.resize(n * 3);
    if (f & VF_UV) v.uv.resize(n * 2);
    if (f & VF_NORMAL) v.nrm.resize(n * 3);
    if ((f & VF_NORMAL) && (f & VF_TANGENT)) v.tan.resize(n * 3), v.bitan.resize(n * 3);
    if (f & VF_COLOR) v.col.resize(n * 4);
    if (f & VF_SKIN) v.weight.resize(n * 4), v.bone.resize(n * 4);
    for (u32 i = 0; i < n; i++) {
        Reader r(p + (size_t)i * size, size);
        f32 bx = 0;
        if (f & VF_POS) {
            r.bytes(&v.pos[i * 3], 12);
            bx = r.f32_();
        }
        if (f & VF_UV) for (int k = 0; k < 2; k++) v.uv[i * 2 + k] = f16_to_f32(r.u16_());
        if (f & VF_UV2) r.skip(4);
        if (f & VF_NORMAL) {
            for (int k = 0; k < 3; k++) v.nrm[i * 3 + k] = unit(r.u8_());
            const f32 by = unit(r.u8_());
            if (f & VF_TANGENT) {
                for (int k = 0; k < 3; k++) v.tan[i * 3 + k] = unit(r.u8_());
                const f32 bz = unit(r.u8_());
                v.bitan[i * 3] = bx, v.bitan[i * 3 + 1] = by, v.bitan[i * 3 + 2] = bz;
            }
        }
        if (f & VF_COLOR) for (int k = 0; k < 4; k++) v.col[i * 4 + k] = (f32)r.u8_() / 255.f;
        if (f & VF_SKIN) {
            for (int k = 0; k < 4; k++) v.weight[i * 4 + k] = f16_to_f32(r.u16_());
            r.bytes(&v.bone[i * 4], 4);
        }
    }
}

struct Part {
    std::vector<u16> bones, vmap, tris;  // tris: numbers of the shape's vertices
    std::vector<f32> weights;
    std::vector<u8> idx;
    u16 nw = 0, tail = 0;
    bool has_faces = false;
};

struct Skin {
    Verts verts;
    std::vector<Part> parts;
};

class Converter {
public:
    explicit Converter(const std::vector<u8> &in) : in_(in) {}

    std::vector<u8> run() {
        head();
        const size_t old = blocks_.size();
        for (size_t i = 0; i < old; i++) {
            const std::string t = types_[type_of_[i]];
            if (t == "BSTriShape" || t == "BSDynamicTriShape" || t == "BSSubIndexTriShape" || t == "BSMeshLODTriShape") shape((s32)i, t);
            else if (t == "NiSkinPartition") partition((s32)i);
            else if (t == "NiParticleSystem" || t == "BSStripParticleSystem" || t == "NiMeshParticleSystem") particles((s32)i);
        }
        for (size_t i = 0; i < old; i++) if (types_[type_of_[i]] == "BSLightingShaderProperty") look((s32)i);  // now it is known which blend
        return write();
    }

private:
    const std::vector<u8> &in_;
    std::vector<std::string> types_;
    std::vector<u16> type_of_;
    std::vector<std::vector<u8>> blocks_;  // rewritten and new ones; empty = as in the file
    std::vector<std::pair<size_t, size_t>> at_;
    Out strings_;
    std::set<s32> blended_;  // shaders of shapes that blend
    size_t export_at_ = 0, export_end_ = 0, foot_ = 0;

    void head() {
        Reader r(in_.data(), in_.size());
        r.seek(kStreamAt - 4);
        const u32 n = r.u32_();
        r.skip(4);
        export_at_ = r.pos();
        for (int i = 0; i < 3; i++) r.skip(r.u8_());
        export_end_ = r.pos();
        const u16 nt = r.u16_();
        for (u16 i = 0; i < nt; i++) {
            const u32 l = r.u32_();
            if (l > 4096) throw ParseError("bad type name");
            types_.push_back(r.str(l));
        }
        r.need((size_t)n * 6);
        for (u32 i = 0; i < n; i++) {
            type_of_.push_back(r.u16_());
            if ((type_of_.back() & 0x7FFF) >= nt) throw ParseError("bad block type");
            type_of_.back() &= 0x7FFF;
        }
        std::vector<u32> size(n);
        for (u32 &s : size) s = r.u32_();
        const u32 ns = r.u32_(), longest = r.u32_();
        strings_.put(ns), strings_.put(longest);
        for (u32 i = 0; i < ns; i++) {
            const u32 l = r.u32_();
            r.need(l);
            // Distant objects: what the later edition also shows as a whole beyond the detailed cells has a shape of its own there.
            std::string s((const char *)r.ptr(), l);
            r.skip(l);
            if (ends_with(s, "-LargeRef")) s.resize(s.size() - 9);
            strings_.sized(s);
        }
        const u32 groups = r.u32_();
        strings_.put(groups);
        r.need((size_t)groups * 4);
        strings_.raw(r.ptr(), (size_t)groups * 4);
        r.skip((size_t)groups * 4);
        size_t o = r.pos();
        for (u32 s : size) {
            if (s > in_.size() - o) throw ParseError("block past the end");
            at_.push_back({o, s});
            o += s;
        }
        foot_ = o;
        blocks_.resize(n);
    }

    // Values of materials the Special Edition changed for its own lighting, back to the 2011 game's. Found by comparing every
    // shape of both editions (osk-editions meshes); no shape of 2011 meets these conditions.
    void look(s32 b) {
        Reader r = block(b);
        r.skip(4);  // kind of shader
        r.skip(4);
        r.skip((size_t)r.u32_() * 4);
        r.skip(4);
        const size_t flags = r.pos();
        const u32 f1 = r.u32_(), f2 = r.u32_();
        r.skip(16);
        const s32 set = r.s32_();
        r.skip(12 + 4 + 4 + 4 + 4);
        const size_t shine = r.pos();
        f32 v[5];  // glossiness, colour, strength
        for (f32 &x : v) x = r.f32_();
        u32 g1 = f1, g2 = f2;
        f32 w[4] = {v[0], v[1], v[2], v[3]};
        // Decals write no depth any more. (The engine switches it off for the blended ones by itself.)
        if ((f1 & (SLSF1_DECAL | SLSF1_DYNAMIC_DECAL)) && !blended_.count(b)) g2 |= SLSF2_ZBUFFER_WRITE;
        if ((f1 & SLSF1_SPECULAR) && is(set, "BSShaderTextureSet")) {
            Reader q = block(set);
            const std::string t = q.u32_() ? norm_texture_path(q.str(q.u32_())) : std::string();
            const auto near_ = [](f32 a, f32 x) { return std::fabs(a - x) < 0.005f; };
            // Ground, dirt cliffs and roads all shine alike; in 2011 most of them did not.
            if (starts_with(t, "textures/landscape/") && !starts_with(t, "textures/landscape/trees/") && v[0] == 30 && v[1] == 1 && v[2] == 1 && v[3] == 1 && v[4] == 1) {
                const auto as = [&](f32 gloss, f32 x, f32 y, f32 z) { w[0] = gloss, w[1] = x, w[2] = y, w[3] = z; };
                if (ends_with(t, "/dirtcliffs01.dds")) as(80, 0.13725f, 0.13725f, 0.13725f);
                else if (ends_with(t, "/dirtcliffsroots01.dds")) as(100, 1, 1, 1);
                else if (ends_with(t, "/road01.dds")) as(80, 0.50588f, 0.60784f, 0.68235f);
                else g1 &= ~(u32)SLSF1_SPECULAR;
            } else if (starts_with(t, "textures/landscape/mountains/mountainslab0") && v[0] > 186 && v[0] < 188 && near_(v[1], 0.373f) && near_(v[4], 1.04f)) g1 &= ~(u32)SLSF1_SPECULAR;
        }
        if (g1 == f1 && g2 == f2 && w[0] == v[0]) return;
        std::vector<u8> &o = blocks_[(size_t)b];
        o.assign(in_.begin() + (ptrdiff_t)at_[(size_t)b].first, in_.begin() + (ptrdiff_t)(at_[(size_t)b].first + at_[(size_t)b].second));
        std::memcpy(o.data() + flags, &g1, 4), std::memcpy(o.data() + flags + 4, &g2, 4);
        std::memcpy(o.data() + shine, w, sizeof w);
    }

    u16 type(const char *name) {
        for (size_t i = 0; i < types_.size(); i++) if (types_[i] == name) return (u16)i;
        types_.push_back(name);
        return (u16)(types_.size() - 1);
    }
    bool is(s32 b, const char *name) const { return b >= 0 && (size_t)b < at_.size() && types_[type_of_[(size_t)b]] == name; }
    Reader block(s32 b) const { return Reader(in_.data() + at_[(size_t)b].first, at_[(size_t)b].second); }
    void done(const Reader &r) const { if (r.left()) throw ParseError(std::to_string(r.left()) + " bytes left over"); }

    // NiObjectNET + NiAVObject: the same in both editions; returns with `r` behind it.
    static void av(Reader &r) {
        r.skip(4);
        r.skip((size_t)r.u32_() * 4);
        r.skip(4 + 4 + 12 + 36 + 4 + 4);
    }

    static void read_skin(Reader r, Skin &s) {
        const u32 np = r.u32_(), bytes = r.u32_(), size = r.u32_();
        const u64 desc = r.u64_();
        if (np > 4096) throw ParseError("bad partition count");
        if (bytes) {
            if (!size || size != desc_size(desc) || bytes % size) throw ParseError("bad vertex size");
            r.need(bytes);
            read_verts(r.ptr(), bytes, desc, bytes / size, s.verts);
            r.skip(bytes);
        }
        for (u32 p = 0; p < np; p++) {
            Part q;
            const u32 nv = r.u16_(), nt = r.u16_(), nb = r.u16_(), ns = r.u16_();
            q.nw = r.u16_();
            for (u32 i = 0; i < nb; i++) q.bones.push_back(r.u16_());
            if (r.u8_()) for (u32 i = 0; i < nv; i++) q.vmap.push_back(r.u16_());
            else for (u32 i = 0; i < nv; i++) q.vmap.push_back((u16)i);
            if (r.u8_()) {
                q.weights.resize((size_t)nv * q.nw);
                r.bytes(q.weights.data(), q.weights.size() * 4);
            }
            std::vector<u16> strip(ns);
            for (u16 &l : strip) l = r.u16_();
            q.has_faces = r.u8_() != 0;
            if (q.has_faces) {
                if (ns) for (u16 l : strip) r.skip((size_t)l * 2);
                else r.skip((size_t)nt * 6);
            }
            if (r.u8_()) {
                q.idx.resize((size_t)nv * q.nw);
                r.bytes(q.idx.data(), q.idx.size());
            }
            q.tail = r.u16_();
            r.skip(8);  // the vertices' description again
            for (u32 i = 0; i < nt * 3; i++) q.tris.push_back(r.u16_());
            s.parts.push_back(std::move(q));
        }
        if (r.left()) throw ParseError("skin partition: bytes left over");
    }

    void partition(s32 b) {
        Skin s;
        read_skin(block(b), s);
        Out o;
        o.put((u32)s.parts.size());
        for (Part &p : s.parts) {
            // the weights and bones from the vertices, where the partition has none of its own
            if ((p.weights.empty() || p.idx.empty()) && !s.verts.weight.empty()) {
                p.nw = 4, p.weights.clear(), p.idx.clear();
                for (u16 v : p.vmap) {
                    if (v >= s.verts.n) throw ParseError("partition: vertex out of range");
                    p.weights.insert(p.weights.end(), &s.verts.weight[v * 4u], &s.verts.weight[v * 4u] + 4);
                    p.idx.insert(p.idx.end(), &s.verts.bone[v * 4u], &s.verts.bone[v * 4u] + 4);
                }
            }
            std::vector<s32> local(65536, -1);
            for (size_t i = 0; i < p.vmap.size(); i++) local[p.vmap[i]] = (s32)i;
            o.put((u16)p.vmap.size()), o.put((u16)(p.tris.size() / 3)), o.put((u16)p.bones.size()), o.put((u16)0), o.put(p.nw);
            for (u16 v : p.bones) o.put(v);
            o.put((u8)1);
            for (u16 v : p.vmap) o.put(v);
            o.put((u8)!p.weights.empty());
            o.raw((const u8 *)p.weights.data(), p.weights.size() * 4);
            o.put((u8)1);
            for (u16 v : p.tris) {
                if (local[v] < 0) throw ParseError("partition: a triangle's vertex is not in it");
                o.put((u16)local[v]);
            }
            o.put((u8)!p.idx.empty());
            o.raw(p.idx.data(), p.idx.size());
            o.put(p.tail);
        }
        blocks_[(size_t)b] = std::move(o.b);
    }

    void shape(s32 b, const std::string &t) {
        Reader r = block(b);
        av(r);
        const size_t av_end = r.pos();
        f32 bound[4];
        r.bytes(bound, 16);
        const s32 skin = r.s32_(), shader = r.s32_(), alpha = r.s32_();
        const u64 desc = r.u64_();
        const u32 nt = r.u16_();
        u32 nv = r.u16_();
        const u32 bytes = r.u32_();
        Verts v;
        std::vector<u16> tris;
        if (bytes) {
            const size_t want = (size_t)nv * desc_size(desc);
            r.need(want);
            read_verts(r.ptr(), want, desc, nv, v);
            r.skip(want);
            tris.resize(nt * 3);
            r.bytes(tris.data(), tris.size() * 2);
        }
        r.skip((size_t)r.u32_() * 2);  // the same shape once more, for particles that start on it
        if (t == "BSDynamicTriShape") {
            const u32 db = r.u32_();
            if (db / 16 < nv) throw ParseError("dynamic shape: too few positions");
            if (v.n != nv && !bytes) v.n = nv;
            v.pos.resize(nv * 3);
            const size_t end = r.pos() + db;
            for (u32 i = 0; i < nv; i++) {
                r.bytes(&v.pos[i * 3], 12);
                const f32 bx = r.f32_();
                if (!v.bitan.empty()) v.bitan[i * 3] = bx;
            }
            r.seek(end);
        }
        std::vector<u8> tail;  // what the 2011 kinds have behind NiTriShape's own fields
        if (t == "BSSubIndexTriShape" || t == "BSMeshLODTriShape") {
            tail.assign(r.ptr(), r.ptr() + r.left());
            r.skip(t == "BSMeshLODTriShape" ? 12 : (size_t)Reader(r).u32_() * 9 + 4);
        }
        done(r);
        // a skinned shape's vertices and triangles are in its skin partition
        if (!bytes && skin >= 0 && (is(skin, "NiSkinInstance") || is(skin, "BSDismemberSkinInstance"))) {
            Reader sr = block(skin);
            sr.s32_();
            const s32 part = sr.s32_();
            if (is(part, "NiSkinPartition")) {
                Skin s;
                read_skin(block(part), s);
                std::vector<f32> pos = std::move(v.pos), bx;
                if (nv && s.verts.n != nv) throw ParseError("skin partition: another count of vertices");
                nv = s.verts.n;  // (the shape itself says none)
                v = std::move(s.verts);
                if (!pos.empty()) {
                    v.pos = std::move(pos);
                    if (!v.bitan.empty()) {  // its x lies beside the positions
                        const u8 *d = in_.data() + at_[(size_t)b].first + at_[(size_t)b].second - (size_t)nv * 16;
                        for (u32 i = 0; i < nv; i++) std::memcpy(&v.bitan[i * 3], d + i * 16 + 12, 4);
                    }
                }
                for (const Part &p : s.parts) tris.insert(tris.end(), p.tris.begin(), p.tris.end());
            }
        }
        if (bound[3] <= 0 && !v.pos.empty()) sphere(v.pos, bound);
        if (is(alpha, "NiAlphaProperty")) {
            Reader a = block(alpha);
            a.skip(4);
            a.skip((size_t)a.u32_() * 4 + 4);
            if (a.u16_() & 1) blended_.insert(shader);
        }
        s32 data = -1;
        if (nv && v.pos.size() == (size_t)nv * 3) {
            data = (s32)blocks_.size();
            blocks_.push_back(tri_data(v, tris, bound));
            type_of_.push_back(type("NiTriShapeData"));
        }
        Out o;
        o.raw(in_.data() + at_[(size_t)b].first, av_end);
        o.put(data), o.put(skin);
        o.put((u32)0), o.put((s32)-1), o.put((u8)0);  // materials, the active one, needs update
        o.put(shader), o.put(alpha);
        o.raw(tail.data(), tail.size());
        blocks_[(size_t)b] = std::move(o.b);
        type_of_[(size_t)b] = type(t == "BSSubIndexTriShape" ? "BSSegmentedTriShape" : t == "BSMeshLODTriShape" ? "BSLODTriShape" : "NiTriShape");
    }

    // Around the middle of the box, as the 2011 game's skinned shapes have it; the Special Edition's have none.
    static void sphere(const std::vector<f32> &pos, f32 b[4]) {
        f32 lo[3] = {pos[0], pos[1], pos[2]}, hi[3] = {pos[0], pos[1], pos[2]}, far = 0;
        for (size_t i = 0; i < pos.size(); i++) lo[i % 3] = std::min(lo[i % 3], pos[i]), hi[i % 3] = std::max(hi[i % 3], pos[i]);
        for (int k = 0; k < 3; k++) b[k] = (lo[k] + hi[k]) / 2;
        for (size_t i = 0; i < pos.size(); i += 3) {
            const f32 x = pos[i] - b[0], y = pos[i + 1] - b[1], z = pos[i + 2] - b[2];
            far = std::max(far, x * x + y * y + z * z);
        }
        b[3] = std::sqrt(far);
    }

    static std::vector<u8> tri_data(const Verts &v, const std::vector<u16> &tris, const f32 bound[4]) {
        Out o;
        auto floats = [&](const std::vector<f32> &f) { o.raw((const u8 *)f.data(), f.size() * 4); };
        o.put((s32)0), o.put((u16)v.n), o.put((u8)0), o.put((u8)0);
        o.put((u8)1), floats(v.pos);
        o.put((u16)((v.uv.empty() ? 0 : 1) | (v.tan.empty() ? 0 : 0x1000)));
        o.put((u32)0);  // material CRC
        o.put((u8)!v.nrm.empty()), floats(v.nrm);
        if (!v.tan.empty()) floats(v.tan), floats(v.bitan);
        for (int k = 0; k < 4; k++) o.put(bound[k]);
        o.put((u8)!v.col.empty()), floats(v.col);
        floats(v.uv);
        o.put((u16)0x4000), o.put((s32)-1);  // static, no additional data
        const size_t n = tris.size() / 3;
        if (n > 65535) throw ParseError("too many triangles");
        o.put((u16)n), o.put((u32)(n * 3)), o.put((u8)(n != 0));
        o.raw((const u8 *)tris.data(), tris.size() * 2);
        o.put((u16)0);  // match groups
        return std::move(o.b);
    }

    void particles(s32 b) {
        Reader r = block(b);
        av(r);
        Out o;
        o.raw(in_.data() + at_[(size_t)b].first, r.pos());
        r.skip(16);  // bounding sphere
        const s32 skin = r.s32_(), shader = r.s32_(), alpha = r.s32_();
        r.skip(8);  // vertex description
        const u64 near_far = r.u64_();
        const s32 data = r.s32_();
        o.put(data), o.put(skin);
        o.put((u32)0), o.put((s32)-1), o.put((u8)0);
        o.put(shader), o.put(alpha), o.put(near_far);
        o.raw(r.ptr(), r.left());  // world space, modifiers
        blocks_[(size_t)b] = std::move(o.b);
    }

    std::vector<u8> write() const {
        Out o;
        o.b.reserve(in_.size() * 2);
        o.raw(in_.data(), kStreamAt - 4);
        o.put((u32)blocks_.size()), o.put(LE_STREAM);
        o.raw(in_.data() + export_at_, export_end_ - export_at_);
        o.put((u16)types_.size());
        for (const std::string &t : types_) o.sized(t);
        for (u16 t : type_of_) o.put(t);
        for (size_t i = 0; i < blocks_.size(); i++) o.put((u32)(blocks_[i].empty() && i < at_.size() ? at_[i].second : blocks_[i].size()));
        o.raw(strings_.b.data(), strings_.b.size());
        for (size_t i = 0; i < blocks_.size(); i++) {
            if (blocks_[i].empty() && i < at_.size()) o.raw(in_.data() + at_[i].first, at_[i].second);
            else o.raw(blocks_[i].data(), blocks_[i].size());
        }
        o.raw(in_.data() + foot_, in_.size() - foot_);
        return std::move(o.b);
    }
};

}  // namespace

bool nif_is_se(const u8 *d, size_t n) {
    if (n < kStreamAt + 4 || std::memcmp(d, kHead, kHeadLen)) return false;
    u32 user, stream;
    std::memcpy(&user, d + kHeadLen + 5, 4);
    std::memcpy(&stream, d + kStreamAt, 4);
    return d[kHeadLen + 4] == 1 && user == 12 && stream == SE_STREAM;
}

bool nif_from_se(const std::vector<u8> &in, std::vector<u8> &out, std::string &err) {
    try {
        std::vector<u8> r = Converter(in).run();
        out = std::move(r);
        return true;
    } catch (const std::exception &e) {
        err = std::string("Special Edition model: ") + e.what();
        return false;
    }
}

}  // namespace oska
