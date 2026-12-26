/* Ordering of a frame's draws (gfx_submit.c): portable, no allocation, checked against the plain versions by
 * tests/gfx_test_sort.c. The order is exactly the one a stable sort of the 64-bit keys gives. */
#ifndef OSK_GFX_SORT_H
#define OSK_GFX_SORT_H

#include <string.h>

#include <osk/types.h>

/* 2^OSK_SORT_BITS buckets a pass, 256 for short lists, where clearing the buckets would cost more than a pass. */
#define OSK_SORT_BITS 10u
#define OSK_SORT_PASSES 8u
#define OSK_SORT_MAX 16384u

/* Stable LSD radix sort of n keys (n <= OSK_SORT_MAX) with an index each. The input is keys[0] / idx[0]; returns which half holds
 * the result, the other one is scratch. Made for a 32-bit core: only bits that differ between keys are sorted by (a digit
 * starts at the lowest one left, inside one word of the key), all histograms come from one walk over the keys, the passes
 * move 2-byte positions only, and every key is moved once, at the end. */
static inline int osk_sort_keys(u64 *keys0, u64 *keys1, u16 *idx0, u16 *idx1, u32 n) {
    static u16 count[OSK_SORT_PASSES][1u << OSK_SORT_BITS]; /* one caller at a time: the thread that submits */
    static u16 pos[2][OSK_SORT_MAX];
    u64 all_or = 0, all_and = ~0ull;
    for (u32 i = 0; i < n; i++) all_or |= keys0[i], all_and &= keys0[i];
    const u64 vary = n ? all_or ^ all_and : 0;
    const u32 bits = n >= 384u ? OSK_SORT_BITS : 8u, mask = (1u << bits) - 1u;
    u32 shift[OSK_SORT_PASSES], np = 0, nlow = 0;
    for (u32 w = 0; w < 2; w++) {
        u32 left = (u32)(vary >> (32u * w));
        while (left) {
            const u32 s = (u32)__builtin_ctz(left);
            shift[np++] = s;
            left &= s + bits >= 32u ? 0u : ~0u << (s + bits);
        }
        if (!w) nlow = np;
    }
    if (!np) return 0;
    for (u32 p = 0; p < np; p++) memset(count[p], 0, sizeof count[0][0] << bits);
    for (u32 i = 0; i < n; i++) {
        const u64 k = keys0[i];
        const u32 lo = (u32)k, hi = (u32)(k >> 32);
        u32 p = 0;
        for (; p < nlow; p++) count[p][(lo >> shift[p]) & mask]++;
        for (; p < np; p++) count[p][(hi >> shift[p]) & mask]++;
    }
    for (u32 p = 0; p < np; p++) {
        u16 *c = count[p], *to = pos[p & 1u];
        const u16 *from = pos[~p & 1u];
        const u32 sh = shift[p] & 31u;
        u32 sum = 0;
        for (u32 b = 0; b <= mask; b++) { const u32 t = c[b]; c[b] = (u16)sum; sum += t; }
        if (p < nlow) {
            if (!p) for (u32 i = 0; i < n; i++) to[c[((u32)keys0[i] >> sh) & mask]++] = (u16)i;
            else for (u32 i = 0; i < n; i++) { const u32 e = from[i]; to[c[((u32)keys0[e] >> sh) & mask]++] = (u16)e; }
        } else {
            if (!p) for (u32 i = 0; i < n; i++) to[c[((u32)(keys0[i] >> 32) >> sh) & mask]++] = (u16)i;
            else for (u32 i = 0; i < n; i++) { const u32 e = from[i]; to[c[((u32)(keys0[e] >> 32) >> sh) & mask]++] = (u16)e; }
        }
    }
    const u16 *order = pos[(np - 1u) & 1u];
    for (u32 i = 0; i < n; i++) keys1[i] = keys0[order[i]], idx1[i] = idx0[order[i]];
    return 1;
}

/* Walks order[0..n) and puts next the one among the following `window` whose five textures differ least from the one
 * before it (ties: the first), the skipped ones keeping their order. tex[i] goes with order[i]. */
static inline void osk_sort_greedy5(u16 *order, u32 (*tex)[5], u32 n, u32 window) {
    for (u32 i = 1; i < n; i++) {
        const u32 *cur = tex[i - 1];
        const u32 lim = i + window < n ? i + window : n;
        u32 best = i, best_c = 6;
        for (u32 j = i; j < lim && best_c; j++) {
            const u32 *t = tex[j];
            const u32 c = (u32)(t[0] != cur[0]) + (t[1] != cur[1]) + (t[2] != cur[2]) + (t[3] != cur[3]) + (t[4] != cur[4]);
            if (c < best_c) best_c = c, best = j;
        }
        if (best == i) continue;
        const u16 pick = order[best];
        u32 pt[5];
        memcpy(pt, tex[best], sizeof pt);
        memmove(&order[i + 1], &order[i], (best - i) * sizeof *order);
        memmove(tex[i + 1], tex[i], (best - i) * sizeof tex[0]);
        order[i] = pick;
        memcpy(tex[i], pt, sizeof pt);
    }
}

#endif
