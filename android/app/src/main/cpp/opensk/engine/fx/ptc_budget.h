/* The particle fill budget follows the GPU's headroom (quality ptc_px .. ptc_px_max).
 *
 * Skyrim draws every particle. m3's fixed budget (ptc_px 11500 estimated pixels, set for Alduin's firestorm over Helgen)
 * thinned the smoke of an inn's fire pit to nothing and shrank its flames to 45 % even where the frame had time to spare
 * (HARDWARE, the Sleeping Giant: 16.7 ms frames, none late). Here the budget rises while finished frames reach the display
 * on time and falls back at once when one arrives late, the signal the frame-cost governor uses (gfx_governor.h
 * osk_gov_feedback, OskGfxExtraStats.flip_late_us). A scene that is already late (the firestorm, a fill-bound hall) keeps
 * the floor, as before.
 *
 * Rise: x OSK_PTC_UP a frame, never above `ceil`. Late: x OSK_PTC_DOWN at once, `ceil` drops to OSK_PTC_CEIL of the level
 * that was late (so the next rise settles below it), then OSK_PTC_HOLD frames without a rise; `ceil` climbs back by
 * x OSK_PTC_CEIL_UP a frame. The particle system smooths each material's share over ~0.5 s (particles.c MatMesh.scale),
 * so a fire grows and shrinks, never jumps. Header-only: the app and tests/fx_test_ptc_budget.c use the same code. */
#ifndef OSK_FX_PTC_BUDGET_H
#define OSK_FX_PTC_BUDGET_H

#include <osk/types.h>

#define OSK_PTC_LATE_US 1200  /* as the governor's auto_late_ms */
#define OSK_PTC_EARLY_US 600  /* rise only while frames arrive well before this */
#define OSK_PTC_UP 1.03f      /* ~2 s from 11.5k to 120k px at 60 fps */
#define OSK_PTC_DOWN 0.7f
#define OSK_PTC_CEIL 0.85f
#define OSK_PTC_CEIL_UP 1.0002f /* +1.2 % a second: back at the level that was late after ~14 s */
#define OSK_PTC_HOLD 90u

typedef struct OskPtcBudget {
    f32 floor, cap; /* quality ptc_px, ptc_px_max */
    f32 px, ceil;
    u32 hold;
} OskPtcBudget;

static inline void osk_ptc_budget_init(OskPtcBudget *b, f32 floor, f32 cap) {
    b->floor = floor;
    b->cap = cap > floor ? cap : floor;
    b->px = floor;
    b->ceil = b->cap;
    b->hold = 0;
}

/* late_us: the worst arrival of a finished frame after a vblank since the last frame (< 0: no flip seen). Returns the
 * fill budget for this frame. */
static inline f32 osk_ptc_budget_update(OskPtcBudget *b, s32 late_us) {
    if (b->cap <= b->floor || late_us < 0) return b->px;
    if (late_us > OSK_PTC_LATE_US) {
        f32 c = b->px * OSK_PTC_CEIL;
        b->ceil = c > b->floor ? c : b->floor;
        f32 p = b->px * OSK_PTC_DOWN;
        b->px = p > b->floor ? p : b->floor;
        b->hold = OSK_PTC_HOLD;
        return b->px;
    }
    f32 c = b->ceil * OSK_PTC_CEIL_UP;
    b->ceil = c < b->cap ? c : b->cap;
    if (b->hold) {
        b->hold--;
    } else if (late_us < OSK_PTC_EARLY_US) {
        f32 p = b->px * OSK_PTC_UP;
        if (p > b->ceil) p = b->ceil;
        if (p > b->px) b->px = p;
    }
    return b->px;
}

#endif
