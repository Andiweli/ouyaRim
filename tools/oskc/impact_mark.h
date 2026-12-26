// The picture an impact leaves on what is hit (IPCT DNAM -> TXST TX00), with its decal data (DODT): the impact's own, or the
// texture set's where the impact says it has none of its own (IPCT DATA flag 1). For osk-records (IPDS) and osk-combatsnd.
#pragma once

#include "esm_reader.h"

#include <cstring>
#include <string>
#include <unordered_map>

namespace osk {
struct ImpactMark {
    std::string tex, normal, glow; // normalized paths; its relief and what of it shines (TX01, TX03), "" none
    bool dull; // its texture set has no specular light (TXST DNAM 1)
    u8 dodt[36];     // min / max width, min / max height, depth, shininess, parallax scale, passes, flags, pad, colour
    bool sized;
};
inline std::unordered_map<u32, ImpactMark> impact_marks(const esm::LoadOrder &lo) {
    const auto fcc = [](const char *s) { u32 v; std::memcpy(&v, s, 4); return v; };
    const auto rd = [](const u8 *p) { u32 v; std::memcpy(&v, p, 4); return v; };
    std::unordered_map<u32, ImpactMark> sets, out;
    for (const u32 type : {fcc("TXST"), fcc("IPCT")})
        for (const esm::Record &r : lo.records()) {
            esm::RecordData d;
            if (r.type != type || lo.winner(r.form_id) != &r || r.deleted() || !lo.read(r, d)) continue;
            ImpactMark m{};
            if (const esm::Subrecord *x = d.find(fcc("DODT")); x && x->size >= 36) std::memcpy(m.dodt, x->data, 36), m.sized = true;
            if (type == fcc("TXST")) {
                m.tex = d.zstring(fcc("TX00")), m.normal = d.zstring(fcc("TX01")), m.glow = d.zstring(fcc("TX03"));
                const esm::Subrecord *f = d.find(fcc("DNAM"));
                m.dull = f && f->size && (f->data[0] & 1);
                if (!m.tex.empty()) sets[r.form_id] = m;
                continue;
            }
            const esm::Subrecord *x = d.find(fcc("DNAM")), *data = d.find(fcc("DATA"));
            const auto t = x && x->size >= 4 ? sets.find(lo.resolve(r.plugin, rd(x->data))) : sets.end();
            if (t == sets.end()) continue;
            if (!m.sized || (data && data->size >= 21 && (data->data[20] & 1))) std::memcpy(m.dodt, t->second.dodt, 36), m.sized = t->second.sized;
            m.tex = esm::normalize_asset_path(t->second.tex, "textures/"), m.dull = t->second.dull;
            if (!t->second.normal.empty()) m.normal = esm::normalize_asset_path(t->second.normal, "textures/");
            if (!t->second.glow.empty()) m.glow = esm::normalize_asset_path(t->second.glow, "textures/");
            if (m.sized) out[r.form_id] = m;
        }
    return out;
}
} // namespace osk
