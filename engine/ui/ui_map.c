/* The world map's tables (map.osk, osk/map.h): what kind of place each map marker is, and which worlds share the map.
 * The picture in the file is not used: the map is drawn in 3D (ui_swf_map.c, engine/world/world_map.c). */
#include "ui/menu_art.h"
#include "ui/ui_internal.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <osk/map.h>

#include "platform/file.h"

#define MAP_MAX_MARKERS 1024
#define MAP_MAX_CHILDREN 64

static struct {
    u32 world;
    OskMapMarker mk[MAP_MAX_MARKERS];
    u32 child[MAP_MAX_CHILDREN];
    u32 nmk, nchild;
} M;

int osk_ui_set_map(const void *file, u32 size) {
    memset(&M, 0, sizeof M);
    if (!file) return 0;
    const OskMapHeader *h = (const OskMapHeader *)file;
    if (size < sizeof *h || h->magic != OSK_MAP_MAGIC || h->version != OSK_MAP_VERSION || h->header_size != sizeof *h ||
        (u64)h->marker_off + (u64)h->marker_count * sizeof(OskMapMarker) > size || (u64)h->child_off + (u64)h->child_count * 4u > size)
        return -1;
    M.world = h->world;
    M.nmk = h->marker_count < MAP_MAX_MARKERS ? h->marker_count : MAP_MAX_MARKERS;
    memcpy(M.mk, (const u8 *)file + h->marker_off, M.nmk * sizeof(OskMapMarker));
    M.nchild = h->child_count < MAP_MAX_CHILDREN ? h->child_count : MAP_MAX_CHILDREN;
    memcpy(M.child, (const u8 *)file + h->child_off, M.nchild * 4u);
    return 0;
}

int osk_ui_map_load(const char *root) {
    OskFile f;
    char path[300];
    snprintf(path, sizeof path, "%smap.osk", root ? root : "ux0:data/opensk/");
    if (osk_file_open(&f, path) != OSK_OK && osk_file_open(&f, "ux0:data/opensk/map.osk") != OSK_OK) return -1;
    OskMapHeader h;
    u8 *buf = NULL;
    int r = -1;
    if (osk_file_read_at(&f, 0, &h, sizeof h) == (s64)sizeof h && h.magic == OSK_MAP_MAGIC && h.image_off < (1u << 20) &&
        (buf = malloc(h.image_off)) != NULL && osk_file_read_at(&f, 0, buf, h.image_off) == (s64)h.image_off)
        r = osk_ui_set_map(buf, h.image_off);
    free(buf);
    osk_file_close(&f);
    return r;
}

u32 ui_map_world(void) { return M.world ? M.world : 0x3Cu; }

int ui_map_covers(u32 world) {
    if (world && world == ui_map_world()) return 1;
    for (u32 i = 0; i < M.nchild; i++)
        if (M.child[i] == world) return 1;
    return 0;
}

int ui_map_marker(u32 ref, u32 *flags) {
    u32 lo = 0, hi = M.nmk;
    while (lo < hi) {
        u32 mid = (lo + hi) / 2;
        if (M.mk[mid].ref < ref) lo = mid + 1;
        else hi = mid;
    }
    if (lo == M.nmk || M.mk[lo].ref != ref) return -1;
    *flags = M.mk[lo].flags;
    return M.mk[lo].type;
}
