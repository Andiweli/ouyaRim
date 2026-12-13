/* T-M3 quality profiles (quality.h). The m2 / m3 values are tuned against the PREDICTED GPU model in
 * BENCHMARK_RESULTS.md "T-M3"; m1 is the pre-T-M3 renderer and must stay byte-identical to it. */
#include "app/quality.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "core/log.h"

void osk_quality_snap_res(u32 *w, u32 *h) {
    if (*w == 720 && *h == 408) return;
    if (*w == 640 && *h == 368) return;
    if (*w == 480 && *h == 272) return; /* diagnostics only (not used by a profile) */
    *w = 960;
    *h = 544;
}

void osk_quality_preset(OskQuality *q, OskQualityId id) {
    memset(q, 0, sizeof *q);
    /* m1 = the renderer before T-M3 (app/world/grass/gfx defaults) */
    q->id = OSK_QUALITY_M1;
    snprintf(q->name, sizeof q->name, "m1");
    q->pacing = OSK_QUALITY_PACING_VBLANK;
    q->vblank_interval = 2;
    q->frame_budget_ms = 33.3f;
    q->frame_dt = 1.f / 30.f;
    q->render_w = 960;
    q->render_h = 544;
    q->detail_radius = 2;
    q->terrain_radius = 4;
    q->lod_switch_cells[0] = q->lod_switch_cells[1] = q->lod_switch_cells[2] = 0.f; /* world default {5, 8, 32} */
    q->lod_radius_cells = 0.f;
    q->tree_lod_cells = 16.f;
    q->min_screen_px = 1.f;
    q->grass_radius = 1280.f;
    q->grass_density = 1.f;
    q->grass_max_tris = 12000;
    q->point_lights_max = 4;
    q->mesh_lod_px = 2.0f;
    q->nm_lod_px = 0.f;
    q->at_solid = 2;        /* main default since 21c5a8c (HARDWARE A/B: cost-neutral, normal maps back) */
    q->at_order = 1;
    q->gov_budget_ms = 35.f; /* HARDWARE 2026-12-09: 36 -> approach 75 hitches once T-QUEST3 starts the WIChangeLocation02 scene (NPC + particles at the 33.3 ms edge; actors/blended/particles off each -> 0), 35 -> 3 hitches / 7 routes (9ed5a7d main_gov35). Earlier (7281dc5, fade range on): 38 -> bridge 48 ms (LOD x1 never engaged), 37 -> 8 hitches, 36 -> 5 hitches / 7 routes; was 38 (1533..1556, 8 px / LOD x2) */
    q->gov_base_ms = 7.2f;
    q->gov_max_px = 8.f;
    q->gov_lod_max = 2.f;
    /* T-PARTICLES: fill budget from the HARDWARE calibration (BENCHMARK_RESULTS T-PARTICLES, PREDICTED): ~6 ns per
     * blended effect_f pixel, ~13 ns with a greyscale palette -> 120k px ~ 0.7-1.6 ms at m1 */
    q->ptc_max = 2048;
    q->ptc_emitters = 64;
    q->ptc_radius = 4096.f;
    q->ptc_px = 120000.f;
    q->ptc_birth = 1.f;
    if (id == OSK_QUALITY_M2) {
        q->id = OSK_QUALITY_M2;
        snprintf(q->name, sizeof q->name, "m2");
        q->pacing = OSK_QUALITY_PACING_40;
        q->vblank_interval = 1;
        q->frame_budget_ms = 25.f;
        q->frame_dt = 1.f / 40.f;
        /* native 960x544 (lead/user decision 2026-12-09: lower render resolution is not the speed lever; HARDWARE
         * matrix 5d2bc9a: the scene is vertex-bound, half-res flat only -0.7 ms). res=720x408 stays as an A/B knob. */
        q->terrain_radius = 3;  /* outer full-detail terrain ring -> terrain LOD (HOST: bridge -67k tris, vista -60k) */
        q->lod_switch_cells[0] = 4.f;
        q->lod_switch_cells[1] = 8.f;
        q->lod_switch_cells[2] = 32.f;
        q->mesh_lod_px = 3.0f;
        q->nm_lod_px = 32.f;    /* HARDWARE matrix 5d2bc9a nm_lod_32: -0.16...-0.45 ms */
        q->grass_max_tris = 9000;
        q->gov_budget_ms = 25.f;
        q->gov_base_ms = 7.2f;  /* native resolution: same base as m1 */
        q->ptc_max = 1536;      /* T-PARTICLES: ~0.5-1.0 ms PREDICTED */
        q->ptc_emitters = 48;
        q->ptc_radius = 3584.f;
        q->ptc_px = 80000.f;
        q->ptc_birth = 0.85f;
        q->gov_max_px = 16.f;   /* the governor's ceiling (64 bins x 0.25 px); "31 16 5" HARDWARE candidate */
        q->gov_lod_max = 5.f;
    } else if (id == OSK_QUALITY_M3) {
        q->id = OSK_QUALITY_M3;
        snprintf(q->name, sizeof q->name, "m3");
        q->pacing = OSK_QUALITY_PACING_VBLANK;
        q->vblank_interval = 1;
        q->frame_budget_ms = 16.7f;
        q->frame_dt = 1.f / 60.f;
        /* native 960x544; locked 60 FPS with strictly increased draw distances, full particles, & responsive governor */
        q->detail_radius = 1;   /* 3x3 full-detail drawn cells + 5x5 RAM/GPU structural preload halo (zero mesh-cache eviction) */
        q->terrain_radius = 2;  /* 5x5 full-detail terrain (up from 3x3) */
        q->lod_switch_cells[0] = 1.25f; /* +25%-+40% longer high-detail LOD reach (up from {1.0, 2.2, 5.0}) */
        q->lod_switch_cells[1] = 2.8f;
        q->lod_switch_cells[2] = 7.0f;
        q->lod_radius_cells = 18.0f; /* ~1050 m full Skyrim mountain horizon (2.0x up from 9.0) */
        q->tree_lod_cells = 7.5f;    /* ~440 m distant pine forests (1.67x up from 4.5) */
        q->min_screen_px = 2.4f;     /* draws smaller/farther objects (down from 3.0 px) */
        q->grass_radius = 768.f;     /* +20% grass reach (up from 640 u) */
        q->grass_max_tris = 3000;    /* +25% grass density cap (up from 2400) */
        q->point_lights_max = 2;     /* framewide cap; per-draw light_sets give up to 4 lights indoors */
        q->mesh_lod_px = 2.0f;  /* crisp near/mid geometry; >120px hero/trees protected <=2.2px in gfx_submit.c */
        q->nm_lod_px = 384.f;   /* 1.33x farther outdoor normal maps (down from 512 px); 48 px inside interiors */
        q->gov_budget_ms = 14.0f;
        q->ptc_max = 2048;      /* full m1 particle pool (up from 280): eliminates particles.pool_full */
        q->ptc_emitters = 64;   /* full m1 emitter cap (up from 18): eliminates particles.emitters_full */
        q->ptc_radius = 3200.f; /* +25% particle draw distance (up from 2560 u) */
        q->ptc_px = 11500.f;    /* 60 FPS Alduin firestorm fill budget (keeps all 64 emitters active without overdraw hitches) */
        q->ptc_birth = 0.85f;   /* +21% particle birth rate (up from 0.70) */
        q->gov_base_ms = 5.6f;
        q->gov_max_px = 44.f;   /* 22% gentler worst-case culling (down from 56 px); closed loop keeps cull=0 when on time */
        q->gov_lod_max = 5.5f;  /* 22% sharper worst-case mesh LOD (down from x7.0) */
    }
}

static int parse_res(const char *v, u32 *w, u32 *h) {
    unsigned a = 0, b = 0;
    if (sscanf(v, "%ux%u", &a, &b) != 2) return 0;
    *w = a;
    *h = b;
    osk_quality_snap_res(w, h);
    return 1;
}

static int apply_kv(OskQuality *q, const char *k, const char *v) {
    f32 f = (f32)strtod(v, NULL);
    u32 u = (u32)strtoul(v, NULL, 0);
    if (!strcmp(k, "res")) return parse_res(v, &q->render_w, &q->render_h);
    if (!strcmp(k, "vblank")) { q->vblank_interval = u; q->pacing = OSK_QUALITY_PACING_VBLANK; return 1; }
    if (!strcmp(k, "pacing")) { q->pacing = !strcmp(v, "40") ? OSK_QUALITY_PACING_40 : OSK_QUALITY_PACING_VBLANK; return 1; }
    if (!strcmp(k, "budget")) { q->frame_budget_ms = f; return 1; }
    if (!strcmp(k, "dt")) { q->frame_dt = f > 0.f && f <= 0.1f ? f : q->frame_dt; return 1; }
    if (!strcmp(k, "detail")) { q->detail_radius = u; return 1; }
    if (!strcmp(k, "terrain")) { q->terrain_radius = u; return 1; }
    if (!strcmp(k, "lod")) {
        f32 a[4] = {0, 0, 0, 0};
        int n = sscanf(v, "%f,%f,%f,%f", &a[0], &a[1], &a[2], &a[3]);
        if (n < 3) return 0;
        for (int i = 0; i < 3; i++) q->lod_switch_cells[i] = a[i];
        if (n == 4) q->lod_radius_cells = a[3];
        return 1;
    }
    if (!strcmp(k, "treelod")) { q->tree_lod_cells = f; return 1; }
    if (!strcmp(k, "minpx")) { q->min_screen_px = f; return 1; }
    if (!strcmp(k, "grass")) { q->grass_radius = f; return 1; }
    if (!strcmp(k, "grass_density")) { q->grass_density = f; return 1; }
    if (!strcmp(k, "grass_tris")) { q->grass_max_tris = u; return 1; }
    if (!strcmp(k, "pl")) { q->point_lights_max = u > 4 ? 4 : u; return 1; }
    if (!strcmp(k, "meshlod")) { q->mesh_lod_px = f; return 1; }
    if (!strcmp(k, "nmlod")) { q->nm_lod_px = f; return 1; }
    if (!strcmp(k, "atsolid")) { q->at_solid = u > 2 ? 2 : u; return 1; }
    if (!strcmp(k, "atorder")) { q->at_order = u != 0; return 1; }
    if (!strcmp(k, "gov")) { q->gov_budget_ms = f; return 1; }
    if (!strcmp(k, "gov_base")) { q->gov_base_ms = f; return 1; }
    if (!strcmp(k, "gov_px")) { q->gov_max_px = f; return 1; }
    if (!strcmp(k, "gov_lod")) { q->gov_lod_max = f; return 1; }
    if (!strcmp(k, "ptc_max")) { q->ptc_max = u; return 1; }
    if (!strcmp(k, "ptc_emitters")) { q->ptc_emitters = u; return 1; }
    if (!strcmp(k, "ptc_radius")) { q->ptc_radius = f; return 1; }
    if (!strcmp(k, "ptc_px")) { q->ptc_px = f; return 1; }
    if (!strcmp(k, "ptc_birth")) { q->ptc_birth = f; return 1; }
    return 0;
}

int osk_quality_parse(OskQuality *q, const char *text) {
    char buf[512];
    snprintf(buf, sizeof buf, "%s", text ? text : "");
    char *tok[32];
    int nt = 0;
    /* whitespace / ';' separate tokens; key=value tokens may contain commas (lod=4,8,32) */
    for (char *p = strtok(buf, " \t\r\n;"); p && nt < 32; p = strtok(NULL, " \t\r\n;")) tok[nt++] = p;
    int known = 1;
    int first_kv = 0;
    if (nt > 0 && !strchr(tok[0], '=')) {
        char n[16];
        snprintf(n, sizeof n, "%s", tok[0]);
        for (char *c = n; *c; c++) *c = (char)tolower((unsigned char)*c);
        if (!strcmp(n, "m1")) osk_quality_preset(q, OSK_QUALITY_M1);
        else if (!strcmp(n, "m2")) osk_quality_preset(q, OSK_QUALITY_M2);
        else if (!strcmp(n, "m3")) osk_quality_preset(q, OSK_QUALITY_M3);
        else {
            OSK_LOGW("quality: unknown profile '%s', using m1", tok[0]);
            osk_quality_preset(q, OSK_QUALITY_M1);
            known = 0;
        }
        first_kv = 1;
    } else {
        osk_quality_preset(q, OSK_QUALITY_M1);
    }
    int overrides = 0;
    for (int i = first_kv; i < nt; i++) {
        char *eq = strchr(tok[i], '=');
        if (!eq) { OSK_LOGW("quality: '%s' ignored (expected key=value)", tok[i]); continue; }
        *eq = 0;
        if (apply_kv(q, tok[i], eq + 1)) overrides++;
        else OSK_LOGW("quality: unknown or bad key '%s'", tok[i]);
    }
    if (overrides) {
        size_t l = strlen(q->name);
        if (l + 1 < sizeof q->name) q->name[l] = '+', q->name[l + 1] = 0;
    }
    return known;
}

void osk_quality_log(const OskQuality *q, const char *source) {
    OSK_LOGI("quality: profile %s (%s): %s, budget %.1f ms, dt %.4f, render %ux%u, detail %u terrain %u, LOD switch "
             "%.1f %.1f %.1f radius %.1f, tree LOD %.0f cells, min %.1f px, grass r %.0f x%.2f cap %u, point lights %u, "
             "mesh LOD %.1f px, NM LOD %.0f px, at_solid %u at_order %u, governor %.1f ms (base %.1f, <= %.1f px, LOD x%.2f)",
             q->name, source ? source : "default",
             q->pacing == OSK_QUALITY_PACING_40 ? "40 fps (2/1 vblank)" : (q->vblank_interval == 1 ? "vblank 1" : "vblank 2"),
             (double)q->frame_budget_ms, (double)q->frame_dt, (unsigned)q->render_w, (unsigned)q->render_h,
             (unsigned)q->detail_radius, (unsigned)q->terrain_radius, (double)q->lod_switch_cells[0],
             (double)q->lod_switch_cells[1], (double)q->lod_switch_cells[2], (double)q->lod_radius_cells,
             (double)q->tree_lod_cells, (double)q->min_screen_px, (double)q->grass_radius, (double)q->grass_density,
             (unsigned)q->grass_max_tris, (unsigned)q->point_lights_max, (double)q->mesh_lod_px, (double)q->nm_lod_px,
             (unsigned)q->at_solid, (unsigned)q->at_order, (double)q->gov_budget_ms, (double)q->gov_base_ms,
             (double)q->gov_max_px, (double)q->gov_lod_max);
    OSK_LOGI("quality: particles max %u, emitters %u, radius %.0f, fill %.0f px, birth x%.2f", (unsigned)q->ptc_max,
             (unsigned)q->ptc_emitters, (double)q->ptc_radius, (double)q->ptc_px, (double)q->ptc_birth);
}
