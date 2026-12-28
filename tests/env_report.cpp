// env_report: evaluate the engine/env runtime on a converted env.osk and write the Riverwood
// validation table (docs/env/RIVERWOOD_WEATHER.md). Not a ctest: it needs the user's converted data.
//
//   env_report [env.osk] [out.md]
#include "env/env.h"

#include <osk/hash.h>
#include <osk/pak.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

static const f32 kRiverwood[2] = {21941.0f, -44792.0f}; // map marker 0x000162A4
static const f32 kWhiterun[2] = {18500.0f, -9000.0f};
static const f32 kHours[4] = {6.0f, 12.0f, 18.0f, 0.0f};

static bool load(const char *path, std::vector<u64> &mem, u32 &size) {
    FILE *f = std::fopen(path, "rb");
    if (!f) return false;
    OskPakHeader h;
    bool ok = std::fread(&h, sizeof h, 1, f) == 1 && h.magic == OSK_PAK_MAGIC;
    for (u32 i = 0; ok && i < h.entry_count; i++) {
        OskPakEntry e;
        ok = std::fseek(f, (long)(h.toc_offset + i * sizeof e), SEEK_SET) == 0 && std::fread(&e, sizeof e, 1, f) == 1;
        if (!ok || e.key != osk_path_key(OSK_ENV_KEY_PATH)) continue;
        size = e.size;
        mem.resize((size + 7) / 8);
        ok = std::fseek(f, (long)e.offset, SEEK_SET) == 0 && std::fread(mem.data(), 1, size, f) == size;
        std::fclose(f);
        return ok;
    }
    std::fclose(f);
    return false;
}

static void rgb(FILE *o, const f32 *c) {
    std::fprintf(o, " %d,%d,%d |", (int)std::lround(c[0] * 255), (int)std::lround(c[1] * 255),
                 (int)std::lround(c[2] * 255));
}

static const char *weather_name(const OskEnv &e, u32 id) {
    const OskEnvWeather *w = osk_env_find_weather(&e, id);
    return w ? w->editor_id : "?";
}

static void row_rgb(FILE *o, const char *name, const OskEnvState *s, const f32 *(*get)(const OskEnvState &)) {
    std::fprintf(o, "| %s |", name);
    for (int i = 0; i < 4; i++) rgb(o, get(s[i]));
    std::fputc('\n', o);
}

template <typename F> static void row_f(FILE *o, const char *name, const char *fmt, const OskEnvState *s, F get) {
    std::fprintf(o, "| %s |", name);
    for (int i = 0; i < 4; i++) {
        std::fputc(' ', o);
        std::fprintf(o, fmt, (double)get(s[i]));
        std::fputs(" |", o);
    }
    std::fputc('\n', o);
}

static void row_vec(FILE *o, const char *name, const OskEnvState *s, const f32 *(*get)(const OskEnvState &)) {
    std::fprintf(o, "| %s |", name);
    for (int i = 0; i < 4; i++) {
        const f32 *v = get(s[i]);
        std::fprintf(o, " %.3f, %.3f, %.3f |", (double)v[0], (double)v[1], (double)v[2]);
    }
    std::fputc('\n', o);
}

static void ambient_row(FILE *o, const char *name, const OskEnvState *s, f32 nx, f32 ny, f32 nz) {
    std::fprintf(o, "| %s |", name);
    for (int i = 0; i < 4; i++) {
        f32 c[3];
        for (int k = 0; k < 3; k++) {
            const f32 *m = s[i].ambient_matrix[k];
            c[k] = m[0] * nx + m[1] * ny + m[2] * nz + m[3];
        }
        rgb(o, c);
    }
    std::fputc('\n', o);
}

static const char *kHeader = "| value | 06:00 | 12:00 | 18:00 | 00:00 |\n|---|---|---|---|---|\n";

static void table(FILE *o, const OskEnvState *s) {
    std::fputs(kHeader, o);
    std::fprintf(o, "| ToD weights (rise/day/set/night) |");
    for (int i = 0; i < 4; i++)
        std::fprintf(o, " %.2f / %.2f / %.2f / %.2f |", (double)s[i].tod_weight[0], (double)s[i].tod_weight[1],
                     (double)s[i].tod_weight[2], (double)s[i].tod_weight[3]);
    std::fputc('\n', o);
    row_vec(o, "light dir (x east, y north, z up)", s, [](const OskEnvState &v) -> const f32 * { return v.light_dir; });
    row_vec(o, "sun disc dir", s, [](const OskEnvState &v) -> const f32 * { return v.sun_dir; });
    row_rgb(o, "sunlight (directional)", s, [](const OskEnvState &v) -> const f32 * { return v.sunlight; });
    row_vec(o, "sun colour x HDR scale (OSK_F_SUN_COLOR, 0..1 units)", s,
            [](const OskEnvState &v) -> const f32 * { return v.sun_color; });
    row_rgb(o, "ambient mean (FrameView)", s, [](const OskEnvState &v) -> const f32 * { return v.ambient; });
    ambient_row(o, "ambient on floor (n=+Z)", s, 0, 0, 1);
    ambient_row(o, "ambient on ceiling (n=-Z)", s, 0, 0, -1);
    ambient_row(o, "ambient on wall facing east", s, 1, 0, 0);
    row_rgb(o, "fog near colour", s, [](const OskEnvState &v) -> const f32 * { return v.fog_near_color; });
    row_rgb(o, "fog far colour (FrameView)", s, [](const OskEnvState &v) -> const f32 * { return v.fog_far_color; });
    row_f(o, "fog near", "%.0f", s, [](const OskEnvState &v) { return v.fog_near; });
    row_f(o, "fog far", "%.0f", s, [](const OskEnvState &v) { return v.fog_far; });
    row_f(o, "fog power", "%.2f", s, [](const OskEnvState &v) { return v.fog_power; });
    row_f(o, "fog max", "%.2f", s, [](const OskEnvState &v) { return v.fog_max; });
    row_rgb(o, "sky upper", s, [](const OskEnvState &v) -> const f32 * { return v.colors[OSK_WC_SKY_UPPER]; });
    row_rgb(o, "horizon", s, [](const OskEnvState &v) -> const f32 * { return v.colors[OSK_WC_HORIZON]; });
    row_rgb(o, "sky lower", s, [](const OskEnvState &v) -> const f32 * { return v.colors[OSK_WC_SKY_LOWER]; });
    row_rgb(o, "sun disc colour", s, [](const OskEnvState &v) -> const f32 * { return v.colors[OSK_WC_SUN]; });
    row_rgb(o, "sun glare colour", s, [](const OskEnvState &v) -> const f32 * { return v.colors[OSK_WC_SUN_GLARE]; });
    row_rgb(o, "stars", s, [](const OskEnvState &v) -> const f32 * { return v.colors[OSK_WC_STARS]; });
    row_rgb(o, "effect lighting", s, [](const OskEnvState &v) -> const f32 * { return v.colors[OSK_WC_EFFECT_LIGHTING]; });
    row_rgb(o, "water multiplier", s, [](const OskEnvState &v) -> const f32 * { return v.colors[OSK_WC_WATER_MULT]; });
    row_f(o, "imagespace saturation", "%.3f", s, [](const OskEnvState &v) { return v.image.saturation; });
    row_f(o, "imagespace brightness", "%.3f", s, [](const OskEnvState &v) { return v.image.brightness; });
    row_f(o, "imagespace contrast", "%.3f", s, [](const OskEnvState &v) { return v.image.contrast; });
    row_f(o, "tint amount", "%.3f", s, [](const OskEnvState &v) { return v.image.tint_amount; });
    row_vec(o, "tint colour (0..1)", s, [](const OskEnvState &v) -> const f32 * { return v.image.tint; });
    row_f(o, "HDR sunlight scale (T-LIGHT: applied to the sun)", "%.2f", s, [](const OskEnvState &v) { return v.image.sunlight_scale; });
    row_f(o, "HDR white (tonemap)", "%.2f", s, [](const OskEnvState &v) { return v.image.white; });
    row_f(o, "HDR sky scale (added to the sky)", "%.2f", s, [](const OskEnvState &v) { return v.image.sky_scale; });
    row_f(o, "grade pivot (estimate)", "%.3f", s, [](const OskEnvState &v) { return v.grade_avg_luma; });
    row_f(o, "tonemap gain at the pivot", "%.3f", s, [](const OskEnvState &v) { return v.grade_tone; });
    row_vec(o, "grade of mid grey 0.5", s, [](const OskEnvState &v) -> const f32 * {
        static f32 out[4][3];
        static int n = 0;
        f32 *r = out[n++ & 3];
        for (int k = 0; k < 3; k++) r[k] = 0.5f * (v.grade[k][0] + v.grade[k][1] + v.grade[k][2]) + v.grade[k][3];
        return r;
    });
}

static void sample(OskEnv &e, OskEnvState *s) {
    for (int i = 0; i < 4; i++) {
        osk_env_set_time(&e, kHours[i], 1);
        osk_env_evaluate(&e, &s[i]);
    }
}

int main(int argc, char **argv) {
    std::string fallback = std::string(std::getenv("OSK_DATA") ? std::getenv("OSK_DATA")
                                       : (std::string(std::getenv("HOME") ? std::getenv("HOME") : ".") +
                                          "/OpenSK-Vita-data").c_str()) + "/env.osk";
    const char *in = argc > 1 ? argv[1] : fallback.c_str();
    std::vector<u64> mem;
    u32 size = 0;
    OskEnv e;
    if (!load(in, mem, size) || osk_env_init(&e, mem.data(), size) != OSK_OK) {
        std::fprintf(stderr, "cannot load %s\n", in);
        return 1;
    }
    FILE *o = argc > 2 ? std::fopen(argv[2], "w") : stdout;
    if (!o) return 1;

    std::fputs("# Riverwood weather reference values\n\n"
               "Generated by `build/host/tests/env_report <env.osk> docs/env/RIVERWOOD_WEATHER.md` from the\n"
               "converted data (Skyrim.esm + Update.esm) through the `engine/env` runtime. Colours are 0..255 in\n"
               "gamma space, as the records store them; directions are unit vectors. These are the engine's\n"
               "values, not measurements from the PC game: see WEATHER_NOTES.md for what is verified.\n\n",
               o);

    osk_env_set_position(&e, kRiverwood[0], kRiverwood[1]);
    if (osk_env_set_exterior(&e, 0x3C) != OSK_OK) return 1;
    const OskEnvClimate *c = osk_env_current_climate(&e);
    const OskEnvRegion *rg = (const OskEnvRegion *)(const void *)(e.base + e.hdr->regions.offset);
    const OskEnvChance *ch = (const OskEnvChance *)(const void *)(e.base + e.hdr->chances.offset);
    const OskEnvWeather *we = (const OskEnvWeather *)(const void *)(e.base + e.hdr->weathers.offset);
    std::fprintf(o, "## Selection\n\n- Worldspace Tamriel (0000003C), climate %s (%08X): sunrise %.2f-%.2f, sunset %.2f-%.2f.\n",
                 c->editor_id, c->form_id, (double)c->sunrise_begin, (double)c->sunrise_end, (double)c->sunset_begin,
                 (double)c->sunset_end);
    for (int k = 0; k < 2; k++) {
        const f32 *p = k ? kWhiterun : kRiverwood;
        osk_env_set_position(&e, p[0], p[1]);
        OskEnvState tmp;
        osk_env_update(&e, 0.0f, &tmp);
        std::fprintf(o, "- %s (%.0f, %.0f): ", k ? "Whiterun plains" : "Riverwood", (double)p[0], (double)p[1]);
        if (e.region == OSK_ENV_NONE) {
            std::fputs("no weather region.\n", o);
            continue;
        }
        const OskEnvRegion &r = rg[e.region];
        std::fprintf(o, "region %s (%08X, priority %u):", r.editor_id, r.form_id, r.priority);
        for (u32 i = 0; i < r.chance_count; i++)
            std::fprintf(o, " %s %d%%%s", we[ch[r.chance_first + i].weather].editor_id, ch[r.chance_first + i].chance,
                         i + 1 < r.chance_count ? "," : ".\n");
    }
    osk_env_set_position(&e, kRiverwood[0], kRiverwood[1]);

    OskEnvState s[4];
    const u32 shown[] = {0x0000081A, 0x00012F89, 0x000C821E};
    for (u32 id : shown) {
        if (osk_env_force_weather(&e, id, 1) != OSK_OK) continue;
        sample(e, s);
        std::fprintf(o, "\n## %s (%08X)%s\n\n", weather_name(e, id), id,
                     id == 0x81A ? ": reference Riverwood weather (joint most likely in its region)" : "");
        table(o, s);
        if (id == 0x81A) {
            std::fputs("\nClouds (up to 8, most opaque first; layer number is Skyrim's draw order):\n\n"
                       "| hour | layer: alpha, rgb |\n|---|---|\n", o);
            for (int i = 0; i < 4; i++) {
                std::fprintf(o, "| %02d:00 |", (int)kHours[i]);
                for (u32 k = 0; k < s[i].cloud_count; k++) {
                    const OskEnvCloudState &cl = s[i].clouds[k];
                    std::fprintf(o, " %u: %.2f (%d,%d,%d);", cl.layer, (double)cl.alpha,
                                 (int)std::lround(cl.color[0] * 255), (int)std::lround(cl.color[1] * 255),
                                 (int)std::lround(cl.color[2] * 255));
                }
                std::fputs(" |\n", o);
            }
        }
    }
    osk_env_release_weather(&e);

    const u32 cells[] = {0x000133C6, 0x000371DE};
    const char *names[] = {"RiverwoodSleepingGiantInn", "BleakFallsBarrow01"};
    std::fputs("\n## Interiors\n\n| value | Sleeping Giant Inn | Bleak Falls Barrow |\n|---|---|---|\n", o);
    OskEnvState in_s[2];
    for (int i = 0; i < 2; i++) {
        if (osk_env_set_interior(&e, cells[i]) != OSK_OK) {
            std::fprintf(stderr, "missing interior %s\n", names[i]);
            return 1;
        }
        osk_env_evaluate(&e, &in_s[i]);
    }
    struct Row { const char *n; const f32 *a, *b; };
    const Row rows[] = {{"directional colour", in_s[0].sunlight, in_s[1].sunlight},
                        {"ambient mean", in_s[0].ambient, in_s[1].ambient},
                        {"fog near colour", in_s[0].fog_near_color, in_s[1].fog_near_color},
                        {"fog far colour", in_s[0].fog_far_color, in_s[1].fog_far_color}};
    for (const Row &r : rows) {
        std::fprintf(o, "| %s |", r.n);
        rgb(o, r.a);
        rgb(o, r.b);
        std::fputc('\n', o);
    }
    std::fprintf(o, "| fog near / far | %.0f / %.0f | %.0f / %.0f |\n", (double)in_s[0].fog_near, (double)in_s[0].fog_far,
                 (double)in_s[1].fog_near, (double)in_s[1].fog_far);
    std::fprintf(o, "| fog power / max | %.2f / %.2f | %.2f / %.2f |\n", (double)in_s[0].fog_power,
                 (double)in_s[0].fog_max, (double)in_s[1].fog_power, (double)in_s[1].fog_max);
    std::fprintf(o, "| saturation / brightness / contrast | %.2f / %.2f / %.2f | %.2f / %.2f / %.2f |\n",
                 (double)in_s[0].image.saturation, (double)in_s[0].image.brightness, (double)in_s[0].image.contrast,
                 (double)in_s[1].image.saturation, (double)in_s[1].image.brightness, (double)in_s[1].image.contrast);
    if (o != stdout) std::fclose(o);
    return 0;
}
