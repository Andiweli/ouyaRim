// osk-snow: STAT directional materials (snow) -> snow.osk (osk/snow.h). T-SNOW.
//
//   osk-snow --data <Skyrim/Data> [--out snow.osk] [--marks-textures list.txt] [--geometry pak ..] [--plugins Skyrim.esm,Update.esm]
//
// Opens the install READ-ONLY. For every STAT whose DNAM names a MATO: a single-pass one has its colour in the record (snow,
// sulfur), a two-pass one draws the texture of its model over the surface (ice, moss; snow on glaciers): that texture's mean
// colour; a model that glows (the lichen of Falmer caves) is OSK_SNOWF_GLOW. And what lies placed on the ground and walls:
// blood, burns, paint (osk/placed_marks.h; its pictures into --marks-textures). Two OSKP entries and snow_dump.txt next to --out.
#include "plugin_list.h"
#include "esm_reader.h"
#include "bsa.h"
#include "mark_shapes.h"
#include "mesh.h"
#include "nif.h"
#include "subspec.h"
#include "util.h"
#include "world_math.h"

#include "common/pak_writer.h"

#include <osk/hash.h>
#include <osk/placed_marks.h>
#include <osk/snow.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <vector>

using namespace osk;
using namespace oska;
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
    bool down = false; // it grows on what faces down (the lichen of Falmer caves hangs from the ceilings)
    u8 flags = 0;
    u32 stats = 0;
};

// The two-pass MATOs that draw plain snow (landscape/snowmatshader.nif: textures/landscape/snow01.dds).
bool is_glacier(const std::string &edid) { return edid.rfind("SnowMaterialGlacier", 0) == 0; }

// What a two-pass MATO's model paints: the mean colour of its texture, or that it glows.
bool model_paint(BsaSet &bsa, std::string model, Mato &m) {
    std::string err, tex;
    std::vector<u8> bytes, px;
    for (char &c : model) c = c == '\\' ? '/' : (char)std::tolower((unsigned char)c);
    if (model.rfind("meshes/", 0) != 0) model = "meshes/" + model;
    NifFile nif;
    u32 w = 0, h = 0;
    if (!bsa.extract(model, bytes, &err) || !nif_parse(bytes.data(), bytes.size(), NifParseOptions(), nif, err) || nif.geoms.empty()) return false;
    const NifMaterial &mat = nif.geoms[0].mat;
    if (!norm_texture_path(mat.textures[2]).empty() && mat.emissive_mult > 0.f && mat.emissive[0] + mat.emissive[1] + mat.emissive[2] > 0.f) {
        m.flags = OSK_SNOWF_TWO_PASS | OSK_SNOWF_GLOW;
        return true;
    }
    tex = norm_texture_path(mat.textures[0]);
    if (tex.empty() || !bsa.extract(tex, bytes, &err) || !dds_decode_rgba(bytes.data(), bytes.size(), w, h, px, err)) return false;
    double sum[3] = {};
    for (size_t i = 0; i < px.size(); i++) if (i % 4 < 3) sum[i % 4] += px[i];
    for (int k = 0; k < 3; k++) m.color[k] = (f32)(sum[k] / (255.0 * w * h));
    m.flags = OSK_SNOWF_TWO_PASS;
    return true;
}

Mato read_mato(const esm::LoadOrder &lo, BsaSet &bsa, u32 form) {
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
        m.used = true;
    } else if (is_glacier(m.edid)) {
        static const f32 k_snow01[3] = {0.42f, 0.455f, 0.494f}; // SnowMaterialObject1P's colour
        std::memcpy(m.color, k_snow01, sizeof k_snow01);
        m.flags = OSK_SNOWF_TWO_PASS;
        m.used = true;
    } else if (const std::string model = d.zstring(tag("MODL")); !model.empty()) {
        m.used = model_paint(bsa, model, m);
        m.down = rd_f32(s->data + 24) > 0.f; // the way it is projected: a two-pass one lies on what faces it
    }
    return m;
}

// The marks laid on the ground and walls (osk/placed_marks.h) and the pictures they need.
std::vector<u8> placed_marks(const esm::LoadOrder &lo, const std::vector<std::string> &geometry, std::set<std::string> &tex, std::string &dump) {
    std::map<u32, u16> type_of;
    std::vector<OskMarkType> types;
    std::vector<OskMarkRef> refs;
    std::vector<u32> count;
    std::vector<std::string> name;
    esm::RecordData d;
    for (const auto &r : lo.records()) {
        if (r.type != tag("TXST") || lo.winner(r.form_id) != &r || r.deleted() || !lo.read(r, d)) continue;
        const esm::Subrecord *o = d.find(tag("DODT")), *n = d.find(tag("DNAM"));
        if (!o || o->size < 36 || types.size() >= 0xffffu) continue;
        const std::string p[3] = {d.zstring(tag("TX00")), d.zstring(tag("TX01")), d.zstring(tag("TX03"))};
        if (p[0].empty()) continue;
        OskMarkType t{};
        u64 *key[3] = {&t.texture, &t.relief, &t.glow};
        for (int k = 0; k < 3; k++) if (!p[k].empty()) *key[k] = osk_path_key(esm::normalize_asset_path(p[k], "textures/").c_str());
        for (int k = 0; k < 2; k++) t.w[k] = rd_f32(o->data + 4 * k), t.h[k] = rd_f32(o->data + 8 + 4 * k);
        t.depth = rd_f32(o->data + 16);
        t.gloss = n && n->size >= 2 && (n->data[0] & 1u) ? 0.f : rd_f32(o->data + 20);
        t.flags = o->data[29];
        for (int k = 0; k < 3; k++) t.color[k] = o->data[32 + k];
        t.form_id = r.form_id;
        type_of[r.form_id] = (u16)types.size();
        types.push_back(t), count.push_back(0), name.push_back(d.zstring(tag("EDID")));
    }
    for (const auto &r : lo.records()) {
        if (r.type != tag("REFR") || lo.winner(r.form_id) != &r || r.deleted() || !lo.read(r, d)) continue;
        const esm::Subrecord *b = d.find(tag("NAME")), *at = d.find(tag("DATA")), *ep = d.find(tag("XESP"));
        if (!b || b->size < 4 || !at || at->size < 24) continue;
        const auto t = type_of.find(lo.resolve(r.plugin, rd_u32(b->data)));
        if (t == type_of.end() || !(r.parent_world || r.parent_cell)) continue;
        OskMarkRef m{};
        m.space = r.parent_world ? r.parent_world : r.parent_cell, m.ref = r.form_id, m.type = t->second;
        if (r.flags & 0x800u) m.flags |= OSK_MARKR_OFF;
        if (ep && ep->size >= 8) {
            m.parent = lo.resolve(r.plugin, rd_u32(ep->data));
            if (ep->data[4] & 1u) m.flags |= OSK_MARKR_OPPOSITE;
            if (const esm::Record *pr = lo.winner(m.parent); pr && (pr->flags & 0x800u)) m.flags |= OSK_MARKR_PARENT_OFF;
        }
        f32 v[6], w[12];
        for (int k = 0; k < 6; k++) v[k] = rd_f32(at->data + 4 * k);
        world::skyrim_ref_matrix(v, v + 3, 1.f, w);
        for (int k = 0; k < 3; k++) m.pos[k] = v[k], m.ahead[k] = w[k * 4 + 1], m.up[k] = w[k * 4 + 2];
        refs.push_back(m), count[t->second]++;
    }
    // only the types that lie somewhere
    std::vector<OskMarkType> used;
    std::vector<u16> now(types.size());
    for (size_t i = 0; i < types.size(); i++) {
        if (!count[i]) continue;
        now[i] = (u16)used.size(), used.push_back(types[i]);
        char line[160];
        std::snprintf(line, sizeof line, "mark %08X %-34s %4u refs\n", types[i].form_id, name[i].c_str(), count[i]);
        dump += line;
        const esm::Record *r = lo.winner(types[i].form_id);
        if (r && lo.read(*r, d))
            for (const u32 sub : {tag("TX00"), tag("TX01"), tag("TX03")})
                if (const std::string p = d.zstring(sub); !p.empty()) tex.insert(esm::normalize_asset_path(p, "textures/"));
    }
    for (OskMarkRef &m : refs) m.type = now[m.type];
    std::sort(refs.begin(), refs.end(), [](const OskMarkRef &a, const OskMarkRef &b) { return a.space != b.space ? a.space < b.space : a.ref < b.ref; });
    std::vector<OskMarkVert> vert;
    std::vector<u16> index;
    if (!geometry.empty()) mark_shapes(geometry, [&](u32 base) { const esm::Record *b = lo.winner(base); return b && b->type == tag("STAT"); }, used, refs, vert, index);
    OskMarksHeader h{};
    h.magic = OSK_MARKS_MAGIC, h.version = OSK_MARKS_VERSION;
    h.type_count = (u32)used.size(), h.type_offset = (u32)sizeof h;
    h.ref_count = (u32)refs.size(), h.ref_offset = (u32)(sizeof h + used.size() * sizeof(OskMarkType));
    h.vert_count = (u32)vert.size(), h.vert_offset = (u32)(h.ref_offset + refs.size() * sizeof(OskMarkRef));
    h.index_count = (u32)index.size(), h.index_offset = (u32)(h.vert_offset + vert.size() * sizeof(OskMarkVert));
    std::vector<u8> out((const u8 *)&h, (const u8 *)(&h + 1));
    out.insert(out.end(), (const u8 *)used.data(), (const u8 *)(used.data() + used.size()));
    out.insert(out.end(), (const u8 *)refs.data(), (const u8 *)(refs.data() + refs.size()));
    out.insert(out.end(), (const u8 *)vert.data(), (const u8 *)(vert.data() + vert.size()));
    out.insert(out.end(), (const u8 *)index.data(), (const u8 *)(index.data() + index.size()));
    std::printf("osk-snow: %zu marks of %zu kinds laid on the ground and walls\n", refs.size(), used.size());
    return out;
}

} // namespace

int main(int argc, char **argv) {
    std::string data_dir, out = "snow.osk", marks_tex, plugins = "Skyrim.esm,Update.esm";
    std::vector<std::string> geometry; // the paks with the models, the cells and the land: what the marks lie on
    for (int i = 1; i < argc; i++) {
        const std::string a = argv[i];
        if (a == "--data" && i + 1 < argc) data_dir = argv[++i];
        else if (a == "--out" && i + 1 < argc) out = argv[++i];
        else if (a == "--marks-textures" && i + 1 < argc) marks_tex = argv[++i];
        else if (a == "--geometry" && i + 1 < argc) geometry.push_back(argv[++i]);
        else if (a == "--plugins" && i + 1 < argc) plugins = argv[++i];
        else { data_dir.clear(); break; }
    }
    if (data_dir.empty()) {
        std::fprintf(stderr, "usage: osk-snow --data <Skyrim Data dir> [--out snow.osk] [--marks-textures list.txt] [--geometry pak ..] [--plugins a,b]\n");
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

    BsaSet bsa;
    if (!bsa.open_data_dir(data_dir, {"Meshes", "Textures"}, &err)) { std::fprintf(stderr, "error: %s\n", err.c_str()); return 1; }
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
        if (mi == matos.end()) mi = matos.emplace(mf, read_mato(lo, bsa, mf)).first;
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
            if (m.flags & OSK_SNOWF_GLOW) p.ramp_scale = 8.f, p.ramp_bias = -8.f * std::cos(angle * 0.01745329252f); // whole triangles, no gradient
            if (m.down) p.ramp_scale = -p.ramp_scale;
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

    std::string dump;
    std::set<std::string> mark_tex;
    const std::vector<u8> marks = placed_marks(lo, geometry, mark_tex, dump);
    if (!marks_tex.empty()) {
        std::string list;
        for (const std::string &t : mark_tex) list += t + "\n";
        write_text(marks_tex, list);
    }
    PakWriter pw;
    if (!pw.open(out) ||
        !pw.add(osk_path_key(OSK_SNOW_KEY_PATH), OSK_ASSET_RAW, payload.data(), payload.size(), OSK_SNOW_KEY_PATH) ||
        !pw.add(osk_path_key(OSK_MARKS_KEY_PATH), OSK_ASSET_RAW, marks.data(), marks.size(), OSK_MARKS_KEY_PATH) ||
        !pw.finish()) {
        std::fprintf(stderr, "error: cannot write %s\n", out.c_str());
        return 1;
    }
    char line[256];
    for (const auto &kv : matos) {
        const Mato &m = kv.second;
        std::snprintf(line, sizeof line, "MATO %08X %-36s %-7s STATs %4u falloff %.3f colour %.3f %.3f %.3f\n", kv.first,
                      m.edid.c_str(), !m.used ? "SKIPPED" : m.flags & OSK_SNOWF_GLOW ? "glows" : "used", m.stats, m.falloff, m.color[0], m.color[1], m.color[2]);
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
