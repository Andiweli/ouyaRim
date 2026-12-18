// osk-emittance: REFR XEMI (external emittance) -> emittance.osk (osk/emittance.h). Owner: lead.
//
//   osk-emittance --data <Skyrim/Data> [--out emittance.osk] [--plugins Skyrim.esm,Update.esm]
//
// Opens the install READ-ONLY. For every placed reference with an XEMI field, resolves the target:
//   LIGH -> its DATA colour (constant);
//   REGN -> the RDWT weather list of its weather data block (RDAT type 3), chance-weighted mean of each weather's
//           Effect Lighting row (NAM0 row 9) for the four times of day.
// Writes one OSKP entry (OSK_EMIT_KEY_PATH) and emittance_dump.txt next to --out.
#include "plugin_list.h"
#include "bsa.h"
#include "esm_reader.h"
#include "nif.h"

#include "common/pak_writer.h"

#include <osk/emittance.h>
#include <osk/env.h>
#include <osk/hash.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>

using namespace osk;
using oska::BsaSet;
using oska::NifFile;
using oska::NifGeom;
using oska::nif_parse;
using esm::tag;

namespace {

u32 rd_u32(const u8 *p) { u32 v; std::memcpy(&v, p, 4); return v; }
s32 rd_s32(const u8 *p) { s32 v; std::memcpy(&v, p, 4); return v; }

struct Curve {
    OskEmitCurve c{};
    std::string edid;
};

// One NAM0 row of a weather, 4 times of day. Returns false when the weather is missing or has no NAM0.
bool weather_row(const esm::LoadOrder &lo, u32 form, u32 row, f32 out[4][3]) {
    const esm::Record *r = lo.winner(form);
    if (!r || r->type != tag("WTHR")) return false;
    esm::RecordData d;
    if (!lo.read(*r, d)) return false;
    const esm::Subrecord *s = d.find(tag("NAM0"));
    if (!s || s->size < (row + 1) * 16u) return false;
    for (int t = 0; t < 4; t++)
        for (int k = 0; k < 3; k++) out[t][k] = s->data[row * 16 + t * 4 + k];
    return true;
}

bool resolve(const esm::LoadOrder &lo, u32 target, u32 row, Curve &cv, std::string &why) {
    const esm::Record *r = lo.winner(target);
    if (!r) { why = "target missing"; return false; }
    esm::RecordData d;
    if (!lo.read(*r, d)) { why = "target unreadable"; return false; }
    cv.c.source_form_id = target;
    cv.edid = d.zstring(tag("EDID"));
    if (r->type == tag("LIGH")) {
        const esm::Subrecord *s = d.find(tag("DATA"));
        if (!s || s->size < 12) { why = "LIGH without DATA"; return false; }
        cv.c.kind = OSK_EMIT_SRC_LIGHT;
        for (int t = 0; t < 4; t++)
            for (int k = 0; k < 3; k++) cv.c.color[t][k] = s->data[8 + k]; // time s32, radius u32, colour rgba
        return true;
    }
    if (r->type != tag("REGN")) { why = "target is " + esm::tag_str(r->type); return false; }
    cv.c.kind = OSK_EMIT_SRC_REGION;
    u32 block = 0;
    f32 sum[4][3] = {}, wsum = 0;
    for (const auto &s : d.subs()) {
        if (s.type == tag("RDAT") && s.size >= 4) block = rd_u32(s.data);
        if (s.type != tag("RDWT") || block != 3) continue;
        for (u32 off = 0; off + 12 <= s.size; off += 12) {
            u32 w = lo.resolve(r->plugin, rd_u32(s.data + off));
            s32 chance = rd_s32(s.data + off + 4);
            f32 col[4][3];
            if (chance <= 0 || !weather_row(lo, w, row, col)) continue;
            for (int t = 0; t < 4; t++)
                for (int k = 0; k < 3; k++) sum[t][k] += col[t][k] * (f32)chance;
            wsum += (f32)chance;
        }
    }
    if (wsum <= 0) {
        // No weather data block (ordinary exterior regions used by interior windows): the engine behaviour is not
        // known; assume plain daylight, the vanilla FXLightRegionSunlight curve (kind OSK_EMIT_SRC_REGION_FALLBACK).
        const esm::Record *fb = lo.find_by_editor_id(tag("REGN"), "FXLightRegionSunlight");
        if (!fb || fb->form_id == target) { why = "REGN without weather list"; return false; }
        Curve tmp;
        if (!resolve(lo, fb->form_id, row, tmp, why)) return false;
        std::memcpy(cv.c.color, tmp.c.color, sizeof cv.c.color);
        cv.c.kind = OSK_EMIT_SRC_REGION_FALLBACK;
        return true;
    }
    for (int t = 0; t < 4; t++)
        for (int k = 0; k < 3; k++) cv.c.color[t][k] = (u8)std::min(255.f, sum[t][k] / wsum + 0.5f);
    return true;
}

bool write_text(const std::string &path, const std::string &s) {
    FILE *f = std::fopen(path.c_str(), "wb");
    if (!f) return false;
    std::fwrite(s.data(), 1, s.size(), f);
    return std::fclose(f) == 0;
}

} // namespace

int main(int argc, char **argv) {
    std::string data_dir, out = "emittance.osk", plugins = "Skyrim.esm,Update.esm";
    for (int i = 1; i < argc; i++) {
        const std::string a = argv[i];
        if (a == "--data" && i + 1 < argc) data_dir = argv[++i];
        else if (a == "--out" && i + 1 < argc) out = argv[++i];
        else if (a == "--plugins" && i + 1 < argc) plugins = argv[++i];
        else {
            std::fprintf(stderr, "usage: osk-emittance --data <Skyrim Data dir> [--out emittance.osk] [--plugins a,b]\n");
            return a == "-h" || a == "--help" ? 0 : 2;
        }
    }
    if (data_dir.empty()) {
        std::fprintf(stderr, "usage: osk-emittance --data <Skyrim Data dir> [--out emittance.osk]\n");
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
    if (!lo.build(&err)) {
        std::fprintf(stderr, "error: %s\n", err.c_str());
        return 1;
    }

    BsaSet bsa;
    if (!bsa.open_data_dir(data_dir, {"Meshes"}, &err)) {
        std::fprintf(stderr, "error: %s\n", err.c_str());
        return 1;
    }
    // Does the base object's mesh have a shape with SLSF1 External_Emittance (bit 29)? XEMI is ignored otherwise.
    std::map<std::string, bool> mesh_ext;
    u32 skipped_no_flag = 0, skipped_no_mesh = 0;
    auto base_has_ext_emit = [&](u16 plugin, const esm::RecordData &rd) -> int {
        const esm::Subrecord *n = rd.find(tag("NAME"));
        if (!n || n->size < 4) return -1;
        const esm::Record *b = lo.winner(lo.resolve(plugin, rd_u32(n->data)));
        if (!b) return -1;
        esm::RecordData bd;
        if (!lo.read(*b, bd)) return -1;
        std::string model = bd.zstring(tag("MODL"));
        if (model.empty()) return -1;
        model = esm::normalize_asset_path(model, "meshes/");
        auto it = mesh_ext.find(model);
        if (it != mesh_ext.end()) return it->second;
        std::vector<u8> bytes;
        std::string e;
        NifFile nif;
        bool has = false;
        if (bsa.extract(model, bytes, &e) && nif_parse(bytes.data(), bytes.size(), nif, e))
            for (const NifGeom &g : nif.geoms) has |= (g.mat.flags1 & (1u << 29)) != 0;
        mesh_ext[model] = has;
        return has;
    };

    auto base_is_light = [&](u16 plugin, const esm::RecordData &rd) {
        const esm::Subrecord *n = rd.find(tag("NAME"));
        const esm::Record *b = n && n->size >= 4 ? lo.winner(lo.resolve(plugin, rd_u32(n->data))) : nullptr;
        return b && b->type == tag("LIGH");
    };

    std::map<u32, u32> ref_target;  // winning REFR -> XEMI target
    std::map<u32, u32> light_target; // same, the base is a LIGH: the colour scales the light
    for (const auto &r : lo.records()) {
        if (r.type != tag("REFR") || lo.winner(r.form_id) != &r) continue;
        static const char k_xemi[4] = {'X', 'E', 'M', 'I'};
        if (!r.compressed() && std::search(r.body, r.body + r.body_size, k_xemi, k_xemi + 4) == r.body + r.body_size)
            continue;
        esm::RecordData d;
        if (!lo.read(r, d)) continue;
        const esm::Subrecord *x = d.find(tag("XEMI"));
        if (r.deleted()) continue;
        if (x && x->size >= 4) {
            if (base_is_light(r.plugin, d))
                if (u32 t = lo.resolve(r.plugin, rd_u32(x->data))) light_target[r.form_id] = t;
            int ext = base_has_ext_emit(r.plugin, d);
            if (ext <= 0) {
                (ext < 0 ? skipped_no_mesh : skipped_no_flag)++;
                continue;
            }
            u32 t = lo.resolve(r.plugin, rd_u32(x->data));
            if (t) ref_target[r.form_id] = t;
        }
    }
    std::map<std::pair<u32, int>, u32> curve_of;  // target, 0 = glow / 1 = light -> curve index
    std::vector<Curve> curves;
    std::vector<OskEmitRef> refs, lights;
    std::map<std::string, u32> failures;
    std::map<u32, u32> uses;
    for (int pass = 0; pass < 2; pass++)
    for (const auto &kv : pass ? light_target : ref_target) {
        const std::pair<u32, int> key(kv.second, pass);
        auto it = curve_of.find(key);
        if (it == curve_of.end()) {
            Curve cv;
            std::string why;
            if (!resolve(lo, kv.second, OSK_WC_EFFECT_LIGHTING, cv, why)) {
                failures[why + ": " + cv.edid + " " + std::to_string(kv.second)]++;
                curve_of[key] = 0xFFFFFFFFu;
                continue;
            }
            it = curve_of.emplace(key, (u32)curves.size()).first;
            curves.push_back(cv);
        }
        if (it->second == 0xFFFFFFFFu) { failures["target unresolved (repeat)"]++; continue; }
        (pass ? lights : refs).push_back({kv.first, it->second});
        uses[it->second]++;
    }

    std::vector<u8> payload(sizeof(OskEmitHeader));
    OskEmitHeader h{};
    h.magic = OSK_EMIT_MAGIC;
    h.version = OSK_EMIT_VERSION;
    h.curve_count = (u32)curves.size();
    h.curve_offset = (u32)payload.size();
    for (const auto &c : curves) {
        const u8 *p = (const u8 *)&c.c;
        payload.insert(payload.end(), p, p + sizeof c.c);
    }
    while (payload.size() & 7u) payload.push_back(0);
    h.ref_count = (u32)refs.size();
    h.ref_offset = (u32)payload.size();
    const u8 *rp = (const u8 *)refs.data(); // std::map order: sorted by ref form id
    payload.insert(payload.end(), rp, rp + refs.size() * sizeof(OskEmitRef));
    h.light_count = (u32)lights.size();
    h.light_offset = (u32)payload.size();
    const u8 *lp = (const u8 *)lights.data();
    payload.insert(payload.end(), lp, lp + lights.size() * sizeof(OskEmitRef));
    std::memcpy(payload.data(), &h, sizeof h);

    PakWriter pw;
    if (!pw.open(out) ||
        !pw.add(osk_path_key(OSK_EMIT_KEY_PATH), OSK_ASSET_RAW, payload.data(), payload.size(), OSK_EMIT_KEY_PATH) ||
        !pw.finish()) {
        std::fprintf(stderr, "error: cannot write %s\n", out.c_str());
        return 1;
    }
    std::string dump;
    char line[256];
    for (size_t i = 0; i < curves.size(); i++) {
        const OskEmitCurve &c = curves[i].c;
        std::snprintf(line, sizeof line, "curve %3zu %08X %-44s %s refs %4u  rise %3u %3u %3u  day %3u %3u %3u  set %3u %3u %3u  night %3u %3u %3u\n",
                      i, c.source_form_id, curves[i].edid.c_str(), c.kind == OSK_EMIT_SRC_LIGHT ? "LIGH" : c.kind == OSK_EMIT_SRC_REGION ? "REGN" : "REGN*",
                      uses[(u32)i], c.color[0][0], c.color[0][1], c.color[0][2], c.color[1][0], c.color[1][1],
                      c.color[1][2], c.color[2][0], c.color[2][1], c.color[2][2], c.color[3][0], c.color[3][1],
                      c.color[3][2]);
        dump += line;
    }
    for (const auto &f : failures) {
        std::snprintf(line, sizeof line, "unresolved: %s x%u\n", f.first.c_str(), f.second);
        dump += line;
    }
    std::string dir = ".";
    if (size_t s = out.find_last_of('/'); s != std::string::npos) dir = out.substr(0, s);
    write_text(dir + "/emittance_dump.txt", dump);
    std::printf("wrote %s: %zu refs, %zu lights, %zu curves (%zu B payload); XEMI refs skipped: %u mesh without "
                "External_Emittance, %u no mesh\n", out.c_str(), refs.size(), lights.size(), curves.size(), payload.size(),
                skipped_no_flag, skipped_no_mesh);
    return 0;
}
