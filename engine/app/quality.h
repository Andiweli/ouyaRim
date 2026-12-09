/* T-M3 quality profiles: one place that sets every frame-rate knob (pacing, render resolution, draw distance, LOD,
 * frame-cost governor, grass, point lights, fragment program LOD). Owner: lead (engine/app). Contract: INTERFACES.md
 * "Quality profiles (T-M3)".
 *
 *   m1  30 fps (vblank interval 2), 960x544: exactly the engine defaults, no profile applied (the default)
 *   m2  40 fps on the fixed 60 Hz panel: alternating 2/1-vblank presentation, 25 ms frame budget
 *   m3  60 fps (vblank interval 1), 16.7 ms frame budget, reduced-feature profile
 *
 * Selection: Vita ux0:data/opensk/quality.txt, host (osk-sim) env OSK_QUALITY. Text = a profile name optionally
 * followed by key=value overrides (separated by whitespace, newlines or ';'), e.g. "m3", "m3 res=720x408 pl=4".
 * Keys: see osk_quality_parse (and INTERFACES.md). Unknown names fall back to m1 with a warning.
 *
 * Precedence for every knob: the existing per-knob switch files / env vars (gfx_governor.txt, gfx_mesh_lod_px,
 * lod_switch_cells.txt, OSK_GOVERNOR, OSK_MESH_LOD_PX, OSK_LOD_SWITCH, ...) > the profile > built-in defaults.
 *
 * Header + one C file, no engine dependencies beyond osk/types.h: the Vita main, osk-sim, route.c and app.c consume
 * the struct; gfx and the mock submit only see plain values (OskGfxConfig fields / setters). */
#ifndef OSK_APP_QUALITY_H
#define OSK_APP_QUALITY_H

#include <osk/types.h>

typedef enum OskQualityId { OSK_QUALITY_M1 = 1, OSK_QUALITY_M2 = 2, OSK_QUALITY_M3 = 3 } OskQualityId;

enum {
    OSK_QUALITY_PACING_VBLANK = 0, /* every frame waits `vblank_interval` vblanks (2 = 30 fps, 1 = 60 fps) */
    OSK_QUALITY_PACING_40 = 1      /* alternating 2 / 1 vblank waits: 3 vblanks per 2 frames = 40 fps on 60 Hz */
};

typedef struct OskQuality {
    u32 id;                   /* OskQualityId of the base profile */
    char name[48];            /* "m1" / "m2" / "m3", "+" appended when key=value overrides were applied */
    /* pacing */
    u32 pacing;               /* OSK_QUALITY_PACING_* */
    u32 vblank_interval;      /* PACING_VBLANK: vblanks per frame */
    f32 frame_budget_ms;      /* 33.3 / 25 / 16.7: route summary "quality" block, frames over budget */
    f32 frame_dt;             /* sim step of fixed-dt benchmark routes and osk-sim (1/30, 1/40, 1/60) */
    /* render resolution (the display scaler upscales 720x408 / 640x368 to the panel; UI stays in 960x544 units) */
    u32 render_w, render_h;
    /* world (engine/world OskWorldConfig) */
    u32 detail_radius;        /* cells with refs around the camera (2 = 5x5) */
    u32 terrain_radius;       /* terrain-only ring (4) */
    f32 lod_switch_cells[3];  /* object LOD switch distances; 0 = world default {5, 8, 32} */
    f32 lod_radius_cells;     /* 0 = world default (LOD roots over the converted grid) */
    f32 tree_lod_cells;       /* tree LOD billboard distance (16) */
    f32 min_screen_px;        /* world size culling: projected radius threshold (1.0) */
    /* grass (engine/grass OskGrassConfig) */
    f32 grass_radius;         /* units (1280) */
    f32 grass_density;        /* density_scale multiplier (1) */
    u32 grass_max_tris;       /* per-frame triangle cap (12000) */
    /* lights */
    u32 point_lights_max;     /* frame point lights (<= 4) */
    /* renderer (engine/gfx: OskGfxConfig defaults; switch files still win) */
    f32 mesh_lod_px;          /* per-mesh LOD projected-error threshold (2.0) */
    f32 nm_lod_px;            /* normal-mapped statics below this projected radius use the per-vertex lit twin (0 = off) */
    u32 at_solid;             /* T-ALPHA never-discarding alpha test drawn opaque: 0 off, 1 same image, 2 material program (2) */
    u32 at_order;             /* T-ALPHA alpha-test pass in front-to-back bands (1) */
    /* T-SPIKE frame-cost governor (gfx_governor.h): budget and model base for this profile */
    f32 gov_budget_ms;        /* 34 for m1; <= 0 = off */
    f32 gov_base_ms;          /* model constant (7.2 = the full-resolution, full-shading HARDWARE fit) */
    f32 gov_max_px;           /* cull radius ceiling (12; <= 16) */
    f32 gov_lod_max;          /* per-mesh LOD multiplier ceiling (4) */
    /* T-PARTICLES (engine/fx/particles.h; the switch file particles.txt / OSK_PARTICLES still wins) */
    u32 ptc_max;              /* live particle cap (2048) */
    u32 ptc_emitters;         /* active emitter slots (64) */
    f32 ptc_radius;           /* activation distance, units (4096) */
    f32 ptc_px;               /* estimated blended pixels per frame (120000; 0 = no cap) */
    f32 ptc_birth;            /* birth-rate multiplier (1) */
} OskQuality;

/* Built-in profile `id` (out-of-range = m1). */
void osk_quality_preset(OskQuality *q, OskQualityId id);
/* Parses "<profile> [key=value ...]" into q (starts from the named preset; NULL / empty = m1). Returns 1 when the text
 * named a known profile, 0 when it fell back to m1. Keys: res=WxH vblank=N pacing=40|vblank budget=MS dt=S detail=N
 * terrain=N lod=A,B,C[,R] treelod=CELLS minpx=PX grass=RADIUS grass_density=K grass_tris=N pl=N meshlod=PX nmlod=PX
 * atsolid=N atorder=N gov=BUDGET gov_base=MS gov_px=PX gov_lod=X ptc_max=N ptc_emitters=N ptc_radius=UNITS ptc_px=PX
 * ptc_birth=K. */
int osk_quality_parse(OskQuality *q, const char *text);
/* The supported render sizes: 960x544, 720x408, 640x368 (sceDisplay framebuffer sizes). Anything else -> 960x544. */
void osk_quality_snap_res(u32 *w, u32 *h);
/* One log line with every knob (call once at start). */
void osk_quality_log(const OskQuality *q, const char *source);
/* Short id for logs / route summaries: q->name. */
static inline const char *osk_quality_name(const OskQuality *q) { return q ? q->name : "m1"; }

#endif
