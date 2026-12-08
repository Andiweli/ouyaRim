/* External emittance table (osk/emittance.h, engine/world/world_emit.c): validation, lookup, time-of-day blend. */
#include "world/world.h"

#include <osk/emittance.h>

#include <stdio.h>
#include <string.h>

static int fails;
#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

typedef struct {
    OskEmitHeader h;
    OskEmitCurve c[2];
    OskEmitRef r[3];
} Payload;

static void build(Payload *p) {
    memset(p, 0, sizeof *p);
    p->h.magic = OSK_EMIT_MAGIC;
    p->h.version = OSK_EMIT_VERSION;
    p->h.curve_count = 2;
    p->h.curve_offset = (u32)offsetof(Payload, c);
    p->h.ref_count = 3;
    p->h.ref_offset = (u32)offsetof(Payload, r);
    /* curve 0: invert window (black by day, 178 at sunset, 255 at night); curve 1: constant LIGH */
    static const u8 inv[4] = {0, 0, 178, 255};
    for (int t = 0; t < 4; t++)
        for (int k = 0; k < 3; k++) {
            p->c[0].color[t][k] = inv[t];
            p->c[1].color[t][k] = (u8)(100 + k);
        }
    p->c[1].kind = OSK_EMIT_SRC_LIGHT;
    p->r[0] = (OskEmitRef){0x0009C8D4u, 0}; /* sorted by form id */
    p->r[1] = (OskEmitRef){0x000A0000u, 1};
    p->r[2] = (OskEmitRef){0x000B0000u, 0};
}

int main(void) {
    Payload p;
    build(&p);
    CHECK(osk_world_emit_set(&p, sizeof p) == 3);
    CHECK(osk_world_emit_count() == 3);
    const u8 *t = osk_world_emit_lookup(0x0009C8D4u);
    CHECK(t && t[0] == 0 && t[3] == 255); /* set() evaluates midday */
    CHECK(!osk_world_emit_lookup(0x0009C8D5u) && !osk_world_emit_lookup(0) && !osk_world_emit_lookup(0xFFFFFFFFu));
    const f32 night[4] = {0, 0, 0, 1}, dusk[4] = {0, 0.5f, 0.5f, 0};
    osk_world_emit_update(night);
    t = osk_world_emit_lookup(0x000B0000u);
    CHECK(t && t[0] == 255 && t[1] == 255 && t[2] == 255);
    osk_world_emit_update(dusk);
    t = osk_world_emit_lookup(0x0009C8D4u);
    CHECK(t && t[0] == 89); /* 0.5 * 0 + 0.5 * 178 */
    t = osk_world_emit_lookup(0x000A0000u);
    CHECK(t && t[0] == 100 && t[2] == 102);
    /* invalid tables are refused and clear the state */
    Payload bad = p;
    bad.r[1].ref_form_id = 0x00090000u; /* unsorted */
    CHECK(osk_world_emit_set(&bad, sizeof bad) == -1 && osk_world_emit_count() == 0);
    bad = p;
    bad.r[2].curve = 5;
    CHECK(osk_world_emit_set(&bad, sizeof bad) == -1);
    CHECK(osk_world_emit_set(&p, sizeof p - 1) == -1);
    bad = p;
    bad.h.magic = 0;
    CHECK(osk_world_emit_set(&bad, sizeof bad) == -1);
    CHECK(osk_world_emit_set(NULL, 0) == 0 && !osk_world_emit_lookup(0x0009C8D4u));
    if (fails) return 1;
    printf("world_emit: ok\n");
    return 0;
}
