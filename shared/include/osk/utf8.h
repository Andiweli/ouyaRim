/* Text as the converter writes it: UTF-8, in every language. */
#pragma once
#include <osk/types.h>
#include <stddef.h>

/* Room in bytes (a Cyrillic letter takes two). */
#define OSK_NAME_LEN 128   /* a name of the game: Russian ones take up to 112 */
#define OSK_PROMPT_LEN 192 /* a verb, a name and a state */

/* The next letter of `*s` (not at its end) and one step on. A byte that is no UTF-8 stands for itself (Latin-1, as data from before 1.1 had);
 * a letter cut off at the end of a buffer is U+FFFD, which no font has. */
static inline u32 osk_utf8_next(const char **s) {
    const u8 *c = (const u8 *)*s;
    const u32 n = c[0] < 0xC2 || c[0] > 0xF4 ? 1u : c[0] < 0xE0 ? 2u : c[0] < 0xF0 ? 3u : 4u;
    u32 v = n == 1u ? c[0] : c[0] & (0x7Fu >> n);
    for (u32 i = 1; i < n; i++) {
        if ((c[i] & 0xC0u) != 0x80u) {
            *s += c[i] ? 1u : i;
            return c[i] ? c[0] : 0xFFFDu;
        }
        v = v << 6 | (c[i] & 63u);
    }
    *s += n;
    return v;
}
/* Bytes `c` takes; written to `d` (4 bytes of room). */
static inline u32 osk_utf8_put(char *d, u32 c) {
    if (c < 0x80u) return d[0] = (char)c, 1u;
    if (c < 0x800u) return d[0] = (char)(0xC0u | c >> 6), d[1] = (char)(0x80u | (c & 63u)), 2u;
    if (c < 0x10000u) return d[0] = (char)(0xE0u | c >> 12), d[1] = (char)(0x80u | (c >> 6 & 63u)), d[2] = (char)(0x80u | (c & 63u)), 3u;
    return d[0] = (char)(0xF0u | c >> 18), d[1] = (char)(0x80u | (c >> 12 & 63u)), d[2] = (char)(0x80u | (c >> 6 & 63u)), d[3] = (char)(0x80u | (c & 63u)), 4u;
}
/* Takes off a letter cut in the middle at the end of `s`, as snprintf leaves it when the buffer is too small. */
static inline void osk_utf8_trim(char *s) {
    for (const char *p = s; *p;) {
        char *at = s + (p - s);
        if (osk_utf8_next(&p) == 0xFFFDu && !*p) *at = 0;
    }
}
/* The capital of a letter of the languages Skyrim came in. */
static inline u32 osk_letter_upper(u32 c) {
    if (c < 0x80u) return c >= 'a' && c <= 'z' ? c - 32u : c;
    if (c <= 0xFFu) return c >= 0xE0u && c != 0xF7u ? (c == 0xFFu ? 0x178u : c - 32u) : c;
    if (c <= 0x17Eu) {
        if (c == 0x131u || c == 0x138u || c == 0x149u) return c;
        return ((c >= 0x139u && c <= 0x148u) || c >= 0x179u) ? c - !(c & 1u) : c - (c & 1u);
    }
    return c >= 0x430u && c <= 0x44Fu ? c - 32u : c >= 0x450u && c <= 0x45Fu ? c - 80u : c;
}
static inline u32 osk_letter_lower(u32 c) {
    if (c < 0x80u) return c >= 'A' && c <= 'Z' ? c + 32u : c;
    if (c <= 0xDEu) return c >= 0xC0u && c != 0xD7u ? c + 32u : c;
    if (c == 0x178u) return 0xFFu;
    if (c >= 0x100u && c <= 0x17Eu) return c != 0x130u && osk_letter_upper(c) == c && osk_letter_upper(c + 1u) == c ? c + 1u : c;
    return c >= 0x410u && c <= 0x42Fu ? c + 32u : c >= 0x400u && c <= 0x40Fu ? c + 80u : c;
}
/* `s` in capitals, cut at a letter if `cap` is too small. */
static inline void osk_utf8_upper(char *d, size_t cap, const char *s) {
    size_t n = 0;
    while (*s) {
        char b[4];
        const u32 k = osk_utf8_put(b, osk_letter_upper(osk_utf8_next(&s)));
        if (n + k >= cap) break;
        for (u32 i = 0; i < k; i++) d[n++] = b[i];
    }
    if (cap) d[n] = 0;
}
