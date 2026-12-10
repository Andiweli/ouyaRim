// Landscape data converters (contract v1.4). See landscape_convert.h and tools/oskc/B6_FORMAT_NOTES.md.
#include "landscape_convert.h"

#include <osk/hash.h>

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace osk {
namespace landscape {

using esm::tag;

namespace {
inline u32 rd32(const u8 *p) { u32 v; std::memcpy(&v, p, 4); return v; }
inline f32 rdf(const u8 *p) { f32 v; std::memcpy(&v, p, 4); return v; }
size_t align16(size_t v) { return (v + 15) & ~(size_t)15; }
}  // namespace

// ---------------------------------------------------------------------------------------------
bool parse_lst(const u8 *p, size_t n, std::vector<LstEntry> &out, std::string *err) {
    out.clear();
    if (n < 4) { if (err) *err = "lst: short"; return false; }
    u32 c = rd32(p);
    if (4 + (size_t)c * 32 > n) { if (err) *err = "lst: truncated"; return false; }
    for (u32 i = 0; i < c; i++) {
        const u8 *e = p + 4 + (size_t)i * 32;
        LstEntry l;
        l.index = rd32(e);
        l.width = rdf(e + 4);
        l.height = rdf(e + 8);
        l.uv_min[0] = rdf(e + 12); l.uv_min[1] = rdf(e + 16);
        l.uv_max[0] = rdf(e + 20); l.uv_max[1] = rdf(e + 24);
        l.unknown = rd32(e + 28);
        out.push_back(l);
    }
    return true;
}

bool parse_btt(const u8 *p, size_t n, std::vector<BttInstance> &out, std::string *err) {
    out.clear();
    if (n < 4) { if (err) *err = "btt: short"; return false; }
    size_t o = 0;
    u32 types = rd32(p);
    o = 4;
    for (u32 t = 0; t < types; t++) {
        if (o + 8 > n) { if (err) *err = "btt: truncated type header"; return false; }
        u32 idx = rd32(p + o), cnt = rd32(p + o + 4);
        o += 8;
        if (o + (size_t)cnt * 32 > n) { if (err) *err = "btt: truncated instances"; return false; }
        for (u32 i = 0; i < cnt; i++, o += 32) {
            BttInstance b;
            b.type = idx;
            for (int k = 0; k < 3; k++) b.pos[k] = rdf(p + o + 4 * k);
            b.rot = rdf(p + o + 12);
            b.scale = rdf(p + o + 16);
            b.ref_form_id = rd32(p + o + 20);
            out.push_back(b);
        }
    }
    if (o != n) { if (err) *err = "btt: trailing bytes"; return false; }
    return true;
}

bool build_treelod_payload(const std::vector<LstEntry> &lst, const std::vector<BttInstance> &inst, u32 lod_world,
                           u32 level, int grid_x, int grid_y, u64 atlas_key, std::vector<u8> &out, TreeLodStats &st) {
    std::map<u32, const LstEntry *> by_index;
    for (const auto &l : lst) by_index[l.index] = &l;
    struct Tmp { int gx, gy; u16 type; OskTreeLodInstance in; u32 ref; };
    std::vector<Tmp> tmp;
    std::map<u32, u16> local;  // lst index -> local type index
    std::vector<OskTreeLodType> types;
    f32 bmin[3] = {FLT_MAX, FLT_MAX, FLT_MAX}, bmax[3] = {-FLT_MAX, -FLT_MAX, -FLT_MAX};
    for (const auto &b : inst) {
        auto it = by_index.find(b.type);
        if (it == by_index.end()) { st.unknown_type++; continue; }
        auto lt = local.find(b.type);
        u16 ti;
        if (lt == local.end()) {
            ti = (u16)types.size();
            local[b.type] = ti;
            OskTreeLodType t{};
            t.width = it->second->width;
            t.height = it->second->height;
            std::memcpy(t.uv_min, it->second->uv_min, 8);
            std::memcpy(t.uv_max, it->second->uv_max, 8);
            t.lst_index = b.type;
            types.push_back(t);
        } else {
            ti = lt->second;
        }
        Tmp t{};
        t.gx = (int)std::floor(b.pos[0] / OSK_CELL_SIZE);
        t.gy = (int)std::floor(b.pos[1] / OSK_CELL_SIZE);
        t.type = ti;
        std::memcpy(t.in.pos, b.pos, 12);
        t.in.type = ti;
        f32 r = std::fmod(b.rot, 2.f * (f32)M_PI);
        if (r < 0) r += 2.f * (f32)M_PI;
        t.in.rot = (u8)((int)std::lround(r * 256.f / (2.f * (f32)M_PI)) & 255);
        t.in.scale_q = (u8)std::max(1, std::min(255, (int)std::lround(b.scale * 64.f)));
        t.ref = b.ref_form_id;
        tmp.push_back(t);
        const OskTreeLodType &ty = types[ti];
        f32 hw = ty.width * b.scale * 0.5f, h = ty.height * b.scale;
        bmin[0] = std::min(bmin[0], b.pos[0] - hw); bmax[0] = std::max(bmax[0], b.pos[0] + hw);
        bmin[1] = std::min(bmin[1], b.pos[1] - hw); bmax[1] = std::max(bmax[1], b.pos[1] + hw);
        bmin[2] = std::min(bmin[2], b.pos[2]); bmax[2] = std::max(bmax[2], b.pos[2] + h);
    }
    std::stable_sort(tmp.begin(), tmp.end(), [](const Tmp &a, const Tmp &b) {
        if (a.gy != b.gy) return a.gy < b.gy;
        if (a.gx != b.gx) return a.gx < b.gx;
        return a.type < b.type;
    });
    std::vector<OskTreeLodCell> cells;
    for (size_t i = 0; i < tmp.size(); i++) {
        if (cells.empty() || cells.back().grid_x != tmp[i].gx || cells.back().grid_y != tmp[i].gy) {
            OskTreeLodCell c{};
            c.grid_x = (s16)tmp[i].gx;
            c.grid_y = (s16)tmp[i].gy;
            c.first = (u32)i;
            cells.push_back(c);
        }
        cells.back().count++;
    }
    if (tmp.empty()) { for (int k = 0; k < 3; k++) bmin[k] = bmax[k] = 0; }
    OskTreeLodHeader h{};
    h.magic = OSK_TREELOD_MAGIC;
    h.version = OSK_TREELOD_VERSION;
    h.world_form_id = lod_world;
    h.grid_x = (s16)grid_x;
    h.grid_y = (s16)grid_y;
    h.level = level;
    h.atlas_key = atlas_key;
    std::memcpy(h.bounds_min, bmin, 12);
    std::memcpy(h.bounds_max, bmax, 12);
    size_t off = align16(sizeof h);
    h.type_count = (u32)types.size(); h.type_offset = (u32)off; off = align16(off + types.size() * sizeof(OskTreeLodType));
    h.instance_count = (u32)tmp.size(); h.instance_offset = (u32)off; off = align16(off + tmp.size() * sizeof(OskTreeLodInstance));
    h.ref_offset = (u32)off; off = align16(off + tmp.size() * 4);
    h.cell_count = (u32)cells.size(); h.cell_offset = (u32)off; off = align16(off + cells.size() * sizeof(OskTreeLodCell));
    out.assign(off, 0);
    std::memcpy(out.data(), &h, sizeof h);
    if (!types.empty()) std::memcpy(out.data() + h.type_offset, types.data(), types.size() * sizeof(OskTreeLodType));
    for (size_t i = 0; i < tmp.size(); i++) {
        std::memcpy(out.data() + h.instance_offset + i * sizeof(OskTreeLodInstance), &tmp[i].in, sizeof(OskTreeLodInstance));
        std::memcpy(out.data() + h.ref_offset + i * 4, &tmp[i].ref, 4);
    }
    if (!cells.empty()) std::memcpy(out.data() + h.cell_offset, cells.data(), cells.size() * sizeof(OskTreeLodCell));
    st.instances += (int)tmp.size();
    st.types += (int)types.size();
    st.cells += (int)cells.size();
    return true;
}

// ---------------------------------------------------------------------------------------------
void decode_watr(const esm::LoadOrder &lo, const esm::Record &r, const esm::RecordData &d, OskWaterType &w,
                 std::vector<std::string> &noise) {
    w = OskWaterType{};
    noise.assign(3, std::string());
    w.form_id = r.form_id;
    std::snprintf(w.editor_id, sizeof w.editor_id, "%s", d.zstring(tag("EDID")).c_str());
    w.opacity = 75;
    if (const auto *s = d.find(tag("ANAM")); s && s->size >= 1) w.opacity = s->data[0];
    if (const auto *s = d.find(tag("FNAM")); s && s->size >= 1) w.flags = s->data[0];
    if (const auto *s = d.find(tag("TNAM")); s && s->size >= 4) w.material_form_id = lo.resolve(r.plugin, rd32(s->data));
    if (const auto *s = d.find(tag("INAM")); s && s->size >= 4) w.image_space_form_id = lo.resolve(r.plugin, rd32(s->data));
    if (const auto *s = d.find(tag("DNAM"))) {
        const u8 *p = s->data;
        const u32 n = s->size;
        auto f = [&](u32 off, f32 &dst) { if (off + 4 <= n) dst = rdf(p + off); };
        auto c = [&](u32 off, u8 *dst) { if (off + 4 <= n) std::memcpy(dst, p + off, 4); };
        f(16, w.sun_specular_power);
        f(20, w.reflectivity);
        f(24, w.fresnel);
        f(32, w.fog_above_near);
        f(36, w.fog_above_far);
        c(40, w.shallow_color);
        c(44, w.deep_color);
        c(48, w.reflection_color);
        if (n > 52) w.texture_blend = p[52];
        f(96, w.noise_falloff);
        for (int k = 0; k < 3; k++) {
            f(100 + 4 * k, w.noise_wind_dir[k]);
            f(112 + 4 * k, w.noise_wind_speed[k]);
            f(172 + 4 * k, w.noise_uv_scale[k]);
            f(184 + 4 * k, w.noise_amplitude[k]);
        }
        f(132, w.fog_above_amount);
        f(140, w.fog_under_amount);
        f(144, w.fog_under_near);
        f(148, w.fog_under_far);
        f(152, w.refraction_magnitude);
        f(156, w.specular_power);
        f(164, w.specular_radius);
        f(168, w.specular_brightness);
        f(196, w.reflection_magnitude);
        f(200, w.sun_sparkle_magnitude);
        f(204, w.sun_specular_magnitude);
        for (int k = 0; k < 4; k++) f(208 + 4 * k, w.depth[k]);
        f(224, w.sun_sparkle_power);
    }
    if (const auto *s = d.find(tag("NAM0")); s && s->size >= 12) std::memcpy(w.linear_velocity, s->data, 12);
    if (const auto *s = d.find(tag("NAM1")); s && s->size >= 12) std::memcpy(w.angular_velocity, s->data, 12);
    const u32 nt[3] = {tag("NAM2"), tag("NAM3"), tag("NAM4")};
    for (int k = 0; k < 3; k++) {
        std::string t = d.zstring(nt[k]);
        if (t.empty()) continue;
        noise[k] = esm::normalize_asset_path(t, "textures/");
        w.noise_texture_key[k] = osk_path_key(noise[k].c_str());
    }
}

void build_water_payload(const WaterWorld &ww, std::vector<OskWaterType> types, std::vector<u8> &out) {
    std::sort(types.begin(), types.end(), [](const OskWaterType &a, const OskWaterType &b) { return a.form_id < b.form_id; });
    OskWaterHeader h{};
    h.magic = OSK_WATER_MAGIC;
    h.version = OSK_WATER_VERSION;
    h.flags = ww.wrld_flags;
    h.world_form_id = ww.world_form_id;
    h.default_water_form_id = ww.default_water;
    h.lod_water_form_id = ww.lod_water;
    h.lod_water_height = ww.lod_water_height;
    h.default_water_height = ww.default_water_height;
    h.type_count = (u32)types.size();
    h.type_offset = (u32)align16(sizeof h);
    out.assign(align16(h.type_offset + types.size() * sizeof(OskWaterType)), 0);
    std::memcpy(out.data(), &h, sizeof h);
    if (!types.empty()) std::memcpy(out.data() + h.type_offset, types.data(), types.size() * sizeof(OskWaterType));
}

u32 activator_water(const esm::LoadOrder &lo, const esm::Record &r, const esm::RecordData &d) {
    const auto *s = r.type == tag("ACTI") ? d.find(tag("WNAM")) : nullptr;
    return s && s->size >= 4 ? lo.resolve(r.plugin, rd32(s->data)) : 0;
}

// ---------------------------------------------------------------------------------------------
void decode_gras(const esm::LoadOrder &lo, const esm::Record &r, const esm::RecordData &d, OskGrassType &g,
                 std::string &model) {
    (void)lo;
    g = OskGrassType{};
    g.form_id = r.form_id;
    std::snprintf(g.editor_id, sizeof g.editor_id, "%s", d.zstring(tag("EDID")).c_str());
    if (const auto *s = d.find(tag("OBND")); s && s->size >= 12) std::memcpy(g.bounds, s->data, 12);
    model.clear();
    std::string m = d.zstring(tag("MODL"));
    if (!m.empty()) {
        model = esm::normalize_asset_path(m, "meshes/");
        g.mesh_key = osk_path_key(model.c_str());
    }
    if (const auto *s = d.find(tag("DATA")); s && s->size >= 29) {
        const u8 *p = s->data;
        g.density = p[0];
        g.min_slope = p[1];
        g.max_slope = p[2];
        std::memcpy(&g.units_from_water, p + 4, 2);
        g.water_mode = (u16)rd32(p + 8);
        g.position_range = rdf(p + 12);
        g.height_range = rdf(p + 16);
        g.color_range = rdf(p + 20);
        g.wave_period = rdf(p + 24);
        g.flags = p[28];
    }
}

u16 GrassBuilder::set_for_ltex(const esm::LoadOrder &lo, u32 ltex) {
    auto it = set_by_ltex.find(ltex);
    if (it != set_by_ltex.end()) return it->second;
    u16 result = OSK_GRASS_NONE;
    const esm::Record *lr = ltex ? lo.winner(ltex) : nullptr;
    esm::RecordData ld;
    if (lr && lr->type == tag("LTEX") && lo.read(*lr, ld)) {
        std::vector<u16> idx;
        for (const auto &s : ld.subs()) {
            if (s.type != tag("GNAM") || s.size < 4) continue;
            u32 gf = lo.resolve(lr->plugin, rd32(s.data));
            auto ti = type_by_form.find(gf);
            if (ti == type_by_form.end()) {
                const esm::Record *gr = lo.winner(gf);
                esm::RecordData gd;
                if (!gr || gr->type != tag("GRAS") || !lo.read(*gr, gd)) { gras_missing++; continue; }
                OskGrassType gt;
                std::string model;
                decode_gras(lo, *gr, gd, gt, model);
                ti = type_by_form.emplace(gf, (u16)types.size()).first;
                types.push_back(gt);
                models.push_back(model);
            }
            idx.push_back(ti->second);
        }
        if (!idx.empty()) {
            OskGrassSet gs{};
            gs.ltex_form_id = ltex;
            gs.first = (u16)list.size();
            gs.count = (u16)idx.size();
            list.insert(list.end(), idx.begin(), idx.end());
            result = (u16)sets.size();
            sets.push_back(gs);
        }
    }
    set_by_ltex[ltex] = result;
    return result;
}

u32 grass_cell_seed(u32 world, int gx, int gy) {
    u32 v[3] = {world, (u32)(s32)gx, (u32)(s32)gy};
    return (u32)osk_fnv1a64(v, sizeof v, OSK_FNV64_OFFSET);
}

void GrassBuilder::build(u32 world, u32 terrain_world, f32 spacing, f32 radius, std::vector<u8> &out) const {
    std::vector<OskGrassCell> cs = cells;
    std::sort(cs.begin(), cs.end(), [](const OskGrassCell &a, const OskGrassCell &b) {
        return a.grid_y != b.grid_y ? a.grid_y < b.grid_y : a.grid_x < b.grid_x;
    });
    OskGrassHeader h{};
    h.magic = OSK_GRASS_MAGIC;
    h.version = OSK_GRASS_VERSION;
    h.world_form_id = world;
    h.terrain_world_form_id = terrain_world;
    h.recommended_spacing = spacing;
    h.recommended_radius = radius;
    size_t off = align16(sizeof h);
    h.type_count = (u32)types.size(); h.type_offset = (u32)off; off = align16(off + types.size() * sizeof(OskGrassType));
    h.set_count = (u32)sets.size(); h.set_offset = (u32)off; off = align16(off + sets.size() * sizeof(OskGrassSet));
    h.list_count = (u32)list.size(); h.list_offset = (u32)off; off = align16(off + list.size() * 2);
    h.cell_count = (u32)cs.size(); h.cell_offset = (u32)off; off = align16(off + cs.size() * sizeof(OskGrassCell));
    out.assign(off, 0);
    std::memcpy(out.data(), &h, sizeof h);
    if (!types.empty()) std::memcpy(out.data() + h.type_offset, types.data(), types.size() * sizeof(OskGrassType));
    if (!sets.empty()) std::memcpy(out.data() + h.set_offset, sets.data(), sets.size() * sizeof(OskGrassSet));
    if (!list.empty()) std::memcpy(out.data() + h.list_offset, list.data(), list.size() * 2);
    if (!cs.empty()) std::memcpy(out.data() + h.cell_offset, cs.data(), cs.size() * sizeof(OskGrassCell));
}

}  // namespace landscape
}  // namespace osk
