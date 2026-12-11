/* Dynamic Skyrim-style Macro Sun-Visibility Map (world_sunmap.h). */
#include "world/world_sunmap.h"

#include <math.h>
#include <string.h>

#define N OSK_SUNMAP_SIZE
#define STEP OSK_SUNMAP_STEP
#define SNAP (STEP * 8.0f) /* 2048 units = 0.5 cell: prevents heightfield shimmering while walking */
#define ROWS_PER_FRAME 16u

static struct {
    int init;
    int valid;
    int height_dirty;
    f32 ox, oy;          /* world origin of texel (0,0) */
    f32 sun[3];          /* sun direction currently baked */
    f32 strength;        /* 0..1 */
    u32 row_cursor;      /* next row to raymarch in amortized sweep */
    u32 generation;
    OskSunMapHeightFn height_fn;
    void *height_user;
    f32 h_terr[N * N];   /* terrain elevation */
    f32 h_canopy[N * N]; /* max(terrain, static building/wall/rock canopy top) */
    u8 vis[N * N];       /* 0..255 sun visibility */
} SM;

/* 24 accelerating raymarch steps in texels starting at 2.5 texels (640 u..33,280 u) so local terrain
 * bumps right next to roads/houses never falsely self-shadow; near shadows cover 0..2300 u cleanly. */
static const f32 k_steps[24] = {
    2.5f,  3.5f,  4.5f,  6.0f,  7.5f,  9.5f,  11.5f, 14.0f,
    17.0f, 20.5f, 24.5f, 29.0f, 34.0f, 40.0f, 46.5f, 54.0f,
    62.0f, 71.0f, 81.0f, 92.0f, 104.0f, 117.0f, 130.0f, 144.0f,
};

void osk_sunmap_init(void) {
    memset(&SM, 0, sizeof SM);
    memset(SM.vis, 255, sizeof SM.vis);
    SM.init = 1;
    SM.height_dirty = 1;
    SM.generation = 1;
}

void osk_sunmap_shutdown(void) {
    memset(&SM, 0, sizeof SM);
}

void osk_sunmap_reset(void) {
    if (!SM.init) osk_sunmap_init();
    SM.valid = 0;
    SM.height_dirty = 1;
    SM.row_cursor = 0;
    SM.strength = 0.0f;
    memset(SM.vis, 255, sizeof SM.vis);
    SM.generation++;
}

void osk_sunmap_set_height_fn(OskSunMapHeightFn fn, void *user) {
    SM.height_fn = fn;
    SM.height_user = user;
    SM.height_dirty = 1;
}

void osk_sunmap_mark_dirty(void) {
    SM.height_dirty = 1;
}

static void rebuild_heights(void) {
    /* 1. Fill coarse terrain + loaded building/wall/rock canopy from engine/world. */
    w_sunmap_fill_heights(SM.ox, SM.oy, STEP, N, SM.h_terr, SM.h_canopy);

    /* 2. Refine near-camera terrain texels using exact collision terrain height when available. */
    if (SM.height_fn) {
        const u32 c0 = N / 4u;
        const u32 c1 = (N * 3u) / 4u;
        for (u32 y = c0; y < c1; y++) {
            const f32 wy = SM.oy + ((f32)y + 0.5f) * STEP;
            for (u32 x = c0; x < c1; x++) {
                const f32 wx = SM.ox + ((f32)x + 0.5f) * STEP;
                f32 z = 0.0f;
                if (SM.height_fn(SM.height_user, wx, wy, &z)) {
                    const u32 idx = y * N + x;
                    SM.h_terr[idx] = z;
                    if (SM.h_canopy[idx] < z) SM.h_canopy[idx] = z;
                }
            }
        }
    }
    SM.height_dirty = 0;
}

static void march_rows(u32 y0, u32 count, const f32 sun_dir[3]) {
    const f32 sx = sun_dir[0], sy = sun_dir[1], sz = sun_dir[2];
    const f32 hlen = sqrtf(sx * sx + sy * sy);
    if (sz <= 0.03f) {
        for (u32 y = y0; y < y0 + count && y < N; y++)
            memset(SM.vis + y * N, 0, N);
        return;
    }
    if (hlen < 0.02f) {
        /* Sun nearly straight overhead: only tall overhangs/canopies shade the ground. */
        for (u32 y = y0; y < y0 + count && y < N; y++) {
            for (u32 x = 0; x < N; x++) {
                const u32 idx = y * N + x;
                const f32 diff = SM.h_canopy[idx] - SM.h_terr[idx];
                f32 v = diff > 160.0f ? 0.35f : 1.0f;
                SM.vis[idx] = (u8)(v * 255.0f + 0.5f);
            }
        }
        return;
    }
    const f32 dx = sx / hlen;
    const f32 dy = sy / hlen;
    const f32 slope = sz / hlen; /* rise per horizontal world unit */
    const f32 slope_step = slope * STEP;

    for (u32 y = y0; y < y0 + count && y < N; y++) {
        const f32 fy = (f32)y + 0.5f;
        u8 *out_row = SM.vis + y * N;
        for (u32 x = 0; x < N; x++) {
            const u32 idx0 = y * N + x;
            const f32 z0 = SM.h_terr[idx0] + 128.0f; /* above local ground ripples so only true hills/ridges occlude */
            const f32 fx = (f32)x + 0.5f;
            f32 vis = 1.0f;

            for (u32 s = 0; s < 24u; s++) {
                const f32 t = k_steps[s];
                const f32 tx = fx + dx * t;
                const f32 ty = fy + dy * t;
                if (tx < 0.0f || ty < 0.0f || tx >= (f32)N || ty >= (f32)N) break;
                const u32 ix = (u32)tx;
                const u32 iy = (u32)ty;
                const f32 z_occ = SM.h_canopy[iy * N + ix];
                const f32 z_ray = z0 + t * slope_step;
                const f32 diff = z_ray - z_occ;
                const f32 penumbra = t * (STEP * 0.065f) + 96.0f;
                if (diff < penumbra) {
                    f32 sv = 0.5f + diff / (2.0f * penumbra);
                    if (sv < 0.0f) sv = 0.0f;
                    if (sv < vis) {
                        vis = sv;
                        if (vis <= 0.02f) {
                            vis = 0.0f;
                            break;
                        }
                    }
                }
            }
            /* Keep realistic sky-scatter bounce floor inside macro mountain valleys (matches Skyrim atmosphere). */
            const f32 final_vis = 0.25f + 0.75f * vis;
            out_row[x] = (u8)(final_vis * 255.0f + 0.5f);
        }
    }
}

void osk_sunmap_update(const f32 cam_pos[3], const f32 sun_dir[3], int interior) {
    if (!SM.init) osk_sunmap_init();
    if (interior || !sun_dir || sun_dir[2] <= 0.03f) {
        if (SM.strength > 0.0f) {
            SM.strength = 0.0f;
            SM.generation++;
        }
        return;
    }

    /* Smooth strength ramp at sunrise/sunset (sun_dir.z in [0.03, 0.14]). */
    f32 str = (sun_dir[2] - 0.03f) * (1.0f / 0.11f);
    if (str < 0.0f) str = 0.0f;
    if (str > 1.0f) str = 1.0f;
    SM.strength = str;

    const f32 want_ox = floorf(cam_pos[0] / SNAP) * SNAP - OSK_SUNMAP_SPAN * 0.5f;
    const f32 want_oy = floorf(cam_pos[1] / SNAP) * SNAP - OSK_SUNMAP_SPAN * 0.5f;
    const int moved = !SM.valid || fabsf(want_ox - SM.ox) > 1.0f || fabsf(want_oy - SM.oy) > 1.0f;

    const f32 sdot = SM.valid ? (SM.sun[0] * sun_dir[0] + SM.sun[1] * sun_dir[1] + SM.sun[2] * sun_dir[2]) : -1.0f;
    const int sun_jumped = !SM.valid || sdot < 0.996f; /* > ~5 deg jump (wait / time-skip / boot) */

    if (moved) {
        SM.ox = want_ox;
        SM.oy = want_oy;
        SM.height_dirty = 1;
    }
    if (SM.height_dirty) {
        rebuild_heights();
        SM.row_cursor = 0;
    }

    if (moved || sun_jumped) {
        /* Immediate full refresh on boot, teleport, cell-window recenter, or big time-skip. */
        memcpy(SM.sun, sun_dir, sizeof SM.sun);
        march_rows(0, N, SM.sun);
        SM.row_cursor = 0;
        SM.valid = 1;
        SM.generation++;
        return;
    }

    /* Amortized sweep: update 16 rows per frame when sun drifts or sweep is in progress. */
    const int sun_drifted = sdot < 0.99995f; /* ~0.6 deg */
    if (SM.row_cursor == 0 && !sun_drifted) return;

    if (SM.row_cursor == 0) memcpy(SM.sun, sun_dir, sizeof SM.sun);
    march_rows(SM.row_cursor, ROWS_PER_FRAME, SM.sun);
    SM.row_cursor += ROWS_PER_FRAME;
    if (SM.row_cursor >= N) SM.row_cursor = 0;
    SM.generation++;
}

void osk_sunmap_get_view(OskSunMapView *out) {
    if (!out) return;
    if (!SM.init) osk_sunmap_init();
    out->pixels = SM.vis;
    out->width = N;
    out->height = N;
    out->origin_x = SM.ox;
    out->origin_y = SM.oy;
    out->world_span = OSK_SUNMAP_SPAN;
    out->strength = SM.valid ? SM.strength : 0.0f;
    out->generation = SM.generation;
}

f32 osk_sunmap_sample(f32 wx, f32 wy) {
    if (!SM.init || !SM.valid || SM.strength <= 0.001f) return 1.0f;
    const f32 fx = (wx - SM.ox) * (1.0f / STEP) - 0.5f;
    const f32 fy = (wy - SM.oy) * (1.0f / STEP) - 0.5f;
    if (fx < 0.0f || fy < 0.0f || fx >= (f32)(N - 1u) || fy >= (f32)(N - 1u)) return 1.0f;
    const u32 x0 = (u32)fx, y0 = (u32)fy;
    const f32 tx = fx - (f32)x0, ty = fy - (f32)y0;
    const f32 v00 = (f32)SM.vis[y0 * N + x0];
    const f32 v10 = (f32)SM.vis[y0 * N + x0 + 1u];
    const f32 v01 = (f32)SM.vis[(y0 + 1u) * N + x0];
    const f32 v11 = (f32)SM.vis[(y0 + 1u) * N + x0 + 1u];
    const f32 vx0 = v00 + (v10 - v00) * tx;
    const f32 vx1 = v01 + (v11 - v01) * tx;
    const f32 v = (vx0 + (vx1 - vx0) * ty) * (1.0f / 255.0f);
    return 1.0f + (v - 1.0f) * SM.strength;
}
