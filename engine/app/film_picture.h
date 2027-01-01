/* A decoded film picture (4:2:0, a plane of brightness and one of U and V in turn, TV range, BT.601) as the display wants
 * it: R, G, B, 255. Whole pairs of rows; `w` is a multiple of 16. */
#ifndef OSK_APP_FILM_PICTURE_H
#define OSK_APP_FILM_PICTURE_H

#include <osk/types.h>
#if defined(__ARM_NEON)
#include <arm_neon.h>
#endif

/* the same whole numbers in both versions: 64 = 1.0, sums stop at the ends of 16 bits */
#define FILM_Y 75  /* 1.164 */
#define FILM_RV 102 /* 1.596 */
#define FILM_GV 52  /* 0.813 */
#define FILM_GU 25  /* 0.391 */
#define FILM_BU 129 /* 2.018 */

static inline u8 film_channel(int y, int c) {
    int v = y + c;
    v = v > 32767 ? 32767 : v;
    v = (v + 32) >> 6;
    return (u8)(v < 0 ? 0 : v > 255 ? 255 : v);
}

static inline void film_row_c(const u8 *y, const u8 *uv, u32 *out, u32 w) {
    for (u32 x = 0; x < w; x++) {
        const int l = (y[x] > 16 ? y[x] - 16 : 0) * FILM_Y, u = uv[x & ~1u] - 128, v = uv[x | 1u] - 128;
        out[x] = (u32)film_channel(l, FILM_RV * v) | (u32)film_channel(l, -FILM_GV * v - FILM_GU * u) << 8 |
                 (u32)film_channel(l, FILM_BU * u) << 16 | 0xFF000000u;
    }
}

#if defined(__ARM_NEON)
static inline uint8x8_t film_channel_n(int16x8_t y, int16x8_t c) { return vqrshrun_n_s16(vqaddq_s16(y, c), 6); }

static inline void film_row(const u8 *y, const u8 *uv, u32 *out, u32 w) {
    for (u32 x = 0; x < w; x += 16) {
        const uint8x16_t l = vqsubq_u8(vld1q_u8(y + x), vdupq_n_u8(16));
        const uint8x8x2_t c = vld2_u8(uv + x);
        const int16x8_t u = vreinterpretq_s16_u16(vsubl_u8(c.val[0], vdup_n_u8(128))),
                        v = vreinterpretq_s16_u16(vsubl_u8(c.val[1], vdup_n_u8(128)));
        const int16x8_t r = vmulq_n_s16(v, FILM_RV), b = vmulq_n_s16(u, FILM_BU),
                        g = vmlaq_n_s16(vmulq_n_s16(v, -FILM_GV), u, -FILM_GU);
        const int16x8x2_t rr = vzipq_s16(r, r), gg = vzipq_s16(g, g), bb = vzipq_s16(b, b);
        const int16x8_t l0 = vreinterpretq_s16_u16(vmull_u8(vget_low_u8(l), vdup_n_u8(FILM_Y))),
                        l1 = vreinterpretq_s16_u16(vmull_u8(vget_high_u8(l), vdup_n_u8(FILM_Y)));
        uint8x16x4_t o;
        o.val[0] = vcombine_u8(film_channel_n(l0, rr.val[0]), film_channel_n(l1, rr.val[1]));
        o.val[1] = vcombine_u8(film_channel_n(l0, gg.val[0]), film_channel_n(l1, gg.val[1]));
        o.val[2] = vcombine_u8(film_channel_n(l0, bb.val[0]), film_channel_n(l1, bb.val[1]));
        o.val[3] = vdupq_n_u8(255);
        vst4q_u8((u8 *)(out + x), o);
    }
}
#else
static inline void film_row(const u8 *y, const u8 *uv, u32 *out, u32 w) { film_row_c(y, uv, out, w); }
#endif

static inline void film_picture(const u8 *src, u32 w, u32 h, u32 *out, u32 pitch) {
    const u8 *uv = src + w * h;
    for (u32 y = 0; y < h; y++) film_row(src + y * w, uv + (y >> 1) * w, out + y * pitch, w);
}

#endif
