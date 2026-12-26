/* The shade of placed things near the camera, per vertex (osk/sunshade.h OSK_SUNVERTS; baked by osk-sunshade --verts).
 * The cells around the camera's have theirs read into memory of the renderer (osk_world_set_sunverts_gpu) a piece a frame;
 * a thing further off, or before its cell's is there, has the thirds of osk_world_shade_lookup. */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include <osk/hash.h>
#include <osk/pak.h>
#include <osk/sunshade.h>
#include <osk/world.h>

#include "asset/asset_shim.h"
#include "asset/pak.h"
#include "asset/stream.h"
#include "core/log.h"
#include "world/world.h"

#define SV_CELLS 16u
#define SV_PIECE (96u << 10)   /* bytes handed to the renderer a frame */
#define SV_MAX (3u << 20)      /* of its memory, all cells together */

enum { SV_FREE = 0, SV_READING, SV_COPYING, SV_READY, SV_NONE /* the cell has none */ };
typedef struct SvCell {
    s32 gx, gy;
    u32 state, gen, size, at, block;
    u8 *mem;                 /* the payload while it is read and copied */
    OskSunVertsRef *refs;
    u32 count;
    OskStreamId id;
} SvCell;

static struct {
    SvCell c[SV_CELLS];
    OskWorldSunVertsGpu gpu;
    u32 world, gen, bytes;
} V;

void osk_world_set_sunverts_gpu(const OskWorldSunVertsGpu *gpu) {
    w_sunverts_close();
    memset(&V.gpu, 0, sizeof V.gpu);
    if (gpu) V.gpu = *gpu;
}

static void on_read(void *user, OskStreamId id, OskResult result, void *dst, u32 size) {
    const u32 u = (u32)(uintptr_t)user;
    SvCell *c = &V.c[u % SV_CELLS];
    (void)id;
    if (c->gen != u / SV_CELLS || c->state != SV_READING) { /* dropped meanwhile */
        oskshim_free(dst);
        return;
    }
    const OskSunVertsHeader *h = (const OskSunVertsHeader *)dst;
    const u64 head = result == OSK_OK && size >= sizeof *h ? sizeof *h + (u64)h->count * sizeof(OskSunVertsRef) : 0;
    int ok = head && head <= size && h->magic == OSK_SUNVERTS_MAGIC && h->version == OSK_SUNVERTS_VERSION && h->count;
    const OskSunVertsRef *r = (const OskSunVertsRef *)(h + 1);
    for (u32 i = 0; ok && i < h->count; i++)
        ok = !(r[i].offset & 3u) && (u64)r[i].offset + (u64)r[i].vertex_count * 4u <= size - head && (!i || r[i].form_id > r[i - 1].form_id);
    c->state = SV_NONE;
    if (ok && V.bytes + (size - head) <= SV_MAX && (c->refs = (OskSunVertsRef *)oskshim_alloc((size_t)h->count * sizeof *r)) != NULL) {
        c->block = V.gpu.alloc((u32)(size - head));
        if (c->block) {
            memcpy(c->refs, r, (size_t)h->count * sizeof *r);
            c->count = h->count;
            c->mem = (u8 *)dst;
            c->size = size;
            c->at = (u32)head;
            V.bytes += (u32)(size - head);
            c->state = SV_COPYING;
            return;
        }
        oskshim_free(c->refs);
        c->refs = NULL;
    }
    oskshim_free(dst);
}

static void cell_drop(SvCell *c) {
    if (c->state == SV_READING && osk_stream_cancel(c->id) == 1) oskshim_free(c->mem); /* else on_read frees it */
    if (c->state == SV_COPYING) oskshim_free(c->mem);
    if (c->block) {
        V.gpu.free(c->block);
        V.bytes -= c->size - (u32)(sizeof(OskSunVertsHeader) + c->count * sizeof(OskSunVertsRef));
    }
    oskshim_free(c->refs);
    const u32 gen = c->gen + 1u;
    memset(c, 0, sizeof *c);
    c->gen = gen & 0xFFFFFFu;
}

void w_sunverts_close(void) {
    for (u32 i = 0; i < SV_CELLS; i++)
        if (V.c[i].state) cell_drop(&V.c[i]);
    V.world = 0;
}

void w_sunverts_update(u32 world, const f32 *cam) {
    if (!V.gpu.alloc) return;
    if (world != V.world) {
        w_sunverts_close();
        V.world = world;
    }
    if (!world) return;
    const f32 cx = cam[0] / OSK_CELL_SIZE, cy = cam[1] / OSK_CELL_SIZE;
    u32 busy = 0;
    for (u32 i = 0; i < SV_CELLS; i++) {
        SvCell *c = &V.c[i];
        if (!c->state) continue;
        if (fabsf((f32)c->gx + 0.5f - cx) > 2.2f || fabsf((f32)c->gy + 0.5f - cy) > 2.2f) {
            cell_drop(c);
            continue;
        }
        if (c->state == SV_COPYING && !busy) {
            const u32 n = c->size - c->at < SV_PIECE ? c->size - c->at : SV_PIECE;
            const u32 head = (u32)(sizeof(OskSunVertsHeader) + c->count * sizeof(OskSunVertsRef));
            V.gpu.write(c->block, c->at - head, c->mem + c->at, n);
            c->at += n;
            if (c->at == c->size) {
                oskshim_free(c->mem);
                c->mem = NULL;
                c->state = SV_READY;
            }
        }
        busy |= c->state == SV_READING || c->state == SV_COPYING;
    }
    if (busy) return;
    /* the nearest cell whose nearest side is within three quarters of a cell and is not here yet */
    f32 best = 1e9f;
    s32 bx = 0, by = 0;
    const s32 x0 = (s32)floorf(cx), y0 = (s32)floorf(cy);
    for (s32 y = y0 - 1; y <= y0 + 1; y++)
        for (s32 x = x0 - 1; x <= x0 + 1; x++) {
            const f32 dx = fabsf((f32)x + 0.5f - cx), dy = fabsf((f32)y + 0.5f - cy), d = dx > dy ? dx : dy;
            if (d > 1.25f || d >= best) continue;
            u32 k = 0;
            while (k < SV_CELLS && !(V.c[k].state && V.c[k].gx == x && V.c[k].gy == y)) k++;
            if (k < SV_CELLS) continue;
            best = d, bx = x, by = y;
        }
    if (best > 2.f) return;
    for (u32 i = 0; i < SV_CELLS; i++) {
        SvCell *c = &V.c[i];
        if (c->state) continue;
        char path[64];
        snprintf(path, sizeof path, OSK_SUNVERTS_KEY_FMT, (unsigned)world, (int)bx, (int)by);
        OskPak *pak;
        const OskPakEntry *e = osk_assets_find(osk_path_key(path), &pak);
        c->gx = bx, c->gy = by;
        c->state = SV_NONE;
        if (!e || e->type != OSK_ASSET_RAW || (e->flags & OSK_PAK_F_LZ4)) return;
        c->mem = (u8 *)oskshim_alloc(e->size);
        if (!c->mem) return;
        c->state = SV_READING; /* grass tier: below what makes cells drawable */
        c->id = osk_stream_request_entry(pak, e, 0, c->mem, e->size, 0x30000080u, on_read, (void *)(uintptr_t)(c->gen * SV_CELLS + i));
        if (!c->id) {
            oskshim_free(c->mem);
            c->mem = NULL;
            c->state = SV_NONE;
        }
        return;
    }
}

const void *w_sunverts_cell(s32 gx, s32 gy) {
    for (u32 i = 0; i < SV_CELLS; i++) {
        const SvCell *c = &V.c[i];
        if (c->state == SV_READY && c->gx == gx && c->gy == gy) return c;
    }
    return NULL;
}

u32 w_sunverts_find_in(const void *cell, u32 form, u64 mesh) {
    if (!cell) return 0;
    const SvCell *c = (const SvCell *)cell;
    u32 lo = 0, hi = c->count;
    while (lo < hi) {
        const u32 mid = (lo + hi) >> 1;
        if (c->refs[mid].form_id < form) lo = mid + 1;
        else hi = mid;
    }
    if (lo < c->count && c->refs[lo].form_id == form && c->refs[lo].mesh == mesh) return c->block << 26 | c->refs[lo].offset >> 2;
    return 0;
}

u32 w_sunverts_find(s32 gx, s32 gy, u32 form, u64 mesh) {
    return w_sunverts_find_in(w_sunverts_cell(gx, gy), form, mesh);
}
