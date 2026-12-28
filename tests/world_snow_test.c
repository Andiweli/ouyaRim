/* Projected-snow table (osk/snow.h, engine/world/world_snow.c): validation, lookup by STAT, the ramps, and the snow row of
 * the per-draw block (engine/gfx/gfx_drawblock.h osk_drawblock_snow) against the world-space formula. */
#include "gfx/gfx_drawblock.h"
#include "world/world.h"

#include <osk/snow.h>

#include <math.h>
#include <stdio.h>
#include <string.h>

static int fails;
#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

typedef struct {
    OskSnowHeader h;
    OskSnowParam p[2];
    OskSnowStat s[3];
} Payload;

static void build(Payload *p) {
    memset(p, 0, sizeof *p);
    p->h.magic = OSK_SNOW_MAGIC;
    p->h.version = OSK_SNOW_VERSION;
    p->h.param_count = 2;
    p->h.param_offset = (u32)offsetof(Payload, p);
    p->h.stat_count = 3;
    p->h.stat_offset = (u32)offsetof(Payload, s);
    p->p[0] = (OskSnowParam){2.0f, -0.5f, {113, 123, 134}, 0, 0x1234u};
    p->p[1] = (OskSnowParam){4.0f, 1.5f, {175, 211, 0}, OSK_SNOWF_GLOW, 0x5678u};
    p->s[0] = (OskSnowStat){0x0001A000u, 0}; /* sorted by form id */
    p->s[1] = (OskSnowStat){0x0001A001u, 1};
    p->s[2] = (OskSnowStat){0x01000800u, 0};
}

static void table(void) {
    Payload p;
    u32 n;
    build(&p);
    CHECK(osk_world_snow_set(&p, sizeof p) == 3);
    CHECK(osk_world_snow_count() == 3);
    CHECK(osk_world_snow_lookup(0x0001A000u) == 1 && osk_world_snow_lookup(0x0001A001u) == 2 &&
          osk_world_snow_lookup(0x01000800u) == 1);
    CHECK(!osk_world_snow_lookup(0) && !osk_world_snow_lookup(0x00019FFFu) && !osk_world_snow_lookup(0x0001A002u) &&
          !osk_world_snow_lookup(0xFFFFFFFFu));
    const f32 (*r)[4] = osk_world_snow_ramps(&n);
    CHECK(n == 2 && r[0][0] == 2.0f && r[0][1] == -0.5f && r[1][0] == 4.0f && r[1][1] == 1.5f);
    CHECK(r[0][2] == (f32)(127u << 16 | 127u << 8 | 128u) && r[0][3] == 0.0f); /* the colour of snow itself: half of 1 */
    CHECK(r[1][2] == (f32)(197u << 16 | 218u << 8) && r[1][3] == 1.0f);
    /* invalid tables are refused and leave no snow */
    Payload bad = p;
    bad.s[1].base_form_id = 0x0001A000u; /* not strictly ascending */
    CHECK(osk_world_snow_set(&bad, sizeof bad) == -1 && osk_world_snow_count() == 0 && !osk_world_snow_lookup(0x0001A000u));
    bad = p;
    bad.s[2].param = 2;
    CHECK(osk_world_snow_set(&bad, sizeof bad) == -1);
    bad = p;
    bad.h.param_count = OSK_SNOW_MAX_PARAMS + 1u;
    CHECK(osk_world_snow_set(&bad, sizeof bad) == -1);
    bad = p;
    bad.h.stat_offset = 0xFFFFFFFCu;
    CHECK(osk_world_snow_set(&bad, sizeof bad) == -1);
    bad = p;
    bad.h.version++;
    CHECK(osk_world_snow_set(&bad, sizeof bad) == -1);
    CHECK(osk_world_snow_set(&p, sizeof p - 1) == -1 && osk_world_snow_set(&p, 16) == -1);
    CHECK(osk_world_snow_set(NULL, 0) == 0 && osk_world_snow_count() == 0);
    osk_world_snow_ramps(&n);
    CHECK(n == 0);
}

/* row . (object normal, 1) == ramp_scale * (world normal).z + ramp_bias for a rotated + uniformly scaled ref */
static void row(void) {
    const f32 ramp[2] = {3.25f, -1.75f};
    f32 o[4];
    osk_drawblock_snow(o, NULL, ramp);
    CHECK(o[0] == 0.0f && o[1] == 0.0f && o[2] == 3.25f && o[3] == -1.75f);
    for (int t = 0; t < 64; t++) {
        const f32 a = (f32)t * 0.37f, b = (f32)t * 0.73f, s = 0.25f + (f32)t * 0.05f;
        const f32 ca = cosf(a), sa = sinf(a), cb = cosf(b), sb = sinf(b);
        const f32 R[9] = {ca, -sa * cb, sa * sb, sa, ca * cb, -ca * sb, 0, sb, cb}; /* Rz(a) * Rx(b) */
        f32 W[12];
        for (int i = 0; i < 3; i++) {
            for (int j = 0; j < 3; j++) W[i * 4 + j] = R[i * 3 + j] * s;
            W[i * 4 + 3] = 100.0f * (f32)i;
        }
        osk_drawblock_snow(o, W, ramp);
        const f32 n[3] = {sinf(b * 1.7f) * cosf(a), sinf(b * 1.7f) * sinf(a), cosf(b * 1.7f)};
        const f32 nz = R[6] * n[0] + R[7] * n[1] + R[8] * n[2];
        CHECK(fabsf(o[0] * n[0] + o[1] * n[1] + o[2] * n[2] + o[3] - (ramp[0] * nz + ramp[1])) < 1e-4f);
    }
}

int main(void) {
    table();
    row();
    if (fails) return 1;
    printf("world_snow: ok\n");
    return 0;
}
