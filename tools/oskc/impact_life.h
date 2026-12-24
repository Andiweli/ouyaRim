// How long Skyrim shows the model of an impact (IPCT MODL). TESV.exe 0x5f00f0 (BSTempEffectParticle; every impact is made with its
// flag 4): not the record's own time but the longest stop - start of the controllers on the model's nodes, shapes and particle
// systems (0x5efbc0; those on their properties do not count), 0.1 s at least. Only a model without any stays for the record's time.
#pragma once

#include <osk/types.h>

#include <cstring>
#include <string>
#include <unordered_set>
#include <vector>

namespace osk {
inline float impact_life(const std::vector<u8> &nif, float record) {
    static const std::unordered_set<std::string> objects = {
        "NiNode", "BSFadeNode", "BSLeafAnimNode", "BSTreeNode", "BSValueNode", "BSOrderedNode", "BSMultiBoundNode", "BSBlastNode", "BSRangeNode",
        "BSDamageStage", "BSDebrisNode", "BSMasterParticleSystem", "NiBillboardNode", "NiSwitchNode", "NiLODNode", "NiTriShape", "NiTriStrips",
        "BSLODTriShape", "BSSegmentedTriShape", "NiParticleSystem", "BSStripParticleSystem", "NiPointLight", "NiSpotLight", "NiDirectionalLight", "NiAmbientLight", "NiCamera"};
    size_t o = 0;
    bool ok = true;
    const auto get = [&](size_t at, auto &v) {
        if (at + sizeof v > nif.size()) { ok = false; std::memset(&v, 0, sizeof v); }
        else std::memcpy(&v, nif.data() + at, sizeof v);
    };
    const auto u32_at = [&](size_t at) { u32 v; get(at, v); return v; };
    while (o < nif.size() && nif[o] != '\n') o++;
    const u32 blocks = u32_at(o + 1 + 9); // (version, endian, user version, blocks, the other user version)
    o += 1 + 17;
    if (!ok || blocks > 65535u) return record;
    for (int i = 0; i < 3; i++) o += 1u + (o < nif.size() ? nif[o] : 0u);
    u16 ntypes;
    get(o, ntypes), o += 2;
    std::vector<std::string> types;
    for (u32 i = 0; ok && i < ntypes; i++) {
        const u32 n = u32_at(o);
        if (!ok || o + 4 + n > nif.size()) return record;
        types.emplace_back((const char *)nif.data() + o + 4, n), o += 4 + n;
    }
    std::vector<u16> type(blocks);
    for (u16 &t : type) get(o, t), o += 2;
    std::vector<size_t> at(blocks + 1);
    const size_t sizes = o;
    o += 4u * blocks;
    const u32 strings = u32_at(o);
    o += 8;
    for (u32 i = 0; ok && i < strings; i++) o += 4 + u32_at(o);
    o += 4 + 4 * (size_t)u32_at(o);
    for (u32 i = 0; ok && i < blocks; i++) at[i] = o, o += u32_at(sizes + 4 * i);
    if (!ok || o > nif.size()) return record;
    float most = -1.f;
    for (u32 i = 0; ok && i < blocks; i++) {
        if ((type[i] & 0x7fffu) >= types.size() || !objects.count(types[type[i] & 0x7fffu])) continue;
        u32 c = u32_at(at[i] + 8 + 4 * (size_t)u32_at(at[i] + 4));
        for (int k = 0; ok && c < blocks && k < 64; k++, c = u32_at(at[c])) {
            float start, stop;
            get(at[c] + 14, start), get(at[c] + 18, stop);
            if (stop - start >= most) most = stop - start;
        }
    }
    return !ok || most == -1.f ? record : most < 0.1f ? 0.1f : most;
}
} // namespace osk
