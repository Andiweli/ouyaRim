/* Mixer inner loops (pure, no allocation). Samples are planar s16; accumulators are planar s32 in
 * s16 units; gains are Q15 (32767 = 1.0). NEON and scalar versions are bit-exact. */
#ifndef OSK_AUDIO_MIX_H
#define OSK_AUDIO_MIX_H

#include <osk/types.h>

#if defined(__ARM_NEON) || defined(__ARM_NEON__)
#define OSK_AUDIO_NEON 1
#endif

/* Linear-interpolation resample. `src` must be readable up to index ((phase + (n-1)*step) >> 32) + 1.
 * phase/step are Q32.32 source samples. */
void osk_mix_resample(s16 *dst, const s16 *src, u32 n, u64 phase, u64 step);

/* acc[i] += (src[i] * g_i) >> 15 with g_i ramping linearly from g0 towards g1 (Q15). */
void osk_mix_add(s32 *acc, const s16 *src, u32 n, s32 g0, s32 g1);
void osk_mix_add_scalar(s32 *acc, const s16 *src, u32 n, s32 g0, s32 g1);

/* Saturates two planar accumulators into interleaved s16 stereo. */
void osk_mix_output(s16 *dst, const s32 *l, const s32 *r, u32 n);
void osk_mix_output_scalar(s16 *dst, const s32 *l, const s32 *r, u32 n);

#endif
