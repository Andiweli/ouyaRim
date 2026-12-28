#include "subspec.h"

#include "bc_codec.h"
#include "dds.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace oska {

static void rgb565(u16 c, int out[3]) {
    out[0] = ((c >> 11) & 31) * 255 / 31;
    out[1] = ((c >> 5) & 63) * 255 / 63;
    out[2] = (c & 31) * 255 / 31;
}

// One BC1 colour block -> 16 RGBA texels (row-major 4x4). four_colour forces the 4-colour mode (BC2/BC3 colour blocks).
static void bc1_block(const u8 *b, bool four_colour, u8 out[16][4]) {
    u16 c0 = (u16)(b[0] | b[1] << 8), c1 = (u16)(b[2] | b[3] << 8);
    int p[4][4];
    rgb565(c0, p[0]);
    rgb565(c1, p[1]);
    p[0][3] = p[1][3] = p[2][3] = p[3][3] = 255;
    if (four_colour || c0 > c1) {
        for (int k = 0; k < 3; k++) {
            p[2][k] = (2 * p[0][k] + p[1][k] + 1) / 3;
            p[3][k] = (p[0][k] + 2 * p[1][k] + 1) / 3;
        }
    } else {
        for (int k = 0; k < 3; k++) { p[2][k] = (p[0][k] + p[1][k]) / 2; p[3][k] = 0; }
        p[3][3] = 0;
    }
    u32 idx = (u32)b[4] | (u32)b[5] << 8 | (u32)b[6] << 16 | (u32)b[7] << 24;
    for (int i = 0; i < 16; i++) {
        int s = (idx >> (2 * i)) & 3;
        for (int k = 0; k < 4; k++) out[i][k] = (u8)p[s][k];
    }
}

bool dds_decode_rgba(const u8 *data, size_t size, u32 &w, u32 &h, std::vector<u8> &rgba, std::string &err) {
    DdsImage img;
    if (!dds_parse(data, size, img, err)) return false;
    const DdsLevel &l = img.faces[0][0];
    w = l.width;
    h = l.height;
    rgba.assign((size_t)w * h * 4, 255);
    if (img.format == DdsFormat::RGBA8) {
        rgba = l.data;
        return true;
    }
    u32 bb = dds_block_bytes(img.format);
    if (img.format != DdsFormat::BC1 && img.format != DdsFormat::BC2 && img.format != DdsFormat::BC3) {
        err = "subspec: unsupported source format " + img.src_format;
        return false;
    }
    u32 bw = std::max(1u, (w + 3) / 4), bh = std::max(1u, (h + 3) / 4);
    if (l.data.size() < (size_t)bw * bh * bb) { err = "subspec: short level"; return false; }
    for (u32 by = 0; by < bh; by++)
        for (u32 bx = 0; bx < bw; bx++) {
            const u8 *b = l.data.data() + ((size_t)by * bw + bx) * bb;
            u8 t[16][4];
            if (img.format == DdsFormat::BC1) {
                bc1_block(b, false, t);
            } else {
                bc1_block(b + 8, true, t);
                if (img.format == DdsFormat::BC2) {
                    for (int i = 0; i < 16; i++) t[i][3] = (u8)(((b[i / 2] >> ((i & 1) * 4)) & 15) * 17);
                } else {
                    int a[8] = {b[0], b[1]};
                    if (a[0] > a[1])
                        for (int k = 1; k < 7; k++) a[k + 1] = ((7 - k) * a[0] + k * a[1] + 3) / 7;
                    else {
                        for (int k = 1; k < 5; k++) a[k + 1] = ((5 - k) * a[0] + k * a[1] + 2) / 5;
                        a[6] = 0;
                        a[7] = 255;
                    }
                    u64 bits = 0;
                    for (int k = 0; k < 6; k++) bits |= (u64)b[2 + k] << (8 * k);
                    for (int i = 0; i < 16; i++) t[i][3] = (u8)a[(bits >> (3 * i)) & 7];
                }
            }
            for (int i = 0; i < 16; i++) {
                u32 x = bx * 4 + (i & 3), y = by * 4 + (i >> 2);
                if (x < w && y < h) std::memcpy(&rgba[((size_t)y * w + x) * 4], t[i], 4);
            }
        }
    return true;
}

std::vector<u8> rgba_resize(const std::vector<u8> &src, u32 sw, u32 sh, u32 w, u32 h) {
    std::vector<u8> out((size_t)w * h * 4);
    for (u32 y = 0; y < h; y++)
        for (u32 x = 0; x < w; x++) {
            // source footprint of the destination texel (at least one texel: upscaling replicates)
            u32 x0 = (u32)((u64)x * sw / w), x1 = std::max(x0 + 1, (u32)((u64)(x + 1) * sw / w));
            u32 y0 = (u32)((u64)y * sh / h), y1 = std::max(y0 + 1, (u32)((u64)(y + 1) * sh / h));
            u32 sum[4] = {0, 0, 0, 0}, n = 0;
            for (u32 sy = y0; sy < y1 && sy < sh; sy++)
                for (u32 sx = x0; sx < x1 && sx < sw; sx++, n++)
                    for (int c = 0; c < 4; c++) sum[c] += src[((size_t)sy * sw + sx) * 4 + c];
            for (int c = 0; c < 4; c++) out[((size_t)y * w + x) * 4 + c] = (u8)(n ? (sum[c] + n / 2) / n : 0);
        }
    return out;
}

static u32 pot_floor(u32 v) {
    u32 p = 1;
    while (p * 2 <= v) p *= 2;
    return p;
}

static void write_rgba_dds(const std::vector<u8> &px, u32 w, u32 h, std::vector<u8> &dds) {
    // legacy DX9 header, 32-bit RGB + alpha, masks R 0xFF (byte 0) .. A 0xFF000000 (byte 3)
    u32 hdr[32] = {};
    hdr[0] = 0x20534444u;  // "DDS "
    hdr[1] = 124;
    hdr[2] = 0x1 | 0x2 | 0x4 | 0x8 | 0x1000;  // caps, height, width, pitch, pixelformat
    hdr[3] = h;
    hdr[4] = w;
    hdr[5] = w * 4;
    hdr[19] = 32;               // pixel format size
    hdr[20] = 0x40 | 0x1;       // DDPF_RGB | DDPF_ALPHAPIXELS
    hdr[22] = 32;
    hdr[23] = 0x000000FFu;
    hdr[24] = 0x0000FF00u;
    hdr[25] = 0x00FF0000u;
    hdr[26] = 0xFF000000u;
    hdr[27] = 0x1000;           // DDSCAPS_TEXTURE
    dds.resize(sizeof hdr + px.size());
    std::memcpy(dds.data(), hdr, sizeof hdr);
    std::memcpy(dds.data() + sizeof hdr, px.data(), px.size());
}

bool build_subspec_dds(const u8 *sk, size_t sk_size, const u8 *s, size_t s_size, u32 max_dim, std::vector<u8> &dds,
                       std::string &err) {
    u32 skw = 0, skh = 0, sw = 0, sh = 0;
    std::vector<u8> a, b;
    if (sk && sk_size && !dds_decode_rgba(sk, sk_size, skw, skh, a, err)) return false;
    if (s && s_size && !dds_decode_rgba(s, s_size, sw, sh, b, err)) return false;
    if (a.empty() && b.empty()) { err = "subspec: no source"; return false; }
    u32 w = pot_floor(std::max(skw, sw)), h = pot_floor(std::max(skh, sh));
    while (max_dim && (w > max_dim || h > max_dim)) { w = std::max(1u, w / 2); h = std::max(1u, h / 2); }
    if (!a.empty()) a = rgba_resize(a, skw, skh, w, h);
    if (!b.empty()) b = rgba_resize(b, sw, sh, w, h);
    std::vector<u8> px((size_t)w * h * 4);
    for (size_t i = 0; i < (size_t)w * h; i++) {
        for (int c = 0; c < 3; c++) px[i * 4 + c] = a.empty() ? 0 : a[i * 4 + c];
        px[i * 4 + 3] = b.empty() ? 0 : b[i * 4 + 0];
    }
    write_rgba_dds(px, w, h, dds);
    return true;
}

bool build_weapon_blood_dds(const u8 *src, size_t size, std::vector<u8> &dds, std::string &err) {
    u32 w = 0, h = 0;
    std::vector<u8> a;
    if (!dds_decode_rgba(src, size, w, h, a, err)) return false;
    u32 ow = pot_floor(w), oh = pot_floor(h); // uncompressed: half size keeps the BC source's bytes (256 x 512 -> 128 x 256)
    while (ow > 128 || oh > 256) ow = std::max(1u, ow / 2), oh = std::max(1u, oh / 2);
    if (ow != w || oh != h) a = rgba_resize(a, w, h, ow, oh), w = ow, h = oh;
    std::vector<u8> px((size_t)w * h * 4);
    for (size_t i = 0; i < (size_t)w * h; i++) {
        // Skyrim's effect shader, BLOOD: blood = b, thinned where g is within REF_Y of REF_X; colour m =
        // saturate((2, 1, 1) - blood) * (1 - blood * REF_Z), multiplied into the weapon (NiAlphaProperty 0x1243:
        // ZERO, SRC_COLOR, alpha test g > 0). Here as an alpha blend whose fade the draw's alpha can scale: a = how
        // much m darkens (1 - m.g), rgb = the red m keeps over a steel-grey weapon (kBloodUnder).
        const f32 g = a[i * 4 + 1] / 255.f, d = std::min(1.f, std::max(0.f, g - kBloodRefX));
        f32 blood = a[i * 4 + 2] / 255.f;
        if (d < kBloodRefY) blood *= d / kBloodRefY;
        const f32 dark = 1.f - blood * kBloodRefZ;
        const f32 mr = std::min(1.f, 2.f - blood) * dark, mg = std::max(0.f, 1.f - blood) * dark;
        const f32 al = a[i * 4 + 1] ? 1.f - mg : 0.f;
        const f32 r = al > 1e-3f ? std::min(1.f, std::max(0.f, kBloodUnder * (mr - mg) / al)) : 0.f;
        px[i * 4 + 0] = (u8)std::lround(r * 255.f);
        px[i * 4 + 1] = px[i * 4 + 2] = 0;
        px[i * 4 + 3] = (u8)std::lround(al * 255.f);
    }
    write_rgba_dds(px, w, h, dds);
    return true;
}

// BC1 with all its mip levels
static void write_bc1_dds(std::vector<u8> px, u32 w, u32 h, std::vector<u8> &dds) {
    u32 hdr[32] = {0x20534444u, 124, 0x1 | 0x2 | 0x4 | 0x1000 | 0x20000 | 0x80000, h, w, std::max(1u, (w + 3) / 4) * std::max(1u, (h + 3) / 4) * 8, 0, 0};
    hdr[19] = 32, hdr[20] = 0x4, hdr[21] = 0x31545844u /* DXT1 */, hdr[27] = 0x1000 | 0x400000 | 0x8;
    dds.assign(sizeof hdr, 0);
    for (u32 n = 1;; n++) {
        for (u32 by = 0; by < h; by += 4)
            for (u32 bx = 0; bx < w; bx += 4) {
                u8 t[16][4], out[8];
                for (u32 i = 0; i < 16; i++) std::memcpy(t[i], &px[((size_t)std::min(h - 1, by + i / 4) * w + std::min(w - 1, bx + i % 4)) * 4], 4);
                bc1_encode_block(t, out);
                dds.insert(dds.end(), out, out + 8);
            }
        hdr[7] = n;
        if (w == 1 && h == 1) break;
        const u32 nw = std::max(1u, w / 2), nh = std::max(1u, h / 2);
        px = rgba_resize(px, w, h, nw, nh), w = nw, h = nh;
    }
    std::memcpy(dds.data(), hdr, sizeof hdr);
}

static const char kLayers[] = "|layers|";
std::string layered_path(const Layered &l) {
    char s[64];
    std::snprintf(s, sizeof s, "|%g %g %g|", l.su, l.sv, l.env);
    return l.outer + kLayers + l.inner + s + l.cube + (l.normal.empty() ? "" : "|" + l.normal);
}
bool layered_parse(const std::string &path, Layered &l) {
    const size_t a = path.find(kLayers), b = a == std::string::npos ? a : path.find('|', a + sizeof kLayers - 1);
    const size_t c = b == std::string::npos ? b : path.find('|', b + 1);
    if (c == std::string::npos || std::sscanf(path.c_str() + b, "|%f %f %f|", &l.su, &l.sv, &l.env) != 3) return false;
    l.outer = path.substr(0, a), l.inner = path.substr(a + sizeof kLayers - 1, b - a - sizeof kLayers + 1), l.cube = path.substr(c + 1);
    if (const size_t d = l.cube.find('|'); d != std::string::npos) l.normal = l.cube.substr(d + 1), l.cube.resize(d);
    return true;
}

bool build_layered_dds(const Layered &l, const std::vector<u8> &outer, const std::vector<u8> &inner, const std::vector<u8> &cube,
                       const std::vector<u8> &normal, std::vector<u8> &dds, std::string &err) {
    u32 w = 0, h = 0, iw = 0, ih = 0, cw = 0, ch = 0;
    std::vector<u8> o, in, c;
    if (!dds_decode_rgba(outer.data(), outer.size(), w, h, o, err) || !dds_decode_rgba(inner.data(), inner.size(), iw, ih, in, err)) return false;
    f32 env[3] = {0.f, 0.f, 0.f};
    if (!cube.empty()) {
        if (!dds_decode_rgba(cube.data(), cube.size(), cw, ch, c, err)) return false;
        for (size_t i = 0; i < c.size(); i++) if (i % 4 < 3) env[i % 4] += l.env * (f32)c[i] / (f32)(c.size() / 4);
    }
    std::vector<u8> gloss; // how much of it: the normal map's alpha
    if (!normal.empty()) {
        if (!dds_decode_rgba(normal.data(), normal.size(), cw, ch, gloss, err)) return false;
        gloss = rgba_resize(gloss, cw, ch, w, h);
    }
    // the inner layer as small as it is seen on the outer one
    const u32 nw = std::max(1u, std::min(iw, (u32)std::lround(w / std::max(std::fabs(l.su), 1e-3f)))), nh = std::max(1u, std::min(ih, (u32)std::lround(h / std::max(std::fabs(l.sv), 1e-3f))));
    in = rgba_resize(in, iw, ih, nw, nh);
    std::vector<u8> px((size_t)w * h * 4);
    for (u32 y = 0; y < h; y++)
        for (u32 x = 0; x < w; x++) {
            const u8 *a = &o[((size_t)y * w + x) * 4];
            const f32 u = (x + 0.5f) / w * l.su, v = (y + 0.5f) / h * l.sv;
            const u32 ix = std::min(nw - 1, (u32)((u - std::floor(u)) * nw)), iy = std::min(nh - 1, (u32)((v - std::floor(v)) * nh));
            const u8 *b = &in[((size_t)iy * nw + ix) * 4];
            const f32 k = kLayerFacing * (1.f - a[3] / 255.f);
            const f32 shine = gloss.empty() ? 1.f : gloss[((size_t)y * w + x) * 4 + 3] / 255.f;
            u8 *p = &px[((size_t)y * w + x) * 4];
            for (int j = 0; j < 3; j++) p[j] = (u8)std::lround(std::min(255.f, a[j] + (b[j] - a[j]) * k + env[j] * shine));
            p[3] = 255;
        }
    write_bc1_dds(std::move(px), w, h, dds);
    return true;
}

static const char kGlows[] = "|glows|";
std::string glowing_path(const Glowing &g) {
    char s[64];
    std::snprintf(s, sizeof s, "|%g %g", g.mult, g.ref);
    return g.base + "|glows" + s;
}
bool glowing_parse(const std::string &path, Glowing &g) {
    const size_t a = path.find(kGlows);
    if (a == std::string::npos || std::sscanf(path.c_str() + a + sizeof kGlows - 1, "%f %f", &g.mult, &g.ref) != 2) return false;
    g.base = path.substr(0, a);
    return true;
}
bool build_glowing_dds(const Glowing &g, const std::vector<u8> &base, std::vector<u8> &dds, std::string &err) {
    u32 w = 0, h = 0;
    std::vector<u8> b;
    if (!dds_decode_rgba(base.data(), base.size(), w, h, b, err)) return false;
    std::vector<u8> px((size_t)w * h * 4);
    for (size_t i = 0; i < px.size(); i += 4) {
        for (int j = 0; j < 3; j++) px[i + j] = b[i + 3] <= g.ref ? 0 : (u8)std::lround(std::min(255.f, b[i + j] * g.mult));
        px[i + 3] = 255;
    }
    write_bc1_dds(std::move(px), w, h, dds);
    return true;
}

}  // namespace oska
