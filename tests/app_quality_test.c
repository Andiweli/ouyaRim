/* T-M3 quality profiles (engine/app/quality.c): m1 = the pre-T-M3 defaults, parser overrides, fallbacks. */
#include "app/quality.h"

#include <math.h>
#include <string.h>

#include "core_check.h"
#include "gfx/gfx_governor.h"
#include "grass/grass.h"
#include "world/world.h"

static int feq(f32 a, f32 b) { return fabsf(a - b) < 1e-4f; }

int main(void) {
    OskQuality q;
    OskWorldConfig wc;
    OskGrassConfig gc;
    osk_world_default_config(&wc);
    osk_grass_default_config(&gc);

    /* m1 leaves every knob at the engine default (the m1 = main identity the image compare checks) */
    osk_quality_preset(&q, OSK_QUALITY_M1);
    CHECK(!strcmp(q.name, "m1") && q.id == OSK_QUALITY_M1);
    CHECK(q.pacing == OSK_QUALITY_PACING_VBLANK && q.vblank_interval == 2);
    CHECK(q.render_w == 960 && q.render_h == 544);
    CHECK(q.detail_radius == wc.detail_radius && q.terrain_radius == wc.terrain_radius);
    CHECK(q.lod_switch_cells[0] == 0.f && q.lod_radius_cells == 0.f); /* 0 = keep the world default */
    CHECK(feq(q.tree_lod_cells, wc.tree_lod_cells) && feq(q.min_screen_px, wc.min_screen_px));
    CHECK(feq(q.grass_radius, gc.radius) && feq(q.grass_density, 1.f) && q.grass_max_tris == gc.max_tris_drawn);
    CHECK(q.point_lights_max == 4 && feq(q.mesh_lod_px, 2.f) && q.nm_lod_px == 0.f);
    CHECK(q.at_solid == 2 && q.at_order == 1); /* engine defaults since 21c5a8c */
    OskGovConfig gv;
    osk_gov_defaults(&gv);
    CHECK(feq(q.gov_budget_ms, gv.budget_ms) && feq(q.gov_base_ms, gv.base_ms) && feq(q.gov_max_px, gv.max_px) &&
          feq(q.gov_lod_max, gv.lod_max));

    /* m2: 40 fps pacing, m3: vblank 1, both at native 960x544 (res= is an A/B knob only) */
    CHECK(osk_quality_parse(&q, "m2\n") == 1);
    CHECK(!strcmp(q.name, "m2") && q.pacing == OSK_QUALITY_PACING_40 && feq(q.frame_budget_ms, 25.f));
    CHECK(q.render_w == 960 && q.render_h == 544 && feq(q.frame_dt, 1.f / 40.f));
    CHECK(osk_quality_parse(&q, "M3") == 1);
    CHECK(!strcmp(q.name, "m3") && q.vblank_interval == 1 && q.pacing == OSK_QUALITY_PACING_VBLANK);
    CHECK(q.render_w == 960 && q.render_h == 544 && q.point_lights_max == 2 && feq(q.frame_budget_ms, 16.7f));

    /* overrides, commas inside values, name gets '+' */
    CHECK(osk_quality_parse(&q, "m3 res=720x408 pl=9 lod=4,8,32,20;gov=0") == 1);
    CHECK(!strcmp(q.name, "m3+") && q.render_w == 720 && q.render_h == 408);
    CHECK(q.point_lights_max == 4); /* clamped */
    CHECK(feq(q.lod_switch_cells[0], 4.f) && feq(q.lod_switch_cells[2], 32.f) && feq(q.lod_radius_cells, 20.f));
    CHECK(q.gov_budget_ms == 0.f);
    /* unsupported resolution snaps to 960x544; bad keys are ignored */
    CHECK(osk_quality_parse(&q, "m2 res=800x600 bogus=1 noequals") == 1);
    CHECK(q.render_w == 960 && q.render_h == 544 && !strcmp(q.name, "m2+"));
    /* unknown profile / empty text -> m1 */
    CHECK(osk_quality_parse(&q, "ultra") == 0 && !strcmp(q.name, "m1"));
    CHECK(osk_quality_parse(&q, "") == 1 && !strcmp(q.name, "m1"));
    CHECK(osk_quality_parse(&q, NULL) == 1 && q.vblank_interval == 2);
    /* only overrides: m1 base */
    CHECK(osk_quality_parse(&q, "pacing=40 dt=0.025") == 1);
    CHECK(q.id == OSK_QUALITY_M1 && q.pacing == OSK_QUALITY_PACING_40 && feq(q.frame_dt, 0.025f));
    printf("test_app_quality: ok\n");
    return 0;
}
