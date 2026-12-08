/* See rec_lookup.h (Agent G1). */
#include "game/rec_lookup.h"

#include <osk/hash.h>

#include <stdlib.h>
#include <string.h>

#include "asset/pak.h"

/* T-P3: shared resident payload ranges */
#define REC_RES_SLOTS 48
static struct { const void *entry; u8 *mem; u32 off, size, refs; } s_res[REC_RES_SLOTS];
static u32 s_res_bytes;

u32 osk_rec_lookup_resident_bytes(void) { return s_res_bytes; }

static const u8 *res_acquire(const OskPak *pak, const OskPakEntry *e, u32 off, u32 size) {
    int free_i = -1;
    for (int i = 0; i < REC_RES_SLOTS; i++) {
        if (s_res[i].refs && s_res[i].entry == e && s_res[i].off == off && s_res[i].size == size) {
            s_res[i].refs++;
            return s_res[i].mem;
        }
        if (!s_res[i].refs && free_i < 0) free_i = i;
    }
    if (free_i < 0) return NULL;
    u8 *m = (u8 *)malloc(size ? size : 1);
    if (!m) return NULL;
    if (osk_pak_read_sync(pak, e, off, m, size) != (s64)size) { free(m); return NULL; }
    s_res[free_i].entry = e;
    s_res[free_i].mem = m;
    s_res[free_i].off = off;
    s_res[free_i].size = size;
    s_res[free_i].refs = 1;
    s_res_bytes += size;
    return m;
}

static void res_release(const u8 *mem) {
    for (int i = 0; i < REC_RES_SLOTS; i++)
        if (s_res[i].refs && s_res[i].mem == mem) {
            if (--s_res[i].refs == 0) {
                free(s_res[i].mem);
                s_res_bytes -= s_res[i].size;
                s_res[i].mem = NULL;
                s_res[i].entry = NULL;
            }
            return;
        }
}

/* bytes [off, off + n) of the payload: from the resident range when it covers them, else a pak read */
static int rec_read(const OskRecLookup *t, u32 off, void *out, u32 n) {
    if (t->res && off >= t->res_off && (u64)off + n <= (u64)t->res_off + t->res_size) {
        memcpy(out, t->res + (off - t->res_off), n);
        return 1;
    }
    return osk_pak_read_sync((const OskPak *)t->pak, (const OskPakEntry *)t->entry, off, out, n) == (s64)n;
}

int osk_rec_lookup_open(OskRecLookup *t, u32 fourcc) {
    memset(t, 0, sizeof *t);
    OskPak *pak = NULL;
    const OskPakEntry *e = osk_assets_find(osk_synth_key(OSK_ASSET_RECORDS, OSK_REC_KIND_TABLE, fourcc, 0), &pak);
    if (!e || e->size < sizeof t->hdr) return 0;
    if (osk_pak_read_sync(pak, e, 0, &t->hdr, sizeof t->hdr) != (s64)sizeof t->hdr || t->hdr.magic != OSK_RECORDS_MAGIC)
        return 0;
    t->pak = pak;
    t->entry = e;
    int is_pool = t->hdr.rec_type == OSK_FOURCC('S', 'T', 'R', 'P') || t->hdr.rec_type == OSK_FOURCC('A', 'S', 'T', 'R');
    if (e->size <= OSK_REC_RESIDENT_FULL_KB * 1024u) {
        t->res = res_acquire(pak, e, 0, e->size);
        t->res_off = 0;
        t->res_size = t->res ? e->size : 0;
    } else if (!is_pool && t->hdr.key_kind != 0xFFFF && t->hdr.row_size &&
               (u64)t->hdr.count * t->hdr.row_size <= OSK_REC_RESIDENT_ROWS_KB * 1024u &&
               (u64)t->hdr.rows_offset + (u64)t->hdr.count * t->hdr.row_size <= e->size) {
        u32 n = t->hdr.count * t->hdr.row_size;
        t->res = res_acquire(pak, e, t->hdr.rows_offset, n);
        t->res_off = t->hdr.rows_offset;
        t->res_size = t->res ? n : 0;
    }
    if (t->res && t->res_off == 0 && !is_pool && t->hdr.key_kind != 0xFFFF && t->hdr.count &&
        t->hdr.keys_offset + t->hdr.count * 4u <= e->size && (t->hdr.keys_offset & 3u) == 0) {
        t->keys = (u32 *)(uintptr_t)(t->res + t->hdr.keys_offset); /* key column inside the resident copy */
        t->keys_shared = 1;
    } else if (t->hdr.key_kind != 0xFFFF && t->hdr.rec_type != OSK_FOURCC('S', 'T', 'R', 'P') &&
        t->hdr.rec_type != OSK_FOURCC('A', 'S', 'T', 'R') && t->hdr.count) { /* string pools have no key column */
        u32 n = t->hdr.count * 4u;
        if (t->hdr.keys_offset + n > e->size || !(t->keys = (u32 *)malloc(n)) ||
            osk_pak_read_sync(pak, e, t->hdr.keys_offset, t->keys, n) != (s64)n) {
            free(t->keys);
            t->keys = NULL;
            if (t->res) res_release(t->res);
            t->res = NULL;
            return 0;
        }
    }
    t->ok = 1;
    return 1;
}

void osk_rec_lookup_close(OskRecLookup *t) {
    if (!t->keys_shared) free(t->keys);
    if (t->res) res_release(t->res);
    memset(t, 0, sizeof *t);
}

int osk_rec_lookup_row_at(const OskRecLookup *t, u32 i, void *out, u32 cap) {
    if (!t->ok || i >= t->hdr.count) return 0;
    u32 n = t->hdr.row_size < cap ? t->hdr.row_size : cap;
    const OskPakEntry *e = (const OskPakEntry *)t->entry;
    u32 off = t->hdr.rows_offset + i * t->hdr.row_size;
    if (off + n > e->size) return 0;
    return rec_read(t, off, out, n);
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
    return rec_read(t, off, out, bytes) ? n : 0;
}

int osk_rec_lookup_list_range(const OskRecLookup *t, OskRecList l, u32 eu, u32 cap, u32 *off, u32 *bytes) {
    if (!t->ok || !l.count || !eu || !cap) return -1;
    u32 n = l.count < cap ? l.count : cap;
    const OskPakEntry *e = (const OskPakEntry *)t->entry;
    *off = t->hdr.lists_offset + l.first * eu * 4u;
    *bytes = n * eu * 4u;
    if ((u64)*off + *bytes > e->size) return -1;
    return t->res && *off >= t->res_off && (u64)*off + *bytes <= (u64)t->res_off + t->res_size;
}

int osk_rec_lookup_str(const OskRecLookup *pool, u32 off, char *out, u32 cap) {
    if (!pool->ok || !cap) return 0;
    const OskPakEntry *e = (const OskPakEntry *)pool->entry;
    u32 at = pool->hdr.rows_offset + off;
    if (at >= e->size) return 0;
    u32 n = e->size - at < cap - 1 ? e->size - at : cap - 1;
    if (!rec_read(pool, at, out, n)) return 0;
    out[n] = 0;
    return 1;
}
