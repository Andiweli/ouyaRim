#include "subspec.h"

#include "dds.h"

#include <algorithm>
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
    return true;
}

}  // namespace oska
