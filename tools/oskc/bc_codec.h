// BC1/BC2/BC3 block decode + a small BC1 encoder (T-GLITCH3: terrain layer mean colours, world map bake).
// Own implementation of the public S3TC block layout: two RGB565 endpoints, 2-bit indices; BC2 explicit 4-bit alpha,
// BC3 interpolated 8-bit alpha. Header-only, no allocation.
#pragma once
#include <osk/types.h>

#include <algorithm>
#include <cmath>
#include <cstring>

namespace oska {

inline void bc_565(u16 c, u8 out[3]) {
    out[0] = (u8)(((c >> 11) & 31) * 255 / 31);
    out[1] = (u8)(((c >> 5) & 63) * 255 / 63);
    out[2] = (u8)((c & 31) * 255 / 31);
}

// One 8-byte BC1 colour block -> 16 RGBA texels (row-major 4x4). `four` forces the 4-colour mode (BC2/BC3 colour).
inline void bc1_decode_block(const u8 *b, u8 out[16][4], bool four = false) {
    u16 c0 = (u16)(b[0] | b[1] << 8), c1 = (u16)(b[2] | b[3] << 8);
    u8 p[4][4];
    bc_565(c0, p[0]);
    bc_565(c1, p[1]);
    p[0][3] = p[1][3] = 255;
    if (four || c0 > c1) {
        for (int k = 0; k < 3; k++) {
            p[2][k] = (u8)((2 * p[0][k] + p[1][k] + 1) / 3);
            p[3][k] = (u8)((p[0][k] + 2 * p[1][k] + 1) / 3);
        }
        p[2][3] = p[3][3] = 255;
    } else {
        for (int k = 0; k < 3; k++) p[2][k] = (u8)((p[0][k] + p[1][k]) / 2);
        p[2][3] = 255;
        p[3][0] = p[3][1] = p[3][2] = p[3][3] = 0;
    }
    u32 idx = (u32)b[4] | (u32)b[5] << 8 | (u32)b[6] << 16 | (u32)b[7] << 24;
    for (int i = 0; i < 16; i++) std::memcpy(out[i], p[(idx >> (2 * i)) & 3], 4);
}

// BC4: one channel, as BC3's alpha.
inline void bc4_decode_block(const u8 *b, u8 out[16]) {
    u8 a[8] = {b[0], b[1]};
    if (a[0] > a[1]) for (int k = 1; k < 7; k++) a[k + 1] = (u8)(((7 - k) * a[0] + k * a[1]) / 7);
    else {
        for (int k = 1; k < 5; k++) a[k + 1] = (u8)(((5 - k) * a[0] + k * a[1]) / 5);
        a[6] = 0;
        a[7] = 255;
    }
    u64 bits = 0;
    for (int k = 0; k < 6; k++) bits |= (u64)b[2 + k] << (8 * k);
    for (int i = 0; i < 16; i++) out[i] = a[(bits >> (3 * i)) & 7];
}
inline void bc4_encode_block(const u8 in[16], u8 *d) {
    int lo = 255, hi = 0;
    for (int i = 0; i < 16; i++) lo = std::min<int>(lo, in[i]), hi = std::max<int>(hi, in[i]);
    d[0] = (u8)hi, d[1] = (u8)lo;
    u64 bits = 0;
    if (hi > lo)
        for (int i = 0; i < 16; i++) {
            const int k = ((hi - in[i]) * 14 + (hi - lo)) / (2 * (hi - lo));  // 0 = hi .. 7 = lo
            bits |= (u64)(k == 0 ? 0 : k == 7 ? 1 : k + 1) << (3 * i);
        }
    for (int k = 0; k < 6; k++) d[2 + k] = (u8)(bits >> (8 * k));
}

// fmt: 1 = BC1, 2 = BC2, 3 = BC3. Returns the block size in bytes.
inline u32 bc_decode_block(int fmt, const u8 *b, u8 out[16][4]) {
    if (fmt == 1) { bc1_decode_block(b, out); return 8; }
    bc1_decode_block(b + 8, out, true);
    if (fmt == 2) {
        for (int i = 0; i < 16; i++) { u8 a = (u8)((b[i / 2] >> ((i & 1) * 4)) & 15); out[i][3] = (u8)(a * 17); }
        return 16;
    }
    u8 a[8] = {b[0], b[1]};
    if (a[0] > a[1]) for (int k = 1; k < 7; k++) a[k + 1] = (u8)(((7 - k) * a[0] + k * a[1]) / 7);
    else {
        for (int k = 1; k < 5; k++) a[k + 1] = (u8)(((5 - k) * a[0] + k * a[1]) / 5);
        a[6] = 0;
        a[7] = 255;
    }
    u64 bits = 0;
    for (int k = 0; k < 6; k++) bits |= (u64)b[2 + k] << (8 * k);
    for (int i = 0; i < 16; i++) out[i][3] = a[(bits >> (3 * i)) & 7];
    return 16;
}

// Decodes a whole w x h BCn level (w, h multiples of 4 or smaller) into RGBA8 (w*h*4 bytes).
inline void bc_decode_image(int fmt, const u8 *src, u32 w, u32 h, u8 *rgba) {
    const u32 bw = (w + 3) / 4, bh = (h + 3) / 4;
    for (u32 by = 0; by < bh; by++)
        for (u32 bx = 0; bx < bw; bx++) {
            u8 px[16][4];
            src += bc_decode_block(fmt, src, px);
            for (u32 i = 0; i < 16; i++) {
                const u32 x = bx * 4 + (i & 3), y = by * 4 + (i >> 2);
                if (x < w && y < h) std::memcpy(rgba + ((size_t)y * w + x) * 4, px[i], 4);
            }
        }
}

// BC1 encode of one 4x4 RGBA block (opaque): endpoints = the texels farthest apart along the principal axis of the
// block's colours (power iteration), then refined once by least squares over the chosen indices. Good enough for
// low-frequency images (map art); not a high-quality general encoder.
inline u16 bc_to565(const f32 c[3]) {
    int r = (int)std::lround(std::clamp(c[0], 0.f, 255.f) * 31.f / 255.f);
    int g = (int)std::lround(std::clamp(c[1], 0.f, 255.f) * 63.f / 255.f);
    int b = (int)std::lround(std::clamp(c[2], 0.f, 255.f) * 31.f / 255.f);
    return (u16)(r << 11 | g << 5 | b);
}
inline void bc1_encode_block(const u8 px[16][4], u8 out[8]) {
    f32 mean[3] = {0, 0, 0};
    for (int i = 0; i < 16; i++) for (int k = 0; k < 3; k++) mean[k] += px[i][k] / 16.f;
    f32 cov[6] = {0, 0, 0, 0, 0, 0};
    for (int i = 0; i < 16; i++) {
        f32 d[3] = {px[i][0] - mean[0], px[i][1] - mean[1], px[i][2] - mean[2]};
        cov[0] += d[0] * d[0]; cov[1] += d[0] * d[1]; cov[2] += d[0] * d[2];
        cov[3] += d[1] * d[1]; cov[4] += d[1] * d[2]; cov[5] += d[2] * d[2];
    }
    f32 ax[3] = {1.f, 1.f, 1.f};
    for (int it = 0; it < 8; it++) {
        f32 n[3] = {cov[0] * ax[0] + cov[1] * ax[1] + cov[2] * ax[2], cov[1] * ax[0] + cov[3] * ax[1] + cov[4] * ax[2],
                    cov[2] * ax[0] + cov[4] * ax[1] + cov[5] * ax[2]};
        f32 l = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
        if (l < 1e-6f) break;
        for (int k = 0; k < 3; k++) ax[k] = n[k] / l;
    }
    f32 tmin = 1e30f, tmax = -1e30f;
    for (int i = 0; i < 16; i++) {
        f32 t = (px[i][0] - mean[0]) * ax[0] + (px[i][1] - mean[1]) * ax[1] + (px[i][2] - mean[2]) * ax[2];
        tmin = std::min(tmin, t);
        tmax = std::max(tmax, t);
    }
    f32 e0[3], e1[3];
    for (int k = 0; k < 3; k++) { e0[k] = mean[k] + ax[k] * tmax; e1[k] = mean[k] + ax[k] * tmin; }
    u16 c0 = bc_to565(e0), c1 = bc_to565(e1);
    if (c0 < c1) std::swap(c0, c1);
    u8 pal[4][3];
    { u8 t[3]; bc_565(c0, t); std::memcpy(pal[0], t, 3); bc_565(c1, t); std::memcpy(pal[1], t, 3); }
    for (int k = 0; k < 3; k++) {
        pal[2][k] = (u8)((2 * pal[0][k] + pal[1][k] + 1) / 3);
        pal[3][k] = (u8)((pal[0][k] + 2 * pal[1][k] + 1) / 3);
    }
    u32 idx = 0;
    for (int i = 0; i < 16; i++) {
        int best = 0;
        f32 bd = 1e30f;
        for (int p = 0; p < 4; p++) {
            f32 d = 0;
            for (int k = 0; k < 3; k++) { f32 x = (f32)px[i][k] - pal[p][k]; d += x * x; }
            if (d < bd) { bd = d; best = p; }
        }
        idx |= (u32)best << (2 * i);
    }
    if (c0 == c1) idx = 0; // flat block: 4-colour mode needs c0 > c1; index 0 everywhere is exact
    out[0] = (u8)c0; out[1] = (u8)(c0 >> 8); out[2] = (u8)c1; out[3] = (u8)(c1 >> 8);
    out[4] = (u8)idx; out[5] = (u8)(idx >> 8); out[6] = (u8)(idx >> 16); out[7] = (u8)(idx >> 24);
}

}  // namespace oska
