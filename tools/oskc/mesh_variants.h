// Texture-swapped model variants (base record MODS "alternate textures" -> TXST): e.g. RockPileS01FieldGrass01WR is
// rockpiles01.nif with its dirt skirt in field grass, RockPileM02Snow the same in snow. 1583 (model, swap) pairs in
// Skyrim.esm, 28500 placed refs. A variant is a separate mesh path, "<model>@<hash8>.nif", listed in mesh_variants.txt:
//   <base form id hex> TAB <variant path> TAB <model path> TAB <shape name> TAB <3d index> TAB <slot0|slot1|...|slot7>
// A water activator (ACTI WNAM, e.g. Whiterun's channels) names its WATR type the same way: shape "#water", slot0 = the
// WATR form id in hex; osk-mesh writes it into the model's water materials (OskMaterial.env_mask_key).
// one line per swapped shape; slots are BSShaderTextureSet slots, empty = the model's own texture (slots 0 and 1) / none.
// Written by `osk-world --mesh-variants OUT`; read by osk-world (OSK_MESH_VARIANTS or <out dir>/mesh_variants.txt) and
// osk-mesh (--variants). Header-only.
#pragma once
#include <osk/types.h>

#include <cstdio>
#include <cstdlib>
#include <string>
#include <unordered_map>
#include <vector>

namespace oskv {

constexpr const char *kWaterShape = "#water";

struct TexSwap {
    std::string shape;
    u32 index = 0;
    std::string tex[8];
};
struct Variant {
    std::string model;
    std::vector<TexSwap> swaps;
    u32 water = 0; // WATR form id, 0 = none
};
struct Variants {
    std::unordered_map<u32, std::string> by_base;        // base form id -> variant path
    std::unordered_map<std::string, Variant> by_path;    // variant path -> model + swaps

    bool load(const std::string &file) {
        FILE *f = std::fopen(file.c_str(), "rb");
        if (!f) return false;
        char line[4096];
        std::unordered_map<std::string, u32> owner; // the form whose lines define the variant
        while (std::fgets(line, sizeof line, f)) {
            std::string l(line);
            while (!l.empty() && (l.back() == '\n' || l.back() == '\r')) l.pop_back();
            std::vector<std::string> c;
            size_t p = 0;
            for (;;) {
                size_t t = l.find('\t', p);
                c.push_back(l.substr(p, t == std::string::npos ? std::string::npos : t - p));
                if (t == std::string::npos) break;
                p = t + 1;
            }
            if (c.size() != 6) continue;
            u32 form = (u32)std::strtoul(c[0].c_str(), nullptr, 16);
            by_base[form] = c[1];
            auto o = owner.emplace(c[1], form);
            if (!o.second && o.first->second != form) continue;
            Variant &v = by_path[c[1]];
            v.model = c[2];
            TexSwap s;
            s.shape = c[3];
            s.index = (u32)std::strtoul(c[4].c_str(), nullptr, 10);
            size_t q = 0;
            for (int k = 0; k < 8; k++) {
                size_t t = c[5].find('|', q);
                s.tex[k] = c[5].substr(q, t == std::string::npos ? std::string::npos : t - q);
                if (t == std::string::npos) break;
                q = t + 1;
            }
            if (s.shape == kWaterShape) v.water = (u32)std::strtoul(s.tex[0].c_str(), nullptr, 16);
            else v.swaps.push_back(s);
        }
        std::fclose(f);
        return true;
    }
};

// "<x>@<hash8>.nif" -> "<x>.nif", "<x>@<hash8>_1.nif" -> "<x>_1.nif" (any other path unchanged)
inline std::string model_of(const std::string &p) {
    size_t n = p.size();
    if (n > 13 && p[n - 13] == '@' && p.compare(n - 4, 4, ".nif") == 0) return p.substr(0, n - 13) + ".nif";
    if (n > 15 && p[n - 15] == '@' && p[n - 6] == '_' && p.compare(n - 4, 4, ".nif") == 0) return p.substr(0, n - 15) + p.substr(n - 6);
    return p;
}

} // namespace oskv
