/* Weather clouds (osk/env.h, engine/world/world_clouds.c): which ones a weather shows, the cross-fade between two, and which
 * placements stay with their cells. */
#include "world/world.h"

#include <osk/env.h>
#include <osk/world.h>

#include <stdio.h>
#include <string.h>

static int fails;
#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

typedef struct {
    OskEnvCloudHeader h;
    OskEnvCloudBase b[3];
    OskEnvCloudWeather w[3];
    OskEnvCloudRef r[2];
} Table;

static Table table(void) {
    Table t;
    memset(&t, 0, sizeof t);
    t.h = (OskEnvCloudHeader){OSK_ENV_CLOUDS_MAGIC, 3, 3, 2};
    t.b[0] = (OskEnvCloudBase){0x100, 1u << 1};              /* clear weathers */
    t.b[1] = (OskEnvCloudBase){0x200, 1u << 2};              /* cloudy ones */
    t.b[2] = (OskEnvCloudBase){0x300, (1u << 1) | (1u << 2)}; /* both */
    t.w[0] = (OskEnvCloudWeather){0x81a, 1};
    t.w[1] = (OskEnvCloudWeather){0x900, 2};
    t.w[2] = (OskEnvCloudWeather){0xa00, 0}; /* shows none */
    t.r[0].world_form_id = t.r[1].world_form_id = 0x3c;
    t.r[1].base = 2;
    return t;
}

static u8 there(u32 base) { return osk_world_cloud_color((u32)osk_world_cloud_kind(base, OSK_REFF_ENABLE_PARENT))[3]; }

int main(void) {
    static const f32 rgb[3] = {1.f, 0.5f, 0.f};
    Table t = table();
    CHECK(osk_world_clouds_set(&t, sizeof t) == 2 && osk_world_cloud_count() == 2);
    osk_world_clouds_update(0x81a, 0, 1.f, rgb);
    CHECK(there(0x100) == 255 && there(0x200) == 0 && there(0x300) == 255);
    const u8 *c = osk_world_cloud_color((u32)osk_world_cloud_kind(0x100, OSK_REFF_ENABLE_PARENT));
    CHECK(c[0] == 255 && c[1] == 128 && c[2] == 0);
    osk_world_clouds_update(0x900, 0x81a, 0.25f, rgb); /* a quarter of the way: what both show stays whole */
    CHECK(there(0x100) == 191 && there(0x200) == 64 && there(0x300) == 255);
    osk_world_clouds_update(0xa00, 0x900, 1.f, rgb);
    CHECK(!there(0x100) && !there(0x200) && !there(0x300));
    osk_world_clouds_update(0xbad, 0, 1.f, rgb); /* a weather the table does not know */
    CHECK(!there(0x300));
    /* a placement without a parent is the layer's: its cell never draws it, whatever the weather */
    osk_world_clouds_update(0x81a, 0, 1.f, rgb);
    CHECK(osk_world_cloud_color((u32)osk_world_cloud_kind(0x100, 0))[3] == 0);
    CHECK(osk_world_cloud_kind(0x101, 0) == -1);
    /* tables that do not fit are refused */
    Table bad = t;
    bad.b[1].form_id = 0x100;
    CHECK(osk_world_clouds_set(&bad, sizeof bad) == -1 && osk_world_cloud_count() == 0 && osk_world_cloud_kind(0x100, 0) == -1);
    bad = t, bad.r[1].base = 3;
    CHECK(osk_world_clouds_set(&bad, sizeof bad) == -1);
    bad = t, bad.w[2].set = OSK_ENV_CLOUD_SETS;
    CHECK(osk_world_clouds_set(&bad, sizeof bad) == -1);
    CHECK(osk_world_clouds_set(&t, sizeof t - 1) == -1);
    CHECK(osk_world_clouds_set(NULL, 0) == 0); /* data converted before there were any */
    if (fails) return 1;
    printf("world_clouds: ok\n");
    return 0;
}
