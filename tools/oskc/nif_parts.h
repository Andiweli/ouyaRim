// The parts of an effect that hangs on several bones (NiStringsExtraData "AttachT" = MultiTechnique): each of its nodes with an
// "AttachT" of its own, NamedNode&BONE, goes to that bone, and its place in the file is of no account (Skyrim puts the bone's in
// its stead; FXIceWraithMultiParticles is laid out side by side). Such a part is a model of its own here: "PATH.nif@0", "@1" ..
#pragma once
#include "bsa.h"
#include "nif.h"

#include <cstring>
#include <string>
#include <vector>

namespace oska {

struct NifPart { s32 block; std::string bone; };

inline std::string attach_of(const std::vector<u8> &d, const NifBlockTable &b, s32 node) { // "" = none
    const u8 *p = d.data() + b.offs[(size_t)node], *e = p + b.sizes[(size_t)node];
    u32 n = 0;
    if (e - p < 8) return "";
    std::memcpy(&n, p + 4, 4);
    if (n > 64 || (size_t)(e - p) < 8 + 4 * (size_t)n) return "";
    for (u32 i = 0; i < n; i++) {
        s32 x;
        std::memcpy(&x, p + 8 + 4 * i, 4);
        if (!b.valid(x) || b.type(x) != "NiStringsExtraData" || b.sizes[(size_t)x] < 12) continue;
        const u8 *q = d.data() + b.offs[(size_t)x];
        u32 name, count, len;
        std::memcpy(&name, q, 4), std::memcpy(&count, q + 4, 4), std::memcpy(&len, q + 8, 4);
        if (name >= b.strings.size() || b.strings[name] != "AttachT" || !count || len > b.sizes[(size_t)x] - 12) continue;
        return std::string((const char *)q + 12, len);
    }
    return "";
}
inline bool is_node(const NifBlockTable &b, s32 i) { return b.valid(i) && b.type(i).find("Node") != std::string::npos; }

inline std::vector<NifPart> nif_parts(const std::vector<u8> &d, const NifBlockTable &b) {
    std::vector<NifPart> r;
    if (b.roots.empty() || !is_node(b, b.roots[0]) || attach_of(d, b, b.roots[0]) != "MultiTechnique") return r;
    for (s32 i = 0; i < (s32)b.type_of.size(); i++) {
        const std::string a = is_node(b, i) ? attach_of(d, b, i) : std::string();
        if (!a.compare(0, 10, "NamedNode&") && a.size() > 10) r.push_back({i, a.substr(10)});
    }
    return r;
}

// "PATH.nif@3" -> PATH.nif and 3; -1: a whole model
inline int split_part(std::string &path) {
    const size_t at = path.rfind(".nif@");
    if (at == std::string::npos) return -1;
    const int k = std::atoi(path.c_str() + at + 5);
    path.resize(at + 4);
    return k;
}

// Leaves of the file that part alone: the root's only child, where the root is.
inline bool take_part(std::vector<u8> &d, int k, std::string *err) {
    NifFile f;
    std::string why;
    if (!nif_parse(d.data(), d.size(), f, why)) { if (err) *err = why; return false; }
    const std::vector<NifPart> parts = nif_parts(d, f.blocks);
    if (k < 0 || (size_t)k >= parts.size()) { if (err) *err = "no such part"; return false; }
    auto place = [&](s32 node) { // -> its transform: 12 B translation, 36 B rotation, 4 B scale
        u8 *p = d.data() + f.blocks.offs[(size_t)node];
        u32 n;
        std::memcpy(&n, p + 4, 4);
        return p + 8 + 4 * (size_t)n + 4 + 4; // name, extra data, controller, flags
    };
    static const f32 kRest[13] = {0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 1, 1};
    std::memcpy(place(parts[(size_t)k].block), kRest, sizeof kRest);
    u8 *p = place(f.blocks.roots[0]) + sizeof kRest + 4; // (collision)
    u32 n;
    std::memcpy(&n, p, 4);
    if (!n || n > 4096) { if (err) *err = "no children"; return false; }
    for (u32 i = 0; i < n; i++) {
        const s32 c = i ? -1 : parts[(size_t)k].block;
        std::memcpy(p + 4 + 4 * i, &c, 4);
    }
    return true;
}

inline bool find_model(const BsaSet &set, std::string path) { return split_part(path), set.find(path); }
inline bool extract_model(const BsaSet &set, std::string path, std::vector<u8> &d, std::string *err) {
    const int k = split_part(path);
    return set.extract(path, d, err) && (k < 0 || take_part(d, k, err));
}

} // namespace oska
