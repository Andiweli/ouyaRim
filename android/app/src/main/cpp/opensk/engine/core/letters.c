#include "core/letters.h"

#include <string.h>
#include <osk/le.h>

static struct {
    const u8 *file;
    int image[OSK_LETTERS_PAGES];
} L;
#define FILE_OF ((const OskLettersFile *)(const void *)L.file)

int osk_letters_there(void) { return L.file != NULL; }
void osk_letters_moved(const void *file) { L.file = (const u8 *)file; }

static int fits(u32 off, u64 bytes, u32 size) { return !(off & 3u) && off <= size && bytes <= size - off; }
int osk_letters_open(const void *file, u32 size, int (*up)(const void *blocks, u32 w, u32 h)) {
    const OskLettersFile *h = (const OskLettersFile *)file;
    memset(&L, 0, sizeof L);
    if (!file || size < sizeof *h || h->magic != OSK_LETTERS_MAGIC || h->version != OSK_LETTERS_VERSION || h->size != size) return -1;
    if (!h->count || h->count > 0x20000u || !h->size_count || h->size_count > OSK_LETTERS_SIZES || h->pages_off > size ||
        !fits(h->codes_off, (u64)h->count * 4u, h->pages_off))
        return -1;
    u32 n = 0;
    for (u32 s = 0; s < h->size_count; s++) {
        const OskLettersSize *z = &h->sizes[s];
        const u32 w = z->page_w, hh = z->page_h;
        if (!(z->px > 0.f) || w < 4u || hh < 4u || w > 4096u || hh > 4096u || (w & (w - 1u)) || (hh & (hh - 1u)) || z->first_page != n ||
            !z->pages || n + z->pages > OSK_LETTERS_PAGES || z->pages_off < h->pages_off || !fits(z->pages_off, (u64)w * hh / 2u * z->pages, size) ||
            !fits(z->letters_off, (u64)h->count * sizeof(OskLetter), h->pages_off))
            return -1;
        const OskLetter *l = (const OskLetter *)(const void *)((const u8 *)file + z->letters_off);
        for (u32 i = 0; i < h->count; i++)
            if (l[i].page >= z->pages) return -1;
        n += z->pages;
    }
    if (n != h->page_count) return -1;
    for (u32 s = 0; s < h->size_count; s++) {
        const OskLettersSize *z = &h->sizes[s];
        for (u32 i = 0; i < z->pages; i++) {
            const int id = up((const u8 *)file + z->pages_off + (size_t)z->page_w * z->page_h / 2u * i, z->page_w, z->page_h);
            if (id <= 0) return -1;
            L.image[z->first_page + i] = id;
        }
    }
    L.file = (const u8 *)file;
    return 0;
}

static int (*s_pictures)(u32 code, OskLetterPic *out);
void osk_letters_pictures(int (*fn)(u32 code, OskLetterPic *out)) { s_pictures = fn; }
int osk_letters_get(u32 code, f32 px, f32 shown, OskLetterPic *out) {
    if (code - OSK_LETTERS_PICTURES < 256u) return s_pictures ? s_pictures(code, out) : 0;
    if (!L.file) return 0;
    const OskLettersFile *h = FILE_OF;
    const OskLeU32 *c = (const OskLeU32 *)(const void *)(L.file + h->codes_off);
    u32 lo = 0, hi = h->count;
    while (lo < hi) {
        const u32 m = (lo + hi) / 2u;
        if (c[m].v < code) lo = m + 1u;
        else hi = m;
    }
    if (lo >= h->count || c[lo].v != code) return 0;
    u32 s = 0;
    while (s + 1u < h->size_count && shown > h->sizes[s].px * 1.2f) s++;
    const OskLettersSize *z = &h->sizes[s];
    const OskLetter *l = (const OskLetter *)(const void *)(L.file + z->letters_off) + lo;
    const f32 k = px / z->px;
    out->image = L.image[z->first_page + l->page];
    out->x = l->x_off * k, out->y = l->y_off * k, out->w = l->w * k, out->h = l->h * k;
    out->rise = 0, out->own = 0;
    out->advance = l->advance_q4 / 16.f * k;
    out->u0 = (f32)l->u / z->page_w, out->v0 = (f32)l->v / z->page_h;
    out->u1 = (f32)(l->u + l->w) / z->page_w, out->v1 = (f32)(l->v + l->h) / z->page_h;
    return 1;
}
