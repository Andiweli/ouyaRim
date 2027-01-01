#include "audio/mix.h"

#ifdef OSK_AUDIO_NEON
#include <arm_neon.h>
#endif

/* Well-defined arithmetic right shifts matching ARM ASR / NEON vshrn / vsraq (no C11 signed-shift UB). */
static inline s32 asr15(s32 x) { return x < 0 ? ~((~x) >> 15) : (x >> 15); }
static inline s32 asr16(u32 u) {
    s32 s = (s32)u;
    return s < 0 ? ~((~s) >> 16) : (s >> 16);
}

void osk_mix_resample(s16 *dst, const s16 *src, u32 n, u64 phase, u64 step)
{
    if (step == (1ull << 32) && (u32)phase == 0) { /* 48 kHz source at unit pitch: copy */
        const s16 *s = src + (u32)(phase >> 32);
        for (u32 i = 0; i < n; i++)
            dst[i] = s[i];
        return;
    }
    for (u32 i = 0; i < n; i++) {
        u32 idx = (u32)(phase >> 32);
        s32 frac = (s32)((u32)phase >> 17); /* Q15 */
        s32 a = src[idx], b = src[idx + 1];
        dst[i] = (s16)(a + asr15((b - a) * frac));
        phase += step;
    }
}

/* Per-frame gain increment in Q15.16. */
static inline s32 ramp_inc(s32 g0, s32 g1, u32 n) { return n ? (s32)((s64)(g1 - g0) * 65536 / (s64)n) : 0; }

void osk_mix_add_scalar(s32 *acc, const s16 *src, u32 n, s32 g0, s32 g1)
{
    u32 g = (u32)g0 << 16, inc = (u32)ramp_inc(g0, g1, n);
    if (!inc) { /* most of the time */
        for (u32 i = 0; g0 && i < n; i++) acc[i] += asr15((s32)src[i] * g0);
        return;
    }
    for (u32 i = 0; i < n; i++) {
        acc[i] += asr15((s32)src[i] * asr16(g));
        g += inc;
    }
}

void osk_mix_output_scalar(s16 *dst, const s32 *l, const s32 *r, u32 n)
{
    for (u32 i = 0; i < n; i++) {
        s32 a = l[i], b = r[i];
        dst[2 * i] = (s16)(a > 32767 ? 32767 : (a < -32768 ? -32768 : a));
        dst[2 * i + 1] = (s16)(b > 32767 ? 32767 : (b < -32768 ? -32768 : b));
    }
}

#ifdef OSK_AUDIO_NEON
void osk_mix_add(s32 *acc, const s16 *src, u32 n, s32 g0, s32 g1)
{
    s32 inc = ramp_inc(g0, g1, n);
    u32 g0_u = (u32)g0 << 16, inc_u = (u32)inc;
    const s32 lanes[4] = { 0, 1, 2, 3 };
    int32x4_t g = vmlaq_n_s32(vdupq_n_s32((s32)g0_u), vld1q_s32(lanes), inc);
    int32x4_t gstep = vdupq_n_s32((s32)(inc_u * 4u));
    u32 i = 0;
    for (; i + 4 <= n; i += 4) {
        int32x4_t prod = vmull_s16(vld1_s16(src + i), vshrn_n_s32(g, 16));
        vst1q_s32(acc + i, vsraq_n_s32(vld1q_s32(acc + i), prod, 15));
        g = vaddq_s32(g, gstep);
    }
    for (; i < n; i++)
        acc[i] += asr15((s32)src[i] * asr16(g0_u + inc_u * i));
}

void osk_mix_output(s16 *dst, const s32 *l, const s32 *r, u32 n)
{
    u32 i = 0;
    for (; i + 4 <= n; i += 4) {
        int16x4x2_t out;
        out.val[0] = vqmovn_s32(vld1q_s32(l + i));
        out.val[1] = vqmovn_s32(vld1q_s32(r + i));
        vst2_s16(dst + 2 * i, out);
    }
    osk_mix_output_scalar(dst + 2 * i, l + i, r + i, n - i);
}
#else
void osk_mix_add(s32 *acc, const s16 *src, u32 n, s32 g0, s32 g1) { osk_mix_add_scalar(acc, src, n, g0, g1); }
void osk_mix_output(s16 *dst, const s32 *l, const s32 *r, u32 n) { osk_mix_output_scalar(dst, l, r, n); }
#endif
