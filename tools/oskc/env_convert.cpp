// Environment converter (Agent W). See env_convert.h and docs/env/WEATHER_NOTES.md.
#include "env_convert.h"

#include <osk/hash.h>

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>

namespace osk {
namespace env {

using esm::tag;

namespace {

u32 rd_u32(const u8 *p) { u32 v; std::memcpy(&v, p, 4); return v; }
s32 rd_s32(const u8 *p) { s32 v; std::memcpy(&v, p, 4); return v; }
f32 rd_f32(const u8 *p) { f32 v; std::memcpy(&v, p, 4); return v; }

void rgb(u8 *dst, const u8 *src) { dst[0] = src[0]; dst[1] = src[1]; dst[2] = src[2]; }

void copy_name(char (&dst)[OSK_ENV_NAME_LEN], const std::string &s) {
    std::memset(dst, 0, sizeof dst);
    std::memcpy(dst, s.data(), std::min(s.size(), sizeof dst - 1));
}

// Form id stored in a subrecord, remapped to load order space (0 stays 0).
u32 ref(const esm::LoadOrder &lo, const esm::Record &r, const u8 *p) {
    u32 v = rd_u32(p);
    return v ? lo.resolve(r.plugin, v) : 0;
}
u32 ref_sub(const esm::LoadOrder &lo, const esm::Record &r, const esm::RecordData &d, u32 type) {
    const esm::Subrecord *s = d.find(type);
    return s && s->size >= 4 ? ref(lo, r, s->data) : 0;
}

u64 asset_key(Database &db, const std::string &raw, const char *root) {
    if (raw.empty()) return 0;
    std::string n = esm::normalize_asset_path(raw, root);
    db.texture_paths[n]++;
    return osk_path_key(n.c_str());
}

// DALC: 6 axis colours, [specular colour, fresnel power]. 24 B (old) or 32 B.
void read_dalc(const esm::Subrecord &s, u8 (*axes)[3], u8 *spec, f32 *fresnel) {
    for (int i = 0; i < OSK_AX_COUNT; i++) rgb(axes[i], s.data + i * 4);
    if (s.size >= 32) {
        rgb(spec, s.data + 24);
        *fresnel = rd_f32(s.data + 28);
    } else {
        spec[0] = spec[1] = spec[2] = 0;
        *fresnel = 1.0f;
    }
}

std::vector<Chance> read_chances(const esm::LoadOrder &lo, const esm::Record &r, const esm::Subrecord &s) {
    std::vector<Chance> out;
    for (u32 off = 0; off + 12 <= s.size; off += 12) {
        Chance c;
        c.weather = ref(lo, r, s.data + off);
        c.chance = rd_s32(s.data + off + 4);
        c.global = ref(lo, r, s.data + off + 8);
        out.push_back(c);
    }
    return out;
}

// XCLL / LGTM DATA. Fields beyond the record's size keep their defaults.
void read_lighting(const u8 *p, u32 size, OskEnvLighting &l) {
    l.fog_power = 1.0f;
    l.fog_max = 1.0f;
    l.fresnel = 1.0f;
    if (size < 40) return;
    rgb(l.ambient, p);
    rgb(l.directional, p + 4);
    rgb(l.fog_near_color, p + 8);
    rgb(l.fog_far_color, p + 8);
    l.fog_near = rd_f32(p + 12);
    l.fog_far = rd_f32(p + 16);
    l.dir_rot_xy = rd_s32(p + 20);
    l.dir_rot_z = rd_s32(p + 24);
    l.dir_fade = rd_f32(p + 28);
    l.clip_distance = rd_f32(p + 32);
    l.fog_power = rd_f32(p + 36);
    // 92 B layout: DALC block at 40, then fog far colour, fog max, light fade begin/end, inherit.
    if (size >= 92) {
        for (int i = 0; i < OSK_AX_COUNT; i++) rgb(l.dalc[i], p + 40 + i * 4);
        rgb(l.specular, p + 64);
        l.fresnel = rd_f32(p + 68);
        rgb(l.fog_far_color, p + 72);
        l.fog_max = rd_f32(p + 76);
        l.light_fade_begin = rd_f32(p + 80);
        l.light_fade_end = rd_f32(p + 84);
    }
}

} // namespace

bool parse_weather(const esm::LoadOrder &lo, const esm::Record &r, const esm::RecordData &d, Database &db) {
    Weather out;
    OskEnvWeather &w = out.w;
    w.form_id = r.form_id;
    copy_name(w.editor_id, d.zstring(tag("EDID")));
    for (int t = 0; t < OSK_TOD_COUNT; t++) w.dalc_fresnel[t] = 1.0f;

    // NAM0: rows x 4 times of day x RGBA. Older records have 13 or 14 rows.
    if (const auto *s = d.find(tag("NAM0"))) {
        u32 rows = std::min<u32>(s->size / 16, OSK_WC_COUNT);
        for (u32 row = 0; row < rows; row++)
            for (int t = 0; t < OSK_TOD_COUNT; t++) rgb(w.color[row][t], s->data + row * 16 + t * 4);
    } else {
        db.warnings.push_back(std::string("WTHR without NAM0: ") + w.editor_id);
    }
    // Records with a short NAM0 keep the glare colours in NAM2 (sun) and NAM3 (moon).
    const u32 nam0_rows = d.find(tag("NAM0")) ? d.find(tag("NAM0"))->size / 16 : 0;
    const std::pair<u32, int> glare[2] = {{tag("NAM2"), OSK_WC_SUN_GLARE}, {tag("NAM3"), OSK_WC_MOON_GLARE}};
    for (const auto &g : glare)
        if (const auto *s = d.find(g.first); s && s->size >= 16 && nam0_rows <= (u32)g.second)
            for (int t = 0; t < OSK_TOD_COUNT; t++) rgb(w.color[g.second][t], s->data + t * 4);

    int dalc_n = 0;
    for (const auto &s : d.subs())
        if (s.type == tag("DALC") && dalc_n < OSK_TOD_COUNT && s.size >= 24) {
            read_dalc(s, w.dalc[dalc_n], w.dalc_specular[dalc_n], &w.dalc_fresnel[dalc_n]);
            dalc_n++;
        }

    if (const auto *s = d.find(tag("FNAM")); s && s->size >= 16) {
        f32 f[8] = {0, 0, 0, 0, 1, 1, 1, 1};
        std::memcpy(f, s->data, std::min<u32>(s->size, 32));
        w.fog_day_near = f[0];
        w.fog_day_far = f[1];
        w.fog_night_near = f[2];
        w.fog_night_far = f[3];
        w.fog_day_power = f[4];
        w.fog_night_power = f[5];
        w.fog_day_max = f[6];
        w.fog_night_max = f[7];
    }

    if (const auto *s = d.find(tag("DATA")); s && s->size >= 19) {
        const u8 *p = s->data;
        w.wind_speed = p[0];
        w.trans_delta = p[3];
        w.sun_glare = p[4];
        w.sun_damage = p[5];
        w.precip_begin = p[6];
        w.precip_end = p[7];
        w.thunder_begin = p[8];
        w.thunder_end = p[9];
        w.thunder_freq = p[10];
        w.flags = (u8)(p[11] & 0x0F);
        rgb(w.lightning_color, p + 12);
        w.wind_dir = p[17];
        w.wind_dir_range = p[18];
    } else {
        db.warnings.push_back(std::string("WTHR without 19 B DATA: ") + w.editor_id);
    }

    if (const auto *s = d.find(tag("IMSP")); s && s->size >= 16)
        for (int t = 0; t < OSK_TOD_COUNT; t++) w.imagespace[t] = ref(lo, r, s->data + t * 4);
    w.precipitation = ref_sub(lo, r, d, tag("MNAM"));
    w.visual_effect = ref_sub(lo, r, d, tag("NNAM"));

    // Cloud layers: texture subrecord "?0TX" with first char '0' + layer; NAM1 = disabled bits.
    u32 disabled = 0;
    if (const auto *s = d.find(tag("NAM1")); s && s->size >= 4) disabled = rd_u32(s->data);
    const auto *rnam = d.find(tag("RNAM")); // Y speeds
    const auto *qnam = d.find(tag("QNAM")); // X speeds
    const auto *pnam = d.find(tag("PNAM")); // colours
    const auto *jnam = d.find(tag("JNAM")); // alphas
    for (int layer = 0; layer < 32; layer++) {
        const u32 t = (u32)('0' + layer) | ((u32)'0' << 8) | ((u32)'T' << 16) | ((u32)'X' << 24);
        const auto *s = d.find(t);
        if (!s || !s->size || (disabled & (1u << layer))) continue;
        std::string path((const char *)s->data, strnlen((const char *)s->data, s->size));
        if (path.empty()) continue;
        OskEnvCloud c{};
        c.layer = (u8)layer;
        c.texture_key = asset_key(db, path, "textures/");
        if (qnam && qnam->size > (u32)layer) c.speed_x = (s8)std::max(-127, (int)qnam->data[layer] - 127);
        if (rnam && rnam->size > (u32)layer) c.speed_y = (s8)std::max(-127, (int)rnam->data[layer] - 127);
        for (int k = 0; k < OSK_TOD_COUNT; k++) {
            c.color[k][0] = c.color[k][1] = c.color[k][2] = 255;
            c.alpha[k] = 1.0f;
            if (pnam && pnam->size >= (u32)(layer + 1) * 16) rgb(c.color[k], pnam->data + layer * 16 + k * 4);
            if (jnam && jnam->size >= (u32)(layer + 1) * 16) c.alpha[k] = rd_f32(jnam->data + layer * 16 + k * 4);
        }
        out.clouds.push_back(c);
    }

    db.weathers[r.form_id] = std::move(out);
    return true;
}

bool parse_climate(const esm::LoadOrder &lo, const esm::Record &r, const esm::RecordData &d, Database &db) {
    Climate out;
    OskEnvClimate &c = out.c;
    c.form_id = r.form_id;
    const std::string edid = d.zstring(tag("EDID"));
    copy_name(c.editor_id, edid);
    if (const auto *s = d.find(tag("WLST"))) out.list = read_chances(lo, r, *s);
    c.sunrise_begin = 5.5f;
    c.sunrise_end = 10.0f;
    c.sunset_begin = 16.0f;
    c.sunset_end = 20.5f;
    if (const auto *s = d.find(tag("TNAM")); s && s->size >= 6) {
        c.sunrise_begin = s->data[0] / 6.0f; // units of 10 minutes
        c.sunrise_end = s->data[1] / 6.0f;
        c.sunset_begin = s->data[2] / 6.0f;
        c.sunset_end = s->data[3] / 6.0f;
        c.volatility = s->data[4];
        c.moon_phase_days = (u8)(s->data[5] & 0x3F);
        c.moons = (u8)(s->data[5] >> 6);
    }
    c.sun_texture = asset_key(db, d.zstring(tag("FNAM")), "textures/");
    c.glare_texture = asset_key(db, d.zstring(tag("GNAM")), "textures/");
    if (std::string m = d.zstring(tag("MODL")); !m.empty())
        c.stars_model = osk_path_key(esm::normalize_asset_path(m, "meshes/").c_str());
    if (edid == "DefaultClimate") db.default_climate = r.form_id;
    db.climates[r.form_id] = std::move(out);
    return true;
}

bool parse_region(const esm::LoadOrder &lo, const esm::Record &r, const esm::RecordData &d, Database &db) {
    Region out;
    out.r.form_id = r.form_id;
    copy_name(out.r.editor_id, d.zstring(tag("EDID")));
    out.r.world_form_id = ref_sub(lo, r, d, tag("WNAM"));
    // RPLD = polygon points (x, y); RDAT {type, flags, priority} introduces a data block.
    u32 block = 0;
    u8 flags = 0, priority = 0;
    bool have_weather = false;
    for (const auto &s : d.subs()) {
        if (s.type == tag("RPLD")) {
            std::vector<OskEnvPoint> poly;
            for (u32 off = 0; off + 8 <= s.size; off += 8)
                poly.push_back({rd_f32(s.data + off), rd_f32(s.data + off + 4)});
            if (poly.size() >= 3) out.polys.push_back(std::move(poly));
        } else if (s.type == tag("RDAT") && s.size >= 6) {
            block = rd_u32(s.data);
            flags = s.data[4];
            priority = s.data[5];
        } else if (s.type == tag("RDWT") && block == 3) {
            out.list = read_chances(lo, r, s);
            out.r.override_flag = (u8)(flags & 1);
            out.r.priority = priority;
            have_weather = true;
        }
    }
    if (have_weather && !out.list.empty()) db.regions[r.form_id] = std::move(out);
    else db.regions.erase(r.form_id);
    return true;
}

bool parse_imagespace(const esm::LoadOrder &lo, const esm::Record &r, const esm::RecordData &d, Database &db) {
    (void)lo;
    OskEnvImagespace i{};
    i.form_id = r.form_id;
    copy_name(i.editor_id, d.zstring(tag("EDID")));
    i.white = 1.0f;
    i.sunlight_scale = i.sky_scale = 1.0f;
    i.saturation = i.brightness = i.contrast = 1.0f;
    if (const auto *s = d.find(tag("HNAM")); s && s->size >= 36) std::memcpy(&i.eye_adapt_speed, s->data, 36);
    if (const auto *s = d.find(tag("CNAM")); s && s->size >= 12) std::memcpy(&i.saturation, s->data, 12);
    if (const auto *s = d.find(tag("TNAM")); s && s->size >= 16) std::memcpy(&i.tint_amount, s->data, 16);
    // The two records that only have the older ENAM form keep neutral values.
    if (!d.find(tag("HNAM")))
        db.warnings.push_back(std::string("IMGS without HNAM (neutral values): ") + i.editor_id);
    db.imagespaces[r.form_id] = i;
    return true;
}

bool parse_template(const esm::LoadOrder &lo, const esm::Record &r, const esm::RecordData &d, Database &db) {
    (void)lo;
    OskEnvTemplate t{};
    t.form_id = r.form_id;
    copy_name(t.editor_id, d.zstring(tag("EDID")));
    if (const auto *s = d.find(tag("DATA"))) read_lighting(s->data, s->size, t.light);
    else read_lighting(nullptr, 0, t.light);
    // The directional ambient block of a template lives in its own DALC subrecord.
    if (const auto *s = d.find(tag("DALC")); s && s->size >= 24)
        read_dalc(*s, t.light.dalc, t.light.specular, &t.light.fresnel);
    db.templates[r.form_id] = t;
    return true;
}

bool parse_cell(const esm::LoadOrder &lo, const esm::Record &r, const esm::RecordData &d, Database &db) {
    const auto *data = d.find(tag("DATA"));
    if (!data || !data->size || !(data->data[0] & 1)) return false; // not an interior
    const u16 cell_flags = data->size >= 2 ? (u16)(data->data[0] | (data->data[1] << 8)) : data->data[0];
    Interior in;
    in.i.form_id = r.form_id;
    copy_name(in.editor_id, d.zstring(tag("EDID")));
    if (cell_flags & 0x0080) in.i.flags |= OSK_ENV_INTERIORF_SHOW_SKY;
    if (cell_flags & 0x0100) in.i.flags |= OSK_ENV_INTERIORF_SKY_LIGHTING;
    in.i.lighting_template = ref_sub(lo, r, d, tag("LTMP"));
    in.i.imagespace = ref_sub(lo, r, d, tag("XCIM"));
    in.i.sky_region = ref_sub(lo, r, d, tag("XCCM"));
    read_lighting(nullptr, 0, in.i.light);
    if (const auto *s = d.find(tag("XCLL")); s && s->size >= 40) {
        read_lighting(s->data, s->size, in.i.light);
        in.has_xcll = true;
        if (s->size >= 92) in.inherit = rd_u32(s->data + 88);
    }
    db.interiors[r.form_id] = in;
    return true;
}

void resolve_interiors(Database &db) {
    for (auto &kv : db.interiors) {
        Interior &in = kv.second;
        auto it = db.templates.find(in.i.lighting_template);
        if (it == db.templates.end()) continue;
        const OskEnvLighting &t = it->second.light;
        OskEnvLighting &l = in.i.light;
        const u32 m = in.has_xcll ? in.inherit : 0x7FFu;
        if (m & 0x001) { // ambient colour (and the directional ambient set)
            std::memcpy(l.ambient, t.ambient, 3);
            std::memcpy(l.dalc, t.dalc, sizeof l.dalc);
            std::memcpy(l.specular, t.specular, 3);
            l.fresnel = t.fresnel;
        }
        if (m & 0x002) std::memcpy(l.directional, t.directional, 3);
        if (m & 0x004) {
            std::memcpy(l.fog_near_color, t.fog_near_color, 3);
            std::memcpy(l.fog_far_color, t.fog_far_color, 3);
        }
        if (m & 0x008) l.fog_near = t.fog_near;
        if (m & 0x010) l.fog_far = t.fog_far;
        if (m & 0x020) { l.dir_rot_xy = t.dir_rot_xy; l.dir_rot_z = t.dir_rot_z; }
        if (m & 0x040) l.dir_fade = t.dir_fade;
        if (m & 0x080) l.clip_distance = t.clip_distance;
        if (m & 0x100) l.fog_power = t.fog_power;
        if (m & 0x200) l.fog_max = t.fog_max;
        if (m & 0x400) { l.light_fade_begin = t.light_fade_begin; l.light_fade_end = t.light_fade_end; }
    }
}

bool read_rooms(const esm::LoadOrder &lo, std::vector<OskEnvRoom> &out, std::string *err) {
    for (const esm::Record &r : lo.records()) {
        if (r.type != tag("REFR") || r.deleted() || lo.winner(r.form_id) != &r) continue;
        esm::RecordData d;
        if (!lo.read(r, d, err)) return false;
        if (!d.find(tag("XRMR"))) continue;
        const OskEnvRoom o{r.form_id, ref_sub(lo, r, d, tag("LNAM")), ref_sub(lo, r, d, tag("INAM"))};
        if (o.lighting_template || o.imagespace) out.push_back(o);
    }
    std::sort(out.begin(), out.end(), [](const OskEnvRoom &a, const OskEnvRoom &b) { return a.ref < b.ref; });
    return true;
}

bool convert(const esm::LoadOrder &lo, Database &db, std::string *err) {
    for (u32 idx = 0; idx < lo.records().size(); idx++) {
        const esm::Record &r = lo.records()[idx];
        const u32 t = r.type;
        const bool wanted = t == tag("WTHR") || t == tag("CLMT") || t == tag("REGN") || t == tag("IMGS") ||
                            t == tag("LGTM") || t == tag("WRLD") || t == tag("GLOB") || t == tag("GMST") ||
                            (t == tag("CELL") && !r.parent_world);
        if (!wanted || lo.winner(r.form_id) != &r) continue;
        if (r.deleted()) continue;
        esm::RecordData d;
        if (!lo.read(r, d, err)) return false;
        if (t == tag("WTHR")) parse_weather(lo, r, d, db);
        else if (t == tag("CLMT")) parse_climate(lo, r, d, db);
        else if (t == tag("REGN")) parse_region(lo, r, d, db);
        else if (t == tag("IMGS")) parse_imagespace(lo, r, d, db);
        else if (t == tag("LGTM")) parse_template(lo, r, d, db);
        else if (t == tag("CELL")) parse_cell(lo, r, d, db);
        else if (t == tag("WRLD")) {
            OskEnvWorld w{};
            w.form_id = r.form_id;
            w.climate = ref_sub(lo, r, d, tag("CNAM"));
            const u32 parent = ref_sub(lo, r, d, tag("WNAM"));
            w.parent = parent;
            u16 pnam = 0;
            d.get(tag("PNAM"), pnam);
            // PNAM bit 4 = use parent climate. Parent is resolved below.
            if (parent && (pnam & 0x10)) w.climate = 0x80000000u | parent;
            db.worlds[r.form_id] = w;
        } else if (t == tag("GLOB")) {
            const std::string e = d.zstring(tag("EDID"));
            f32 v = 0;
            if (!d.get(tag("FLTV"), v)) continue;
            if (e == "TimeScale") db.timescale = v;
            else if (e == "GameHour") db.start_hour = v;
            else if (e == "GameDaysPassed") db.start_days = v;
        } else if (t == tag("GMST")) {
            const std::string e = d.zstring(tag("EDID"));
            f32 v = 0;
            if (e.empty() || e[0] != 'f' || !d.get(tag("DATA"), v)) continue;
            if (e == "fSunXExtreme") db.sun_x = v;
            else if (e == "fSunYExtreme") db.sun_y = v;
            else if (e == "fSunZExtreme") db.sun_z = v;
            else if (e == "fSunDirXExtreme") db.sun_dir_x = v;
            else if (e == "fWeatherTransAccel") db.trans_accel = v;
        }
    }
    // Worldspaces inheriting their parent's climate.
    for (auto &kv : db.worlds) {
        for (int depth = 0; depth < 4 && (kv.second.climate & 0x80000000u); depth++) {
            auto it = db.worlds.find(kv.second.climate & 0x7FFFFFFFu);
            kv.second.climate = it == db.worlds.end() ? 0 : it->second.climate;
        }
        if (kv.second.climate & 0x80000000u) kv.second.climate = 0;
    }
    resolve_interiors(db);
    return true;
}

// ---------------------------------------------------------------- serialisation
namespace {

template <typename T> OskEnvTable append(std::vector<u8> &b, const std::vector<T> &v) {
    b.resize(OSK_ALIGN_UP(b.size(), (size_t)8), 0);
    OskEnvTable t{(u32)b.size(), (u32)v.size()};
    const u8 *p = reinterpret_cast<const u8 *>(v.data());
    b.insert(b.end(), p, p + v.size() * sizeof(T));
    return t;
}

} // namespace

std::vector<u8> serialize(const Database &db) {
    std::vector<OskEnvWeather> weathers;
    std::vector<OskEnvCloud> clouds;
    std::vector<OskEnvChance> chances;
    std::vector<OskEnvClimate> climates;
    std::vector<OskEnvRegion> regions;
    std::vector<OskEnvPoly> polys;
    std::vector<OskEnvPoint> points;
    std::vector<OskEnvImagespace> imagespaces;
    std::vector<OskEnvTemplate> templates;
    std::vector<OskEnvInterior> interiors;
    std::vector<OskEnvWorld> worlds;

    std::map<u32, u32> weather_index;
    for (const auto &kv : db.weathers) { // std::map: sorted by form id
        OskEnvWeather w = kv.second.w;
        w.cloud_first = (u32)clouds.size();
        w.cloud_count = (u32)kv.second.clouds.size();
        clouds.insert(clouds.end(), kv.second.clouds.begin(), kv.second.clouds.end());
        weather_index[kv.first] = (u32)weathers.size();
        weathers.push_back(w);
    }
    auto add_chances = [&](const std::vector<Chance> &list, u32 &first, u32 &count) {
        first = (u32)chances.size();
        for (const Chance &c : list) {
            auto it = weather_index.find(c.weather);
            if (it == weather_index.end()) continue; // dangling reference
            chances.push_back({it->second, c.chance, c.global});
        }
        count = (u32)chances.size() - first;
    };
    for (const auto &kv : db.climates) {
        OskEnvClimate c = kv.second.c;
        add_chances(kv.second.list, c.chance_first, c.chance_count);
        climates.push_back(c);
    }
    for (const auto &kv : db.regions) {
        OskEnvRegion r = kv.second.r;
        add_chances(kv.second.list, r.chance_first, r.chance_count);
        r.poly_first = (u32)polys.size();
        r.poly_count = (u32)kv.second.polys.size();
        for (const auto &poly : kv.second.polys) {
            polys.push_back({(u32)points.size(), (u32)poly.size()});
            points.insert(points.end(), poly.begin(), poly.end());
        }
        regions.push_back(r);
    }
    for (const auto &kv : db.imagespaces) imagespaces.push_back(kv.second);
    for (const auto &kv : db.templates) templates.push_back(kv.second);
    for (const auto &kv : db.interiors) interiors.push_back(kv.second.i);
    for (const auto &kv : db.worlds) worlds.push_back(kv.second);

    OskEnvHeader h{};
    h.magic = OSK_ENV_MAGIC;
    h.version = OSK_ENV_VERSION;
    h.header_size = sizeof(OskEnvHeader);
    h.timescale = db.timescale;
    h.start_hour = db.start_hour;
    h.start_days_passed = db.start_days;
    h.sun_x_extreme = db.sun_x;
    h.sun_y_extreme = db.sun_y;
    h.sun_z_extreme = db.sun_z;
    h.sun_dir_x_extreme = db.sun_dir_x;
    h.weather_trans_accel = db.trans_accel;
    h.default_climate = db.default_climate;

    std::vector<u8> b(sizeof h, 0);
    h.weathers = append(b, weathers);
    h.clouds = append(b, clouds);
    h.chances = append(b, chances);
    h.climates = append(b, climates);
    h.regions = append(b, regions);
    h.polys = append(b, polys);
    h.points = append(b, points);
    h.imagespaces = append(b, imagespaces);
    h.templates = append(b, templates);
    h.interiors = append(b, interiors);
    h.worlds = append(b, worlds);
    b.resize(OSK_ALIGN_UP(b.size(), (size_t)8), 0);
    h.total_size = (u32)b.size();
    std::memcpy(b.data(), &h, sizeof h);
    return b;
}

// ---------------------------------------------------------------- dump
namespace {

void addf(std::string &s, const char *fmt, ...) {
    char buf[512];
    va_list ap;
    va_start(ap, fmt);
    std::vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    s += buf;
}
template <typename T> const T *table(const std::vector<u8> &b, OskEnvTable t) {
    return reinterpret_cast<const T *>(b.data() + t.offset);
}

} // namespace

std::string dump(const std::vector<u8> &b, const Database &db) {
    static const char *const kRows[OSK_WC_COUNT] = {
        "sky_upper", "fog_near", "unknown", "ambient", "sunlight", "sun", "stars", "sky_lower", "horizon",
        "effect_light", "cloudlod_diffuse", "cloudlod_ambient", "fog_far", "sky_statics", "water_mult",
        "sun_glare", "moon_glare"};
    std::string s;
    OskEnvHeader h;
    std::memcpy(&h, b.data(), sizeof h);
    addf(s, "env payload v%u, %u bytes\n", h.version, h.total_size);
    addf(s, "timescale %.1f start_hour %.1f days %.1f sun extremes x %.0f y %.0f z %.0f dir_x %.0f trans_accel %.1f\n",
         h.timescale, h.start_hour, h.start_days_passed, h.sun_x_extreme, h.sun_y_extreme, h.sun_z_extreme,
         h.sun_dir_x_extreme, h.weather_trans_accel);
    addf(s, "weathers %u clouds %u climates %u regions %u imagespaces %u templates %u interiors %u worlds %u\n",
         h.weathers.count, h.clouds.count, h.climates.count, h.regions.count, h.imagespaces.count,
         h.templates.count, h.interiors.count, h.worlds.count);
    const auto *we = table<OskEnvWeather>(b, h.weathers);
    const auto *cl = table<OskEnvCloud>(b, h.clouds);
    const auto *ch = table<OskEnvChance>(b, h.chances);

    const auto *cm = table<OskEnvClimate>(b, h.climates);
    for (u32 i = 0; i < h.climates.count; i++) {
        const OskEnvClimate &c = cm[i];
        addf(s, "\nCLMT %08X %s sunrise %.2f-%.2f sunset %.2f-%.2f volatility %u moons %u phase_days %u\n",
             c.form_id, c.editor_id, c.sunrise_begin, c.sunrise_end, c.sunset_begin, c.sunset_end, c.volatility,
             c.moons, c.moon_phase_days);
        for (u32 k = 0; k < c.chance_count; k++)
            addf(s, "  %3d %s\n", ch[c.chance_first + k].chance, we[ch[c.chance_first + k].weather].editor_id);
    }
    const auto *rg = table<OskEnvRegion>(b, h.regions);
    for (u32 i = 0; i < h.regions.count; i++) {
        const OskEnvRegion &r = rg[i];
        addf(s, "\nREGN %08X %s world %08X priority %u override %u polygons %u\n", r.form_id, r.editor_id,
             r.world_form_id, r.priority, r.override_flag, r.poly_count);
        for (u32 k = 0; k < r.chance_count; k++)
            addf(s, "  %3d %s\n", ch[r.chance_first + k].chance, we[ch[r.chance_first + k].weather].editor_id);
    }
    for (u32 i = 0; i < h.weathers.count; i++) {
        const OskEnvWeather &w = we[i];
        addf(s, "\nWTHR %08X %s flags 0x%X wind %u dir %u+-%u trans_delta %u glare %u precip %u/%u (SPGD %08X)\n",
             w.form_id, w.editor_id, w.flags, w.wind_speed, w.wind_dir, w.wind_dir_range, w.trans_delta,
             w.sun_glare, w.precip_begin, w.precip_end, w.precipitation);
        addf(s, "  fog day %.0f..%.0f pow %.2f max %.2f | night %.0f..%.0f pow %.2f max %.2f\n", w.fog_day_near,
             w.fog_day_far, w.fog_day_power, w.fog_day_max, w.fog_night_near, w.fog_night_far, w.fog_night_power,
             w.fog_night_max);
        addf(s, "  imagespace %08X %08X %08X %08X\n", w.imagespace[0], w.imagespace[1], w.imagespace[2],
             w.imagespace[3]);
        addf(s, "  %-17s %-11s %-11s %-11s %-11s\n", "rgb", "sunrise", "day", "sunset", "night");
        for (int row = 0; row < OSK_WC_COUNT; row++) {
            addf(s, "  %-17s", kRows[row]);
            for (int t = 0; t < OSK_TOD_COUNT; t++)
                addf(s, " %3u,%3u,%3u", w.color[row][t][0], w.color[row][t][1], w.color[row][t][2]);
            s += "\n";
        }
        static const char *const kAx[OSK_AX_COUNT] = {"dalc_x+", "dalc_x-", "dalc_y+", "dalc_y-", "dalc_z+", "dalc_z-"};
        for (int a = 0; a < OSK_AX_COUNT; a++) {
            addf(s, "  %-17s", kAx[a]);
            for (int t = 0; t < OSK_TOD_COUNT; t++)
                addf(s, " %3u,%3u,%3u", w.dalc[t][a][0], w.dalc[t][a][1], w.dalc[t][a][2]);
            s += "\n";
        }
        for (u32 k = 0; k < w.cloud_count; k++) {
            const OskEnvCloud &c = cl[w.cloud_first + k];
            addf(s, "  cloud %2u key %016llx speed %d,%d alpha %.2f %.2f %.2f %.2f colour", c.layer,
                 (unsigned long long)c.texture_key, c.speed_x, c.speed_y, c.alpha[0], c.alpha[1], c.alpha[2],
                 c.alpha[3]);
            for (int t = 0; t < OSK_TOD_COUNT; t++) addf(s, " %3u,%3u,%3u", c.color[t][0], c.color[t][1], c.color[t][2]);
            s += "\n";
        }
    }
    const auto *im = table<OskEnvImagespace>(b, h.imagespaces);
    for (u32 i = 0; i < h.imagespaces.count; i++) {
        const OskEnvImagespace &v = im[i];
        addf(s, "IMGS %08X %s sat %.2f bright %.2f contrast %.2f tint %.2f (%.2f %.2f %.2f) sunscale %.2f skyscale %.2f white %.2f\n",
             v.form_id, v.editor_id, v.saturation, v.brightness, v.contrast, v.tint_amount, v.tint[0], v.tint[1],
             v.tint[2], v.sunlight_scale, v.sky_scale, v.white);
    }
    for (const auto &kv : db.interiors) {
        const OskEnvInterior &c = kv.second.i;
        addf(s, "CELL %08X %s ltmp %08X imgs %08X amb %u,%u,%u dir %u,%u,%u fog %.0f..%.0f\n", c.form_id,
             kv.second.editor_id, c.lighting_template, c.imagespace, c.light.ambient[0], c.light.ambient[1],
             c.light.ambient[2], c.light.directional[0], c.light.directional[1], c.light.directional[2],
             c.light.fog_near, c.light.fog_far);
    }
    return s;
}

} // namespace env
} // namespace osk
