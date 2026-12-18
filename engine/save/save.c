/* Save format: writer, validating reader, atomic file helpers. See save.h. Owner: U1. */
#include "save/save.h"

#include <stdio.h>
#include <string.h>

#include "core/log.h"
#include "platform/file.h"

#ifndef OSK_SAVE_GIT_HASH
#define OSK_SAVE_GIT_HASH 0u
#endif

u32 osk_save_build_hash(void) { return (u32)OSK_SAVE_GIT_HASH; }

/* ------------------------------------------------------------------ CRC32 (reflected, 0xEDB88320) */
static u32 g_crc_table[256];
static volatile int g_crc_ready;

static void crc_init(void) {
    for (u32 i = 0; i < 256; i++) {
        u32 c = i;
        for (int k = 0; k < 8; k++) c = (c & 1u) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
        g_crc_table[i] = c;
    }
    g_crc_ready = 1; /* racing initialisers write identical values */
}

u32 osk_crc32(u32 crc, const void *data, size_t size) {
    if (!g_crc_ready) crc_init();
    const u8 *p = (const u8 *)data;
    crc = ~crc;
    while (size--) crc = g_crc_table[(crc ^ *p++) & 0xFFu] ^ (crc >> 8);
    return ~crc;
}

/* ------------------------------------------------------------------ writer */
static u32 pad4(u32 n) { return (n + (OSK_SAVE_ALIGN - 1)) & ~(OSK_SAVE_ALIGN - 1); }

void osk_save_writer_init(OskSaveWriter *w, void *buf, u32 cap) {
    memset(w, 0, sizeof *w);
    w->buf = (u8 *)buf;
    w->cap = cap;
    w->used = sizeof(OskSaveHeader);
    if (cap < sizeof(OskSaveHeader)) w->overflow = 1;
}

u8 *osk_save_begin(OskSaveWriter *w, u32 fourcc, u32 version, u32 *room) {
    if (room) *room = 0;
    if (w->overflow || w->open_at) { w->overflow = 1; return NULL; }
    if ((u64)w->used + sizeof(OskSaveChunk) > w->cap) { w->overflow = 1; return NULL; }
    OskSaveChunk c = {fourcc, version, 0, 0};
    memcpy(w->buf + w->used, &c, sizeof c);
    w->open_at = w->used;
    w->used += sizeof(OskSaveChunk);
    if (room) *room = w->cap - w->used;
    return w->buf + w->used;
}

void osk_save_end(OskSaveWriter *w, u32 size) {
    if (!w->open_at) { w->overflow = 1; return; }
    OskSaveChunk c;
    memcpy(&c, w->buf + w->open_at, sizeof c);
    w->open_at = 0;
    if (w->overflow || (u64)w->used + pad4(size) > w->cap) { w->overflow = 1; return; }
    u8 *payload = w->buf + w->used;
    memset(payload + size, 0, pad4(size) - size);
    c.size = size;
    c.crc = osk_crc32(osk_crc32(0, &c, 12), payload, size); /* fourcc, version, size + payload */
    memcpy(payload - sizeof c, &c, sizeof c);
    w->used += pad4(size);
    w->chunks++;
}

void osk_save_put(OskSaveWriter *w, u32 fourcc, u32 version, const void *data, u32 size) {
    u32 room = 0;
    u8 *p = osk_save_begin(w, fourcc, version, &room);
    if (!p || room < size) {
        if (p) w->open_at = 0;
        w->overflow = 1;
        return;
    }
    if (size) memcpy(p, data, size);
    osk_save_end(w, size);
}

const char *osk_save_name(const OskSaveHeader *h) {
    if (h->flags & OSK_SAVEF_PACKED_LABEL) { /* "place\0name\0" packed into the 48 bytes */
        const char *e = (const char *)memchr(h->label, 0, sizeof h->label);
        return e && e + 1 < h->label + sizeof h->label && memchr(e + 1, 0, (size_t)(h->label + sizeof h->label - (e + 1))) ? e + 1 : "";
    }
    return memchr(h->label, 0, 32) && memchr(h->label + 32, 0, sizeof h->label - 32) ? h->label + 32 : "";
}
/* the full level is in `reserved` (saves before: the low 8 bits in flags only) */
u32 osk_save_level(const OskSaveHeader *h) { return h->reserved ? h->reserved : h->flags >> 8 & 255u; }
u32 osk_save_race(const OskSaveHeader *h) { return h->flags >> 16 & 255u ? 0x13740u + (h->flags >> 16 & 255u) - 1u : 0; }

u32 osk_save_finish(OskSaveWriter *w, const OskSaveMeta *m) {
    if (w->overflow || w->open_at) return 0;
    OskSaveHeader h;
    memset(&h, 0, sizeof h);
    h.magic = OSK_SAVE_MAGIC;
    h.version = OSK_SAVE_VERSION;
    h.header_size = sizeof h;
    h.file_size = w->used;
    h.chunk_count = w->chunks;
    h.build_hash = osk_save_build_hash();
    h.timestamp = osk_savefs_now();
    if (m) {
        h.flags = m->flags;
        h.playtime_ms = m->playtime_ms;
        h.world_form = m->world_form;
        h.interior_cell = m->interior_cell;
        memcpy(h.pos, m->pos, sizeof h.pos);
        h.game_hour = m->game_hour;
        h.game_day = m->game_day;
        h.save_index = m->save_index;
        const char *place = m->label ? m->label : "", *name = m->name ? m->name : "";
        size_t lp = strlen(place), ln = strlen(name);
        if (lp > 31) lp = 31;
        if (ln > 15 && lp + 1 + ln + 1 <= sizeof h.label) { /* a long name: packed right after the place */
            memcpy(h.label, place, lp);
            memcpy(h.label + lp + 1, name, ln);
            h.flags |= OSK_SAVEF_PACKED_LABEL;
        } else if (ln > 15) { /* both long: the place gives way to the name (up to 31 characters of it) */
            if (ln > 31) ln = 31;
            size_t keep = sizeof h.label - 2 - ln;
            if (lp > keep) lp = keep;
            memcpy(h.label, place, lp);
            memcpy(h.label + lp + 1, name, ln);
            h.flags |= OSK_SAVEF_PACKED_LABEL;
        } else {
            snprintf(h.label, 32, "%s", place);
            snprintf(h.label + 32, sizeof h.label - 32, "%s", name);
        }
        h.flags |= (m->level > 255u ? 255u : m->level) << 8; /* older readers: capped */
        h.reserved = m->level;
        if (m->race >= 0x13740u && m->race < 0x13740u + 255u) h.flags |= (m->race - 0x13740u + 1u) << 16;
    }
    h.header_crc = 0;
    h.header_crc = osk_crc32(0, &h, sizeof h);
    memcpy(w->buf, &h, sizeof h);
    return w->used;
}

/* ------------------------------------------------------------------ reader */
OskResult osk_save_check_header(const void *data, u32 size) {
    if (!data || size < sizeof(OskSaveHeader)) return OSK_ERR_FORMAT;
    OskSaveHeader h;
    memcpy(&h, data, sizeof h);
    if (h.magic != OSK_SAVE_MAGIC || h.header_size != sizeof h) return OSK_ERR_FORMAT;
    if (h.version != OSK_SAVE_VERSION) return OSK_ERR_UNSUPPORTED;
    u32 crc = h.header_crc;
    h.header_crc = 0;
    if (osk_crc32(0, &h, sizeof h) != crc) return OSK_ERR_FORMAT;
    if (h.file_size < sizeof h || (h.file_size & (OSK_SAVE_ALIGN - 1))) return OSK_ERR_FORMAT;
    return OSK_OK;
}

OskResult osk_save_parse(const void *data, u32 size, OskSaveImage *out) {
    memset(out, 0, sizeof *out);
    OskResult r = osk_save_check_header(data, size);
    if (r != OSK_OK) return r;
    const u8 *b = (const u8 *)data;
    const OskSaveHeader *h = (const OskSaveHeader *)data;
    if (h->file_size > size) return OSK_ERR_FORMAT; /* truncated */
    u32 off = sizeof(OskSaveHeader);
    for (u32 i = 0; i < h->chunk_count; i++) {
        if ((u64)off + sizeof(OskSaveChunk) > h->file_size) return OSK_ERR_FORMAT;
        OskSaveChunk c;
        memcpy(&c, b + off, sizeof c);
        off += sizeof c;
        if ((u64)off + pad4(c.size) > h->file_size) return OSK_ERR_FORMAT;
        if (osk_crc32(osk_crc32(0, &c, 12), b + off, c.size) != c.crc) return OSK_ERR_FORMAT;
        for (u32 k = c.size; k < pad4(c.size); k++)
            if (b[off + k]) return OSK_ERR_FORMAT; /* padding must be zero: every byte of the file is checked */
        off += pad4(c.size);
    }
    if (off != h->file_size) return OSK_ERR_FORMAT;
    out->base = b;
    out->size = h->file_size;
    out->hdr = h;
    return OSK_OK;
}

const void *osk_save_find(const OskSaveImage *img, u32 fourcc, u32 *size, u32 *version) {
    if (!img || !img->hdr) return NULL;
    u32 off = sizeof(OskSaveHeader);
    for (u32 i = 0; i < img->hdr->chunk_count; i++) {
        OskSaveChunk c;
        memcpy(&c, img->base + off, sizeof c);
        off += sizeof c;
        if (c.fourcc == fourcc) {
            if (size) *size = c.size;
            if (version) *version = c.version;
            return img->base + off;
        }
        off += pad4(c.size);
    }
    return NULL;
}

/* ------------------------------------------------------------------ files */
OskResult osk_save_write_file(const char *path, const void *data, u32 size) {
    char tmp[512];
    if ((size_t)snprintf(tmp, sizeof tmp, "%s.tmp", path) >= sizeof tmp) return OSK_ERR_GENERIC;
    OskResult r = osk_savefs_write(tmp, data, size);
    if (r != OSK_OK) {
        osk_savefs_remove(tmp);
        OSK_LOGE("save: write %s failed", tmp);
        return r;
    }
    /* read back the header + size check before replacing the previous save (catches short writes) */
    OskFile f;
    if (osk_file_open(&f, tmp) != OSK_OK) return OSK_ERR_IO;
    u64 fsz = osk_file_size(&f);
    osk_file_close(&f);
    if (fsz != size) {
        osk_savefs_remove(tmp);
        OSK_LOGE("save: %s is %llu bytes, expected %u", tmp, (unsigned long long)fsz, (unsigned)size);
        return OSK_ERR_IO;
    }
    r = osk_savefs_replace(tmp, path);
    if (r != OSK_OK) OSK_LOGE("save: rename %s -> %s failed", tmp, path);
    return r;
}

static s64 read_one(const char *path, void *buf, u32 cap) {
    OskFile f;
    if (osk_file_open(&f, path) != OSK_OK) return OSK_ERR_NOT_FOUND;
    u64 sz = osk_file_size(&f);
    if (sz > cap || sz < sizeof(OskSaveHeader)) {
        osk_file_close(&f);
        return sz > cap ? OSK_ERR_NOMEM : OSK_ERR_FORMAT;
    }
    s64 n = osk_file_read_at(&f, 0, buf, (size_t)sz);
    osk_file_close(&f);
    if (n != (s64)sz) return OSK_ERR_IO;
    OskSaveImage img;
    OskResult r = osk_save_parse(buf, (u32)sz, &img);
    return r == OSK_OK ? (s64)img.size : (s64)r;
}

s64 osk_save_read_file(const char *path, void *buf, u32 cap) {
    s64 n = read_one(path, buf, cap);
    if (n >= 0 || n == OSK_ERR_NOMEM) return n;
    char bak[512];
    snprintf(bak, sizeof bak, "%s.bak", path);
    s64 b = read_one(bak, buf, cap);
    if (b >= 0) {
        OSK_LOGW("save: %s unreadable (%d), recovered from .bak", path, (int)n);
        return b;
    }
    return n;
}

OskResult osk_save_read_header(const char *path, OskSaveHeader *out) {
    OskFile f;
    const char *p = path;
    char bak[512];
    OskResult r = OSK_ERR_NOT_FOUND;
    for (int attempt = 0; attempt < 2; attempt++) {
        if (osk_file_open(&f, p) == OSK_OK) {
            u64 sz = osk_file_size(&f);
            s64 n = osk_file_read_at(&f, 0, out, sizeof *out);
            osk_file_close(&f);
            r = n == (s64)sizeof *out ? osk_save_check_header(out, sizeof *out) : OSK_ERR_FORMAT;
            if (r == OSK_OK && out->file_size != sz) r = OSK_ERR_FORMAT; /* torn write */
            if (r == OSK_OK) return OSK_OK;
        }
        snprintf(bak, sizeof bak, "%s.bak", path);
        p = bak;
    }
    return r;
}

OskResult osk_save_remove_file(const char *path) {
    char other[512];
    snprintf(other, sizeof other, "%s.bak", path);
    osk_savefs_remove(other);
    snprintf(other, sizeof other, "%s.tmp", path);
    osk_savefs_remove(other);
    return osk_savefs_remove(path);
}
