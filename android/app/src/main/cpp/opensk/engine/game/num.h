/* Numbers from saves, records, mods and formulas on their way into integers and sums: none of these can trap or wrap. */
#pragma once
#include <osk/types.h>

/* f32 -> u32: 0 for what is not above 0 (NaN too), the largest u32 for what does not fit. */
static inline u32 osk_u32_of(f32 v) { return !(v > 0.f) ? 0u : v >= 4294967296.f ? 0xFFFFFFFFu : (u32)v; }
/* f32 -> s32, 0 for NaN. */
static inline s32 osk_s32_of(f32 v) { return v != v ? 0 : v >= 2147483648.f ? 0x7FFFFFFF : v <= -2147483648.f ? -0x7FFFFFFF - 1 : (s32)v; }
/* s64 -> s32 and u32 + u32, stopping at the ends. */
static inline s32 osk_s32_sat(s64 v) { return v > 0x7FFFFFFF ? 0x7FFFFFFF : v < -(s64)0x7FFFFFFF - 1 ? -0x7FFFFFFF - 1 : (s32)v; }
static inline u32 osk_u32_add(u32 a, u32 b) { return b > 0xFFFFFFFFu - a ? 0xFFFFFFFFu : a + b; }
/* v between lo and hi; NaN is lo. */
static inline f32 osk_f32_in(f32 v, f32 lo, f32 hi) { return !(v > lo) ? lo : v > hi ? hi : v; }
