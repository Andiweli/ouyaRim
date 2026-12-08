#include "asset/pak.h"

#include <string.h>

#include "asset/asset_shim.h"
#include "asset/pak_internal.h"

static OskPak *g_mounts[OSK_PAK_MAX_MOUNTS];
static u32 g_mount_count;

OskPak *osk_pak_mount(const char *path) {
    if (g_mount_count >= OSK_PAK_MAX_MOUNTS) {
        OSK_LOGE("pak: too many mounts (%u) for %s", g_mount_count, path);
        return NULL;
    }
    OskShimFile f;
    if (oskshim_file_open(&f, path) != OSK_OK) {
        OSK_LOGE("pak: cannot open %s", path);
        return NULL;
    }
    OskPakHeader h;
    s64 fsize = oskshim_file_size(&f);
    if (oskshim_file_read_at(&f, &h, sizeof h, 0) != (s64)sizeof h || h.magic != OSK_PAK_MAGIC ||
        h.version != OSK_PAK_VERSION || h.header_size != sizeof(OskPakHeader) ||
        h.toc_offset + (u64)h.entry_count * sizeof(OskPakEntry) > (u64)fsize) {
        OSK_LOGE("pak: bad header in %s", path);
        oskshim_file_close(&f);
        return NULL;
    }
    size_t plen = strlen(path);
    size_t toc_bytes = (size_t)h.entry_count * sizeof(OskPakEntry);
    OskPak *p = (OskPak *)oskshim_alloc(sizeof(OskPak) + toc_bytes + plen + 1);
    if (!p) {
        oskshim_file_close(&f);
        return NULL;
    }
    p->file = f;
    p->header = h;
    p->entries = (OskPakEntry *)(p + 1);
    p->path = (char *)p->entries + toc_bytes;
    memcpy(p->path, path, plen + 1);
    if (toc_bytes && oskshim_file_read_at(&f, p->entries, (u32)toc_bytes, h.toc_offset) != (s64)toc_bytes) {
        OSK_LOGE("pak: TOC read failed in %s", path);
        oskshim_file_close(&f);
        oskshim_free(p);
        return NULL;
    }
    for (u32 i = 0; i < h.entry_count; i++) {
        const OskPakEntry *e = &p->entries[i];
        if ((i && e->key <= p->entries[i - 1].key) || e->offset + e->size > (u64)fsize) {
            OSK_LOGE("pak: TOC entry %u unsorted/out of range in %s", i, path);
            oskshim_file_close(&f);
            oskshim_free(p);
            return NULL;
        }
    }
    g_mounts[g_mount_count++] = p;
    return p;
}

void osk_pak_unmount(OskPak *pak) {
    if (!pak) return;
    for (u32 i = 0; i < g_mount_count; i++) {
        if (g_mounts[i] != pak) continue;
        memmove(&g_mounts[i], &g_mounts[i + 1], (g_mount_count - i - 1) * sizeof(OskPak *));
        g_mount_count--;
        break;
    }
    oskshim_file_close(&pak->file);
    oskshim_free(pak);
}

void osk_pak_unmount_all(void) {
    while (g_mount_count) osk_pak_unmount(g_mounts[g_mount_count - 1]);
}

const OskPakEntry *osk_pak_find(const OskPak *pak, u64 key) {
    if (!pak) return NULL;
    u32 lo = 0, hi = pak->header.entry_count;
    const OskPakEntry *e = pak->entries;
    while (lo < hi) {
        u32 mid = lo + ((hi - lo) >> 1);
        if (e[mid].key < key) lo = mid + 1;
        else hi = mid;
    }
    return (lo < pak->header.entry_count && e[lo].key == key) ? &e[lo] : NULL;
}

const OskPakEntry *osk_assets_find(u64 key, OskPak **out_pak) {
    for (u32 i = g_mount_count; i-- > 0;) {
        const OskPakEntry *e = osk_pak_find(g_mounts[i], key);
        if (e) {
            if (out_pak) *out_pak = g_mounts[i];
            return e;
        }
    }
    if (out_pak) *out_pak = NULL;
    return NULL;
}

u32 osk_pak_entry_count(const OskPak *pak) { return pak ? pak->header.entry_count : 0; }
const OskPakEntry *osk_pak_entries(const OskPak *pak) { return pak ? pak->entries : NULL; }
u32 osk_pak_build_id(const OskPak *pak) { return pak ? pak->header.build_id : 0; }
const char *osk_pak_path(const OskPak *pak) { return pak ? pak->path : NULL; }
u32 osk_pak_mount_count(void) { return g_mount_count; }
OskPak *osk_pak_mounted(u32 i) { return i < g_mount_count ? g_mounts[i] : NULL; }

s64 osk_pak_read_sync(const OskPak *pak, const OskPakEntry *e, u32 offset, void *dst, u32 size) {
    if (!pak || !e || (u64)offset + size > e->size) return OSK_ERR_GENERIC;
    if (e->flags & OSK_PAK_F_LZ4) return OSK_ERR_UNSUPPORTED;
    return oskshim_file_read_at((OskShimFile *)&pak->file, dst, size, e->offset + offset);
}
