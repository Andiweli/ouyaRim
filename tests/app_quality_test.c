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

    /* drawdist.txt / OSK_DRAWDIST A/B multiplier parsing & scaling */
    f32 dd = 0.f;
    CHECK(osk_quality_parse_drawdist("1", &dd) == 1 && feq(dd, 1.f));
    CHECK(osk_quality_parse_drawdist("  10.0 \n", &dd) == 1 && feq(dd, 10.f));
    CHECK(osk_quality_parse_drawdist("4", &dd) == 1 && feq(dd, 4.f));
    CHECK(osk_quality_parse_drawdist("0.5", &dd) == 1 && feq(dd, 1.f));  /* clamped >= 1 */
    CHECK(osk_quality_parse_drawdist("25", &dd) == 1 && feq(dd, 10.f));  /* clamped <= 10 */
    CHECK(osk_quality_parse_drawdist("bad", &dd) == 0);
    CHECK(osk_quality_parse_drawdist("", &dd) == 0);

    OskQuality q1, q10;
    osk_quality_preset(&q1, OSK_QUALITY_M3);
    q10 = q1;
    osk_quality_apply_drawdist(&q1, 1.f);
    CHECK(feq(q1.drawdist_mult, 1.f) && feq(q1.z_far, 262144.f) && feq(q1.lod_radius_cells, 36.f));
    CHECK(feq(q1.lod_obj_radius_cells, 18.f) && feq(q1.tree_far_cells, 20.f) && feq(q1.actor_far_cull_px, 18.f));
    osk_quality_apply_drawdist(&q10, 10.f);
    CHECK(feq(q10.drawdist_mult, 10.f) && feq(q10.z_far, 655360.f) && feq(q10.lod_radius_cells, 360.f));
    CHECK(feq(q10.lod_obj_radius_cells, 180.f) && feq(q10.tree_far_cells, 200.f) && feq(q10.ptc_radius, 38000.f));
    CHECK(feq(q10.actor_far_cull_px, 9.f) && feq(q10.actor_spawn_radius, 22500.f) && feq(q10.grass_radius, 2160.f));
    CHECK(q10.render_w == 960 && q10.render_h == 544 && q10.vblank_interval == 1); /* never lowers res or 60fps */
    printf("test_app_quality: ok\n");
    return 0;
}
