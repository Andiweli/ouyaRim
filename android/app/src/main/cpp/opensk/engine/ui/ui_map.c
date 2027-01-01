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
#define MAX_MAPS 8
#define HEARD_TAG OSK_FOURCC('H', 'R', 'D', '1') /* in a save, after the places and the mark: count, the places only heard of */
#define MARK_TAG OSK_FOURCC('M', 'R', 'K', '1')

static struct {
    u32 n, nchild, nmap, cur; /* cur: the map he is on, or was last */
    OskUiMarker m[MAX_MARKERS];
    OskMapChild child[MAX_CHILDREN];
    OskMapWorld map[MAX_MAPS];
    u32 saved[MAX_MARKERS], nsaved; /* a loaded save's places that are not in map.osk */
    f32 mark[3];
    int marked;
    u32 mark_world; /* the map it is on */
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

static const OskMapWorld k_tamriel = {0x3Cu, 0, {-30.f * 4096.f, -40.f * 4096.f, 40.f * 4096.f, 15.f * 4096.f}, {50000.f, 80000.f}, 50.f}; /* (its WRLD MNAM) */

static void add_marker(const OskMapMarker *at, f32 reveal) {
    if (M.n >= MAX_MARKERS) return;
    OskUiMarker *m = &M.m[M.n++];
    m->at = *at;
    m->reveal = reveal;
    fresh(m);
}
/* What follows the first map's places in a file made since 1.5 (osk/map.h); 0 when nothing does */
static int more_maps(const u8 *p, u32 left) {
    OskMapTail t;
    if (left < sizeof t) return 0;
    memcpy(&t, p, sizeof t), p += sizeof t, left -= (u32)sizeof t;
    if (t.magic != OSK_MAP_TAIL_MAGIC || !t.map_count || t.map_count > MAX_MAPS || t.child_count > MAX_CHILDREN || t.marker_count > MAX_MARKERS ||
        left < t.map_count * sizeof(OskMapWorld) + t.child_count * sizeof(OskMapChild) + t.marker_count * (sizeof(OskMapMarker) + 4u))
        return 0;
    memcpy(M.map, p, t.map_count * sizeof *M.map), p += t.map_count * sizeof *M.map;
    memcpy(M.child, p, t.child_count * sizeof *M.child), p += t.child_count * sizeof *M.child;
    M.nmap = t.map_count, M.nchild = t.child_count;
    const u8 *reveal = p + t.marker_count * sizeof(OskMapMarker);
    for (u32 i = 0; i < t.marker_count; i++) {
        OskMapMarker at;
        f32 d;
        memcpy(&at, p + i * sizeof at, sizeof at);
        osk_le32_copy(&d, reveal + i * 4u, 4);
        add_marker(&at, d > 0.f ? d : OSK_MAP_REVEAL);
    }
    return 1;
}

int osk_ui_set_map(const void *file, u32 size) {
    M.n = M.nchild = M.nfound = M.cur = 0;
    M.nmap = 1;
    M.map[0] = k_tamriel;
    scan_dirty();
    if (!file) return 0;
    const OskMapHeader *h = (const OskMapHeader *)file;
    if (size < sizeof *h || h->magic != OSK_MAP_MAGIC || h->version != OSK_MAP_VERSION || h->marker_count > MAX_MARKERS ||
        h->child_count > MAX_CHILDREN || size < sizeof *h + h->marker_count * sizeof(OskMapMarker) + h->child_count * 4u)
        return -1;
    const OskMapMarker *m = (const OskMapMarker *)(h + 1);
    const OskLeU32 *child = (const OskLeU32 *)(const void *)(m + h->marker_count);
    const u32 used = (u32)(sizeof *h + h->marker_count * sizeof *m + h->child_count * 4u);
    const OskLeF32 *reveal = size >= used + h->marker_count * 4u ? (const OskLeF32 *)(const void *)((const u8 *)file + used) : NULL;
    for (u32 i = 0; i < h->marker_count; i++)
        add_marker(&m[i], reveal && reveal[i].v > 0.f ? reveal[i].v : reveal ? OSK_MAP_REVEAL : 2000.f); /* (a file of before: about the middle) */
    const u32 end = used + h->marker_count * 4u;
    if (!reveal || size <= end || !more_maps((const u8 *)file + end, size - end)) {
        M.map[0].world = h->world, M.map[0].child_count = M.nchild = h->child_count;
        for (u32 i = 0; i < M.nchild; i++) M.child[i] = (OskMapChild){child[i].v, 1.f, {0.f, 0.f, 0.f}};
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

u32 ui_map_world(void) { return M.nmap ? M.map[M.cur].world : 0x3Cu; }
const OskMapWorld *ui_map_camera(void) { return M.nmap ? &M.map[M.cur] : &k_tamriel; }

/* The map that shows a world, or -1; *at: how the world lies on it (NULL: it is the map's own) */
static int map_of(u32 world, const OskMapChild **at) {
    *at = NULL;
    if (!world) return -1;
    if (!M.nmap) return world == 0x3Cu ? 0 : -1;
    for (u32 k = 0, c = 0; k < M.nmap; c += M.map[k++].child_count) {
        if (M.map[k].world == world) return (int)k;
        for (u32 i = c; i < c + M.map[k].child_count && i < M.nchild; i++)
            if (M.child[i].world == world) { *at = &M.child[i]; return (int)k; }
    }
    return -1;
}
void ui_map_enter(u32 world) {
    const OskMapChild *c;
    const int k = map_of(world, &c);
    if (k >= 0) M.cur = (u32)k;
}
int ui_map_put(u32 world, const f32 p[3], f32 out[3]) {
    const OskMapChild *c;
    if (map_of(world, &c) != (int)M.cur || (c && c->scale == 0.f)) return 0;
    for (u32 i = 0; i < 3; i++) out[i] = c ? p[i] * c->scale + c->offset[i] : p[i];
    return 1;
}
int ui_map_covers(u32 world) {
    const f32 p[3] = {0.f, 0.f, 0.f};
    f32 at[3];
    return ui_map_put(world, p, at);
}

void osk_ui_map_update(const f32 p[3], u32 world, int interior) {
    ui_fog_visit(world, p, interior);
    if (interior) return;
    if (M.scan_world != world) ui_map_enter(world);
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

u32 osk_ui_map_markers(const OskUiMarker **out) {
    *out = M.m;
    return M.n;
}

/* A walled city has the coordinates of the land around it: both are on this map, neither bigger nor somewhere else. */
static int same_coords(u32 world) {
    const OskMapChild *c;
    return map_of(world, &c) == (int)M.cur && (!c || (c->scale == 1.f && c->offset[0] == 0.f && c->offset[1] == 0.f));
}
u32 osk_ui_map_near(const f32 p[3], u32 world, f32 range, const OskUiMarker **out, u32 cap) {
    f32 d2[32];
    u32 n = 0;
    if (cap > 32) cap = 32;
    const int land = same_coords(world);
    u32 asked = world;
    int with = 1; /* the places of `asked` count */
    for (u32 i = 0; i < M.n; i++) {
        const OskUiMarker *m = &M.m[i];
        if (m->at.world != asked) asked = m->at.world, with = asked == world || (land && same_coords(asked));
        if (!with) continue;
        const f32 dx = m->at.pos[0] - p[0], dy = m->at.pos[1] - p[1], dz = m->at.pos[2] - p[2], d = dx * dx + dy * dy + dz * dz;
        if (d > range * range || (n == cap && d >= d2[n - 1]) || osk_ui_map_off(m)) continue;
        u32 k = n < cap ? n++ : n - 1;
        for (; k && d2[k - 1] > d; k--) d2[k] = d2[k - 1], out[k] = out[k - 1];
        d2[k] = d, out[k] = m;
    }
    return n;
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

const f32 *osk_ui_map_mark(void) { return M.marked && M.mark_world == ui_map_world() ? M.mark : NULL; }
void osk_ui_map_set_mark(const f32 *pos) {
    M.marked = pos != NULL;
    if (pos) memcpy(M.mark, pos, sizeof M.mark), M.mark_world = ui_map_world();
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

/* u32 count, the places' refs, the player's own marker (if any), HEARD_TAG, u32 count, the places only heard of, MARK_TAG, the
 * world whose map his marker is on (when that is not Skyrim's). */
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
    if (M.marked && M.mark_world != 0x3Cu && at + 2 < cap) ids[at] = MARK_TAG, ids[at + 1] = M.mark_world, at += 2;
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
    if (size / 4 >= at + 3 && ids[at] != HEARD_TAG && ids[at] != MARK_TAG) osk_ui_map_set_mark((const f32 *)&ids[at]), M.mark_world = 0x3Cu, at += 3;
    if (size / 4 >= at + 2 && ids[at] == HEARD_TAG) {
        const u32 heard = ids[at + 1] < size / 4 - at - 2 ? ids[at + 1] : size / 4 - at - 2;
        for (u32 k = 0; k < heard; k++) (void)osk_ui_map_hear_of(ids[at + 2 + k]);
        at += 2 + heard;
    }
    if (size / 4 >= at + 2 && ids[at] == MARK_TAG) M.mark_world = ids[at + 1];
    for (u32 k = 1; k <= n; k++) {
        int found = 0;
        for (u32 i = 0; i < M.n; i++)
            if (M.m[i].at.ref == ids[k] || M.m[i].at.location == ids[k]) found = M.m[i].discovered = M.m[i].heard = 1;
        if (!found && M.nsaved < MAX_MARKERS) M.saved[M.nsaved++] = ids[k];
    }
}
