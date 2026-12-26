/* See scabbard.h (issue 4). */
#include "game/scabbard.h"

#include <osk/records_ui.h>

#include <stdlib.h>
#include <string.h>

#include "core/log.h"
#include "game/rec_lookup.h"

typedef struct ScbEnt {
    u64 key;
    u32 mask;
} ScbEnt;

static struct {
    int read;
    ScbEnt *e;
    u32 n;
} S;

static int ent_cmp(const void *a, const void *b) {
    const u64 x = ((const ScbEnt *)a)->key, y = ((const ScbEnt *)b)->key;
    return x < y ? -1 : x > y;
}

static void scb_read(void) {
    OskRecLookup t;
    if (!osk_rec_lookup_open(&t, OSK_FOURCC('I', 'N', 'V', 'M'))) return; /* (nothing mounted yet) */
    S.read = 1;
    u32 n = 0, cap = 0;
    for (u32 i = 0; i < t.hdr.count; i++) {
        OskRecInvm r;
        if (!osk_rec_lookup_row_at(&t, i, &r, sizeof r) || !r.hide || !r.model_key) continue;
        if (n == cap) {
            ScbEnt *g = (ScbEnt *)realloc(S.e, (cap = cap ? 2 * cap : 128) * sizeof *g);
            if (!g) break;
            S.e = g;
        }
        S.e[n].key = r.model_key;
        S.e[n++].mask = r.hide;
    }
    osk_rec_lookup_close(&t);
    if (n) qsort(S.e, n, sizeof *S.e, ent_cmp);
    S.n = n;
    OSK_LOGI("scabbard: %u weapon models with a scabbard of their own (%u B)", n, (unsigned)(n * sizeof *S.e));
}

u32 osk_scabbard_mask(u64 mesh_key) {
    if (!S.read) scb_read();
    u32 lo = 0, hi = S.n;
    while (lo < hi) {
        const u32 mid = lo + ((hi - lo) >> 1);
        if (S.e[mid].key < mesh_key) lo = mid + 1;
        else hi = mid;
    }
    return mesh_key && lo < S.n && S.e[lo].key == mesh_key ? S.e[lo].mask : 0;
}

void osk_scabbard_reset(void) {
    free(S.e);
    memset(&S, 0, sizeof S);
}
