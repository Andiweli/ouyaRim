// OSKT decoding for host tools: GXM swizzle -> linear, BC1/2/3 -> RGBA8. Owner: lead.
// The swizzle here is the INVERSE of the converter's; it must match the rule documented in
// INTERFACES.md ("GXM texture layout"). Keep both in sync.
#pragma once

#include <osk/texture.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

namespace osk {

static inline u32 part1by1(u32 x) {
    x &= 0x0000ffff;
    x = (x ^ (x << 8)) & 0x00ff00ff;
    x = (x ^ (x << 4)) & 0x0f0f0f0f;
    x = (x ^ (x << 2)) & 0x33333333;
    x = (x ^ (x << 1)) & 0x55555555;
    return x;
}

// Element index of (x, y) in a swizzled w x h (power-of-two, in elements: texels or 4x4 blocks) image.
// Morton order within min(w,h)-sized square tiles; tiles laid out along the longer axis.
static inline u32 gxm_swizzle_index(u32 x, u32 y, u32 w, u32 h) {
    u32 m = std::min(w, h);
    u32 k = 0;
    while ((1u << k) < m) k++;
    u32 lo = part1by1(y & (m - 1)) | (part1by1(x & (m - 1)) << 1);  // y -> even bits, x -> odd (vitaGL-verified, B1)
    u32 hi = (w > h) ? (x >> k) : (y >> k);
    return (hi << (2 * k)) | lo;
}

static inline void rgb565(u16 c, u8 *o) {
    o[0] = (u8)(((c >> 11) & 31) * 255 / 31);
    o[1] = (u8)(((c >> 5) & 63) * 255 / 63);
    o[2] = (u8)((c & 31) * 255 / 31);
}

static void decode_bc1(const u8 *b, u8 out[16][4], bool force4) {
    u16 c0 = (u16)(b[0] | (b[1] << 8)), c1 = (u16)(b[2] | (b[3] << 8));
    u8 pal[4][4];
    rgb565(c0, pal[0]); rgb565(c1, pal[1]);
    pal[0][3] = pal[1][3] = 255;
    if (c0 > c1 || force4) {
        for (int i = 0; i < 3; i++) {
            pal[2][i] = (u8)((2 * pal[0][i] + pal[1][i]) / 3);
            pal[3][i] = (u8)((pal[0][i] + 2 * pal[1][i]) / 3);
        }
        pal[2][3] = pal[3][3] = 255;
    } else {
        for (int i = 0; i < 3; i++) { pal[2][i] = (u8)((pal[0][i] + pal[1][i]) / 2); pal[3][i] = 0; }
        pal[2][3] = 255; pal[3][3] = 0;
    }
    u32 bits = (u32)b[4] | ((u32)b[5] << 8) | ((u32)b[6] << 16) | ((u32)b[7] << 24);
    for (int i = 0; i < 16; i++) std::memcpy(out[i], pal[(bits >> (2 * i)) & 3], 4);
}

static void decode_block(u8 fmt, const u8 *b, u8 out[16][4]) {
    if (fmt == OSK_TEX_UBC1) { decode_bc1(b, out, false); return; }
    decode_bc1(b + 8, out, true);
    if (fmt == OSK_TEX_UBC2) {
        for (int i = 0; i < 16; i++) { u8 a = (b[i / 2] >> ((i & 1) * 4)) & 15; out[i][3] = (u8)(a * 17); }
    } else {  // UBC3
        u8 a0 = b[0], a1 = b[1], pal[8];
        pal[0] = a0; pal[1] = a1;
        if (a0 > a1) for (int i = 0; i < 6; i++) pal[2 + i] = (u8)(((6 - i) * a0 + (1 + i) * a1) / 7);
        else { for (int i = 0; i < 4; i++) pal[2 + i] = (u8)(((4 - i) * a0 + (1 + i) * a1) / 5); pal[6] = 0; pal[7] = 255; }
        u64 bits = 0;
        for (int i = 0; i < 6; i++) bits |= (u64)b[2 + i] << (8 * i);
        for (int i = 0; i < 16; i++) out[i][3] = pal[(bits >> (3 * i)) & 7];
    }
}

struct Texture {
    int w = 0, h = 0, mips = 0;
    std::vector<std::vector<u8>> level;  // RGBA8 linear per mip
    std::vector<int> lw, lh;

    void sample(float u, float v, int mip, float o[4]) const {
        mip = std::min(std::max(mip, 0), mips - 1);
        int W = lw[mip], H = lh[mip];
        const u8 *p = level[mip].data();
        float fx = u * W - 0.5f, fy = v * H - 0.5f;
        float x0f = std::floor(fx), y0f = std::floor(fy);
        float tx = fx - x0f, ty = fy - y0f;
        int x0 = ((int)x0f % W + W) % W, y0 = ((int)y0f % H + H) % H;
        int x1 = (x0 + 1) % W, y1 = (y0 + 1) % H;
        const u8 *a = p + (y0 * W + x0) * 4, *b = p + (y0 * W + x1) * 4, *c = p + (y1 * W + x0) * 4, *d = p + (y1 * W + x1) * 4;
        for (int i = 0; i < 4; i++)
            o[i] = ((a[i] * (1 - tx) + b[i] * tx) * (1 - ty) + (c[i] * (1 - tx) + d[i] * tx) * ty) / 255.f;
    }
};

static bool decode_texture(const u8 *payload, u32 size, Texture &t) {
    const OskTextureHeader *h = (const OskTextureHeader *)payload;
    if (size < sizeof(OskTextureHeader) || h->magic != OSK_TEXTURE_MAGIC) return false;
    if (h->flags & OSK_TEXF_CUBE) return false;
    const u8 *data = payload + h->data_offset;
    t.w = h->width; t.h = h->height; t.mips = h->mip_count ? h->mip_count : 1;
    t.level.resize(t.mips); t.lw.resize(t.mips); t.lh.resize(t.mips);
    bool bc = h->format >= OSK_TEX_UBC1 && h->format <= OSK_TEX_UBC3;
    for (int m = 0; m < t.mips; m++) {
        int W = std::max(1, t.w >> m), H = std::max(1, t.h >> m);
        t.lw[m] = W; t.lh[m] = H;
        std::vector<u8> &out = t.level[m];
        out.assign((size_t)W * H * 4, 255);
        const u8 *src = data + h->mip_offset[m];
        if (bc) {
            u32 bw = (u32)std::max(1, (W + 3) / 4), bh = (u32)std::max(1, (H + 3) / 4);
            u32 bsz = h->format == OSK_TEX_UBC1 ? 8 : 16;
            for (u32 by = 0; by < bh; by++)
                for (u32 bx = 0; bx < bw; bx++) {
                    u32 idx = h->layout == OSK_TEX_LAYOUT_SWIZZLED ? gxm_swizzle_index(bx, by, bw, bh) : by * bw + bx;
                    u8 px[16][4];
                    decode_block(h->format, src + (size_t)idx * bsz, px);
                    for (int i = 0; i < 16; i++) {
                        int x = (int)bx * 4 + (i & 3), y = (int)by * 4 + (i >> 2);
                        if (x < W && y < H) std::memcpy(&out[((size_t)y * W + x) * 4], px[i], 4);
                    }
                }
        } else if (h->format == OSK_TEX_RGBA8) {
            for (int y = 0; y < H; y++)
                for (int x = 0; x < W; x++) {
                    u32 idx = h->layout == OSK_TEX_LAYOUT_SWIZZLED ? gxm_swizzle_index((u32)x, (u32)y, (u32)W, (u32)H) : (u32)(y * W + x);
                    std::memcpy(&out[((size_t)y * W + x) * 4], src + (size_t)idx * 4, 4);
                }
        } else {
            return false;
        }
    }
    return true;
}

}  // namespace osk
