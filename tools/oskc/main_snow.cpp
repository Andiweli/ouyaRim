// osk-snow: STAT directional materials (snow) -> snow.osk (osk/snow.h). T-SNOW.
//
//   osk-snow --data <Skyrim/Data> [--out snow.osk] [--plugins Skyrim.esm,Update.esm]
//
// Opens the install READ-ONLY. For every STAT whose DNAM names a MATO, keeps the snow ones (single-pass MATOs whose
// colour is neutral to blue, plus the glacier pair) and writes one OSKP entry (OSK_SNOW_KEY_PATH) and snow_dump.txt
// next to --out. Skipped MATOs (ice shader, Falmer glow, tundra moss, sulfur) are listed in the dump.
#include "plugin_list.h"
#include "esm_reader.h"

#include "common/pak_writer.h"

#include <osk/hash.h>
#include <osk/snow.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>

using namespace osk;
using esm::tag;

namespace {

u32 rd_u32(const u8 *p) { u32 v; std::memcpy(&v, p, 4); return v; }
f32 rd_f32(const u8 *p) { f32 v; std::memcpy(&v, p, 4); return v; }

// textures/effects/projectednoise.dds, red channel over its 16384 texels: 2 % are below 0.161, 98 % below 0.688 (HOST).
constexpr f32 kNoiseLo = 0.161f, kNoiseHi = 0.688f;
// Weight on a vertical face (n.z = 0). Angles above 100 degrees (Windhelm's walls: 120) would put full snow on vertical
// walls; the original keeps their relief with the normal map, the engine's distant per-vertex programs cannot: the walls
// became flat colour (osk-view). Capped, they are frosted and their stone stays visible. Upward faces are unaffected.
constexpr f32 kMaxBias = 0.25f;

struct Mato {
    std::string edid;
    bool used = false;
    f32 falloff = 0;
    f32 color[3] = {};
    u8 flags = 0;
    u32 stats = 0;
};

// The two-pass MATOs that draw plain snow (landscape/snowmatshader.nif: textures/landscape/snow01.dds).
bool is_glacier(const std::string &edid) { return edid.rfind("SnowMaterialGlacier", 0) == 0; }

Mato read_mato(const esm::LoadOrder &lo, u32 form) {
    Mato m;
    const esm::Record *r = lo.winner(form);
    esm::RecordData d;
    if (!r || r->type != tag("MATO") || !lo.read(*r, d)) { m.edid = "(missing)"; return m; }
    m.edid = d.zstring(tag("EDID"));
    // DATA 48 B: falloff scale, falloff bias, noise uv, material uv, projection vector[3], normal dampener, colour[3],
    // flags (bit 0 = single pass)
    const esm::Subrecord *s = d.find(tag("DATA"));
    if (!s || s->size < 48) return m;
    m.falloff = rd_f32(s->data);
    for (int k = 0; k < 3; k++) m.color[k] = rd_f32(s->data + 32 + 4 * k);
    if (rd_u32(s->data + 44) & 1u) {
        m.used = m.color[2] >= m.color[0]; // snow is neutral to blue; the sulfur ones are yellow
    } else if (is_glacier(m.edid)) {
        static const f32 k_snow01[3] = {0.42f, 0.455f, 0.494f}; // SnowMaterialObject1P's colour
        std::memcpy(m.color, k_snow01, sizeof k_snow01);
        m.flags = OSK_SNOWF_TWO_PASS;
        m.used = true;
    }
    return m;
}

bool write_text(const std::string &path, const std::string &s) {
    FILE *f = std::fopen(path.c_str(), "wb");
    if (!f) return false;
    std::fwrite(s.data(), 1, s.size(), f);
    return std::fclose(f) == 0;
}

} // namespace

int main(int argc, char **argv) {
    std::string data_dir, out = "snow.osk", plugins = "Skyrim.esm,Update.esm";
    for (int i = 1; i < argc; i++) {
        const std::string a = argv[i];
        if (a == "--data" && i + 1 < argc) data_dir = argv[++i];
        else if (a == "--out" && i + 1 < argc) out = argv[++i];
        else if (a == "--plugins" && i + 1 < argc) plugins = argv[++i];
        else { data_dir.clear(); break; }
    }
    if (data_dir.empty()) {
        std::fprintf(stderr, "usage: osk-snow --data <Skyrim Data dir> [--out snow.osk] [--plugins a,b]\n");
        return 2;
    }
    esm::LoadOrder lo;
    std::string err;
    plugins = osk::esm::resolve_plugins_or_die(data_dir, plugins);  // auto / @plugins.txt / masters first
    for (size_t p = 0; p <= plugins.size();) {
        size_t c = plugins.find(',', p);
        if (c == std::string::npos) c = plugins.size();
        const std::string name = plugins.substr(p, c - p);
        p = c + 1;
        if (!name.empty() && !lo.add_file(data_dir + "/" + name, &err)) {
            std::fprintf(stderr, "error: %s\n", err.c_str());
            return 1;
        }
    }
    if (!lo.build(&err)) { std::fprintf(stderr, "error: %s\n", err.c_str()); return 1; }

    std::map<u32, Mato> matos;
    std::map<std::pair<u32, s32>, u32> param_of; // (MATO, angle in 1/100 degree) -> param
    std::vector<OskSnowParam> params;
    std::vector<s32> param_angle;
    std::vector<u32> param_stats;
    std::map<u32, u32> stat_param; // sorted by form id
    u32 with_mato = 0;
    for (const auto &r : lo.records()) {
        if (r.type != tag("STAT") || lo.winner(r.form_id) != &r || r.deleted()) continue;
        esm::RecordData d;
        if (!lo.read(r, d)) continue;
        const esm::Subrecord *dn = d.find(tag("DNAM"));
        if (!dn || dn->size < 8) continue;
        const u32 mf = lo.resolve(r.plugin, rd_u32(dn->data + 4));
        if (!mf) continue;
        with_mato++;
        auto mi = matos.find(mf);
        if (mi == matos.end()) mi = matos.emplace(mf, read_mato(lo, mf)).first;
        Mato &m = mi->second;
        m.stats++;
        if (!m.used) continue;
        const f32 angle = rd_f32(dn->data);
        const auto key = std::make_pair(mf, (s32)std::lround(angle * 100.f));
        auto pi = param_of.find(key);
        if (pi == param_of.end()) {
            if (params.size() >= OSK_SNOW_MAX_PARAMS) {
                std::fprintf(stderr, "error: more than %u angle + MATO pairs\n", OSK_SNOW_MAX_PARAMS);
                return 1;
            }
            // w(x) = (x / falloff - lo) / (hi - lo), x = n.z * va - cos(angle)
            OskSnowParam p{};
            const f32 f = std::max(m.falloff, 0.02f);
            p.ramp_scale = 1.f / (f * (kNoiseHi - kNoiseLo));
            p.ramp_bias = std::min(kMaxBias, -std::cos(angle * 0.01745329252f) * p.ramp_scale -
                                                 kNoiseLo / (kNoiseHi - kNoiseLo));
            for (int k = 0; k < 3; k++) p.color[k] = (u8)std::lround(std::clamp(m.color[k], 0.f, 1.f) * 255.f);
            p.flags = m.flags;
            p.mato_form_id = mf;
            pi = param_of.emplace(key, (u32)params.size()).first;
            params.push_back(p);
            param_angle.push_back(key.second);
            param_stats.push_back(0);
        }
        stat_param[r.form_id] = pi->second;
        param_stats[pi->second]++;
    }

    std::vector<OskSnowStat> stats;
    for (const auto &kv : stat_param) stats.push_back({kv.first, kv.second});
    OskSnowHeader h{};
    h.magic = OSK_SNOW_MAGIC;
    h.version = OSK_SNOW_VERSION;
    h.param_count = (u32)params.size();
    h.param_offset = (u32)sizeof h;
    h.stat_count = (u32)stats.size();
    h.stat_offset = (u32)(sizeof h + params.size() * sizeof(OskSnowParam));
    std::vector<u8> payload((const u8 *)&h, (const u8 *)&h + sizeof h);
    payload.insert(payload.end(), (const u8 *)params.data(), (const u8 *)(params.data() + params.size()));
    payload.insert(payload.end(), (const u8 *)stats.data(), (const u8 *)(stats.data() + stats.size()));

    PakWriter pw;
    if (!pw.open(out) ||
        !pw.add(osk_path_key(OSK_SNOW_KEY_PATH), OSK_ASSET_RAW, payload.data(), payload.size(), OSK_SNOW_KEY_PATH) ||
        !pw.finish()) {
        std::fprintf(stderr, "error: cannot write %s\n", out.c_str());
        return 1;
    }
    std::string dump;
    char line[256];
    for (const auto &kv : matos) {
        const Mato &m = kv.second;
        std::snprintf(line, sizeof line, "MATO %08X %-36s %-7s STATs %4u falloff %.3f colour %.3f %.3f %.3f\n", kv.first,
                      m.edid.c_str(), m.used ? "used" : "SKIPPED", m.stats, m.falloff, m.color[0], m.color[1], m.color[2]);
        dump += line;
    }
    for (size_t i = 0; i < params.size(); i++) {
        std::snprintf(line, sizeof line, "param %3zu MATO %08X angle %6.2f STATs %4u ramp %.3f %+.3f\n", i,
                      params[i].mato_form_id, param_angle[i] / 100.0, param_stats[i], params[i].ramp_scale,
                      params[i].ramp_bias);
        dump += line;
    }
    std::string dir = ".";
    if (size_t s = out.find_last_of('/'); s != std::string::npos) dir = out.substr(0, s);
    write_text(dir + "/snow_dump.txt", dump);
    std::printf("wrote %s: %zu of %u STATs with a MATO, %zu params (%zu B payload)\n", out.c_str(), stats.size(), with_mato,
                params.size(), payload.size());
    return 0;
}
