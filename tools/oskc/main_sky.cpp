// osk-sky (T-SKY): meshes/sky/clouds.nif -> sky.osk (OSKY cloud-layer geometry, shared/include/osk/sky.h) + report.
//   osk-sky [--data DIR] [--outdir DIR] [--out sky.osk] [--env env.osk] [--grid W H]
//   osk-sky --stars [--data DIR] [--outdir DIR] [--out stars.osk]
//   osk-sky --statics [--data DIR] [--outdir DIR] [--out skyfx_table.osk] [--plugins LIST]
// --stars: meshes/sky/stars.nif -> stars.osk (star dome, same layout) + stars_textures.txt (star and moon textures, for
// osk-tex --list) + stars_report.txt; nothing else is built.
// --statics (C6): the weathers' sky models (WTHR MODL, osk/sky.h "Weather sky models") -> a pak with the table alone,
// plus skyfx_meshes.txt (the models, for osk-mesh --list) and skyfx_textures.txt (the precipitation textures of the
// SPGD records the weathers use, for osk-mesh --tex-list). scripts/convert_all.py merges the three into skyfx.osk.
// The Skyrim Data dir (Meshes BSA) is opened read-only. With --env, the report adds the PREDICTED cloud fragment count
// of every weather (enabled layers x their screen coverage, camera at pitch 0 and 20 degrees, 8 headings averaged).
#include "bsa.h"
#include "esm_reader.h"
#include "plugin_list.h"
#include "nif.h"
#include "pak_read.h"
#include "sky_convert.h"
#include "texture_driver.h"
#include "util.h"

#include "common/pak_writer.h"

#include <osk/env.h>
#include <osk/hash.h>
#include <osk/pak.h>

#include <algorithm>
#include <cmath>
#include <map>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

using namespace oska;

static int usage() {
    std::fprintf(stderr, "usage: osk-sky [--data DIR] [--outdir DIR] [--out sky.osk] [--env env.osk] [--grid W H]\n");
    std::fprintf(stderr, "       osk-sky --stars [--data DIR] [--outdir DIR] [--out stars.osk] [--grid W H]\n");
    std::fprintf(stderr, "       osk-sky --statics [--data DIR] [--outdir DIR] [--out skyfx_table.osk] [--plugins LIST]\n");
    return 2;
}

static int build_stars(const std::string &data, const std::string &outdir, std::string out, u32 gw, u32 gh) {
    if (out.empty()) out = outdir + "/stars.osk";
    const std::string src = "meshes/sky/stars.nif";
    BsaSet set;
    std::string err;
    std::vector<u8> bytes;
    NifFile nif;
    SkyBuildResult res;
    if (!set.open_data_dir(data, {"Meshes", "Textures"}, &err) || !set.extract(src, bytes, &err) ||
        !nif_parse(bytes.data(), bytes.size(), NifParseOptions{}, nif, err) ||
        !sky_build_stars(nif, osk_path_key(src.c_str()), res, err)) {
        std::fprintf(stderr, "error: %s: %s\n", src.c_str(), err.c_str());
        return 1;
    }
    std::vector<std::string> tex = res.textures;
    for (u32 m = 0; m < 2; m++)
        for (u32 p = 0; p < 8; p++) tex.push_back(osk_sky_moon_texture(m, p));
    std::string list;
    for (const std::string &t : tex) {
        if (!set.find(t)) { std::fprintf(stderr, "error: texture %s is not in the BSAs\n", t.c_str()); return 1; }
        list += t + "\n";
    }
    osk::PakWriter pw;
    if (!pw.open(out) ||
        !pw.add(osk_path_key(OSK_SKY_STARS_KEY_PATH), OSK_ASSET_RAW, res.payload.data(), res.payload.size(),
                OSK_SKY_STARS_KEY_PATH) ||
        !pw.finish() || !write_text(outdir + "/stars_textures.txt", list)) {
        std::fprintf(stderr, "error: cannot write %s or %s/stars_textures.txt\n", out.c_str(), outdir.c_str());
        return 1;
    }
    // PREDICTED screen coverage (geometric, pixels above the horizon, unrotated dome): camera pitch 0 and 20 degrees
    std::string rep = "osk-sky --stars: " + src + " -> " + out + "\nlayer name                          verts  tris  elev(deg)     u range        v range      screens@p0 screens@p20  texture\n";
    const f32 kPi = 3.14159265f;
    std::vector<double> cov[2];
    for (int p = 0; p < 2; p++) {
        cov[p].assign(res.layers.size(), 0);
        for (int y = 0; y < 8; y++) {
            SkyCoverage c = sky_coverage(res.payload, y * kPi / 4, p * 20.0f * kPi / 180.0f, 65.0f * kPi / 180.0f, gw, gh);
            for (size_t l = 0; l < res.layers.size(); l++) cov[p][l] += c.covered[l] / (8.0 * gw * gh);
        }
    }
    char line[512];
    for (size_t i = 0; i < res.layers.size(); i++) {
        const SkyLayerStats &s = res.layers[i];
        std::snprintf(line, sizeof line, "%5zu %-28s %6u %5u  %5.1f..%5.1f  %6.2f..%6.2f  %6.2f..%6.2f  %10.2f %11.2f  %s\n", i,
                      s.name.c_str(), s.src_verts, s.tris, s.el_min, s.el_max, s.u_min, s.u_max, s.v_min, s.v_max,
                      cov[0][i], cov[1][i], res.textures[i].c_str());
        rep += line;
    }
    if (!write_text(outdir + "/stars_report.txt", rep)) { std::fprintf(stderr, "error: cannot write the report\n"); return 1; }
    std::printf("wrote %s (%zu B payload, %zu layers), stars_textures.txt (%zu textures), stars_report.txt\n", out.c_str(),
                res.payload.size(), res.layers.size(), tex.size());
    return 0;
}

// The night models' fade, game hours. MEASURED in Skyrim LE (scripts/skyrim_ref.py, SkyrimClear_A over the Throat of the
// World and at Whiterun, frames 12-15 s after `set gamehour`, see HANDOFF.md task C6): none at 19:00 and 19:30, full at
// 20:00 .. 04:30 (faint at 04:30 at the Throat), none at 05:00. Skyrim.esm's GMST fAuroraFadeInStart (19.0) is not where
// the auroras show (they are invisible at 19:30), so it is reported, not used.
static const f32 kAuroraFadeInStart = 19.5f, kAuroraFadeInEnd = 20.0f, kAuroraFadeOutStart = 4.5f, kAuroraFadeOutEnd = 5.0f;

static int build_statics(const std::string &data, const std::string &outdir, std::string out, std::string plugins) {
    using namespace osk;
    using esm::tag;
    if (out.empty()) out = outdir + "/skyfx_table.osk";
    esm::LoadOrder lo;
    std::string err;
    plugins = esm::resolve_plugins_or_die(data, plugins);
    for (size_t p = 0; p <= plugins.size();) {
        size_t c = plugins.find(',', p);
        if (c == std::string::npos) c = plugins.size();
        const std::string name = plugins.substr(p, c - p);
        p = c + 1;
        if (!name.empty() && !lo.add_file(data + "/" + name, &err)) { std::fprintf(stderr, "error: %s\n", err.c_str()); return 1; }
    }
    if (!lo.build(&err)) { std::fprintf(stderr, "error: %s\n", err.c_str()); return 1; }
    OskSkyStaticsHeader h{};
    h.magic = OSK_SKY_STATICS_MAGIC;
    h.version = OSK_SKY_STATICS_VERSION;
    h.fade_in_start = kAuroraFadeInStart, h.fade_in_end = kAuroraFadeInEnd;
    h.fade_out_start = kAuroraFadeOutStart, h.fade_out_end = kAuroraFadeOutEnd;
    std::vector<OskSkyStatic> rows;
    std::map<std::string, int> models;           // model path -> weathers using it
    std::map<u32, std::string> weather_names;
    std::vector<u32> spgd_used;
    std::string gmsts;                           // the aurora GMSTs the plugins carry (reported only)
    std::map<u32, std::string> spgd_tex;         // SPGD form id -> its texture
    for (const esm::Record &r : lo.records()) {
        const bool w = r.type == tag("WTHR"), g = r.type == tag("GMST"), sp = r.type == tag("SPGD");
        if (!(w || g || sp) || r.deleted() || lo.winner(r.form_id) != &r) continue;
        esm::RecordData d;
        if (!lo.read(r, d, &err)) { std::fprintf(stderr, "error: %s\n", err.c_str()); return 1; }
        if (g) {
            const std::string e = d.zstring(tag("EDID"));
            f32 v = 0;
            if (e.compare(0, 7, "fAurora") == 0 && d.get(tag("DATA"), v)) gmsts += e + " " + std::to_string(v) + "\n";
            continue;
        }
        if (sp) { /* the flakes' textures only: rain keeps the engine's plain streak (gfx_weather.c) */
            const std::string t = d.zstring(tag("ICON"));
            const esm::Subrecord *sd = d.find(tag("DATA"));
            u32 type = 0;
            if (sd && sd->size >= 40) std::memcpy(&type, sd->data + 36, 4);
            if (!t.empty() && type != 0) spgd_tex[r.form_id] = esm::normalize_asset_path(t, "textures/");
            continue;
        }
        u32 mnam = 0;
        if (d.get(tag("MNAM"), mnam) && mnam) spgd_used.push_back(lo.resolve(r.plugin, mnam));
        const std::string m = d.zstring(tag("MODL"));
        if (m.empty()) continue;
        const esm::Subrecord *ds = d.find(tag("DATA"));
        const u8 flags = ds && ds->size > 11 ? ds->data[11] : 0;
        const std::string path = esm::normalize_asset_path(m, "meshes/");
        OskSkyStatic e{};
        e.weather = r.form_id;
        e.flags = (flags & 0x10) ? OSK_SKY_STATIC_ALWAYS : 0u;
        e.model = osk_path_key(path.c_str());
        rows.push_back(e);
        models[path]++;
        weather_names[r.form_id] = d.zstring(tag("EDID")) + " " + path + ((flags & 0x10) ? " (always)" : " (night)");
    }
    std::sort(rows.begin(), rows.end(), [](const OskSkyStatic &a, const OskSkyStatic &b) { return a.weather < b.weather; });
    h.count = (u16)rows.size();
    std::vector<u8> payload(sizeof h + rows.size() * sizeof(OskSkyStatic));
    std::memcpy(payload.data(), &h, sizeof h);
    if (!rows.empty()) std::memcpy(payload.data() + sizeof h, rows.data(), rows.size() * sizeof(OskSkyStatic));
    std::string mlist, tlist, rep;
    for (const auto &m : models) mlist += m.first + "\n";
    std::vector<std::string> tex;
    for (u32 f : spgd_used) {
        auto it = spgd_tex.find(f);
        if (it != spgd_tex.end() && std::find(tex.begin(), tex.end(), it->second) == tex.end()) tex.push_back(it->second);
    }
    std::sort(tex.begin(), tex.end());
    for (const std::string &t : tex) tlist += t + "\n";
    char line[256];
    std::snprintf(line, sizeof line, "osk-sky --statics: %zu weathers with a sky model, %zu models, %zu precipitation textures\n"
                  "night models: fade in %.2f..%.2f h, out %.2f..%.2f h\n", rows.size(), models.size(), tex.size(),
                  (double)h.fade_in_start, (double)h.fade_in_end, (double)h.fade_out_start, (double)h.fade_out_end);
    rep = line;
    if (!gmsts.empty()) rep += "plugin GMSTs (not used, see the fade constants):\n" + gmsts;
    for (const auto &w : weather_names) {
        std::snprintf(line, sizeof line, "  %08X %s\n", w.first, w.second.c_str());
        rep += line;
    }
    for (const std::string &t : tex) rep += "  texture " + t + "\n";
    osk::PakWriter pw;
    if (!pw.open(out) ||
        !pw.add(osk_path_key(OSK_SKY_STATICS_KEY_PATH), OSK_ASSET_RAW, payload.data(), payload.size(), OSK_SKY_STATICS_KEY_PATH) ||
        !pw.finish() || !write_text(outdir + "/skyfx_meshes.txt", mlist) || !write_text(outdir + "/skyfx_textures.txt", tlist) ||
        !write_text(outdir + "/skyfx_report.txt", rep)) {
        std::fprintf(stderr, "error: cannot write %s or the lists in %s\n", out.c_str(), outdir.c_str());
        return 1;
    }
    std::fputs(rep.c_str(), stdout);
    return 0;
}

int main(int argc, char **argv) {
    std::string data = default_skyrim_data_dir(), outdir = default_out_dir(), out, env_path, plugins = "Skyrim.esm,Update.esm";
    u32 gw = 240, gh = 136;
    bool stars = false, statics = false;
    for (int i = 1; i < argc; i++) {
        std::string a = argv[i];
        auto next = [&]() -> std::string {
            if (i + 1 >= argc) { std::fprintf(stderr, "missing value for %s\n", a.c_str()); std::exit(2); }
            return argv[++i];
        };
        if (a == "--data") data = next();
        else if (a == "--outdir") outdir = next();
        else if (a == "--out") out = next();
        else if (a == "--stars") stars = true;
        else if (a == "--statics") statics = true;
        else if (a == "--plugins") plugins = next();
        else if (a == "--env") env_path = next();
        else if (a == "--grid") { gw = (u32)std::atoi(next().c_str()); gh = (u32)std::atoi(next().c_str()); }
        else return usage();
    }
    if (gw < 16 || gh < 16) return usage();
    make_dirs(outdir);
    if (stars) return build_stars(data, outdir, out, gw, gh);
    if (statics) return build_statics(data, outdir, out, plugins);
    if (out.empty()) out = outdir + "/sky.osk";

    const std::string src = "meshes/sky/clouds.nif";
    BsaSet set;
    std::string err;
    if (!set.open_data_dir(data, {"Meshes"}, &err)) { std::fprintf(stderr, "error: %s\n", err.c_str()); return 1; }
    std::vector<u8> nif_bytes;
    if (!set.extract(src, nif_bytes, &err)) { std::fprintf(stderr, "error: %s: %s\n", src.c_str(), err.c_str()); return 1; }
    NifFile nif;
    if (!nif_parse(nif_bytes.data(), nif_bytes.size(), NifParseOptions{}, nif, err)) {
        std::fprintf(stderr, "error: %s: %s\n", src.c_str(), err.c_str());
        return 1;
    }
    SkyBuildResult res;
    if (!sky_build(nif, osk_path_key(src.c_str()), res, err)) { std::fprintf(stderr, "error: %s\n", err.c_str()); return 1; }

    osk::PakWriter pw;
    if (!pw.open(out) ||
        !pw.add(osk_path_key(OSK_SKY_KEY_PATH), OSK_ASSET_RAW, res.payload.data(), res.payload.size(), OSK_SKY_KEY_PATH) ||
        !pw.finish()) {
        std::fprintf(stderr, "error: cannot write %s\n", out.c_str());
        return 1;
    }

    // ---- report
    std::string rep;
    char line[512];
    std::snprintf(line, sizeof line, "osk-sky: %s -> %s (%zu B payload, %zu layers, %u non-cloud shapes skipped)\n\n",
                  src.c_str(), out.c_str(), res.payload.size(), res.layers.size(), res.skipped_non_cloud);
    rep += line;
    rep += "layer name                          verts  tris dropped0a  elev(deg)     u range        v range      sr(z>0) a*sr\n";
    u32 tv = 0, tt = 0, td = 0;
    for (size_t i = 0; i < res.layers.size(); i++) {
        const SkyLayerStats &s = res.layers[i];
        std::snprintf(line, sizeof line, "%5zu %-28s %6u %5u %9u  %5.1f..%5.1f  %6.2f..%6.2f  %6.2f..%6.2f  %6.3f %6.3f\n", i,
                      s.name.c_str(), s.src_verts, s.tris, s.dropped_zero_alpha, s.el_min, s.el_max, s.u_min, s.u_max,
                      s.v_min, s.v_max, s.solid_angle, s.alpha_solid_angle);
        rep += line;
        tv += s.src_verts; tt += s.tris; td += s.dropped_zero_alpha;
    }
    std::snprintf(line, sizeof line, "total %34u %5u %9u   (upper hemisphere = 6.283 sr)\n\n", tv, tt, td);
    rep += line;

    // Screen coverage (PREDICTED, geometric): fragments per layer at 960x544, sky above the horizon only.
    const f32 kPi = 3.14159265f, fov = 65.0f * kPi / 180.0f;
    const f32 pitches[2] = {0.0f, 20.0f * kPi / 180.0f};
    const double scale = (960.0 * 544.0) / ((double)gw * gh);
    std::vector<double> frag[2], afrag[2];
    double sky_px[2] = {0, 0};
    for (int p = 0; p < 2; p++) {
        frag[p].assign(res.layers.size(), 0);
        afrag[p].assign(res.layers.size(), 0);
        for (int y = 0; y < 8; y++) {
            SkyCoverage c = sky_coverage(res.payload, y * kPi / 4, pitches[p], fov, gw, gh);
            sky_px[p] += c.sky_pixels * scale / 8;
            for (size_t l = 0; l < res.layers.size(); l++) {
                frag[p][l] += c.covered[l] * scale / 8;
                afrag[p][l] += c.alpha_sum[l] * scale / 8;
            }
        }
    }
    std::snprintf(line, sizeof line,
                  "PREDICTED screen coverage, 960x544, horizontal FOV 65 deg at 4:3 (engine default), 8 headings averaged,\n"
                  "only pixels above the horizon (terrain/buildings hide the rest: an upper bound). Sky pixels: pitch 0 %.0f "
                  "(%.0f%%), pitch 20 %.0f (%.0f%%).\nlayer  frags@p0  frags@p20  (alpha-weighted p0)\n",
                  sky_px[0], 100.0 * sky_px[0] / 522240.0, sky_px[1], 100.0 * sky_px[1] / 522240.0);
    rep += line;
    for (size_t l = 0; l < res.layers.size(); l++) {
        std::snprintf(line, sizeof line, "%5zu %9.0f %10.0f  (%9.0f)\n", l, frag[0][l], frag[1][l], afrag[0][l]);
        rep += line;
    }

    if (!env_path.empty()) {
        PakReader pr;
        std::vector<u8> env;
        if (!pr.open(env_path, &err) || !pr.read(osk_path_key(OSK_ENV_KEY_PATH), env, &err)) {
            std::fprintf(stderr, "warning: --env %s: %s\n", env_path.c_str(), err.c_str());
        } else {
            OskEnvHeader eh;
            std::memcpy(&eh, env.data(), sizeof eh);
            rep += "\nPREDICTED cloud fragments per weather (layers enabled with alpha > 1/255 at that time of day; fill in\n"
                   "screens = fragments / 522240; p0 / p20 = camera pitch). One alpha-blended draw per layer.\n"
                   "weather                          tod      layers  screens@p0 screens@p20\n";
            static const char *tods[4] = {"sunrise", "day", "sunset", "night"};
            for (u32 wi = 0; wi < eh.weathers.count; wi++) {
                OskEnvWeather w;
                std::memcpy(&w, env.data() + eh.weathers.offset + wi * sizeof w, sizeof w);
                if (!w.cloud_count) continue;
                for (int t = 0; t < 4; t++) {
                    double s0 = 0, s20 = 0;
                    u32 n = 0;
                    for (u32 k = 0; k < w.cloud_count; k++) {
                        OskEnvCloud c;
                        std::memcpy(&c, env.data() + eh.clouds.offset + (w.cloud_first + k) * sizeof c, sizeof c);
                        if (c.layer >= res.layers.size() || !(c.alpha[t] > 1.0f / 255.0f)) continue;
                        n++;
                        s0 += frag[0][c.layer];
                        s20 += frag[1][c.layer];
                    }
                    std::snprintf(line, sizeof line, "%-32s %-8s %6u  %10.2f %11.2f\n", w.editor_id, tods[t], n,
                                  s0 / 522240.0, s20 / 522240.0);
                    rep += line;
                }
            }
        }
    }

    std::string rp = outdir + "/sky_report.txt";
    if (!write_text(rp, rep)) { std::fprintf(stderr, "error: cannot write %s\n", rp.c_str()); return 1; }
    std::printf("wrote %s (%zu B payload, %zu layers, %u verts, %u tris, %u zero-alpha tris dropped) and %s\n", out.c_str(),
                res.payload.size(), res.layers.size(), tv, tt, td, rp.c_str());
    return 0;
}
