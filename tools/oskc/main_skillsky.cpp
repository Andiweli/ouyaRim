// osk-skillsky: the sky behind Skyrim's skills screen -> skillsky.osk (osk/skillsky.h). Owner: lead.
//
//   osk-skillsky [--data <Skyrim/Data>] [--out skillsky.osk] [--dome meshes/....nif] [--png DIR]
//
// Looks around from the middle of meshes/interface/intperkskydome.nif, the way the skills screen does, and writes what it
// sees as one strip (the nebula and its stars) plus the drawing of each skill's constellation and the sprites of the perk
// stars and the lines between them. Opens the install READ-ONLY.
#include "bc_codec.h"
#include "bsa.h"
#include "dds.h"
#include "nif.h"
#include "texture.h"
#include "texture_driver.h"
#include "util.h"
#include "oskview/png_io.h"

#include <osk/skillsky.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>

using namespace oska;

namespace {

struct Pic {
    int w = 0, h = 0;
    std::vector<u8> px;
    void at(float u, float v, float out[4]) const { /* wraps */
        u = (u - std::floor(u)) * (float)w - 0.5f, v = (v - std::floor(v)) * (float)h - 0.5f;
        const int x = (int)std::floor(u), y = (int)std::floor(v);
        const float fx = u - (float)x, fy = v - (float)y;
        for (int k = 0; k < 4; k++) out[k] = 0;
        for (int j = 0; j < 4; j++) {
            const int xx = (x + (j & 1) + w) % w, yy = (y + (j >> 1) + h) % h;
            const float f = ((j & 1) ? fx : 1 - fx) * ((j >> 1) ? fy : 1 - fy) / 255.f;
            for (int k = 0; k < 4; k++) out[k] += f * (float)px[((size_t)yy * w + xx) * 4 + k];
        }
    }
};

struct Canvas { /* linear add / blend picture, rgb + coverage */
    int w, h;
    std::vector<float> px;
    Canvas(int w_, int h_) : w(w_), h(h_), px((size_t)w_ * h_ * 4) {}
    float *at(int x, int y) { return &px[((size_t)y * w + x) * 4]; }
};

struct Vtx { float p[3], uv[2], c[4]; };
struct View { float th0, dth, t0, dt; }; /* picture x -> angle clockwise from north, y -> tangent of the height, from the top */

struct Shade {
    const NifMaterial *m;
    const Pic *tex, *pal;
    bool additive;
};

void texel(const Shade &s, const float uv[2], const float c[4], float out[4]) {
    float t[4];
    const NifMaterial &m = *s.m;
    s.tex->at(uv[0] * m.uv_scale[0] + m.uv_offset[0], uv[1] * m.uv_scale[1] + m.uv_offset[1], t);
    const float va = m.flags1 & SLSF1_VERTEX_ALPHA ? c[3] : 1.f;
    const bool vc = (m.flags2 & 0x20u) != 0;
    float tint[3];
    for (int k = 0; k < 3; k++) tint[k] = m.effect_emissive[k] * (vc ? c[k] : 1.f);
    float p[4];
    if (s.pal && (m.flags1 & SLSF1_GREYSCALE_TO_PALETTE_COLOR)) {
        s.pal->at(std::clamp(t[1], 0.02f, 0.98f), std::clamp(tint[0], 0.02f, 0.98f), p);
        for (int k = 0; k < 3; k++) out[k] = p[k] * m.emissive_mult;
    } else
        for (int k = 0; k < 3; k++) out[k] = t[k] * tint[k] * m.emissive_mult;
    out[3] = t[3] * m.effect_emissive[3] * va;
    if (s.pal && (m.flags1 & SLSF1_GREYSCALE_TO_PALETTE_ALPHA)) {
        s.pal->at(std::clamp(t[3], 0.02f, 0.98f), std::clamp(m.effect_emissive[3] * va, 0.02f, 0.98f), p);
        out[3] = p[3] * m.effect_emissive[3]; /* measured against the real screen */
    }
}

struct Pt { float x, y, uv[2], c[4]; };

void raster(Canvas &cv, const Pt &a, const Pt &b, const Pt &c, const Shade &s) {
    const float det = (b.x - a.x) * (c.y - a.y) - (c.x - a.x) * (b.y - a.y);
    if (std::fabs(det) < 1e-9f) return;
    const int x0 = std::max(0, (int)std::floor(std::min({a.x, b.x, c.x}) - 0.5f)), x1 = std::min(cv.w - 1, (int)std::ceil(std::max({a.x, b.x, c.x})));
    const int y0 = std::max(0, (int)std::floor(std::min({a.y, b.y, c.y}) - 0.5f)), y1 = std::min(cv.h - 1, (int)std::ceil(std::max({a.y, b.y, c.y})));
    for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++) {
            const float px = (float)x + 0.5f - a.x, py = (float)y + 0.5f - a.y;
            const float u = (px * (c.y - a.y) - (c.x - a.x) * py) / det, v = ((b.x - a.x) * py - px * (b.y - a.y)) / det;
            if (u < -1e-4f || v < -1e-4f || u + v > 1.0001f) continue;
            float uv[2], col[4];
            for (int k = 0; k < 2; k++) uv[k] = a.uv[k] + (b.uv[k] - a.uv[k]) * u + (c.uv[k] - a.uv[k]) * v;
            for (int k = 0; k < 4; k++) col[k] = a.c[k] + (b.c[k] - a.c[k]) * u + (c.c[k] - a.c[k]) * v;
            texel(s, uv, col, cv.at(x, y));
        }
}

Vtx mid(const Vtx &a, const Vtx &b) {
    Vtx m;
    for (int k = 0; k < 3; k++) m.p[k] = (a.p[k] + b.p[k]) / 2;
    for (int k = 0; k < 2; k++) m.uv[k] = (a.uv[k] + b.uv[k]) / 2;
    for (int k = 0; k < 4; k++) m.c[k] = (a.c[k] + b.c[k]) / 2;
    return m;
}

const float kPi = 3.14159265f;

void tri(Canvas &cv, const View &vw, const Vtx &a, const Vtx &b, const Vtx &c, const Shade &s, int depth) {
    const Vtx *v[3] = {&a, &b, &c};
    float th[3], t[3];
    for (int i = 0; i < 3; i++) {
        th[i] = std::atan2(v[i]->p[0], v[i]->p[1]);
        if (i) th[i] -= 2 * kPi * std::round((th[i] - th[0]) / (2 * kPi));
        t[i] = v[i]->p[2] / std::max(1e-3f, std::hypot(v[i]->p[0], v[i]->p[1]));
    }
    const float bottom = vw.t0 + vw.dt * (float)cv.h;
    if (std::max({t[0], t[1], t[2]}) < bottom || std::min({t[0], t[1], t[2]}) > vw.t0) return;
    float span = 0;
    for (int i = 0; i < 3; i++) span = std::max(span, std::fabs(th[i] - th[(i + 1) % 3]) + std::fabs(std::atan(t[i]) - std::atan(t[(i + 1) % 3])));
    if (span > 0.03f && depth < 9) {
        const Vtx ab = mid(a, b), bc = mid(b, c), ca = mid(c, a);
        tri(cv, vw, a, ab, ca, s, depth + 1);
        tri(cv, vw, ab, b, bc, s, depth + 1);
        tri(cv, vw, ca, bc, c, s, depth + 1);
        tri(cv, vw, ab, bc, ca, s, depth + 1);
        return;
    }
    for (int turn = -1; turn <= 1; turn++) {
        Pt p[3];
        for (int i = 0; i < 3; i++) {
            p[i].x = (th[i] + 2 * kPi * (float)turn - vw.th0) / vw.dth;
            p[i].y = (t[i] - vw.t0) / vw.dt;
            std::memcpy(p[i].uv, v[i]->uv, 8);
            std::memcpy(p[i].c, v[i]->c, 16);
        }
        raster(cv, p[0], p[1], p[2], s);
    }
}

void shape(Canvas &cv, const View &vw, const NifGeom &g, const Shade &s) {
    auto vtx = [&](u32 i) {
        Vtx v{};
        for (int k = 0; k < 3; k++) v.p[k] = g.pos[i * 3 + k];
        for (int k = 0; k < 2 && g.uv.size() > i * 2 + 1; k++) v.uv[k] = g.uv[i * 2 + k];
        for (int k = 0; k < 4; k++) v.c[k] = g.col.size() > i * 4 + 3 ? g.col[i * 4 + k] : 1.f;
        return v;
    };
    for (size_t i = 0; i + 2 < g.tris.size(); i += 3) tri(cv, vw, vtx(g.tris[i]), vtx(g.tris[i + 1]), vtx(g.tris[i + 2]), s, 0);
}

std::vector<u8> bc3(const std::vector<u8> &px, int W, int H) {
    const int bw = W / 4, bh = H / 4;
    std::vector<u8> lin((size_t)bw * bh * 16), out(lin.size());
    for (int by = 0; by < bh; by++)
        for (int bx = 0; bx < bw; bx++) {
            u8 t[16][4], *d = &lin[((size_t)by * bw + bx) * 16];
            int lo = 255, hi = 0, seen = 0;
            for (int i = 0; i < 16; i++) {
                std::memcpy(t[i], &px[((size_t)(by * 4 + i / 4) * W + bx * 4 + i % 4) * 4], 4);
                if (t[i][3] > t[seen][3]) seen = i;
                lo = std::min<int>(lo, t[i][3]), hi = std::max<int>(hi, t[i][3]);
            }
            for (int i = 0; i < 16; i++)
                if (!t[i][3]) std::memcpy(t[i], t[seen], 3);
            d[0] = (u8)hi, d[1] = (u8)lo;
            u64 bits = 0;
            if (hi > lo)
                for (int i = 0; i < 16; i++) {
                    const int k = ((hi - t[i][3]) * 14 + (hi - lo)) / (2 * (hi - lo));
                    bits |= (u64)(k == 0 ? 0 : k == 7 ? 1 : k + 1) << (3 * i);
                }
            for (int k = 0; k < 6; k++) d[2 + k] = (u8)(bits >> (8 * k));
            bc1_encode_block(t, d + 8);
        }
    gxm_swizzle(lin.data(), out.data(), 16, (u32)bw, (u32)bh);
    return out;
}

/* Light to be added on top of a picture, as colour + alpha for an ordinary blend: the same over black. */
void light_to_rgba(const float c[3], u8 out[4]) {
    const float a = std::min(1.f, std::max({c[0], c[1], c[2]}));
    for (int k = 0; k < 3; k++) out[k] = (u8)std::lround(std::clamp(a > 0 ? c[k] / a : 0.f, 0.f, 1.f) * 255.f);
    out[3] = (u8)std::lround(a * 255.f);
}

}  // namespace

int main(int argc, char **argv) {
    std::string data = default_skyrim_data_dir(), out = "skillsky.osk", png, dome = "meshes/interface/intperkskydome.nif";
    for (int i = 1; i + 1 < argc; i += 2) {
        std::string a = argv[i];
        if (a == "--data") data = argv[i + 1];
        else if (a == "--out") out = argv[i + 1];
        else if (a == "--png") png = argv[i + 1];
        else if (a == "--dome") dome = argv[i + 1];
        else { std::fprintf(stderr, "usage: osk-skillsky [--data DIR] [--out skillsky.osk] [--dome NIF] [--png DIR]\n"); return 2; }
    }
    BsaSet set;
    std::string err;
    if (!set.open_data_dir(data, {"Meshes", "Textures"}, &err)) { std::fprintf(stderr, "error: %s\n", err.c_str()); return 1; }
    std::map<std::string, Pic> pics;
    auto pic = [&](const std::string &raw) -> const Pic * {
        if (raw.empty()) return nullptr;
        std::string p = norm_path(raw);
        if (!starts_with(p, "textures/")) p = "textures/" + p;
        auto it = pics.find(p);
        if (it != pics.end()) return it->second.w ? &it->second : nullptr;
        Pic &o = pics[p];
        std::vector<u8> d;
        DdsImage im;
        if (!set.extract(p, d, &err) || !dds_parse(d.data(), d.size(), im, err)) { std::printf("%s: %s\n", p.c_str(), err.c_str()); return nullptr; }
        const DdsLevel &l = im.faces[0][0];
        o.w = (int)l.width, o.h = (int)l.height;
        o.px.resize((size_t)o.w * o.h * 4);
        const int f = im.format == DdsFormat::BC1 ? 1 : im.format == DdsFormat::BC2 ? 2 : im.format == DdsFormat::BC3 ? 3 : 0;
        if (f) bc_decode_image(f, l.data.data(), l.width, l.height, o.px.data());
        else std::copy_n(l.data.data(), std::min(l.data.size(), o.px.size()), o.px.data());
        return &o;
    };
    NifFile nif;
    std::vector<u8> d;
    if (!set.extract(dome, d, &err) || !nif_parse(d.data(), d.size(), NifParseOptions{}, nif, err)) {
        std::fprintf(stderr, "%s: %s\n", dome.c_str(), err.c_str());
        return 1;
    }

    OskSkillSkyHeader h{};
    h.magic = OSK_SKILLSKY_MAGIC, h.version = OSK_SKILLSKY_VERSION;
    std::vector<u8> blob((sizeof h + 255) & ~(size_t)255);
    auto image = [&](int i, const std::vector<u8> &px, int w, int hh) {
        std::vector<u8> b = bc3(px, w, hh);
        h.image[i] = {(u32)w, (u32)hh, (u32)blob.size(), (u32)b.size()};
        blob.insert(blob.end(), b.begin(), b.end());
        if (png.empty()) return;
        std::vector<u8> rgb;
        for (size_t k = 0; k < px.size(); k += 4)
            for (int c = 0; c < 3; c++) rgb.push_back((u8)(px[k + c] * px[k + 3] / 255));
        osk::png_write((png + "/skillsky" + std::to_string(i) + ".png").c_str(), w, hh, rgb.data());
    };

    /* 1: all around */
    const int W = 4096, H = 512;
    View vw{0, 2 * kPi / OSK_SKILLSKY_TURN, OSK_SKILLSKY_TOP, (OSK_SKILLSKY_BOTTOM - OSK_SKILLSKY_TOP) / H};
    Canvas sky(W, H);
    struct Art { const NifGeom *g; int n; };
    std::vector<Art> art;
    for (const NifGeom &g : nif.geoms) {
        if (g.mat.kind != NifMaterial::EFFECT) continue;
        if (g.name.rfind("cImage", 0) == 0) { art.push_back({&g, std::atoi(g.name.c_str() + 6)}); continue; }
        Shade s{&g.mat, pic(g.mat.effect_source), pic(g.mat.effect_greyscale), (g.mat.alpha_flags >> 5 & 15) == 0};
        if (!s.tex) continue;
        Canvas layer(W, H);
        shape(layer, vw, g, s);
        for (size_t i = 0; i < sky.px.size(); i += 4) {
            const float a = std::clamp(layer.px[i + 3], 0.f, 1.f);
            for (int k = 0; k < 3; k++) sky.px[i + k] = std::min(1.f, (s.additive ? sky.px[i + k] : sky.px[i + k] * (1 - a)) + layer.px[i + k] * a);
        }
        std::printf("  %s%s %s\n", g.name.c_str(), s.additive ? " (added)" : "", g.mat.effect_source.c_str());
    }
    {
        std::vector<u8> px((size_t)W * H * 4);
        for (size_t i = 0; i < px.size(); i += 4) {
            for (int k = 0; k < 3; k++) px[i + k] = (u8)std::lround(sky.px[i + k] * 255.f);
            px[i + 3] = 255;
        }
        image(OSK_SKILLSKY_SKY, px, W, H);
    }

    /* 2: the eighteen drawings */
    {
        const int AW = 1024, AH = 1024, tw = 204, th = 256;
        std::vector<u8> at((size_t)AW * AH * 4);
        for (const Art &a : art) {
            if (a.n < 0 || a.n >= 18) continue;
            float lo = 1e9f, hi = -1e9f, t0 = 1e9f, t1 = -1e9f;
            const float mid_th = (float)a.n * kPi / 9.f;
            for (size_t i = 0; i + 2 < a.g->pos.size(); i += 3) {
                float ang = std::atan2(a.g->pos[i], a.g->pos[i + 1]);
                ang -= 2 * kPi * std::round((ang - mid_th) / (2 * kPi));
                const float t = a.g->pos[i + 2] / std::hypot(a.g->pos[i], a.g->pos[i + 1]);
                lo = std::min(lo, ang), hi = std::max(hi, ang), t0 = std::min(t0, t), t1 = std::max(t1, t);
            }
            Shade s{&a.g->mat, pic(a.g->mat.effect_source), nullptr, true};
            Canvas c(tw, th);
            shape(c, View{lo, (hi - lo) / (float)tw, t1, -(t1 - t0) / (float)th}, *a.g, s);
            const int cx = a.n % 5 * tw, cy = a.n / 5 * th;
            for (int y = 0; y < th; y++)
                for (int x = 0; x < tw; x++) {
                    const float *p = c.at(x, y);
                    float l[3];
                    for (int k = 0; k < 3; k++) l[k] = p[k] * std::clamp(p[3] * 2.f, 0.f, 1.f); /* the model shows it at half strength */
                    light_to_rgba(l, &at[((size_t)(cy + y) * AW + cx + x) * 4]);
                }
            OskSkillArt &o = h.art[a.n];
            o.th0 = lo, o.th1 = hi, o.t0 = t0, o.t1 = t1;
            o.u0 = (float)cx / AW, o.v0 = (float)cy / AH, o.u1 = (float)(cx + tw) / AW, o.v1 = (float)(cy + th) / AH;
            std::printf("  drawing %d: %.1f..%.1f deg, height %.3f..%.3f\n", a.n, (double)(lo * 180 / kPi), (double)(hi * 180 / kPi), (double)t0, (double)t1);
        }
        image(OSK_SKILLSKY_ART, at, AW, AH);
    }

    /* 3: the perk star, its glow and the line between two stars (white: the screen colours them) */
    {
        const int S = 256;
        std::vector<u8> px((size_t)S * 2 * S * 4);
        const Pic *star = pic("interface/intperkstars01.dds"), *glow = pic("effects/fxbrightfash01.dds"), *line = pic("interface/intperklines.dds");
        for (int y = 0; y < S; y++)
            for (int x = 0; x < S; x++) {
                float c[4];
                const float u = ((float)x + 0.5f) / S, v = ((float)y + 0.5f) / S;
                if (star) {
                    star->at(u, v, c);
                    u8 *o = &px[((size_t)y * S * 2 + x) * 4];
                    for (int k = 0; k < 4; k++) o[k] = (u8)std::lround(std::clamp(c[k], 0.f, 1.f) * 255.f);
                }
                if (glow && x < S / 2 && y < S / 2) {
                    glow->at(u * 2, v * 2, c);
                    for (int k = 0; k < 3; k++) c[k] *= c[3];
                    light_to_rgba(c, &px[((size_t)y * S * 2 + S + x) * 4]);
                }
                if (line && x < S / 4) {
                    line->at(((float)x + 0.5f) / (S / 4), v, c);
                    for (int k = 0; k < 3; k++) c[k] *= c[3];
                    light_to_rgba(c, &px[((size_t)y * S * 2 + S + S / 2 + x) * 4]);
                }
            }
        image(OSK_SKILLSKY_STAR, px, S * 2, S);
    }
    h.size = (u32)blob.size();
    std::memcpy(blob.data(), &h, sizeof h);
    FILE *f = std::fopen(out.c_str(), "wb");
    if (!f || std::fwrite(blob.data(), 1, blob.size(), f) != blob.size()) { std::fprintf(stderr, "cannot write %s\n", out.c_str()); return 1; }
    std::fclose(f);
    std::printf("wrote %s: %zu KB\n", out.c_str(), blob.size() >> 10);
    return 0;
}
