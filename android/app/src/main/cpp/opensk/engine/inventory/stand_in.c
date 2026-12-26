/* Placed things that stand in for one from a levelled list (see inventory.h and osk/actors.h 'XLIB'). */
#include "inventory/inventory.h"
#include "inventory/inv_internal.h"

#include <osk/actors.h>
#include <osk/records.h>

#include <string.h>

#include "core/log.h"

#define ROWS 4096u
typedef struct Rolled { u32 ref, item; } Rolled;
static struct {
    u32 (*level)(u32 ref);
    u32 key[ROWS], rows;
    OskRecStandIn row[ROWS];
    u32 some[512];                /* a bit for every reference that may be in the table */
    Rolled r[OSK_STAND_IN_MAX];   /* sorted by ref: what they turned out to be */
    u32 n, times;                 /* what is rolled again is rolled differently */
} S;
static u32 some_bit(u32 ref) { return (ref * 2654435761u) >> 18; }

void osk_stand_in_init(const void *table, u32 (*level)(u32 ref)) {
    memset(&S, 0, sizeof S);
    S.level = level;
    const OskRecTableHeader *h = (const OskRecTableHeader *)table;
    if (!h || h->magic != OSK_RECORDS_MAGIC || h->rec_type != OSK_FOURCC('X', 'L', 'I', 'B') || h->row_size != sizeof(OskRecStandIn)) return;
    S.rows = h->count < ROWS ? h->count : ROWS;
    memcpy(S.key, (const u8 *)table + h->keys_offset, S.rows * 4u);
    memcpy(S.row, (const u8 *)table + h->rows_offset, S.rows * sizeof *S.row);
    for (u32 i = 0; i < S.rows; i++) S.some[some_bit(S.key[i]) >> 5] |= 1u << (some_bit(S.key[i]) & 31u);
    OSK_LOGI("items: %u placed things are rolled from levelled lists, lie in bundles or never come back", (unsigned)S.rows);
}
static const OskRecStandIn *row(u32 ref) {
    if (!(S.some[some_bit(ref) >> 5] >> (some_bit(ref) & 31u) & 1u)) return NULL;
    u32 lo = 0, hi = S.rows;
    while (lo < hi) {
        const u32 mid = (lo + hi) >> 1;
        if (S.key[mid] < ref) lo = mid + 1;
        else hi = mid;
    }
    return lo < S.rows && S.key[lo] == ref ? &S.row[lo] : NULL;
}
void osk_stand_in_reset(void) { S.n = 0; }

static u32 place_of(u32 ref) {
    u32 lo = 0, hi = S.n;
    while (lo < hi) {
        const u32 mid = (lo + hi) >> 1;
        if (S.r[mid].ref < ref) lo = mid + 1;
        else hi = mid;
    }
    return lo;
}

int osk_stand_in(u32 ref, u32 *item) {
    *item = 0;
    const OskRecStandIn *s = row(ref);
    if (!s || !s->list) return 0;
    const u32 at = place_of(ref);
    if (at < S.n && S.r[at].ref == ref) {
        *item = S.r[at].item;
        return 1;
    }
    u32 seed = osk_loot_seed(ref) ^ S.times * 0x9E3779B1u;
    OskInvStack st[16];
    OskInventory got;
    osk_inv_init(&got, st, OSK_ARRAY_COUNT(st));
    osk_loot_resolve_lvli(s->list, 1, &seed, S.level ? S.level(ref) : osk_loot_level(), &got);
    if (!got.n) {
        S.times++; /* it may give something the next time its cell loads */
        return 1;
    }
    *item = st[0].form;
    for (u32 i = 0; i < got.n; i++) inv_xd_free(inv_xid(&st[i]));
    if (S.n < OSK_STAND_IN_MAX) {
        memmove(&S.r[at + 1], &S.r[at], (S.n - at) * sizeof(Rolled));
        S.r[at] = (Rolled){ref, *item}, S.n++;
    }
    return 1;
}
u32 osk_stand_in_known(u32 ref) {
    if (!(S.some[some_bit(ref) >> 5] >> (some_bit(ref) & 31u) & 1u)) return 0;
    const u32 at = place_of(ref);
    return at < S.n && S.r[at].ref == ref ? S.r[at].item : 0;
}
void osk_stand_in_forget(u32 ref) {
    const u32 at = place_of(ref);
    if (at < S.n && S.r[at].ref == ref) memmove(&S.r[at], &S.r[at + 1], (--S.n - at) * sizeof(Rolled)), S.times++;
}
int osk_placed_stays(u32 ref) {
    const OskRecStandIn *s = row(ref);
    return s && s->flags & OSK_STANDIN_F_NO_RESPAWN;
}
s32 osk_placed_count(u32 ref) {
    const OskRecStandIn *s = row(ref);
    return s && s->count ? s->count : 1;
}

/* save: count, then {ref, item}, then how often something was rolled again */
u32 osk_stand_in_save(void *dst, u32 cap) {
    const u32 need = 8u + S.n * (u32)sizeof(Rolled);
    if (cap < need) return 0;
    memcpy(dst, &S.n, 4), memcpy((u8 *)dst + 4, S.r, S.n * sizeof(Rolled));
    memcpy((u8 *)dst + need - 4u, &S.times, 4);
    return need;
}
OskResult osk_stand_in_load(const void *src, u32 size) {
    u32 n;
    S.n = 0;
    if (size < 4u) return OSK_ERR_FORMAT;
    memcpy(&n, src, 4);
    if (n > OSK_STAND_IN_MAX || size < 4u + n * sizeof(Rolled)) return OSK_ERR_FORMAT;
    memcpy(S.r, (const u8 *)src + 4, n * sizeof(Rolled));
    for (u32 i = 1; i < n; i++)
        if (S.r[i - 1].ref >= S.r[i].ref) return OSK_ERR_FORMAT;
    S.n = n;
    if (size >= 8u + n * sizeof(Rolled)) memcpy(&S.times, (const u8 *)src + 4 + n * sizeof(Rolled), 4);
    return OSK_OK;
}
