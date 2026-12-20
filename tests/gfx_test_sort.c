/* Host test: the draw order (engine/gfx/gfx_sort.h) is the one the plain versions give, for every kind of key list. */
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

#include "gfx/gfx_sort.h"

enum { MAXN = 8192 };
static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

static u64 s_rng = 88172645463325252ull;
static u64 rnd(void) { s_rng ^= s_rng << 13; s_rng ^= s_rng >> 7; s_rng ^= s_rng << 17; return s_rng; }

/* what gfx_submit.c did: byte by byte, a histogram a pass */
static int plain(u64 k[2][MAXN], u16 x[2][MAXN], u32 n) {
    int src = 0;
    u64 all_or = 0, all_and = ~0ull;
    for (u32 i = 0; i < n; i++) { all_or |= k[0][i]; all_and &= k[0][i]; }
    const u64 varying = all_or ^ all_and;
    for (u32 shift = 0; shift < 64; shift += 8) {
        if (!((varying >> shift) & 0xFF)) continue;
        u32 count[256];
        memset(count, 0, sizeof count);
        for (u32 i = 0; i < n; i++) count[(k[src][i] >> shift) & 0xFF]++;
        u32 sum = 0;
        for (u32 b = 0; b < 256; b++) { u32 t = count[b]; count[b] = sum; sum += t; }
        for (u32 i = 0; i < n; i++) {
            const u32 d = count[(k[src][i] >> shift) & 0xFF]++;
            k[src ^ 1][d] = k[src][i], x[src ^ 1][d] = x[src][i];
        }
        src ^= 1;
    }
    return src;
}

static u64 ka[2][MAXN], kb[2][MAXN], in[MAXN];
static u16 xa[2][MAXN], xb[2][MAXN];

static void load(u32 n) {
    memcpy(ka[0], in, n * 8u), memcpy(kb[0], in, n * 8u);
    for (u32 i = 0; i < n; i++) xa[0][i] = xb[0][i] = (u16)(i * 7u + 3u);
}
static void same(u32 n) {
    load(n);
    const int a = osk_sort_keys(ka[0], ka[1], xa[0], xa[1], n), b = plain(kb, xb, n);
    CHECK(a == 0 || a == 1);
    CHECK(!memcmp(ka[a], kb[b], n * 8u));
    CHECK(!memcmp(xa[a], xb[b], n * 2u));
    for (u32 i = 1; i < n; i++)
        if (ka[a][i] < ka[a][i - 1]) { CHECK(!"ascending"); break; }
}
/* pass(4) | program(11) | diffuse(13) | group(12) | depth(24), as the renderer packs them */
static u64 draw_key(void) {
    const u64 r = rnd();
    return (r % 5u) << 60 | ((r >> 8) % 40u) << 49 | ((r >> 16) % 300u) << 36 | ((r >> 28) % 200u) << 24 | ((r >> 40) & 0xFFFFFFu);
}

static void test_sort(void) {
    static const u32 sizes[] = {0, 1, 2, 3, 17, 255, 383, 384, 385, 900, 2048, MAXN};
    for (u32 s = 0; s < sizeof sizes / sizeof sizes[0]; s++) {
        const u32 n = sizes[s];
        for (u32 kind = 0; kind < 8; kind++) {
            const u64 base = rnd();
            for (u32 i = 0; i < n; i++)
                in[i] = kind == 0 ? rnd() : kind == 1 ? draw_key() : kind == 2 ? base : kind == 3 ? base ^ ((u64)(rnd() & 1u) << 63 | (rnd() & 1u))
                        : kind == 4 ? (u64)i << 20 : kind == 5 ? (u64)(n - i) << 50 | (rnd() & 3u) : kind == 6 ? base ^ (rnd() & rnd() & rnd() & rnd())
                                                                                                     : base ^ ((rnd() & 0x3FFull) << 54);
            same(n);
        }
    }
    for (u32 it = 0; it < 400; it++) { /* bits that differ anywhere in the key */
        const u64 vary = it < 64 ? 1ull << it : it < 128 ? ~0ull << (it - 64u) : rnd() & rnd(), base = rnd();
        const u32 n = 1u + (u32)(rnd() % 700u);
        for (u32 i = 0; i < n; i++) in[i] = base ^ (rnd() & vary);
        same(n);
    }
}

static void test_greedy(void) {
    static u32 ta[1024][5], tb[1024][5];
    static u16 oa[1024], ob[1024];
    for (u32 it = 0; it < 300; it++) {
        const u32 n = (u32)(rnd() % (it < 280 ? 90u : 1025u)), kinds = 1u + (u32)(rnd() % 9u);
        for (u32 i = 0; i < n; i++) {
            for (u32 u = 0; u < 5; u++) ta[i][u] = tb[i][u] = (u32)(rnd() >> 20) % kinds;
            oa[i] = ob[i] = (u16)i;
        }
        osk_sort_greedy5(oa, ta, n, 16u);
        for (u32 i = 1; i < n; i++) { /* every candidate counted in full */
            u32 best = i, best_c = 6;
            for (u32 j = i; j < n && j < i + 16u; j++) {
                u32 c = 0;
                for (u32 u = 0; u < 5; u++) c += tb[j][u] != tb[i - 1][u];
                if (c < best_c) best_c = c, best = j;
            }
            for (u32 j = best; j > i; j--) {
                u32 t[5];
                const u16 o = ob[j];
                memcpy(t, tb[j], sizeof t), memcpy(tb[j], tb[j - 1], sizeof t), memcpy(tb[j - 1], t, sizeof t);
                ob[j] = ob[j - 1], ob[j - 1] = o;
            }
        }
        CHECK(!memcmp(oa, ob, n * 2u) && !memcmp(ta, tb, n * sizeof ta[0]));
    }
}

int main(void) {
    test_sort();
    test_greedy();
    const u32 n = 900;
    for (u32 i = 0; i < n; i++) in[i] = draw_key();
    double t[2] = {0, 0};
    for (u32 it = 0; it < 4000; it++) {
        load(n);
        const clock_t c0 = clock();
        fails += osk_sort_keys(ka[0], ka[1], xa[0], xa[1], n) > 1;
        const clock_t c1 = clock();
        fails += plain(kb, xb, n) > 1;
        t[0] += (double)(c1 - c0), t[1] += (double)(clock() - c1);
    }
    printf("HOST: %u draws sorted in %.2f us (byte passes %.2f us)\n", n, t[0] / 4000. * 1e6 / CLOCKS_PER_SEC, t[1] / 4000. * 1e6 / CLOCKS_PER_SEC);
    if (fails) { printf("%d failure(s)\n", fails); return 1; }
    printf("ok\n");
    return 0;
}
