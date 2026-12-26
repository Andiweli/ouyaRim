/* T-NEON2 (Plan #6, inst_merge.txt / OSK_INST_MERGE): same-ref identical-state submesh merging helpers.
 * Header-only portable C + ARMv7/ARM64 NEON index rebasing so both Vita gfx_submit.c and HOST tests run
 * the exact same bounds checks and index rebasing kernel. */
#ifndef OSK_GFX_MERGE_H
#define OSK_GFX_MERGE_H

#include <osk/types.h>
#include <stdint.h>

#if defined(__ARM_NEON) || defined(__ARM_NEON__)
#include <arm_neon.h>
#define OSK_MERGE_NEON 1
#else
#define OSK_MERGE_NEON 0
#endif

#ifdef __cplusplus
extern "C" {
#endif

/* Checks that submesh vertex buffer [vb, vb + vcount * stride) can be addressed by u16 indices relative to
 * min_vb (min_vb <= vb). On success writes the vertex base offset into *base_v_out and returns 1. */
static inline int osk_merge_span_ok(uintptr_t min_vb, uintptr_t vb, u32 vcount, u32 stride, u16 *base_v_out) {
    if (!stride || vb < min_vb) return 0;
    uintptr_t diff = vb - min_vb;
    if (diff % stride != 0) return 0;
    uintptr_t base_v = diff / stride;
    if (base_v > 65535u || base_v + (uintptr_t)vcount > 65536u) return 0;
    if (base_v_out) *base_v_out = (u16)base_v;
    return 1;
}

static inline void osk_merge_rebase_u16_scalar(u16 *dst, const u16 *src, u32 count, u16 base_v) {
    for (u32 i = 0; i < count; i++) dst[i] = (u16)(src[i] + base_v);
}

/* Writes dst[i] = src[i] + base_v for i in [0, count). Uses 8-wide NEON vaddq_u16 when available. */
static inline void osk_merge_rebase_u16(u16 *dst, const u16 *src, u32 count, u16 base_v) {
#if OSK_MERGE_NEON
    u32 i = 0;
    uint16x8_t vb = vdupq_n_u16(base_v);
    for (; i + 8u <= count; i += 8u) vst1q_u16(dst + i, vaddq_u16(vld1q_u16(src + i), vb));
    for (; i < count; i++) dst[i] = (u16)(src[i] + base_v);
#else
    osk_merge_rebase_u16_scalar(dst, src, count, base_v);
#endif
}

#ifdef __cplusplus
}
#endif

#endif
