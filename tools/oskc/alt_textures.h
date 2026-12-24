// "Alternate textures" subrecords (MODS of a base record, MO2S .. MO5S of ARMO / ARMA) as rows of a mesh_variants.h list.
#pragma once
#include "esm_reader.h"
#include "mesh_variants.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace oskv {

struct AltTexture {
    std::string shape;
    u32 index = 0;
    std::string slot[8]; // BSShaderTextureSet slots
    std::string row() const {
        std::string r = shape + "\t" + std::to_string(index) + "\t";
        for (int k = 0; k < 8; k++) r += slot[k] + (k < 7 ? "|" : "");
        return r;
    }
};

inline std::vector<AltTexture> alt_textures(const osk::esm::LoadOrder &lo, const osk::esm::Record &r, const osk::esm::Subrecord *s) {
    namespace esm = osk::esm;
    static const int kSlot[8] = {0, 1, 5, 2, 3, 4, 6, 7}; // TXST TX00..TX07 -> slot
    auto rd32 = [](const u8 *p) { u32 v; std::memcpy(&v, p, 4); return v; };
    std::vector<AltTexture> out;
    if (!s || s->size < 4) return out;
    const u8 *p = s->data, *e = s->data + s->size;
    const u32 n = rd32(p);
    p += 4;
    esm::RecordData td;
    for (u32 i = 0; i < n && p + 4 <= e; i++) {
        const u32 nl = rd32(p);
        p += 4;
        if (nl > (size_t)(e - p) || (size_t)(e - p) - nl < 8) break;
        AltTexture a;
        a.shape.assign((const char *)p, nl);
        while (!a.shape.empty() && a.shape.back() == 0) a.shape.pop_back();
        p += nl;
        const u32 txst = lo.resolve(r.plugin, rd32(p));
        a.index = rd32(p + 4);
        p += 8;
        const esm::Record *tr = lo.winner(txst);
        if (!tr || tr->type != esm::tag("TXST") || !lo.read(*tr, td)) continue;
        for (int k = 0; k < 8; k++) {
            const char tg[5] = {'T', 'X', '0', (char)('0' + k), 0};
            const std::string tp = td.zstring(esm::tag(tg));
            if (!tp.empty()) a.slot[kSlot[k]] = esm::normalize_asset_path(tp, "textures/");
        }
        out.push_back(std::move(a));
    }
    return out;
}

inline u32 rows_hash(const std::vector<std::string> &sorted) {
    u32 h = 2166136261u;
    for (const auto &x : sorted) for (unsigned char ch : x + "\n") h = (h ^ ch) * 16777619u;
    return h;
}

// What is worn: "<x>@<hash8>.nif", and "<x>@<hash8>_1.nif" for "<x>_1.nif", so that the rule for thin and heavy people
// (_0 / _1) finds the other one. "" when the subrecord swaps nothing.
inline std::string worn_variant(const std::string &model, const std::vector<AltTexture> &alts) {
    if (alts.empty() || model.size() < 5 || model.compare(model.size() - 4, 4, ".nif") != 0) return "";
    std::vector<std::string> rows;
    for (const AltTexture &a : alts) rows.push_back(a.row());
    std::sort(rows.begin(), rows.end());
    const size_t n = model.size(), end = n > 6 && (model.compare(n - 6, 6, "_0.nif") == 0 || model.compare(n - 6, 6, "_1.nif") == 0) ? 6 : 4;
    char h[12];
    std::snprintf(h, sizeof h, "@%08x", rows_hash(rows));
    return model.substr(0, n - end) + h + model.substr(n - end);
}

} // namespace oskv
