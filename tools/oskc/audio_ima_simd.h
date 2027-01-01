// The beam search of ima_encode_block for several streams at once: one stream a SIMD lane, the same bytes as one by one.
// Included by audio_encode.cpp once a width, with
//   IMA_FN      the function's name
//   IMA_LANES   4 or 8
//   IMA_TARGET  the function's target attribute (or nothing)
// Written in the compilers' portable vector types, so NEON, SSE4.1 and AVX2 come from the same lines.
//
// Differences to the scalar search, none of which shows in the result: errors are kept relative to the best one and
// end at kInf; a lane where that could matter (its list is not full, which only silence and full-scale noise do) is
// reported in the returned mask and has to be searched again by the scalar code.
IMA_TARGET static u32 IMA_FN(const s16 (*x)[OSK_SOUND_BLOCK_FRAMES], const int *start_index, u8 (*codes)[OSK_SOUND_BLOCK_FRAMES],
                             int *end_index) {
    typedef s32 V __attribute__((vector_size(IMA_LANES * 4)));
    typedef u32 U __attribute__((vector_size(IMA_LANES * 4)));
    typedef float F __attribute__((vector_size(IMA_LANES * 4)));
    constexpr s32 kInf = 0x7FFFFFFF;
    const V zero = {};
    const V inf = zero + kInf;
    V e0 = zero, e1 = inf, e2 = inf, e3 = inf;     // errors, ascending
    U p0 = {}, p1 = (U)inf, p2 = (U)inf, p3 = (U)inf;  // predictor + 32768 << 16 | index << 8 | parent << 4 | code
    V st[4] = {};                                   // the step of each node's index
    for (int l = 0; l < IMA_LANES; l++) {
        p0[l] = ((u32)((s32)x[l][0] + 32768) << 16) | ((u32)start_index[l] << 8);
        st[0][l] = st[1][l] = st[2][l] = st[3][l] = osk_ima_steps[start_index[l]];
    }
    U back[OSK_SOUND_BLOCK_FRAMES];
    V open = zero;
    for (u32 i = 0; i < OSK_SOUND_BLOCK_FRAMES; i++) {
        V xi;
        for (int l = 0; l < IMA_LANES; l++) xi[l] = x[l][i];
        const V ce[4] = {e0, e1, e2, e3};
        const U cp[4] = {p0, p1, p2, p3};
        e0 = e1 = e2 = e3 = inf;
        p0 = p1 = p2 = p3 = (U)zero - 1u;
        for (u32 b = 0; b < 4; b++) {
            const V base = ce[b], step = st[b];
            const V pred = (V)(cp[b] >> 16) - 32768;
            const V idx = (V)((cp[b] >> 8) & 0xFFu);
            const V diff = xi - pred;
            const V neg = diff < 0;
            const V dist = (diff ^ neg) - neg;
            // whole-number quotient: n < 2^18 and step < 2^15 are exact floats and n / step is never rounded up to the next whole number
            V mag = __builtin_convertvector(__builtin_convertvector(dist * 4, F) / __builtin_convertvector(step, F), V);
            mag = mag > 7 ? zero + 7 : mag;
            const V s2 = step >> 1, s4 = step >> 2, s8 = step >> 3;
            const U tag = (U)(neg & 8) | (b << 4);
            for (int o = -1; o <= 2; o++) {
                const V m = mag + o;
                const V bad = o < 0 ? m < 0 : o > 0 ? m > 7 : zero;
                const V big = (m & 4) != 0;
                V d = s8 + (step & big) + (s2 & ((m & 2) != 0)) + (s4 & ((m & 1) != 0));
                V p = pred + ((d ^ neg) - neg);
                p = p > 32767 ? zero + 32767 : p;
                p = p < -32768 ? zero - 32768 : p;
                d = xi - p;
                const V sq = (V)((U)d * (U)d);           // below 2^32
                const V sum = (V)((U)base + (U)sq);      // without a carry if neither has its top bit set
                const V e = (sum | ((sq | sum) >> 31) | bad) & kInf;
                V n = idx + (big ? m + m - 6 : zero - 1);
                n = n < 0 ? zero : n;
                n = n > 88 ? zero + 88 : n;
                const U q = ((U)(p + 32768) << 16) | ((U)n << 8) | tag | ((U)m & 7u);
                // Goes in before the first entry that costs more (~c), moving those on down to the last one, or down to the
                // entry of the same state (g: not past it).
                const V c0 = e0 <= e, c1 = e1 <= e, c2 = e2 <= e, c3 = e3 <= e;
                const V g1 = (V)((p0 ^ q) >= 256u), g2 = g1 & (V)((p1 ^ q) >= 256u), g3 = g2 & (V)((p2 ^ q) >= 256u);
                const V t3 = g3 & ~c3, t2 = g2 & ~c2, t1 = g1 & ~c1;
                e3 = t3 ? (c2 ? e : e2) : e3;
                p3 = t3 ? (c2 ? q : p2) : p3;
                e2 = t2 ? (c1 ? e : e1) : e2;
                p2 = t2 ? (c1 ? q : p1) : p2;
                e1 = t1 ? (c0 ? e : e0) : e1;
                p1 = t1 ? (c0 ? q : p0) : p1;
                e0 = c0 ? e0 : e;
                p0 = c0 ? p0 : q;
            }
        }
        back[i] = (p0 & 0xFFu) | ((p1 & 0xFFu) << 8) | ((p2 & 0xFFu) << 16) | (p3 << 24);
        if (i) {
            open |= e3 == inf;
            e1 -= e0; e2 -= e0; e3 -= e0; e0 = zero;
        }
        const U k[4] = {p0, p1, p2, p3};
        for (int b = 0; b < 4; b++)
            for (int l = 0; l < IMA_LANES; l++) {
                const u32 at = (k[b][l] >> 8) & 0xFF;
                st[b][l] = osk_ima_steps[at < 89 ? at : 0];
            }
    }
    u32 again = 0;
    for (int l = 0; l < IMA_LANES; l++) {
        if (open[l]) again |= 1u << l;
        u32 node = 0;
        for (u32 i = OSK_SOUND_BLOCK_FRAMES; i-- > 0;) {
            const u32 v = back[i][l] >> (node * 8);
            codes[l][i] = v & 15;
            node = (v >> 4) & 15;
        }
        end_index[l] = (int)((p0[l] >> 8) & 0xFF);
    }
    return again;
}
#undef IMA_FN
#undef IMA_LANES
#undef IMA_TARGET
