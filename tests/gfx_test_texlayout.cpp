// Host tests: GXM swizzled texture layout rule (engine/gfx/gfx_texlayout.h), cross-checked against an
// independent re-implementation of the emulator's decode direction (index -> (x, y)).
#include <cstdio>
#include <vector>

#include "gfx/gfx_texlayout.h"

static int fails;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

static u32 compact1by1(u32 x) {
    x &= 0x55555555u;
    x = (x ^ (x >> 1)) & 0x33333333u;
    x = (x ^ (x >> 2)) & 0x0f0f0f0fu;
    x = (x ^ (x >> 4)) & 0x00ff00ffu;
    x = (x ^ (x >> 8)) & 0x0000ffffu;
    return x;
}

// decode: linear element index i of a swizzled w x h grid -> (x, y)
static void decode(u32 i, u32 w, u32 h, u32 *x, u32 *y) {
    u32 m = w < h ? w : h, k = gfx_tl_log2(m);
    u32 lo = i & ((m * m) - 1);
    *x = compact1by1(lo >> 1);
    *y = compact1by1(lo);
    u32 upper = (i >> (2 * k)) << k;
    if (w >= h) *x |= upper; else *y |= upper;
}

int main() {
    const u32 dims[][2] = {{1, 1}, {2, 2}, {4, 4}, {8, 8}, {64, 64}, {256, 64}, {64, 256}, {16, 1}, {1, 16}, {128, 32}, {8, 2}};
    for (auto &d : dims) {
        u32 w = d[0], h = d[1];
        std::vector<int> seen(w * h, 0);
        for (u32 y = 0; y < h; y++)
            for (u32 x = 0; x < w; x++) {
                u32 i = gfx_tl_swizzle_index(x, y, w, h);
                CHECK(i < w * h);
                if (i < w * h) seen[i]++;
                u32 dx, dy;
                decode(i, w, h, &dx, &dy);
                CHECK(dx == x && dy == y);
            }
        for (int s : seen) CHECK(s == 1);  // bijection
    }
    // bit order: y in bit 0, x in bit 1
    CHECK(gfx_tl_swizzle_index(0, 1, 4, 4) == 1);
    CHECK(gfx_tl_swizzle_index(1, 0, 4, 4) == 2);
    CHECK(gfx_tl_swizzle_index(1, 1, 4, 4) == 3);
    CHECK(gfx_tl_swizzle_index(2, 0, 4, 4) == 8);
    // non-square: 8x4 = two 4x4 squares left->right; 4x8 = top->bottom
    CHECK(gfx_tl_swizzle_index(4, 0, 8, 4) == 16);
    CHECK(gfx_tl_swizzle_index(0, 4, 4, 8) == 16);

    // level sizes
    CHECK(gfx_tl_level_size(OSK_TEX_UBC1, 256, 256, 0) == 32768);
    CHECK(gfx_tl_level_size(OSK_TEX_UBC1, 256, 256, 6) == 8);   // 4x4
    CHECK(gfx_tl_level_size(OSK_TEX_UBC1, 256, 256, 7) == 8);   // 2x2 -> one block
    CHECK(gfx_tl_level_size(OSK_TEX_UBC1, 256, 256, 8) == 8);   // 1x1 -> one block
    CHECK(gfx_tl_level_size(OSK_TEX_UBC3, 256, 256, 8) == 16);
    CHECK(gfx_tl_level_size(OSK_TEX_RGBA8, 256, 256, 8) == 4);
    CHECK(gfx_tl_level_size(OSK_TEX_UBC1, 256, 64, 6) == 8);    // 4x1 -> one block
    CHECK(gfx_tl_chain_size(OSK_TEX_UBC1, 256, 256, 9) == 43704);
    CHECK(gfx_tl_chain_size(OSK_TEX_RGBA8, 256, 256, 9) == 349524);
    CHECK(gfx_tl_max_mips(256, 256) == 9);
    CHECK(gfx_tl_max_mips(256, 64) == 7);
    CHECK(gfx_tl_max_mips(64, 256) == 7);

    // mip-tail property: levels k.. of (w,h) == full chain of (w>>k, h>>k)
    const u32 fmts[] = {OSK_TEX_UBC1, OSK_TEX_UBC3, OSK_TEX_RGBA8};
    for (u32 f : fmts)
        for (auto &d : dims) {
            u32 w = d[0], h = d[1], n = gfx_tl_max_mips(w, h);
            for (u32 k = 0; k < n; k++) {
                u32 tail = gfx_tl_chain_size(f, w, h, n) - gfx_tl_level_offset(f, w, h, k);
                u32 w2 = w >> k ? w >> k : 1, h2 = h >> k ? h >> k : 1;
                CHECK(tail == gfx_tl_chain_size(f, w2, h2, n - k));
                for (u32 j = 0; j < n - k; j++)
                    CHECK(gfx_tl_level_size(f, w, h, k + j) == gfx_tl_level_size(f, w2, h2, j));
            }
        }
    // 16-byte alignment of tail bases for typical game textures (UBC1 >= 8x8 levels)
    for (u32 k = 0; k <= 6; k++) CHECK((gfx_tl_level_offset(OSK_TEX_UBC1, 512, 512, k) & 15) == 0);
    CHECK((gfx_tl_level_offset(OSK_TEX_UBC1, 512, 512, 8) & 15) == 8);  // a 4x4 UBC1 predecessor breaks alignment

    if (fails) { std::printf("%d failures\n", fails); return 1; }
    std::printf("test_gfx_texlayout: OK\n");
    return 0;
}
