#include "dds_se.h"

#include "bc_codec.h"
#include "util.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace oska {

// ---- BC7 (own decoder after the public format description) ---------------------------------------------------------------
static const u16 kTwo[64] = {  // bit i: pixel i is of the second subset
    0xcccc, 0x8888, 0xeeee, 0xecc8, 0xc880, 0xfeec, 0xfec8, 0xec80, 0xc800, 0xffec, 0xfe80, 0xe800, 0xffe8, 0xff00, 0xfff0, 0xf000,
    0xf710, 0x008e, 0x7100, 0x08ce, 0x008c, 0x7310, 0x3100, 0x8cce, 0x088c, 0x3110, 0x6666, 0x366c, 0x17e8, 0x0ff0, 0x718e, 0x399c,
    0xaaaa, 0xf0f0, 0x5a5a, 0x33cc, 0x3c3c, 0x55aa, 0x9696, 0xa55a, 0x73ce, 0x13c8, 0x324c, 0x3bdc, 0x6996, 0xc33c, 0x9966, 0x0660,
    0x0272, 0x04e4, 0x4e40, 0x2720, 0xc936, 0x936c, 0x39c6, 0x639c, 0x9336, 0x9cc6, 0x817e, 0xe718, 0xccf0, 0x0fcc, 0x7744, 0xee22};
static const u32 kThree[64] = {  // bits 2i, 2i + 1: the subset of pixel i
    0xaa685050, 0x6a5a5040, 0x5a5a4200, 0x5450a0a8, 0xa5a50000, 0xa0a05050, 0x5555a0a0, 0x5a5a5050, 0xaa550000, 0xaa555500, 0xaaaa5500, 0x90909090,
    0x94949494, 0xa4a4a4a4, 0xa9a59450, 0x2a0a4250, 0xa5945040, 0x0a425054, 0xa5a5a500, 0x55a0a0a0, 0xa8a85454, 0x6a6a4040, 0xa4a45000, 0x1a1a0500,
    0x0050a4a4, 0xaaa59090, 0x14696914, 0x69691400, 0xa08585a0, 0xaa821414, 0x50a4a450, 0x6a5a0200, 0xa9a58000, 0x5090a0a8, 0xa8a09050, 0x24242424,
    0x00aa5500, 0x24924924, 0x24499224, 0x50a50a50, 0x500aa550, 0xaaaa4444, 0x66660000, 0xa5a0a5a0, 0x50a050a0, 0x69286928, 0x44aaaa44, 0x66666600,
    0xaa444444, 0x54a854a8, 0x95809580, 0x96969600, 0xa85454a8, 0x80959580, 0xaa141414, 0x96960000, 0xaaaa1414, 0xa05050a0, 0xa0a5a5a0, 0x96000000,
    0x40804080, 0xa9a8a9a8, 0xaaaaaa44, 0x2a4a5254};
// The pixel of each further subset whose highest index bit is left out (the first subset's is pixel 0).
static const u8 kAnchor2[64] = {15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 2, 8,  2,  2, 8,  8,  15, 2,  8, 2, 2, 8, 8, 2, 2,
                                15, 15, 6,  8,  2,  8,  15, 15, 2,  8,  2,  2,  2,  15, 15, 6,  6,  2, 6,  8,  15, 15, 2, 2,  15, 15, 15, 15, 15, 2, 2, 15};
static const u8 kAnchor3a[64] = {3, 3,  15, 15, 8, 3,  15, 15, 8,  8, 6,  6, 6,  5,  3,  3,  3, 3,  8, 15, 3, 3, 6, 10, 5, 8,  8, 6,  8,  5,  15, 15,
                                 8, 15, 3,  5,  6, 10, 8,  15, 15, 3, 15, 5, 15, 15, 15, 15, 3, 15, 5, 5,  5, 8, 5, 10, 5, 10, 8, 13, 15, 12, 3,  3};
static const u8 kAnchor3b[64] = {15, 8, 8,  3,  15, 15, 3, 8,  15, 15, 15, 15, 15, 15, 15, 8, 15, 8, 15, 3,  15, 8,  15, 8,  3,  15, 6,  10, 15, 15, 10, 8,
                                 15, 3, 15, 10, 10, 8,  9, 10, 6,  15, 8,  15, 3,  6,  6,  8, 15, 3, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 3,  15, 15, 8};
static const u8 kWeight2[4] = {0, 21, 43, 64}, kWeight3[8] = {0, 9, 18, 27, 37, 46, 55, 64},
                kWeight4[16] = {0, 4, 9, 13, 17, 21, 26, 30, 34, 38, 43, 47, 51, 55, 60, 64};

void bc7_decode_block(const u8 *b, u8 out[16][4]) {
    struct Mode { u8 subsets, part, rot, sel, color, alpha, pbit, shared, idx, idx2; };
    static const Mode kMode[8] = {{3, 4, 0, 0, 4, 0, 1, 0, 3, 0}, {2, 6, 0, 0, 6, 0, 0, 1, 3, 0}, {3, 6, 0, 0, 5, 0, 0, 0, 2, 0}, {2, 6, 0, 0, 7, 0, 1, 0, 2, 0},
                                  {1, 0, 2, 1, 5, 6, 0, 0, 2, 3}, {1, 0, 2, 0, 7, 8, 0, 0, 2, 2}, {1, 0, 0, 0, 7, 7, 1, 0, 4, 0}, {2, 6, 0, 0, 5, 5, 1, 0, 2, 0}};
    u64 lo, hi;  // the bits not read yet
    std::memcpy(&lo, b, 8), std::memcpy(&hi, b + 8, 8);
    auto bits = [&](u32 n) -> u32 {  // 8 at most
        const u32 v = (u32)lo & ((1u << n) - 1);
        if (n) lo = lo >> n | hi << (64 - n), hi >>= n;
        return v;
    };
    if (!b[0]) { std::memset(out, 0, 64); return; }
    const u32 m = (u32)__builtin_ctz(b[0]);
    bits(m + 1);
    const Mode &q = kMode[m];
    const u32 part = bits(q.part), rot = bits(q.rot), sel = bits(q.sel), ends = q.subsets * 2u;
    u32 e[6][4];
    for (int c = 0; c < 3; c++) for (u32 i = 0; i < ends; i++) e[i][c] = bits(q.color);
    for (u32 i = 0; i < ends; i++) e[i][3] = q.alpha ? bits(q.alpha) : 255;
    u32 p[6] = {};
    const bool has_p = q.pbit || q.shared;
    for (u32 i = 0; i < ends; i++) p[i] = q.pbit ? bits(1) : q.shared ? (i & 1 ? p[i - 1] : bits(1)) : 0;
    for (u32 i = 0; i < ends; i++)
        for (int c = 0; c < 4; c++) {
            u32 n = c < 3 ? q.color : q.alpha, v = e[i][c];
            if (!n) continue;
            if (has_p) v = v << 1 | p[i], n++;
            v <<= 8 - n;
            e[i][c] = v | v >> n;
        }
    auto subset = [&](u32 i) -> u32 { return q.subsets == 1 ? 0 : q.subsets == 2 ? kTwo[part] >> i & 1 : kThree[part] >> (2 * i) & 3; };
    auto anchor = [&](u32 i) {
        return i == 0 || (q.subsets == 2 && i == kAnchor2[part]) || (q.subsets == 3 && (i == kAnchor3a[part] || i == kAnchor3b[part]));
    };
    u32 one[16], two[16] = {};
    for (u32 i = 0; i < 16; i++) one[i] = bits(q.idx - (anchor(i) ? 1u : 0u));
    if (q.idx2) for (u32 i = 0; i < 16; i++) two[i] = bits(q.idx2 - (i ? 0u : 1u));
    auto weight = [](u32 n, u32 i) -> u32 { return n == 2 ? kWeight2[i] : n == 3 ? kWeight3[i] : kWeight4[i]; };
    for (u32 i = 0; i < 16; i++) {
        const u32 s = subset(i) * 2, a = weight(q.idx, one[i]), z = q.idx2 ? weight(q.idx2, two[i]) : a;
        const u32 wc = sel ? z : a, wa = sel ? a : z;
        for (int c = 0; c < 4; c++) {
            const u32 t = c < 3 ? wc : wa;
            out[i][c] = (u8)((e[s][c] * (64 - t) + e[s + 1][c] * t + 32) >> 6);
        }
        if (rot) std::swap(out[i][rot - 1], out[i][3]);
    }
}

// ---- encoding -------------------------------------------------------------------------------------------------------------
// BC1 colours of an opaque block: bc_codec.h's ends along the main axis, then moved to where the chosen steps want them (least
// squares) as long as that helps. The error that is left is what decides.
static f32 bc1_error(const u8 px[16][4], const u8 blk[8]) {
    u8 got[16][4];
    bc1_decode_block(blk, got, true);
    f32 e = 0;
    for (int i = 0; i < 16; i++)
        for (int c = 0; c < 3; c++) { const f32 d = (f32)px[i][c] - got[i][c]; e += d * d; }
    return e;
}
static void bc1_put(const u8 px[16][4], u16 c0, u16 c1, u8 out[8]) {
    if (c0 < c1) std::swap(c0, c1);
    u8 p[4][3];
    bc_565(c0, p[0]), bc_565(c1, p[1]);
    for (int k = 0; k < 3; k++) p[2][k] = (u8)((2 * p[0][k] + p[1][k] + 1) / 3), p[3][k] = (u8)((p[0][k] + 2 * p[1][k] + 1) / 3);
    u32 idx = 0;
    for (int i = 0; i < 16 && c0 != c1; i++) {
        int best = 0, bd = 1 << 30;
        for (int k = 0; k < 4; k++) {
            int d = 0;
            for (int c = 0; c < 3; c++) { const int x = (int)px[i][c] - p[k][c]; d += x * x; }
            if (d < bd) bd = d, best = k;
        }
        idx |= (u32)best << (2 * i);
    }
    const u32 ends = c0 | (u32)c1 << 16;
    std::memcpy(out, &ends, 4), std::memcpy(out + 4, &idx, 4);
}
static void bc1_encode_best(const u8 px[16][4], u8 out[8]) {
    bc1_encode_block(px, out);
    f32 err = bc1_error(px, out);
    for (int it = 0; it < 4 && err > 0; it++) {
        static const f32 kStep[4] = {1.f, 0.f, 2.f / 3.f, 1.f / 3.f};  // how much of the first end each index has
        u32 idx;
        std::memcpy(&idx, out + 4, 4);
        f32 aa = 0, ab = 0, bb = 0, ax[3] = {}, bx[3] = {};
        for (int i = 0; i < 16; i++) {
            const f32 a = kStep[idx >> (2 * i) & 3], b = 1.f - a;
            aa += a * a, ab += a * b, bb += b * b;
            for (int c = 0; c < 3; c++) ax[c] += a * px[i][c], bx[c] += b * px[i][c];
        }
        const f32 det = aa * bb - ab * ab;
        if (std::fabs(det) < 1e-4f) break;
        f32 e0[3], e1[3];
        for (int c = 0; c < 3; c++) e0[c] = (ax[c] * bb - bx[c] * ab) / det, e1[c] = (bx[c] * aa - ax[c] * ab) / det;
        u8 t[8];
        bc1_put(px, bc_to565(e0), bc_to565(e1), t);
        const f32 e = bc1_error(px, t);
        if (e >= err) break;
        err = e, std::memcpy(out, t, 8);
    }
}

namespace {
typedef std::vector<u8> Bytes;
constexpr size_t HEAD = 128;  // "DDS " and its header
u32 rd(const std::vector<u8> &d, size_t at) { u32 v; std::memcpy(&v, d.data() + at, 4); return v; }
void wr(std::vector<u8> &d, size_t at, u32 v) { std::memcpy(d.data() + at, &v, 4); }
// Is no pixel of these DXT5 blocks see-through?
bool solid(const std::vector<u8> &blocks) {
    for (size_t i = 0; i + 16 <= blocks.size(); i += 16) {
        const u8 *d = blocks.data() + i;
        if (d[0] == 255 && d[1] == 255) {
            u64 k;
            std::memcpy(&k, d, 8), k >>= 16;
            for (int p = 0; p < 16; p++, k >>= 3) if ((k & 7) == 6) return false;  // (six levels here: index 6 is 0)
            continue;
        }
        u8 a[16];
        bc4_decode_block(d, a);
        for (u8 v : a) if (v != 255) return false;
    }
    return true;
}
// Snow and a few floors were darkened for the later edition's light, evenly; the pictures of the distant land were not, and in
// the 2011 game's light the near ground would stand out from them. How much brighter 2011's are (osk-editions textures):
struct Light { const char *path; f32 by[3]; };
const Light kLight[] = {
    {"textures/architecture/solitude/sstonefloor01.dds", {1.35f, 1.36f, 1.35f}},
    {"textures/landscape/dirtpath01.dds", {1.35f, 1.34f, 1.44f}},
    {"textures/landscape/dirtsnowpath01.dds", {1.15f, 1.15f, 1.15f}},
    {"textures/landscape/roads/road01snow01.dds", {1.20f, 1.20f, 1.18f}},
    {"textures/landscape/snow01.dds", {1.32f, 1.31f, 1.29f}},
    {"textures/landscape/snow01alta.dds", {1.33f, 1.30f, 1.27f}},
    {"textures/landscape/snow02.dds", {1.26f, 1.23f, 1.21f}},
    {"textures/landscape/snowstone01.dds", {1.14f, 1.14f, 1.15f}},
};
// Every colour of these blocks times `by`: a DXT1 block (8 bytes), or a DXT5 one (16) behind its alpha.
void brighten(std::vector<u8> &blocks, size_t size, const f32 by[3]) {
    for (size_t i = size - 8; i + 8 <= blocks.size(); i += size) {
        u16 c[2], d[2];
        u32 k;
        std::memcpy(c, &blocks[i], 4), std::memcpy(&k, &blocks[i + 4], 4);
        for (int e = 0; e < 2; e++) {
            const u32 r = std::min(31u, (u32)((f32)(c[e] >> 11) * by[0] + 0.5f)), g = std::min(63u, (u32)((f32)(c[e] >> 5 & 63) * by[1] + 0.5f)),
                      b = std::min(31u, (u32)((f32)(c[e] & 31) * by[2] + 0.5f));
            d[e] = (u16)(r << 11 | g << 5 | b);
        }
        if (size == 8 && c[0] > c[1] && d[0] <= d[1]) {  // the order says how the block is read
            if (d[0] == d[1]) k = 0;
            else std::swap(d[0], d[1]), k ^= 0x55555555u;
        } else if (size == 8 && c[0] <= c[1] && d[0] > d[1]) d[0] = d[1];
        std::memcpy(&blocks[i], d, 4), std::memcpy(&blocks[i + 4], &k, 4);
    }
}
bool is_bc7(u32 dxgi) { return dxgi >= 97 && dxgi <= 99; }
}  // namespace

static u32 want_size(const std::string &path, u32 side);
static bool even_shine(const std::string &path);

bool dds_is_se(const u8 *d, size_t n, bool se_archive) {
    if (n < HEAD || std::memcmp(d, "DDS ", 4)) return false;
    u32 dxgi = 0;
    if (!std::memcmp(d + 84, "DX10", 4) && n >= HEAD + 20) std::memcpy(&dxgi, d + HEAD, 4);
    return se_archive || is_bc7(dxgi);
}

bool dds_from_se(const std::string &path, const std::vector<u8> &in, std::vector<u8> &out, std::string &err) {
    auto fail = [&](const char *m) { err = std::string("Special Edition picture: ") + m; return false; };
    if (in.size() < HEAD) return fail("short header");
    const bool dx10 = !std::memcmp(in.data() + 84, "DX10", 4);
    if (dx10 && in.size() < HEAD + 20) return fail("short header");
    const u32 h = rd(in, 12), w = rd(in, 16), dxgi = dx10 ? rd(in, HEAD) : 0, fourcc = rd(in, 84), pf = rd(in, 80), bpp = rd(in, 88);
    const bool cube = rd(in, 112) & 0x200;
    if (!w || !h || w > 16384 || h > 16384) return fail("bad size");
    u32 mips = rd(in, 8) & 0x20000 ? std::max(1u, rd(in, 28)) : 1, most = 1;
    while (std::max(w, h) >> most) most++;
    mips = std::min(mips, most);
    // bytes of a 4x4 block, or of a pixel
    u32 block = 0, pixel = 0;
    if (dx10) block = dxgi >= 70 && dxgi <= 72 ? 8 : dxgi >= 79 && dxgi <= 81 ? 8 : (dxgi >= 73 && dxgi <= 84) || is_bc7(dxgi) ? 16 : 0, pixel = dxgi >= 27 && dxgi <= 32 ? 4 : dxgi >= 87 && dxgi <= 93 ? 4 : 0;
    else if (pf & 4) block = fourcc == OSK_FOURCC('D', 'X', 'T', '1') || fourcc == OSK_FOURCC('A', 'T', 'I', '1') || fourcc == OSK_FOURCC('B', 'C', '4', 'U') ? 8 : 16;
    else pixel = bpp / 8;
    if (!block && !pixel) { out = in; return true; }  // (the reader says what it is)
    auto bytes = [&](u32 l) {
        const size_t lw = std::max(1u, w >> l), lh = std::max(1u, h >> l);
        return block ? (lw + 3) / 4 * ((lh + 3) / 4) * block : lw * lh * pixel;
    };
    const u32 cap = want_size(path, std::max(w, h));
    const bool pow2 = !(w & (w - 1)) && !(h & (h - 1));
    if (!block && pixel == 4 && mips == 1 && !cube && !dx10 && pow2 && std::max(w, h) > 256 && in.size() - HEAD >= bytes(0)) {
        // a picture of many distant things, without smaller levels: they are made here, for the converter to choose from
        Bytes full(in.begin(), in.begin() + (ptrdiff_t)(HEAD + bytes(0)));
        size_t was = HEAD;
        u32 n = 1;
        for (u32 lw = w, lh = h; lw > 1 && lh > 1; n++) {
            const u32 line = lw * 4, nw = lw / 2, nh = lh / 2;
            const size_t to = full.size();
            full.resize(to + (size_t)nw * nh * 4);
            u8 *o = full.data() + to;
            for (u32 y = 0; y < nh; y++)
                for (u32 x = 0; x < nw; x++)
                    for (u32 k = 0; k < 4; k++) {
                        const u8 *q = &full[was + (size_t)y * 2 * line + x * 8 + k];
                        *o++ = (u8)((q[0] + q[4] + q[line] + q[line + 4] + 2) / 4);
                    }
            was = to, lw = nw, lh = nh;
        }
        wr(full, 8, rd(full, 8) | 0x20000), wr(full, 28, n);
        return dds_from_se(path, full, out, err);
    }
    if (starts_with(path, "textures/dlc01/interface/") && block && mips > 1 && !dx10) {
        // the sky of the vampires' and werewolves' skills: the 2011 game's have one level, so no limit takes them down
        out.assign(in.begin(), in.begin() + (ptrdiff_t)(HEAD + bytes(0)));
        wr(out, 8, rd(out, 8) & ~0x20000u), wr(out, 28, 0);
        return true;
    }
    if (!block && pixel >= 3 && mips == 1 && !cube && !dx10 && cap && std::max(w, h) > cap && in.size() - HEAD >= bytes(0) && pow2) {
        // no smaller level to take: the mean of every four pixels
        out = in;
        u32 nw = w, nh = h;
        while (std::max(nw, nh) > cap && nw > 1 && nh > 1) {
            u8 *o = out.data() + HEAD;
            const std::vector<u8> was(o, o + (size_t)nw * nh * pixel);
            const u32 line = nw * pixel;
            nw /= 2, nh /= 2;
            for (u32 y = 0; y < nh; y++)
                for (u32 x = 0; x < nw; x++)
                    for (u32 k = 0; k < pixel; k++) {
                        const u8 *q = &was[(size_t)y * 2 * line + x * 2 * pixel + k];
                        *o++ = (u8)((q[0] + q[pixel] + q[line] + q[line + pixel] + 2) / 4);
                    }
        }
        out.resize(HEAD + (size_t)nw * nh * pixel);
        wr(out, 12, nh), wr(out, 16, nw);
        if (rd(out, 8) & 8) wr(out, 20, nw * pixel);
        return true;
    }
    u32 drop = 0;
    while (cap && drop + 1 < mips && std::max(w, h) >> drop > cap) drop++;
    const u32 kw = std::max(1u, w >> drop), kh = std::max(1u, h >> drop);
    const bool dxt5 = dx10 ? dxgi >= 76 && dxgi <= 78 : (pf & 4) && fourcc == OSK_FOURCC('D', 'X', 'T', '5');
    const bool dxt1 = !dx10 && (pf & 4) && fourcc == OSK_FOURCC('D', 'X', 'T', '1');
    const bool raw = !block && pixel == 4 && (dx10 || (rd(in, 92) && rd(in, 96) && rd(in, 100)));
    const u32 red = !raw || dx10 ? 0 : (u32)__builtin_ctz(rd(in, 92)) / 8, blue = !raw || dx10 ? 2 : (u32)__builtin_ctz(rd(in, 100)) / 8;
    // Only one picture of 2011 is like that; the land seen from afar, cube maps and bodies' normals were all compressed.
    const bool code = is_bc7(dxgi) || (raw && !(dx10 && dxgi >= 87) && path != "textures/effects/highfrequencynormals.dds");
    // ... and only the pictures of distant things and the sun's have an alpha that means something
    const bool see = path.find("/objects/") != std::string::npos || path.find("/trees/") != std::string::npos || starts_with(path, "textures/sky/");
    if (!drop && !code && !dxt5 && !dxt1) { out = in; return true; }
    const size_t from = HEAD + (dx10 ? 20 : 0);
    const u32 faces = cube ? 6 : 1;
    size_t chain = 0;
    for (u32 l = 0; l < mips; l++) chain += bytes(l);
    if (in.size() - from < chain * faces) return fail("shorter than its header says");
    // the kept levels of every face, one after the other
    std::vector<u8> kept;
    size_t skip = 0;
    for (u32 l = 0; l < drop; l++) skip += bytes(l);
    kept.reserve((chain - skip) * faces);
    for (u32 f = 0; f < faces; f++) kept.insert(kept.end(), in.begin() + (ptrdiff_t)(from + f * chain + skip), in.begin() + (ptrdiff_t)(from + (f + 1) * chain));
    const bool opaque = dxt5 && (even_shine(path) || solid(kept));
    const Light *light = nullptr;
    for (const Light &l : kLight) if ((dxt5 || dxt1) && path == l.path) light = &l;
    if (!drop && !code && !opaque && !light) { out = in; return true; }
    if (light) brighten(kept, dxt5 ? 16 : 8, light->by);
    std::vector<u8> r(in.begin(), in.begin() + (ptrdiff_t)(code || opaque ? HEAD : from));
    wr(r, 12, kh), wr(r, 16, kw);
    wr(r, 28, mips - drop);
    if (opaque) {  // the picture alone, exactly as it is: without alpha a block's first colour has to be the greater one
        const size_t n = kept.size() / 16;
        for (size_t i = 0; i < n; i++) {
            u16 c[2];
            u32 k;
            std::memcpy(c, kept.data() + i * 16 + 8, 4), std::memcpy(&k, kept.data() + i * 16 + 12, 4);
            if (c[0] < c[1]) std::swap(c[0], c[1]), k ^= 0x55555555u;
            else if (c[0] == c[1]) k = 0;
            std::memcpy(kept.data() + i * 8, c, 4), std::memcpy(kept.data() + i * 8 + 4, &k, 4);
        }
        kept.resize(n * 8), block = 8;
        wr(r, 80, 4), wr(r, 84, OSK_FOURCC('D', 'X', 'T', '1'));
        for (size_t at = 88; at <= 104; at += 4) wr(r, at, 0);
    }
    if (code) {
        // pixels first, block by block, to see whether any is not opaque
        std::vector<u8> px;
        bool clear = false;
        if (raw) {
            size_t at = 0;
            px.reserve(kept.size() + 1024);
            for (u32 l0 = 0; l0 < faces * (mips - drop); l0++) {
                const u32 l = drop + l0 % (mips - drop);
                const u32 lw = std::max(1u, w >> l), lh = std::max(1u, h >> l);
                for (u32 y = 0; y < lh; y += 4)
                    for (u32 x = 0; x < lw; x += 4)
                        for (u32 k = 0; k < 16; k++) {
                            const u8 *q = kept.data() + at + ((size_t)std::min(y + k / 4, lh - 1) * lw + std::min(x + k % 4, lw - 1)) * 4;
                            const u8 o[4] = {q[red], q[1], q[blue], (u8)(see ? q[3] : 255)};
                            clear |= o[3] != 255;
                            px.insert(px.end(), o, o + 4);
                        }
                at += (size_t)lw * lh * 4;
            }
        } else {
            px.resize(kept.size() * 4);
            for (size_t i = 0; i < kept.size() / 16; i++) {
                u8(*p)[4] = (u8(*)[4])(px.data() + i * 64);
                bc7_decode_block(kept.data() + i * 16, p);
                for (int k = 0; k < 16; k++) clear |= p[k][3] != 255;
            }
        }
        const size_t n = px.size() / 64, size = clear ? 16 : 8;
        std::vector<u8> enc(n * size);
        for (size_t i = 0; i < n; i++) {
            const u8(*p)[4] = (const u8(*)[4])(px.data() + i * 64);
            u8 *o = enc.data() + i * size;
            if (clear) {
                u8 a[16];
                for (int k = 0; k < 16; k++) a[k] = p[k][3];
                bc4_encode_block(a, o);
                o += 8;
            }
            bc1_encode_best(p, o);
        }
        wr(r, 80, 4), wr(r, 84, clear ? OSK_FOURCC('D', 'X', 'T', '5') : OSK_FOURCC('D', 'X', 'T', '1'));
        for (size_t at = 88; at <= 104; at += 4) wr(r, at, 0);
        if (raw) wr(r, 8, (rd(r, 8) & ~8u) | 0x80000);  // a size, not a pitch
        kept = std::move(enc);
        block = (u32)size;
    }
    if (rd(r, 8) & 0x80000) wr(r, 20, (kw + 3) / 4 * ((kh + 3) / 4) * block);  // the first level's size
    r.insert(r.end(), kept.begin(), kept.end());
    out = std::move(r);
    return true;
}

// ---- size -----------------------------------------------------------------------------------------------------------------
// Normals of ground and plants got a mask of what shines (their alpha) for the later edition's light. 2011's have none, but for
// ice, rock, roads and some trees.
static bool even_shine(const std::string &path) {
    if (!ends_with(path, "_n.dds")) return false;
    if (starts_with(path, "textures/terrain/")) return true;
    if (path.find("/landscape/") == std::string::npos && path.find("/plants/") == std::string::npos) return false;
    for (const char *s : {"/ice", "marshice", "glacier", "basalt", "crater", "/road01", "roaddetails", "bridge", "standingstone", "dirtcliffs", "mountainslab", "rockset", "cavebaseground",
                          "creepcluster", "eggs", "reachtreebranch", "forestaddon", "forestcut", "stumpdirt", "driftwoodbranches", "glowplant", "caveworm", "groundcover", "coastbeachgrass"})
        if (path.find(s) != std::string::npos) return false;
    return true;
}

// The greatest side a picture has in the 2011 game, for the kinds that are smaller there than the converter's own limits
// (tools/oskc/texture.cpp), which make most of the others the same again; 0 = as it is. (osk-editions textures)
#include "dds_se_sizes.inc.h"

static u32 want_size(const std::string &path, u32 side) {
    if (starts_with(path, "textures/") && ends_with(path, ".dds")) {
        const std::string name = path.substr(9, path.size() - 13);
        const auto *e = std::end(kSides), *k = std::lower_bound(std::begin(kSides), e, name, [](const auto &a, const std::string &b) { return a.name < b; });
        if (k != e && k->name == name) return k->side;
    }
    if (starts_with(path, "textures/actors/character/facegendata/facetint/") || path.find("/tintmasks/") != std::string::npos) return 256;
    if (starts_with(path, "textures/actors/character/eyes/") || starts_with(path, "textures/actors/character/female/facedetails/") || path.find("brows/") != std::string::npos) return 128;
    // what is worn is just twice as large, from 1024 on; weapons are up to four times
    if (starts_with(path, "textures/armor/") && side >= 1024) return side / 2;
    if (starts_with(path, "textures/weapons/") && !ends_with(path, "_n.dds")) return side == 512 ? 256 : 512;
    // the converter leaves the menus' pictures alone: the locks and the title's sign, the sky of the skills
    if (starts_with(path, "textures/interface/objects/")) return side >= 1024 ? std::min(side / 2, 1024u) : 0;
    for (const char *sky : {"intfullnebula", "inteyeconst", "intnebula", "intstarstile01", "intstarstile03", "constalations"})
        if (starts_with(path, std::string("textures/interface/") + sky)) return side / 2;
    return 0;
}

}  // namespace oska
