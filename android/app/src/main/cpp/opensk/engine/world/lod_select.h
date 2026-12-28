/* Distant LOD block selection (T-L1): the quadtree over Skyrim's .btr/.bto blocks (levels 4/8/16/32, OskWorldLodEntry),
 * header-only and free of world state so the host unit test (tests/world_lod_select_test.c) checks exactly what
 * engine/world/world.c runs.
 *
 * One quadtree drives both kinds (terrain .btr and objects .bto are generated per level as a matched pair, so objects
 * never stand on terrain of another level). A block of level L > 4 is split into its 4 children when
 *   - its nearest xy distance to the camera is below switch_cells[L8/L16/L32] (cells), or
 *   - it intersects the near rect (the loaded cell set: cells whose real terrain / refs may be drawn) — so whatever the
 *     switch distances, no block coarser than L4 ever overlaps loaded cells; L4 blocks there are hidden per cell
 *     residency by the caller (world.c lod_block_cover: terrain when fully replaced, objects per covered cell, T-LODHOLE;
 *     with lod_align_terrain the region is whole L4 blocks),
 * unless that would open a hole: when the block has terrain (has(level, x, y, 0)) every child must have terrain too,
 * otherwise the block is drawn whole (blocks outside the converter's per-level margin are missing).
 * Every leaf is reported through emit() exactly once, so the leaves tile the root block without gaps or overlaps. */
#ifndef OSK_WORLD_LOD_SELECT_H
#define OSK_WORLD_LOD_SELECT_H

#include <math.h>
#include <osk/types.h>

typedef struct OskLodSelect {
    f32 cam_x, cam_y;          /* camera position in cells (world units / OSK_CELL_SIZE) */
    f32 switch_cells[3];       /* split L8 / L16 / L32 blocks closer than this (cells, nearest xy distance) */
    f32 obj_radius_cells;      /* > 0: emit L16 object LOD (.bto, kind 1) under unsplit L32 terrain up to this distance */
    s32 near_x0, near_y0, near_x1, near_y1; /* inclusive loaded-cell rect; empty when near_x0 > near_x1 */
    int (*has)(void *user, u32 level, s32 x, s32 y, u32 kind); /* block exists in the world index (NULL: all exist) */
    int (*split_ready)(void *user, u32 level, s32 x, s32 y, f32 dist_cells); /* optional: 1 when children ready (NULL: always 1) */
    void (*emit)(void *user, u32 level, s32 x, s32 y, f32 dist_cells);
    void (*emit_obj)(void *user, u32 level, s32 x, s32 y, f32 dist_cells); /* optional: kind-1-only emit for decoupled L16 .bto */
    void *user;
} OskLodSelect;

/* Nearest xy distance (cells) from the camera to the square block [x, x+level) x [y, y+level). */
static inline f32 osk_lod_block_dist(f32 cam_x, f32 cam_y, s32 x, s32 y, u32 level) {
    f32 x0 = (f32)x, y0 = (f32)y, x1 = x0 + (f32)level, y1 = y0 + (f32)level;
    f32 dx = cam_x < x0 ? x0 - cam_x : cam_x > x1 ? cam_x - x1 : 0.0f;
    f32 dy = cam_y < y0 ? y0 - cam_y : cam_y > y1 ? cam_y - y1 : 0.0f;
    return sqrtf(dx * dx + dy * dy);
}

static inline int osk_lod_block_in_near(const OskLodSelect *s, s32 x, s32 y, u32 level) {
    return s->near_x0 <= s->near_x1 && s->near_y0 <= s->near_y1 && x <= s->near_x1 && x + (s32)level - 1 >= s->near_x0 &&
           y <= s->near_y1 && y + (s32)level - 1 >= s->near_y0;
}

static inline int osk_lod_has(const OskLodSelect *s, u32 level, s32 x, s32 y, u32 kind) {
    return s->has ? s->has(s->user, level, x, y, kind) : 1;
}

/* 1 when block (level, x, y) is replaced by its 4 children. */
static inline int osk_lod_should_split(const OskLodSelect *s, u32 level, s32 x, s32 y, f32 dist_cells) {
    if (level <= 4) return 0;
    u32 si = level == 8 ? 0u : level == 16 ? 1u : 2u;
    if (!(dist_cells < s->switch_cells[si]) && !osk_lod_block_in_near(s, x, y, level)) return 0;
    if (osk_lod_has(s, level, x, y, 0)) { /* never split terrain into a hole */
        s32 h = (s32)level / 2;
        for (u32 c = 0; c < 4; c++)
            if (!osk_lod_has(s, level / 2, x + (c & 1u ? h : 0), y + (c & 2u ? h : 0), 0)) return 0;
    }
    if (s->split_ready && !s->split_ready(s->user, level, x, y, dist_cells)) return 0;
    return 1;
}

static inline void osk_lod_select_block(const OskLodSelect *s, u32 level, s32 x, s32 y) {
    f32 d = osk_lod_block_dist(s->cam_x, s->cam_y, x, y, level);
    if (osk_lod_should_split(s, level, x, y, d)) {
        s32 h = (s32)level / 2;
        osk_lod_select_block(s, level / 2, x, y);
        osk_lod_select_block(s, level / 2, x + h, y);
        osk_lod_select_block(s, level / 2, x, y + h);
        osk_lod_select_block(s, level / 2, x + h, y + h);
        return;
    }
    s->emit(s->user, level, x, y, d);
    /* Decoupled distant object LOD: Skyrim ships .bto up to L16 only (0 L32 .bto). When an L32 block stays unsplit
     * (cheap L32 .btr terrain), emit its L16 .bto quadrants within obj_radius_cells so mountains/castles stay visible. */
    if (level == 32u && s->obj_radius_cells > 0.0f && s->emit_obj && !osk_lod_has(s, 32u, x, y, 1u)) {
        for (u32 c = 0; c < 4u; c++) {
            s32 cx = x + (c & 1u ? 16 : 0), cy = y + (c & 2u ? 16 : 0);
            if (!osk_lod_has(s, 16u, cx, cy, 1u)) continue;
            f32 cd = osk_lod_block_dist(s->cam_x, s->cam_y, cx, cy, 16u);
            if (cd < s->obj_radius_cells) s->emit_obj(s->user, 16u, cx, cy, cd);
        }
    }
}

/* ---------------------------------------------------------------- horizon culler bounds (world.c horiz_build /
 * w_horizon_occluded). The elevation of a height dz seen over an xy rect at distances [d_near, d_far] from the camera is
 * dz / d: for dz >= 0 it is largest at d_near, for dz < 0 (a valley floor, a downhill target) largest at d_far. The ridge
 * must be UNDER-estimated (a floor) and the target OVER-estimated (its top) so nothing visible is ever culled. */

/* Nearest and farthest xy distance from the camera (origin) to the rect [x0, x1] x [y0, y1] (camera-relative). */
static inline void osk_rect_dist_range(f32 x0, f32 y0, f32 x1, f32 y1, f32 *d_near, f32 *d_far) {
    const f32 nx = x0 > 0.0f ? x0 : (x1 < 0.0f ? -x1 : 0.0f);
    const f32 ny = y0 > 0.0f ? y0 : (y1 < 0.0f ? -y1 : 0.0f);
    const f32 fx = fabsf(x0) > fabsf(x1) ? fabsf(x0) : fabsf(x1);
    const f32 fy = fabsf(y0) > fabsf(y1) ? fabsf(y0) : fabsf(y1);
    *d_near = sqrtf(nx * nx + ny * ny);
    *d_far = sqrtf(fx * fx + fy * fy);
}

/* Lowest elevation (dz / d) over [d_near, d_far]: the ridge floor a terrain tile stamps. */
static inline f32 osk_horiz_elev_floor(f32 dz, f32 d_near, f32 d_far) {
    const f32 d = dz >= 0.0f ? d_far : (d_near > 1.0f ? d_near : 1.0f);
    return dz / d;
}

/* Highest elevation (dz / d) over [d_near, d_far]: the top a culled target may reach. */
static inline f32 osk_horiz_elev_top(f32 dz, f32 d_near, f32 d_far) {
    const f32 d = dz >= 0.0f ? (d_near > 1.0f ? d_near : 1.0f) : d_far;
    return dz / d;
}

/* ---------------------------------------------------------------- per-object fade range (T-FADERANGE, world.c)
 * Skyrim (clean-room 00472d50 + 00c6b620 + 00c6ba40): far = 2048 (N - 1) - r, N = uGridsToLoad 5 (OSK_FADE_GRID; not the
 * smaller square drawn here, which made mountains go out in front of the camera, their distant ones hidden), capped at
 * fLODBoundRadiusMult 10 * r; near = fLODFadeOutPercent 0.6 * far; the range setter floors near at 500 and, when it does,
 * raises far below 1000 to 1000. The fade score is 1 before
 * near and falls linearly to 0 at far, on the distance d / M (M = fLODFadeOutMult*, here folded into k = fade_range *
 * mult): a visible ref leaves below score 0.3 (near + 0.7 (far - near)) and an invisible one enters above 0.7
 * (near + 0.3 (far - near)). hyst in (0, 1] keeps the older single-threshold band: enter = hyst * exit. */
typedef struct OskFadeRange {
    f32 exit;  /* drawn refs leave beyond this distance */
    f32 enter; /* refs out of range come back inside this distance */
} OskFadeRange;

/* What has a distant version (flag 0x8000 of the STAT: every mountain, cliff, iceberg and big building; or of the REFR,
 * distant != 0) never goes out of range in Skyrim: it only fades in (00c6c980, fade type 6). Everything larger than half
 * the grid does have one, but a few. */
#define OSK_FADE_GRID 8192.0f
#define OSK_FADE_NEVER 1e9f

static inline OskFadeRange osk_fade_range(f32 radius, f32 grid, int distant, f32 k, f32 hyst) {
    if (distant || radius > 0.5f * OSK_FADE_GRID) {
        const OskFadeRange always = {OSK_FADE_NEVER, OSK_FADE_NEVER};
        return always;
    }
    f32 far = grid - radius;
    if (radius > 0.0f && far > 10.0f * radius) far = 10.0f * radius;
    f32 near = 0.6f * far;
    if (near < 500.0f) {
        near = 500.0f;
        if (far < 1000.0f) far = 1000.0f;
    }
    OskFadeRange fr;
    fr.exit = k * (near + 0.7f * (far - near));
    fr.enter = hyst > 0.0f && hyst <= 1.0f ? hyst * fr.exit : k * (near + 0.3f * (far - near));
    return fr;
}

/* Fade clocks (Skyrim's linear fade scalar: + min(dt / time, 0.1) per update, 1.0 = 65536 ticks): the per-update step,
 * and the fade-in stamp a ramp starting at `progress` (0..65536) gets — 31 bits so it never reads as RANGE_FO_BIT /
 * RANGE_OUT, and >= 2 so it never reads as "not judged" (0) or "fully in" (1). */
static inline u32 osk_fade_clock_step(f32 dt, f32 time) {
    const f32 k = dt / time;
    return (u32)((k < 0.1f ? (k > 0.0f ? k : 0.0f) : 0.1f) * 65536.0f + 0.5f);
}
static inline u32 osk_fade_in_stamp(u32 clock, u32 progress) {
    const u32 st = (clock - progress) & 0x7FFFFFFFu;
    return st < 2u ? 2u : st;
}
/* Ticks since the stamp; a stamp ahead of the clock (clamped up to 2 right after boot) reads as 0, not as ~2^31. */
static inline u32 osk_fade_in_progress(u32 clock, u32 stamp) {
    const u32 p = (clock - stamp) & 0x7FFFFFFFu;
    return p >= 0x40000000u ? 0u : p;
}

#endif
