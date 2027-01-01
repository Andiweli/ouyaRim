/* OSKJ: the pictures of the letters of a language that has thousands of them (Chinese, Japanese). Written by `osk-hud letters`
 * (letters.osk) with the letters the game's texts use; every other font file (hud.osk, menus.osk, racemenu.osk, the movies)
 * leaves them out, and whoever draws text asks here for a letter its own font lacks (engine/core/letters.h).
 *
 * Layout: OskLettersFile, the letters' codes (u32, ascending), then per size OskLetter[count] and its pages: swizzled BC4
 * coverage, power-of-two sides, one after the other. Offsets from the start of the file; the pages are last. */
#ifndef OSK_SHARED_LETTERS_H
#define OSK_SHARED_LETTERS_H

#include "types.h"
#include <osk/le_begin.h>

#define OSK_LETTERS_MAGIC OSK_FOURCC('O', 'S', 'K', 'J')
#define OSK_LETTERS_VERSION 1
#define OSK_LETTERS_SIZES 2
#define OSK_LETTERS_PAGES 8 /* of all sizes */

typedef struct OskLettersSize {
    f32 px; /* the em square */
    u32 letters_off;
    u32 pages_off;
    u16 page_w, page_h, pages, first_page; /* first_page: counted over all sizes */
    u32 pad;
} OskLettersSize;

typedef struct OskLettersFile {
    u32 magic, version;
    u32 size; /* of the file */
    u32 count, codes_off;
    u32 pages_off; /* what follows is only for the GPU */
    u32 size_count, page_count;
    OskLettersSize sizes[OSK_LETTERS_SIZES]; /* small to large */
} OskLettersFile;

typedef struct OskLetter {
    u16 u, v;        /* texels in its page */
    u8 w, h;         /* 0 = a blank */
    s8 x_off, y_off; /* from the pen on the baseline, y down */
    u16 advance_q4;  /* 1/16 px */
    u16 page;        /* of its size */
} OskLetter;

/* Written without spaces: Chinese and Japanese letters, their punctuation, the full-width forms. */
static inline int osk_letter_wide(u32 c) {
    return (c >= 0x2E80u && c <= 0xA4CFu) || (c >= 0xF900u && c <= 0xFAFFu) || (c >= 0xFE30u && c <= 0xFE4Fu) ||
           (c >= 0xFF00u && c <= 0xFFEFu) || (c >= 0x20000u && c <= 0x3FFFFu);
}
/* Never first in a line: closing punctuation, small kana, the long-vowel mark. */
static inline int osk_letter_no_start(u32 c) {
    static const u16 k[] = {'!', '%', ')', ',', '.', ':', ';', '?', ']', '}', 0xB0, 0xB7, 0xBB, 0x2010, 0x2013, 0x2014, 0x2019, 0x201D, 0x2022, 0x2025,
                            0x2026, 0x203A, 0x3001, 0x3002, 0x3005, 0x3009, 0x300B, 0x300D, 0x300F, 0x3011, 0x3015, 0x3017, 0x3019, 0x301B, 0x301C, 0x301E,
                            0x3041, 0x3043, 0x3045, 0x3047, 0x3049, 0x3063, 0x3083, 0x3085, 0x3087, 0x308E, 0x309D, 0x309E, 0x30A1, 0x30A3, 0x30A5, 0x30A7,
                            0x30A9, 0x30C3, 0x30E3, 0x30E5, 0x30E7, 0x30EE, 0x30F5, 0x30F6, 0x30FB, 0x30FC, 0x30FD, 0x30FE, 0xFF01, 0xFF05, 0xFF09, 0xFF0C,
                            0xFF0E, 0xFF1A, 0xFF1B, 0xFF1F, 0xFF3D, 0xFF5D, 0xFF5E, 0xFF61, 0xFF63, 0xFF64};
    u32 lo = 0, hi = sizeof k / sizeof *k;
    while (lo < hi) {
        const u32 m = (lo + hi) / 2;
        if (k[m] == c) return 1;
        if (k[m] < c) lo = m + 1;
        else hi = m;
    }
    return 0;
}
/* Never last in a line: opening brackets and quotes. */
static inline int osk_letter_no_end(u32 c) {
    switch (c) {
    case '(': case '[': case '{': case 0xAB: case 0x2018: case 0x201C: case 0x2039: case 0x3008: case 0x300A: case 0x300C: case 0x300E: case 0x3010:
    case 0x3014: case 0x3016: case 0x3018: case 0x301A: case 0x301D: case 0xFF08: case 0xFF3B: case 0xFF5B: case 0xFF62: return 1;
    default: return 0;
    }
}
/* May a line end between the letters `a` and `b` without a space there? */
static inline int osk_letter_break(u32 a, u32 b) {
    if (!a || (!osk_letter_wide(a) && !osk_letter_wide(b))) return 0;
    if ((a == 0x2014u && b == 0x2014u) || (a == 0x2026u && b == 0x2026u)) return 0;
    return !osk_letter_no_start(b) && !osk_letter_no_end(a);
}

#include <osk/le_end.h>
#endif
