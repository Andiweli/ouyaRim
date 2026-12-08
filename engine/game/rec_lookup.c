/* See rec_lookup.h (Agent G1). */
#include "game/rec_lookup.h"

#include <osk/hash.h>

#include <stdlib.h>
#include <string.h>

#include "asset/pak.h"

int osk_rec_lookup_open(OskRecLookup *t, u32 fourcc) {
    memset(t, 0, sizeof *t);
    OskPak *pak = NULL;
    const OskPakEntry *e = osk_assets_find(osk_synth_key(OSK_ASSET_RECORDS, OSK_REC_KIND_TABLE, fourcc, 0), &pak);
    if (!e || e->size < sizeof t->hdr) return 0;
    if (osk_pak_read_sync(pak, e, 0, &t->hdr, sizeof t->hdr) != (s64)sizeof t->hdr || t->hdr.magic != OSK_RECORDS_MAGIC)
        return 0;
    t->pak = pak;
    t->entry = e;
    if (t->hdr.key_kind != 0xFFFF && t->hdr.rec_type != OSK_FOURCC('S', 'T', 'R', 'P') &&
        t->hdr.rec_type != OSK_FOURCC('A', 'S', 'T', 'R') && t->hdr.count) { /* string pools have no key column */
        u32 n = t->hdr.count * 4u;
        if (t->hdr.keys_offset + n > e->size) return 0;
        t->keys = (u32 *)malloc(n);
        if (!t->keys || osk_pak_read_sync(pak, e, t->hdr.keys_offset, t->keys, n) != (s64)n) {
            free(t->keys);
            t->keys = NULL;
            return 0;
        }
    }
    t->ok = 1;
    return 1;
}

void osk_rec_lookup_close(OskRecLookup *t) {
    free(t->keys);
    memset(t, 0, sizeof *t);
}

int osk_rec_lookup_row_at(const OskRecLookup *t, u32 i, void *out, u32 cap) {
    if (!t->ok || i >= t->hdr.count) return 0;
    u32 n = t->hdr.row_size < cap ? t->hdr.row_size : cap;
    const OskPakEntry *e = (const OskPakEntry *)t->entry;
    u32 off = t->hdr.rows_offset + i * t->hdr.row_size;
    if (off + n > e->size) return 0;
    return osk_pak_read_sync((const OskPak *)t->pak, e, off, out, n) == (s64)n;
}

int osk_rec_lookup_row(const OskRecLookup *t, u32 key, void *out, u32 cap) {
    if (!t->ok || !t->keys) return 0;
    u32 lo = 0, hi = t->hdr.count;
    while (lo < hi) {
        u32 mid = lo + ((hi - lo) >> 1);
        if (t->keys[mid] < key) lo = mid + 1;
        else hi = mid;
    }
    if (lo >= t->hdr.count || t->keys[lo] != key) return 0;
    return osk_rec_lookup_row_at(t, lo, out, cap);
}

u32 osk_rec_lookup_list(const OskRecLookup *t, OskRecList l, u32 eu, u32 *out, u32 cap) {
    if (!t->ok || !l.count || !eu) return 0;
    u32 n = l.count < cap ? l.count : cap;
    const OskPakEntry *e = (const OskPakEntry *)t->entry;
    u32 off = t->hdr.lists_offset + l.first * eu * 4u, bytes = n * eu * 4u;
    if (off + bytes > e->size) return 0;
    return osk_pak_read_sync((const OskPak *)t->pak, e, off, out, bytes) == (s64)bytes ? n : 0;
}

int osk_rec_lookup_str(const OskRecLookup *pool, u32 off, char *out, u32 cap) {
    if (!pool->ok || !cap) return 0;
    const OskPakEntry *e = (const OskPakEntry *)pool->entry;
    u32 at = pool->hdr.rows_offset + off;
    if (at >= e->size) return 0;
    u32 n = e->size - at < cap - 1 ? e->size - at : cap - 1;
    if (osk_pak_read_sync((const OskPak *)pool->pak, e, at, out, n) != (s64)n) return 0;
    out[n] = 0;
    return 1;
}
