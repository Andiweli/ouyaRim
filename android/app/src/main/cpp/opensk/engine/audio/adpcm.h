/* IMA ADPCM. Header-only so the offline encoder (C++) and the runtime decoder share one definition of
 * the reconstruction step and cannot drift apart. */
#ifndef OSK_AUDIO_ADPCM_H
#define OSK_AUDIO_ADPCM_H

#include <osk/types.h>

static const s16 osk_ima_steps[89] = {
    7,     8,     9,     10,    11,    12,    13,    14,    16,    17,    19,    21,    23,
    25,    28,    31,    34,    37,    41,    45,    50,    55,    60,    66,    73,    80,
    88,    97,    107,   118,   130,   143,   157,   173,   190,   209,   230,   253,   279,
    307,   337,   371,   408,   449,   494,   544,   598,   658,   724,   796,   876,   963,
    1060,  1166,  1282,  1411,  1552,  1707,  1878,  2066,  2272,  2499,  2749,  3024,  3327,
    3660,  4026,  4428,  4871,  5358,  5894,  6484,  7132,  7845,  8630,  9493,  10442, 11487,
    12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767};

static const s8 osk_ima_index_adjust[16] = {-1, -1, -1, -1, 2, 4, 6, 8, -1, -1, -1, -1, 2, 4, 6, 8};

typedef struct OskImaState {
    s32 predictor;
    s32 index; /* 0..88 */
} OskImaState;

/* Applies one 4-bit code and returns the reconstructed sample. */
static inline s32 osk_ima_step(OskImaState *s, u32 code) {
    s32 step = osk_ima_steps[s->index];
    /* diff = step*(code&7)/4 + step/8, computed with shifts exactly as the IMA reference does */
    s32 diff = step >> 3;
    if (code & 4) diff += step;
    if (code & 2) diff += step >> 1;
    if (code & 1) diff += step >> 2;
    s32 p = s->predictor + ((code & 8) ? -diff : diff);
    if (p > 32767) p = 32767;
    if (p < -32768) p = -32768;
    s->predictor = p;
    s32 i = s->index + osk_ima_index_adjust[code & 15];
    s->index = i < 0 ? 0 : (i > 88 ? 88 : i);
    return p;
}

/* Decodes one channel block ([s16 predictor][u8 index][u8 0][codes]) into (block_bytes-4)*2 samples. */
static inline void osk_ima_decode_block(const u8 *block, u32 block_bytes, s16 *out) {
    OskImaState s;
    s.predictor = (s16)((u32)block[0] | ((u32)block[1] << 8));
    s.index = block[2] > 88 ? 88 : block[2];
    const u8 *p = block + 4;
    for (u32 i = 4; i < block_bytes; i++) {
        u32 b = *p++;
        *out++ = (s16)osk_ima_step(&s, b & 15);
        *out++ = (s16)osk_ima_step(&s, b >> 4);
    }
}

#endif
