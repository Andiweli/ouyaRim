/* The renderer's part of a quality profile (Vita main, gxmcheck). */
#ifndef OSK_APP_QUALITY_GFX_H
#define OSK_APP_QUALITY_GFX_H

#include "app/quality.h"
#include "gfx/gfx.h"

static inline void osk_quality_gfx(const OskQuality *q, OskGfxConfig *gc) {
    gc->vblank_interval = q->vblank_interval;
    gc->pacing = q->pacing == OSK_QUALITY_PACING_40 ? OSK_GFX_PACING_40 : OSK_GFX_PACING_VBLANK;
    gc->render_w = q->render_w;
    gc->render_h = q->render_h;
    gc->mesh_lod_px = q->mesh_lod_px;
    gc->nm_lod_px = q->nm_lod_px;
    gc->lodblk_px = q->lodblk_px;
    gc->at_solid = q->at_solid + 1u; /* OskGfxConfig: mode + 1 (0 = engine default) */
    gc->at_order = q->at_order + 1u;
    gc->gov_budget_ms = q->gov_budget_ms > 0.f ? q->gov_budget_ms : -1.f;
    gc->gov_base_ms = q->gov_base_ms;
    gc->gov_auto_ms = q->gov_auto_ms;
    gc->gov_max_px = q->gov_max_px;
    gc->gov_lod_max = q->gov_lod_max;
}

#endif
