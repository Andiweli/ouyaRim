/* The map's places (map.osk, osk/map.h), which of them have been discovered, and the player's own marker. */
#include "ui/menu_art.h"
#include "ui/ui_internal.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "core/log.h"
#include "platform/file.h"

#define MAX_MARKERS 768
#define MAX_CHILDREN 64
#define HEARD_TAG OSK_FOURCC('H', 'R', 'D', '1') /* in a save, after the places and the mark: count, the places only heard of */

static struct {
    u32 world, n, nchild;
    OskUiMarker m[MAX_MARKERS];
    u32 child[MAX_CHILDREN];
    u32 saved[MAX_MARKERS], nsaved; /* a loaded save's places that are not in map.osk */
    f32 mark[3];
    int marked;
    /* discovery scan cache: the 768-marker walk (~70 KiB) runs again only after the player moved MOVE_RESCAN units, the
     * world changed, or the markers / their discovered state did */
    f32 scan_at[3];
    u32 scan_world;
    int scan_valid;
    u16 found[4]; /* discovered and not told yet (osk_ui_map_take_found) */
    u32 nfound;
    int (*off)(u32 ref);
} M;
#define MOVE_RESCAN 128.f
static void scan_dirty(void) { M.scan_valid = 0; }
void osk_ui_map_set_off_fn(int (*off)(u32 ref)) { M.off = off; }
int osk_ui_map_off(const OskUiMarker *m) { return M.off && M.off(m->at.ref); }
/* FNAM: bit 0 on the map, bit 1 one can travel there (Helgen; the armies' camps, once they are there) */
static void fresh(OskUiMarker *m) {
    m->discovered = (m->at.flags & 2u) != 0;
    m->heard = (m->at.flags & 1u) != 0;
}

int osk_ui_set_map(const void *file, u32 size) {
    M.world = M.n = M.nchild = 0;
    scan_dirty();
    if (!file) return 0;
    const OskMapHeader *h = (const OskMapHeader *)file;
    if (size < sizeof *h || h->magic != OSK_MAP_MAGIC || h->version != OSK_MAP_VERSION || h->marker_count > MAX_MARKERS ||
        h->child_count > MAX_CHILDREN || size < sizeof *h + h->marker_count * sizeof(OskMapMarker) + h->child_count * 4u)
        return -1;
    const OskMapMarker *m = (const OskMapMarker *)(h + 1);
    M.world = h->world;
    M.n = h->marker_count;
    M.nchild = h->child_count;
    memcpy(M.child, m + M.n, M.nchild * 4u);
    const u32 used = (u32)(sizeof *h + M.n * sizeof *m + M.nchild * 4u);
    const f32 *reveal = size >= used + M.n * 4u ? (const f32 *)(const void *)((const u8 *)file + used) : NULL;
    for (u32 i = 0; i < M.n; i++) {
        M.m[i].at = m[i];
        M.m[i].reveal = reveal && reveal[i] > 0.f ? reveal[i] : reveal ? OSK_MAP_REVEAL : 2000.f; /* (a file of before: about the middle) */
        fresh(&M.m[i]);
    }
    return 0;
}

int osk_ui_map_load(const char *root) {
    OskFile f;
    char path[300];
    snprintf(path, sizeof path, "%smap.osk", root ? root : "ux0:data/opensk/");
    if (osk_file_open(&f, path) != OSK_OK && osk_file_open(&f, "ux0:data/opensk/map.osk") != OSK_OK) return -1;
    const u64 size = osk_file_size(&f);
    void *buf = size < (1u << 20) ? malloc((size_t)size) : NULL;
    const int r = buf && osk_file_read_at(&f, 0, buf, (size_t)size) == (s64)size ? osk_ui_set_map(buf, (u32)size) : -1;
    free(buf);
    osk_file_close(&f);
    if (r) OSK_LOGE("ui: %s does not fit this version: no places on the map (rebuild it with osk-map)", path);
    else OSK_LOGI("ui: %u places on the map", (unsigned)M.n);
    return r;
}

u32 ui_map_world(void) { return M.world ? M.world : 0x3Cu; }

int ui_map_covers(u32 world) {
    if (world && world == ui_map_world()) return 1;
    for (u32 i = 0; i < M.nchild; i++)
        if (M.child[i] == world) return 1;
    return 0;
}

void osk_ui_map_update(const f32 p[3], u32 world, int interior) {
    ui_fog_visit(world, p, interior);
    if (interior) return;
    if (M.scan_valid && M.scan_world == world) {
        const f32 mx = p[0] - M.scan_at[0], my = p[1] - M.scan_at[1], mz = p[2] - M.scan_at[2];
        if (mx * mx + my * my + mz * mz < MOVE_RESCAN * MOVE_RESCAN) return;
    }
    M.scan_valid = 1;
    M.scan_world = world;
    M.scan_at[0] = p[0];
    M.scan_at[1] = p[1];
    M.scan_at[2] = p[2];
    for (u32 i = 0; i < M.n; i++) {
        OskUiMarker *m = &M.m[i];
        if (m->discovered || m->at.world != world) continue;
        const f32 dx = m->at.pos[0] - p[0], dy = m->at.pos[1] - p[1], dz = m->at.pos[2] - p[2];
        if (dx * dx + dy * dy + dz * dz < m->reveal * m->reveal && !osk_ui_map_off(m)) {
            m->discovered = m->heard = 1;
            if (M.nfound < OSK_ARRAY_COUNT(M.found)) M.found[M.nfound++] = (u16)i;
            OSK_LOGI("ui: discovered %s", m->at.name);
        }
    }
}

const OskUiMarker *osk_ui_map_take_found(void) {
    if (!M.nfound) return NULL;
    const OskUiMarker *m = &M.m[M.found[0]];
    memmove(M.found, M.found + 1, --M.nfound * sizeof M.found[0]);
    return m;
}

u32 osk_ui_map_near(const f32 p[3], u32 world, f32 reach, const OskUiMarker **out, u32 cap) {
    f32 at[32];
    u32 n = 0;
    if (cap > OSK_ARRAY_COUNT(at)) cap = OSK_ARRAY_COUNT(at);
    const int map = ui_map_covers(world);
    for (u32 i = 0; i < M.n && cap; i++) {
        const OskUiMarker *m = &M.m[i];
        const f32 dx = m->at.pos[0] - p[0], dy = m->at.pos[1] - p[1], d = dx * dx + dy * dy;
        if (d > reach * reach || (n == cap && d >= at[n - 1])) continue;
        if (m->at.world != world && !(map && ui_map_covers(m->at.world))) continue; /* (a walled city has the coordinates of the land around it) */
        if (osk_ui_map_off(m)) continue;
        u32 k = n < cap ? n++ : cap - 1;
        for (; k && at[k - 1] > d; k--) at[k] = at[k - 1], out[k] = out[k - 1];
        at[k] = d, out[k] = m;
    }
    return n;
}

u32 osk_ui_map_markers(const OskUiMarker **out) {
    *out = M.m;
    return M.n;
}

const OskUiMarker *osk_ui_map_nearest(const f32 p[3], u32 world, int discovered_only, f32 *dist) {
    const OskUiMarker *best = NULL;
    f32 bd = 1e30f;
    for (u32 i = 0; i < M.n; i++) {
        const OskUiMarker *m = &M.m[i];
        if (m->at.world != world || (discovered_only && !m->discovered) || osk_ui_map_off(m)) continue;
        const f32 dx = m->at.pos[0] - p[0], dy = m->at.pos[1] - p[1], d = dx * dx + dy * dy;
        if (d < bd) bd = d, best = m;
    }
    if (dist) *dist = best ? sqrtf(bd) : 0.f;
    return best;
}

const f32 *osk_ui_map_mark(void) { return M.marked ? M.mark : NULL; }
void osk_ui_map_set_mark(const f32 *pos) {
    M.marked = pos != NULL;
    if (pos) memcpy(M.mark, pos, sizeof M.mark);
}

void osk_ui_map_travel(u32 ref, int on) {
    for (u32 i = 0; i < M.n; i++) if (M.m[i].at.ref == ref) M.m[i].discovered = on != 0;
}
int osk_ui_map_hear_of(u32 ref) {
    for (u32 i = 0; i < M.n; i++)
        if (M.m[i].at.ref == ref) {
            const int news = !M.m[i].heard;
            M.m[i].heard = 1;
            return news;
        }
    return 0;
}

void osk_ui_map_reset_discovered(void) {
    ui_fog_reset();
    M.marked = 0;
    M.nsaved = M.nfound = 0;
    for (u32 i = 0; i < M.n; i++) fresh(&M.m[i]);
    scan_dirty();
}

/* u32 count, the places' refs, the player's own marker (if any), HEARD_TAG, u32 count, the places only heard of. */
void osk_ui_map_write_chunk(OskSaveWriter *w) {
    u32 room = 0, n = 0;
    u32 *ids = (u32 *)(void *)osk_save_begin(w, OSK_SAVE_CHUNK_MAP, 1, &room); /* payloads are 4-byte aligned */
    if (!ids) return;
    const u32 cap = room >= 16 ? (room - 16) / 4 : 0;
    for (u32 i = 0; i < M.n && n < cap; i++)
        if (M.m[i].discovered) ids[1 + n++] = M.m[i].at.ref;
    for (u32 i = 0; i < M.nsaved && n < cap; i++) ids[1 + n++] = M.saved[i];
    if (cap) ids[0] = n;
    if (cap && M.marked) memcpy(&ids[1 + n], M.mark, sizeof M.mark);
    u32 at = 1 + n + (M.marked ? 3u : 0u), k = 0;
    for (u32 i = 0; i < M.n && at + 2 + k < cap; i++)
        if (M.m[i].heard && !M.m[i].discovered && !(M.m[i].at.flags & 1u)) ids[at + 2 + k++] = M.m[i].at.ref;
    if (k) ids[at] = HEARD_TAG, ids[at + 1] = k, at += 2 + k;
    osk_save_end(w, !cap ? 0 : at * 4);
    ui_fog_write(w);
}

void osk_ui_map_read_chunk(const OskSaveImage *img) {
    u32 size = 0;
    const u32 *ids = (const u32 *)osk_save_find(img, OSK_SAVE_CHUNK_MAP, &size, NULL);
    osk_ui_map_reset_discovered();
    ui_fog_read(img);
    if (!ids || size < 4) return;
    u32 n = ids[0];
    if (n > (size - 4) / 4) n = (size - 4) / 4;
    u32 at = 1 + n;
    if (size / 4 >= at + 3 && ids[at] != HEARD_TAG) osk_ui_map_set_mark((const f32 *)&ids[at]), at += 3;
    if (size / 4 >= at + 2 && ids[at] == HEARD_TAG)
        for (u32 k = 0; k < ids[at + 1] && at + 2 + k < size / 4; k++) (void)osk_ui_map_hear_of(ids[at + 2 + k]);
    for (u32 k = 1; k <= n; k++) {
        int found = 0;
        for (u32 i = 0; i < M.n; i++)
            if (M.m[i].at.ref == ids[k] || M.m[i].at.location == ids[k]) found = M.m[i].discovered = M.m[i].heard = 1;
        if (!found && M.nsaved < MAX_MARKERS) M.saved[M.nsaved++] = ids[k];
    }
}
