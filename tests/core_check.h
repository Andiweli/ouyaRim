/* Minimal test helpers shared by the core and platform tests. */
#ifndef OSK_TESTS_CORE_CHECK_H
#define OSK_TESTS_CORE_CHECK_H

#include <osk/types.h>
#include <stdio.h>
#include <stdlib.h>

#define CHECK(c)                                                             \
    do {                                                                     \
        if (!(c)) {                                                          \
            fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, #c);      \
            exit(1);                                                         \
        }                                                                    \
    } while (0)

static u32 g_rng = 0x12345678u;
static inline u32 rnd(void)
{
    g_rng ^= g_rng << 13;
    g_rng ^= g_rng >> 17;
    g_rng ^= g_rng << 5;
    return g_rng;
}
static inline u32 rnd_below(u32 n) { return rnd() % n; }
static inline f32 rnd_range(f32 lo, f32 hi) { return lo + (hi - lo) * (f32)(rnd() & 0xffffff) / (f32)0xffffff; }

#endif
