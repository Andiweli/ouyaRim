// Weather/imagespace -> ShFrame for osk-view. Owner: E2.
// Source: the text dump written by the env converter (osk-env, branch t3/weather-sky-runtime):
// <data>/env_dump.txt with WTHR blocks (fog distances/power/max, 4 time-of-day colour columns
// sunrise/day/sunset/night, DALC rows) and IMGS lines (cinematic + HDR scales). Parsing the dump
// keeps osk-view independent of the (not yet merged) binary env payload layout.
#pragma once

#include "shade.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>

namespace osk {

struct Weather {
    std::string name;
    float fog_day[4] = {1200, 60000, 1, 1};   // near, far, power, max
    float fog_night[4] = {1200, 40000, 1, 1};
    unsigned imagespace[4] = {0, 0, 0, 0};   // sunrise, day, sunset, night
    std::map<std::string, std::vector<V3>> rgb;  // row name -> 4 colours (0..1)
};

struct ImageSpace {
    float sat = 1, bright = 1, contrast = 1, tint_amount = 0;
    V3 tint = v3(0, 0, 0);
    float sunscale = 1, skyscale = 1, white = 1;
};

struct EnvDump {
    std::map<std::string, Weather> weathers;
    std::map<unsigned, ImageSpace> imgs;

    bool load(const std::string &path) {
        FILE *f = std::fopen(path.c_str(), "r");
        if (!f) return false;
        char line[1024];
        Weather *cur = nullptr;
        while (std::fgets(line, sizeof line, f)) {
            if (!std::strncmp(line, "WTHR ", 5)) {
                char id[32], name[128];
                if (std::sscanf(line, "WTHR %31s %127s", id, name) == 2) { cur = &weathers[name]; cur->name = name; }
                continue;
            }
            if (!std::strncmp(line, "IMGS ", 5)) {
                cur = nullptr;
                unsigned id; char name[128]; ImageSpace s;
                float tr, tg, tb;
                if (std::sscanf(line, "IMGS %x %127s sat %f bright %f contrast %f tint %f (%f %f %f) sunscale %f skyscale %f white %f", &id,
                                name, &s.sat, &s.bright, &s.contrast, &s.tint_amount, &tr, &tg, &tb, &s.sunscale, &s.skyscale,
                                &s.white) == 12) {
                    s.tint = v3(tr, tg, tb);
                    imgs[id] = s;
                }
                continue;
            }
            if (line[0] != ' ') { cur = nullptr; continue; }
            if (!cur) continue;
            char *p = line;
            while (*p == ' ') p++;
            if (!std::strncmp(p, "fog day", 7)) {
                for (char *q = p; q[0] && q[1]; q++) if (q[0] == '.' && q[1] == '.') { q[0] = ' '; q[1] = ' '; }
                std::sscanf(p, "fog day %f %f pow %f max %f | night %f %f pow %f max %f", &cur->fog_day[0], &cur->fog_day[1],
                            &cur->fog_day[2], &cur->fog_day[3], &cur->fog_night[0], &cur->fog_night[1], &cur->fog_night[2],
                            &cur->fog_night[3]);
            } else if (!std::strncmp(p, "imagespace", 10)) {
                std::sscanf(p, "imagespace %x %x %x %x", &cur->imagespace[0], &cur->imagespace[1], &cur->imagespace[2],
                            &cur->imagespace[3]);
            } else {
                char name[64];
                int n = 0;
                if (std::sscanf(p, "%63s%n", name, &n) != 1) continue;
                std::string rest = p + n;
                for (char &c : rest) if (c == ',') c = ' ';
                int v[12];
                if (std::sscanf(rest.c_str(), "%d %d %d %d %d %d %d %d %d %d %d %d", &v[0], &v[1], &v[2], &v[3], &v[4], &v[5], &v[6],
                                &v[7], &v[8], &v[9], &v[10], &v[11]) == 12) {
                    std::vector<V3> cols;
                    for (int k = 0; k < 4; k++) cols.push_back(v3(v[3 * k] / 255.f, v[3 * k + 1] / 255.f, v[3 * k + 2] / 255.f));
                    cur->rgb[name] = cols;
                }
            }
        }
        std::fclose(f);
        return true;
    }
};

// Time-of-day weights over the 4 key colour columns (sunrise, day, sunset, night), using the
// climate's sunrise/sunset windows (SkyrimClimate: 5.5-10.0 and 16.0-20.5). Each window is split
// in half: night->sunrise->day, day->sunset->night. [INF: Skyrim's exact interpolation curve.]
static inline void tod_weights(float h, float w[4], float sr0 = 5.5f, float sr1 = 10.f, float ss0 = 16.f, float ss1 = 20.5f) {
    for (int i = 0; i < 4; i++) w[i] = 0;
    float srm = 0.5f * (sr0 + sr1), ssm = 0.5f * (ss0 + ss1);
    if (h < sr0 || h >= ss1) w[3] = 1;
    else if (h < srm) { float t = (h - sr0) / (srm - sr0); w[3] = 1 - t; w[0] = t; }
    else if (h < sr1) { float t = (h - srm) / (sr1 - srm); w[0] = 1 - t; w[1] = t; }
    else if (h < ss0) w[1] = 1;
    else if (h < ssm) { float t = (h - ss0) / (ssm - ss0); w[1] = 1 - t; w[2] = t; }
    else { float t = (h - ssm) / (ss1 - ssm); w[2] = 1 - t; w[3] = t; }
}

struct WeatherSetup {
    float hour = 12.f;
    // W2 parity with engine/env (E3 report items 2 and 3; the runtime is the reference, osk-view follows it):
    float grade_mid = -1.f;    // contrast pivot; < 0 = engine/env's estimate (T-LIGHT: 0.26 luma(ambient) + 0.33 luma(fog far);
                               // --no-hdr: the pre-T-LIGHT 0.35 * (luma(ambient) + 0.35 * luma(sun))). Skyrim uses the
                               // adapted average scene luminance, unknown on the CPU.
    bool hdr_scale = true;     // T-LIGHT (engine/env default): sun * IMGS sunlight scale (x2.7 at noon) and the tonemap
                               // white folded into the grade. --no-hdr = the pre-T-LIGHT model (engine light_off).
    bool use_dalc = true;      // directional ambient from DALC (else flat WTHR ambient colour)
    bool grade = true;
};

// Fills the frame block from a weather at an hour. Returns false if the weather is unknown.
static inline bool apply_weather(const EnvDump &env, const std::string &name, const WeatherSetup &ws, ShFrame &F,
                                 std::string *log = nullptr) {
    auto it = env.weathers.find(name);
    if (it == env.weathers.end()) return false;
    const Weather &W = it->second;
    float w[4];
    tod_weights(ws.hour, w);
    auto col = [&](const char *row, V3 def) {
        auto r = W.rgb.find(row);
        if (r == W.rgb.end() || r->second.size() != 4) return def;
        V3 c = v3(0, 0, 0);
        for (int k = 0; k < 4; k++) c = c + r->second[k] * w[k];
        return c;
    };
    float dayw = w[1] + 0.5f * (w[0] + w[2]);
    float fog[4];
    for (int i = 0; i < 4; i++) fog[i] = W.fog_day[i] * dayw + W.fog_night[i] * (1 - dayw);
    F.set_fog(fog[0], fog[1], fog[2], fog[3]);
    F.fog_near = col("fog_near", F.fog_near);
    F.fog_far = col("fog_far", F.fog_far);
    F.sun_color = col("sunlight", F.sun_color);
    if (ws.use_dalc && W.rgb.count("dalc_x+")) {
        V3 d[6] = {col("dalc_x+", v3(0, 0, 0)), col("dalc_x-", v3(0, 0, 0)), col("dalc_y+", v3(0, 0, 0)),
                   col("dalc_y-", v3(0, 0, 0)), col("dalc_z+", v3(0, 0, 0)), col("dalc_z-", v3(0, 0, 0))};
        F.set_dalc(d);
    } else {
        F.set_flat_ambient(col("ambient", v3(0.4f, 0.43f, 0.5f)));
    }
    F.sky[0] = col("sky_upper", F.sky[0]);
    F.sky[1] = col("horizon", F.sky[1]);
    F.sky[2] = col("sky_lower", F.sky[2]);
    F.sun_disc = col("sun", F.sun_disc);

    // imagespace: blend the 4 IMGS by the same weights
    ImageSpace is{};
    float sum = 0;
    ImageSpace acc{}; acc.sat = acc.bright = acc.contrast = acc.sunscale = acc.skyscale = acc.white = 0;
    for (int k = 0; k < 4; k++) {
        auto ii = env.imgs.find(W.imagespace[k]);
        if (ii == env.imgs.end() || w[k] == 0) continue;
        const ImageSpace &s = ii->second;
        acc.sat += s.sat * w[k]; acc.bright += s.bright * w[k]; acc.contrast += s.contrast * w[k];
        acc.tint_amount += s.tint_amount * w[k]; acc.tint = acc.tint + s.tint * w[k];
        acc.sunscale += s.sunscale * w[k]; acc.skyscale += s.skyscale * w[k]; acc.white += s.white * w[k];
        sum += w[k];
    }
    if (sum > 0) {
        float inv = 1.f / sum;
        is.sat = acc.sat * inv; is.bright = acc.bright * inv; is.contrast = acc.contrast * inv;
        is.tint_amount = acc.tint_amount * inv; is.tint = acc.tint * inv;
        is.sunscale = acc.sunscale * inv; is.skyscale = acc.skyscale * inv; is.white = acc.white * inv;
    }
    if (ws.hdr_scale) {
        F.sun_color = F.sun_color * is.sunscale;
    }
    F.grade_on = ws.grade;
    float mid = ws.grade_mid;
    auto luma = [](V3 c) { return 0.2125f * c.x + 0.7154f * c.y + 0.0721f * c.z; };
    if (mid < 0.f) { /* engine/env finish_grade (exterior) */
        V3 amb = v3(F.ambient[0][3], F.ambient[1][3], F.ambient[2][3]);
        if (ws.hdr_scale) mid = 0.26f * luma(amb) + 0.33f * luma(F.fog_far);
        else mid = 0.35f * (luma(amb) + 0.35f * luma(col("sunlight", v3(1, 1, 1))));
    }
    /* engine/env finish_grade: Skyrim's tonemap ratio (1 + L / white) / (1 + L) at the pivot, folded into brightness */
    float tone = (ws.hdr_scale && is.white > 0.05f) ? (1.f + mid / is.white) / (1.f + mid) : 1.f;
    sh_build_grade(F, is.sat, is.tint, is.tint_amount, is.bright * tone, is.contrast, mid);
    if (log) {
        char b[512];
        std::snprintf(b, sizeof b,
                      "weather %s h%.1f tod(%.2f %.2f %.2f %.2f) fog %.0f..%.0f pow %.2f max %.2f | IMGS sat %.2f bright %.2f "
                      "contrast %.2f tint %.2f (%.2f %.2f %.2f) sunscale %.2f skyscale %.2f",
                      name.c_str(), ws.hour, w[0], w[1], w[2], w[3], fog[0], fog[1], fog[2], fog[3], is.sat, is.bright, is.contrast,
                      is.tint_amount, is.tint.x, is.tint.y, is.tint.z, is.sunscale, is.skyscale);
        *log = b;
    }
    return true;
}

// Analytic sun direction for an hour: rises due east at 06:00, sets west at 18:00, culminating
// to the south at `max_elev_deg`. [INF: Skyrim derives it from CLMT timing + sun extremes.]
static inline V3 sun_dir_for_hour(float h, float max_elev_deg = 60.f) {
    float t = (h - 6.f) / 12.f * 3.14159265f;  // 0 at sunrise, pi at sunset
    float e = max_elev_deg * 3.14159265f / 180.f;
    V3 d = v3(std::cos(t), -std::sin(t) * std::cos(e), std::sin(t) * std::sin(e));
    if (d.z < 0.05f) d.z = 0.05f;  // keep a usable light below the horizon (moon-ish)
    return norm(d);
}

}  // namespace osk
