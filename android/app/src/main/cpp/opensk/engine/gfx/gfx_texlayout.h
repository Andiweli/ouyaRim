/* SceGxm swizzled texture layout rules (header-only, C11/C++17, host-testable).
 *
 * Shared by the renderer (validation of OSKT payloads), the bench test-pak generator and (as the
 * reference implementation) the converter. Rule, cross-checked against an open-source GXM wrapper's swizzler/DXT path and
 * Vita3K's texture decoder (see engine/gfx/README.md "GXM texture layout"):
 *
 *  1. Elements: uncompressed formats swizzle texels; UBC1..5 swizzle 4x4 blocks (8 B for UBC1/UBC4,
 *     16 B for UBC2/3/5). A level of w x h texels has bw = ceil(w/4), bh = ceil(h/4) blocks.
 *  2. Within an element grid of ew x eh (both powers of two), let m = min(ew, eh), k = log2(m).
 *     index(x, y) = morton(x mod m, y mod m) + ((x >> k) + (y >> k)) * m * m
 *     morton() interleaves bits with y in bit 0 and x in bit 1 (y0 x0 y1 x1 ...).
 *     i.e. a non-square level is a row (w > h) or column (h > w) of m x m Morton squares.
 *  3. Byte offset of an element = index * element_bytes.
 *  4. Mip chain: levels are packed back to back with NO padding; level i has dimensions
 *     max(1, w>>i) x max(1, h>>i), and its size is bw*bh*element_bytes (UBC: a 1x1, 2x2 or 4x4 level is
 *     exactly one block). Level 0 starts at the texture data pointer (16-byte aligned).
 *  5. Mip count: at most floor(log2(min(w, h))) + 1 levels (the chain stops when the SHORT side reaches 1;
 *     Vita3K never uploads more levels than that).
 *  6. Mip tail: because every level's size depends only on its own dimensions, levels k..n of a chain are
 *     byte-identical to a full chain of a (w>>k) x (h>>k) texture. A tail can therefore be bound as a
 *     texture whose base is level k (data = &level k, size w>>k x h>>k, mip count n-k+1), provided the
 *     level-k offset is 16-byte aligned (true for every level whose predecessors are each >= 16 B).
 */
#ifndef OSK_GFX_TEXLAYOUT_H
#define OSK_GFX_TEXLAYOUT_H

#include <osk/texture.h>

static inline u32 gfx_tl_part1by1(u32 x) {
    x &= 0x0000ffffu;
    x = (x ^ (x << 8)) & 0x00ff00ffu;
    x = (x ^ (x << 4)) & 0x0f0f0f0fu;
    x = (x ^ (x << 2)) & 0x33333333u;
    x = (x ^ (x << 1)) & 0x55555555u;
    return x;
}

static inline u32 gfx_tl_log2(u32 v) {
    u32 r = 0;
    while (v > 1) { v >>= 1; r++; }
    return r;
}

static inline int gfx_tl_is_pot(u32 v) { return v && !(v & (v - 1)); }

/* Element index of (x, y) in a swizzled ew x eh element grid (powers of two; any value >= 1). */
static inline u32 gfx_tl_swizzle_index(u32 x, u32 y, u32 ew, u32 eh) {
    u32 m = ew < eh ? ew : eh;
    u32 k = gfx_tl_log2(m);
    u32 idx = (gfx_tl_part1by1(x & (m - 1)) << 1) | gfx_tl_part1by1(y & (m - 1));
    return idx + (((x >> k) + (y >> k)) << (2 * k));
}

/* Block (element) geometry per OskTexFormat. Returns bytes per element; *bw_px/bh_px = element size. */
static inline u32 gfx_tl_element(u32 fmt, u32 *bw_px, u32 *bh_px) {
    *bw_px = *bh_px = 1;
    switch (fmt) {
    case OSK_TEX_UBC1: case OSK_TEX_UBC4: *bw_px = *bh_px = 4; return 8;
    case OSK_TEX_UBC2: case OSK_TEX_UBC3: case OSK_TEX_UBC5: *bw_px = *bh_px = 4; return 16;
    case OSK_TEX_RGBA8: return 4;
    case OSK_TEX_RGB565: return 2;
    case OSK_TEX_L8: return 1;
    default: return 0;
    }
}

/* Bytes of mip level `level` of a w x h swizzled texture. */
static inline u32 gfx_tl_level_size(u32 fmt, u32 w, u32 h, u32 level) {
    u32 bw, bh;
    u32 eb = gfx_tl_element(fmt, &bw, &bh);
    u32 lw = w >> level, lh = h >> level;
    if (!lw) lw = 1;
    if (!lh) lh = 1;
    return ((lw + bw - 1) / bw) * ((lh + bh - 1) / bh) * eb;
}

static inline u32 gfx_tl_max_mips(u32 w, u32 h) { return gfx_tl_log2(w < h ? w : h) + 1; }

/* Offset of `level` from level 0, and total chain size for `mips` levels. */
static inline u32 gfx_tl_level_offset(u32 fmt, u32 w, u32 h, u32 level) {
    u32 off = 0;
    for (u32 i = 0; i < level; i++) off += gfx_tl_level_size(fmt, w, h, i);
    return off;
}
static inline u32 gfx_tl_chain_size(u32 fmt, u32 w, u32 h, u32 mips) { return gfx_tl_level_offset(fmt, w, h, mips); }

/* Swizzle one level from a linear element array (row-major, ew elements per row) into dst.
 * Works for texels (RGBA8...) and for pre-encoded 4x4 blocks (UBC). */
static inline void gfx_tl_swizzle_level(void *dst, const void *src, u32 ew, u32 eh, u32 elem_bytes) {
    u8 *d = (u8 *)dst;
    const u8 *s = (const u8 *)src;
    for (u32 y = 0; y < eh; y++)
        for (u32 x = 0; x < ew; x++) {
            const u8 *sp = s + ((size_t)y * ew + x) * elem_bytes;
            u8 *dp = d + (size_t)gfx_tl_swizzle_index(x, y, ew, eh) * elem_bytes;
            for (u32 b = 0; b < elem_bytes; b++) dp[b] = sp[b];
        }
}

#endif
