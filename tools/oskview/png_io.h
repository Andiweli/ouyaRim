// Minimal PNG read/write (8-bit RGB/RGBA/grey, non-interlaced) for host tools. Owner: E2.
#pragma once

#include <zlib.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace osk {

struct Image {
    int w = 0, h = 0;
    std::vector<unsigned char> rgb;  // w*h*3
    std::vector<unsigned char> alpha;  // w*h, empty = opaque
};

static inline bool png_write(const char *path, int w, int h, const unsigned char *rgb) {
    std::vector<unsigned char> raw;
    raw.reserve((size_t)(w * 3 + 1) * h);
    for (int y = 0; y < h; y++) {
        raw.push_back(0);
        raw.insert(raw.end(), rgb + (size_t)y * w * 3, rgb + (size_t)(y + 1) * w * 3);
    }
    uLongf zlen = compressBound(raw.size());
    std::vector<unsigned char> z(zlen);
    compress2(z.data(), &zlen, raw.data(), raw.size(), 6);
    FILE *f = std::fopen(path, "wb");
    if (!f) return false;
    auto be32 = [&](unsigned v) { unsigned char b[4] = {(unsigned char)(v >> 24), (unsigned char)(v >> 16), (unsigned char)(v >> 8), (unsigned char)v}; std::fwrite(b, 1, 4, f); };
    auto chunk = [&](const char *type, const unsigned char *data, unsigned len) {
        be32(len);
        unsigned crc = (unsigned)crc32(0, (const Bytef *)type, 4);
        std::fwrite(type, 1, 4, f);
        if (len) { std::fwrite(data, 1, len, f); crc = (unsigned)crc32(crc, data, len); }
        be32(crc);
    };
    static const unsigned char sig[8] = {137, 80, 78, 71, 13, 10, 26, 10};
    std::fwrite(sig, 1, 8, f);
    unsigned char ihdr[13] = {(unsigned char)(w >> 24), (unsigned char)(w >> 16), (unsigned char)(w >> 8), (unsigned char)w,
                              (unsigned char)(h >> 24), (unsigned char)(h >> 16), (unsigned char)(h >> 8), (unsigned char)h, 8, 2, 0, 0, 0};
    chunk("IHDR", ihdr, 13);
    chunk("IDAT", z.data(), (unsigned)zlen);
    chunk("IEND", nullptr, 0);
    std::fclose(f);
    return true;
}

static inline bool png_decode(const std::vector<unsigned char> &d, Image &img, std::string *err = nullptr) {
    auto fail = [&](const char *m) { if (err) *err = m; return false; };
    static const unsigned char sig[8] = {137, 80, 78, 71, 13, 10, 26, 10};
    if (d.size() < 8 || std::memcmp(d.data(), sig, 8)) return fail("not a PNG");
    auto be32 = [&](size_t o) { return (unsigned)d[o] << 24 | (unsigned)d[o + 1] << 16 | (unsigned)d[o + 2] << 8 | d[o + 3]; };
    int w = 0, h = 0, depth = 0, ctype = 0, inter = 0;
    std::vector<unsigned char> idat, plte;
    for (size_t o = 8; o + 8 <= d.size();) {
        unsigned len = be32(o);
        std::string type((const char *)&d[o + 4], 4);
        if (o + 12 + len > d.size()) return fail("truncated");
        const unsigned char *p = &d[o + 8];
        if (type == "IHDR") { w = (int)be32(o + 8); h = (int)be32(o + 12); depth = p[8]; ctype = p[9]; inter = p[12]; }
        else if (type == "IDAT") idat.insert(idat.end(), p, p + len);
        else if (type == "PLTE") plte.assign(p, p + len);
        else if (type == "IEND") break;
        o += 12 + len;
    }
    if (depth != 8 || inter != 0) return fail("only 8-bit non-interlaced PNG supported");
    int ch = ctype == 2 ? 3 : ctype == 6 ? 4 : ctype == 0 ? 1 : ctype == 4 ? 2 : ctype == 3 ? 1 : 0;
    if (!ch) return fail("unsupported colour type");
    size_t stride = (size_t)w * ch;
    std::vector<unsigned char> raw((stride + 1) * h);
    uLongf rl = raw.size();
    if (uncompress(raw.data(), &rl, idat.data(), idat.size()) != Z_OK || rl != raw.size()) return fail("inflate failed");
    std::vector<unsigned char> px(stride * h), prev(stride, 0);
    for (int y = 0; y < h; y++) {
        unsigned char ft = raw[y * (stride + 1)];
        unsigned char *s = &raw[y * (stride + 1) + 1], *o = &px[y * stride];
        for (size_t x = 0; x < stride; x++) {
            int a = x >= (size_t)ch ? o[x - ch] : 0, b = prev[x], c = x >= (size_t)ch ? prev[x - ch] : 0, v = s[x];
            switch (ft) {
            case 1: v += a; break;
            case 2: v += b; break;
            case 3: v += (a + b) / 2; break;
            case 4: { int pp = a + b - c, pa = abs(pp - a), pb = abs(pp - b), pc = abs(pp - c); v += (pa <= pb && pa <= pc) ? a : (pb <= pc ? b : c); } break;
            default: break;
            }
            o[x] = (unsigned char)v;
        }
        std::memcpy(prev.data(), o, stride);
    }
    img.w = w; img.h = h;
    img.rgb.resize((size_t)w * h * 3);
    for (size_t i = 0; i < (size_t)w * h; i++) {
        unsigned char *o = &img.rgb[i * 3];
        const unsigned char *s = &px[i * ch];
        if (ctype == 3) { unsigned k = s[0] * 3u; o[0] = k + 2 < plte.size() ? plte[k] : 0; o[1] = k + 2 < plte.size() ? plte[k + 1] : 0; o[2] = k + 2 < plte.size() ? plte[k + 2] : 0; }
        else if (ch >= 3) { o[0] = s[0]; o[1] = s[1]; o[2] = s[2]; }
        else { o[0] = o[1] = o[2] = s[0]; }
    }
    img.alpha.clear();
    if (ctype == 6 || ctype == 4)
        for (size_t i = 0; i < (size_t)w * h; i++) img.alpha.push_back(px[i * ch + ch - 1]);
    return true;
}
static inline bool png_read(const char *path, Image &img, std::string *err = nullptr) {
    FILE *f = std::fopen(path, "rb");
    if (!f) { if (err) *err = "cannot open"; return false; }
    std::vector<unsigned char> d;
    unsigned char buf[65536];
    size_t n;
    while ((n = std::fread(buf, 1, sizeof buf, f)) > 0) d.insert(d.end(), buf, buf + n);
    std::fclose(f);
    return png_decode(d, img, err);
}

}  // namespace osk
