/* Cells that are as new again (see inventory.h, and engine/quest/quest_reset.c for how long that takes).
 *
 * TESObjectCELL::AttachReset (0x4cd5e0). A cell keeps when it was last detached, a zone that and when it was reset: it is
 * reset when the first of its cells is attached more than the hours after the last of them was detached (0x4abd30), and
 * then each of its cells is as it comes in, for as long as the zone is not left (0x4ac010, 0x4abb50). A cell without a zone
 * goes by its own hours. Only cells the player changed something in are remembered here: the others are as placed anyway. */
#include "inventory/inventory.h"
#include "inventory/inv_internal.h"

#include <string.h>

#include "core/log.h"

typedef struct Cell { u32 cell, hour; } Cell;
typedef struct Zone { u32 zone, left, reset; } Zone; /* hours, 0 = never */
#define CELLS 1024u
#define ZONES 384u
static struct {
    Cell c[CELLS];
    Zone z[ZONES];
    u16 in[ZONES]; /* cells of it that are attached */
    u32 nc, nz;
    int hush;      /* a game was loaded: the cells still here are another one's */
} S;

static Cell *cell_of(u32 cell) {
    for (u32 i = 0; i < S.nc; i++)
        if (S.c[i].cell == cell) return &S.c[i];
    return NULL;
}
static Zone *zone_of(u32 zone, int make) {
    u32 old = ZONES;
    for (u32 i = 0; i < S.nz; i++) {
        if (S.z[i].zone == zone) return &S.z[i];
        if (!S.in[i] && (old == ZONES || S.z[i].left < S.z[old].left)) old = i;
    }
    if (!make) return NULL;
    if (S.nz < ZONES) old = S.nz++;
    if (old == ZONES) return NULL;
    S.z[old] = (Zone){zone, 0, 0}, S.in[old] = 0;
    return &S.z[old];
}
/* 0x4c2850 */
static int over(u32 now, u32 since, f32 hours) { return !since || (now > since && (f32)(now - since) > hours); }

#define DUE 0xFFFFFFFFu /* Cell.hour: a script reset it (Cell.Reset) */
static void note(u32 cell, u32 hour, int changed);
void osk_cell_reset_due(u32 cell) { if (cell) note(cell, DUE, 1); }
void osk_cell_reset_forget(void) { memset(&S, 0, sizeof S); }

int osk_cell_comes(u32 cell, u32 zone, f32 hours, f32 now_hours) {
    const u32 now = now_hours > 1.f ? (u32)now_hours : 1u;
    S.hush = 0;
    if (!cell) return 0;
    int as_new = 0;
    Cell *c = cell_of(cell);
    if (zone) {
        Zone *z = zone_of(zone, 1);
        if (!z) return 0;
        const int out = hours > 0.f && over(now, z->left, hours);
        if (!S.in[z - S.z] && out) z->reset = now;
        S.in[z - S.z]++;
        as_new = c && out && z->reset && c->hour < z->reset;
    } else as_new = c && hours > 0.f && over(now, c->hour, hours); /* (DUE: below) */
    if (c && c->hour == DUE) as_new = 1;
    if (as_new) *c = S.c[--S.nc];
    return as_new;
}
static void note(u32 cell, u32 hour, int changed) {
    Cell *c = cell_of(cell);
    if (c && c->hour == DUE) return; /* (reset while somebody was in it: when he comes back) */
    if (!changed) {
        if (c) *c = S.c[--S.nc];
        return;
    }
    if (!c) {
        if (S.nc < CELLS) c = &S.c[S.nc++];
        else /* the one not seen for longest: its things stay as they are */
            for (u32 i = 0; i < S.nc; i++)
                if (!c || S.c[i].hour < c->hour) c = &S.c[i]; /* (DUE counts as the newest) */
    }
    *c = (Cell){cell, hour};
}
void osk_cell_goes(u32 cell, u32 zone, int changed, f32 now_hours) {
    const u32 now = now_hours > 1.f ? (u32)now_hours : 1u;
    if (!cell || S.hush) return;
    note(cell, now, changed);
    Zone *z = zone ? zone_of(zone, 1) : NULL;
    if (!z) return;
    if (S.in[z - S.z]) S.in[z - S.z]--;
    if (!S.in[z - S.z]) z->left = now;
}
void osk_cell_stays(u32 cell, u32 zone, int changed, f32 now_hours) {
    Zone *z;
    if (!cell) return;
    note(cell, now_hours > 1.f ? (u32)now_hours : 1u, changed);
    (void)(zone && (z = zone_of(zone, 0)) != NULL && (z->left = now_hours > 1.f ? (u32)now_hours : 1u));
}

/* save: cells, zones, then both lists */
u32 osk_cell_reset_save(void *dst, u32 cap) {
    const u32 head[2] = {S.nc, S.nz}, need = (u32)sizeof head + S.nc * (u32)sizeof(Cell) + S.nz * (u32)sizeof(Zone);
    u8 *p = (u8 *)dst;
    if (cap < need) return 0;
    memcpy(p, head, sizeof head), p += sizeof head;
    memcpy(p, S.c, S.nc * sizeof(Cell)), p += S.nc * sizeof(Cell);
    memcpy(p, S.z, S.nz * sizeof(Zone));
    return need;
}
OskResult osk_cell_reset_load(const void *src, u32 size) {
    const u8 *p = (const u8 *)src;
    u32 head[2];
    osk_cell_reset_forget();
    S.hush = 1;
    if (!src) return OSK_OK; /* an older save: from now on */
    if (size < sizeof head) return OSK_ERR_FORMAT;
    memcpy(head, p, sizeof head), p += sizeof head;
    if (head[0] > CELLS || head[1] > ZONES || size < sizeof head + head[0] * sizeof(Cell) + head[1] * sizeof(Zone)) return OSK_ERR_FORMAT;
    memcpy(S.c, p, head[0] * sizeof(Cell)), p += head[0] * sizeof(Cell);
    memcpy(S.z, p, head[1] * sizeof(Zone));
    S.nc = head[0], S.nz = head[1];
    return OSK_OK;
}

/* ---- what is as new ---- */
/* A thing placed for good (its record says so), and one others hold on to (persistent), stays as it is. */
static int item_returns(u32 ref, int persistent) { return !persistent && !osk_placed_stays(ref); }
int osk_ref_changed(u32 ref) { return osk_witems_is_taken(ref) || osk_loot_changed(ref) || osk_stand_in_known(ref); }
void osk_ref_as_new(u32 ref, int persistent, int plant) {
    osk_loot_refill(ref);
    if (!plant && !item_returns(ref, persistent)) return;
    osk_witems_set_taken(ref, 0);
    osk_stand_in_forget(ref);
}
