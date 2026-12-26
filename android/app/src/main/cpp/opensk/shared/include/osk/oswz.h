/* Packed menu movies (.oswz): an .oswf (engine/swf) behind a 16 byte header, as one LZ4 block. A menu's pictures are
 * nearly all flat colour, so a 2.8 MB inventory screen is 0.35 MB to fetch from the card. Written by osk-oswz. */
#ifndef OSK_OSWZ_H
#define OSK_OSWZ_H

#include <string.h>

#include "types.h"

#define OSK_OSWZ_MAGIC OSK_FOURCC('O', 'S', 'W', 'Z')
typedef struct OskOswzHeader {
    u32 magic;
    u32 raw_size;    /* the .oswf */
    u32 packed_size; /* bytes after this header */
    u32 reserved;
} OskOswzHeader;

/* Unpacks an LZ4 block: 1 if it came out as exactly raw_size bytes, 0 if the block is damaged. */
static inline int osk_lz4_unpack(const u8 *in, u32 size, u8 *out, u32 raw_size) {
    const u8 *const end = in + size;
    u32 o = 0;
    while (in < end) {
        const u32 tok = *in++;
        u32 n = tok >> 4, b;
        if (n == 15)
            do {
                if (in >= end) return 0;
                n += b = *in++;
            } while (b == 255 && n < raw_size);
        if (n > (u32)(end - in) || n > raw_size - o) return 0;
        memcpy(out + o, in, n);
        in += n, o += n;
        if (in >= end) break; /* the last run has no match */
        if (end - in < 2) return 0;
        const u32 back = in[0] | (u32)in[1] << 8;
        in += 2;
        n = tok & 15;
        if (n == 15)
            do {
                if (in >= end) return 0;
                n += b = *in++;
            } while (b == 255 && n < raw_size);
        n += 4;
        if (!back || back > o || n > raw_size - o) return 0;
        const u8 *from = out + o - back;
        if (back >= n) memcpy(out + o, from, n);
        else if (back == 1) memset(out + o, *from, n);
        else /* it repeats itself: each copy doubles what may be copied next */
            for (u32 done = 0; done < n;) {
                const u32 k = back + done < n - done ? back + done : n - done;
                memcpy(out + o + done, from, k);
                done += k;
            }
        o += n;
    }
    return o == raw_size;
}

#endif
