/* T-L1: distant LOD block selection invariants (engine/world/lod_select.h, the exact code engine/world/world.c runs).
 * For random cameras, loaded-cell rects and switch distances (default, the coarser "6 12 32" / "5 8 32" that showed
 * artifacts, degenerate 0 / huge values, random):
 *   1. the emitted leaves tile every root L32 block: each cell is covered by exactly one block (no gap, no overlap);
 *   2. no leaf above L4 overlaps the loaded-cell rect (unless the terrain children are missing, case 4);
 *   3. minimality: every split was required (distance below the switch, or overlapping the loaded rect);
 *   4. with sparse terrain (blocks missing outside a per-level margin, as the converter writes them), a leaf never
 *      lacks terrain where a coarser block had it (no terrain holes). */
#include <string.h>

#include "core_check.h"
#include "world/lod_select.h"

#define SPAN 128 /* cells: roots cover [-SPAN/2, SPAN/2) in x and y (4 x 4 L32 roots) */
#define ORG (SPAN / 2)

typedef struct Leaf { u32 level; s32 x, y; f32 d; } Leaf;

static struct {
    u8 cover[SPAN][SPAN];
    Leaf leaves[SPAN * SPAN];
    u32 n;
    int sparse;            /* 1: terrain blocks exist only within margin[level] cells of the region */
    s32 reg_x0, reg_y0, reg_x1, reg_y1;
} T;
static u32 g_kept_whole; /* leaves kept unsplit only because their terrain children are missing */

static int margin_of(u32 level) { return level == 4 ? 6 : level == 8 ? 14 : level == 16 ? 30 : 1 << 20; }

static int has_cb(void *user, u32 level, s32 x, s32 y, u32 kind) {
    (void)user;
    if (kind != 0 || !T.sparse) return 1;
    s32 m = margin_of(level);
    return !(x + (s32)level - 1 < T.reg_x0 - m || x > T.reg_x1 + m || y + (s32)level - 1 < T.reg_y0 - m || y > T.reg_y1 + m);
}

static void emit_cb(void *user, u32 level, s32 x, s32 y, f32 d) {
    (void)user;
    CHECK(level == 4 || level == 8 || level == 16 || level == 32);
    CHECK((x & (s32)(level - 1)) == 0 && (y & (s32)(level - 1)) == 0); /* aligned to its level */
    CHECK(T.n < SPAN * SPAN);
    T.leaves[T.n++] = (Leaf){level, x, y, d};
    for (s32 yy = y; yy < y + (s32)level; yy++)
        for (s32 xx = x; xx < x + (s32)level; xx++) T.cover[yy + ORG][xx + ORG]++;
}

static int overlaps(s32 x, s32 y, u32 level, s32 x0, s32 y0, s32 x1, s32 y1) {
    return x <= x1 && x + (s32)level - 1 >= x0 && y <= y1 && y + (s32)level - 1 >= y0;
}

static s32 al4(s32 v) { return v & ~3; }

static void run_case(const f32 sw[3], f32 cam_x, f32 cam_y, s32 px, s32 py, int sparse) {
    memset(&T, 0, sizeof T);
    T.sparse = sparse;
    s32 cx = (s32)(cam_x >= 0 ? cam_x : cam_x - 1.0f), cy = (s32)(cam_y >= 0 ? cam_y : cam_y - 1.0f);
    /* region = a 12 x 14 converted grid somewhere around the camera */
    T.reg_x0 = cx - 6, T.reg_y0 = cy - 7, T.reg_x1 = T.reg_x0 + 11, T.reg_y1 = T.reg_y0 + 13;
    OskLodSelect s;
    memset(&s, 0, sizeof s);
    s.cam_x = cam_x, s.cam_y = cam_y;
    memcpy(s.switch_cells, sw, sizeof s.switch_cells);
    /* loaded rect as world.c builds it: aligned terrain keep rect (radius 4 + hysteresis 1) U predicted terrain rect */
    s.near_x0 = al4(cx - 5), s.near_y0 = al4(cy - 5), s.near_x1 = al4(cx + 5) + 3, s.near_y1 = al4(cy + 5) + 3;
    s32 qx0 = al4(px - 4), qy0 = al4(py - 4), qx1 = al4(px + 4) + 3, qy1 = al4(py + 4) + 3;
    if (qx0 < s.near_x0) s.near_x0 = qx0;
    if (qy0 < s.near_y0) s.near_y0 = qy0;
    if (qx1 > s.near_x1) s.near_x1 = qx1;
    if (qy1 > s.near_y1) s.near_y1 = qy1;
    s.has = has_cb;
    s.emit = emit_cb;
    for (s32 by = -ORG; by < ORG; by += 32)
        for (s32 bx = -ORG; bx < ORG; bx += 32) osk_lod_select_block(&s, 32, bx, by);

    /* 1. exact tiling */
    for (int y = 0; y < SPAN; y++)
        for (int x = 0; x < SPAN; x++) CHECK(T.cover[y][x] == 1);
    for (u32 i = 0; i < T.n; i++) {
        const Leaf *l = &T.leaves[i];
        int near = overlaps(l->x, l->y, l->level, s.near_x0, s.near_y0, s.near_x1, s.near_y1);
        int kids_terrain = 1;
        if (l->level > 4) {
            s32 h = (s32)l->level / 2;
            for (u32 c = 0; c < 4; c++)
                kids_terrain &= has_cb(NULL, l->level / 2, l->x + (c & 1u ? h : 0), l->y + (c & 2u ? h : 0), 0);
        }
        int parent_terrain = l->level < 32 && has_cb(NULL, l->level * 2, l->x & ~(s32)(l->level * 2 - 1),
                                                     l->y & ~(s32)(l->level * 2 - 1), 0);
        /* 2. nothing coarser than L4 over loaded cells, unless splitting would open a terrain hole */
        if (l->level > 4 && near) CHECK(has_cb(NULL, l->level, l->x, l->y, 0) && !kids_terrain);
        /* distance rule honoured the same way */
        u32 si = l->level == 8 ? 0u : l->level == 16 ? 1u : 2u;
        if (l->level > 4 && l->d < sw[si]) CHECK(has_cb(NULL, l->level, l->x, l->y, 0) && !kids_terrain);
        if (l->level > 4 && (near || l->d < sw[si])) g_kept_whole++;
        /* 3. minimality: the parent had a reason to split */
        if (l->level < 32) {
            u32 P = l->level * 2;
            s32 pxb = l->x & ~(s32)(P - 1), pyb = l->y & ~(s32)(P - 1);
            f32 pd = osk_lod_block_dist(cam_x, cam_y, pxb, pyb, P);
            u32 psi = P == 8 ? 0u : P == 16 ? 1u : 2u;
            CHECK(pd < sw[psi] || overlaps(pxb, pyb, P, s.near_x0, s.near_y0, s.near_x1, s.near_y1));
        }
        /* 4. no terrain hole below a coarser terrain block */
        if (parent_terrain) CHECK(has_cb(NULL, l->level, l->x, l->y, 0));
    }
}

static int has_tamriel_cb(void *u, u32 level, s32 x, s32 y, u32 kind) {
    (void)u; (void)x; (void)y;
    return !(level == 32u && kind == 1u); /* Tamriel ships .btr up to L32, .bto up to L16 only */
}
static u32 g_decoupled_l16, g_decoupled_other;
static void emit_decoupled_cb(void *u, u32 level, s32 x, s32 y, f32 d) {
    (void)u; (void)x; (void)y; (void)d;
    if (level == 16u) g_decoupled_l16++;
    else g_decoupled_other++;
}

/* Horizon culler bounds: for random rects and heights, the ridge floor never exceeds and the target top never falls below
 * dz / d at any point of the rect (sampled on a grid incl. corners and edges). With the old far-only floor (and
 * near-only top) negative heights broke both. */
static void horizon_bounds(void) {
    u32 seed = 12345u;
    for (int it = 0; it < 2000; it++) {
        seed = seed * 1664525u + 1013904223u;
        f32 x0 = (f32)((s32)(seed >> 8) % 120000 - 60000);
        seed = seed * 1664525u + 1013904223u;
        f32 y0 = (f32)((s32)(seed >> 8) % 120000 - 60000);
        seed = seed * 1664525u + 1013904223u;
        f32 w = 1000.0f + (f32)((seed >> 8) % 16000);
        seed = seed * 1664525u + 1013904223u;
        f32 dz = (f32)((s32)(seed >> 8) % 12000 - 6000);
        f32 x1 = x0 + w, y1 = y0 + w;
        f32 dn, df;
        osk_rect_dist_range(x0, y0, x1, y1, &dn, &df);
        if (dn < 64.0f) continue; /* the camera inside / on the rect: both callers skip it */
        const f32 lo = osk_horiz_elev_floor(dz, dn, df), hi = osk_horiz_elev_top(dz, dn, df);
        for (int sy = 0; sy <= 8; sy++)
            for (int sx = 0; sx <= 8; sx++) {
                f32 px = x0 + w * (f32)sx / 8.0f, py = y0 + w * (f32)sy / 8.0f;
                f32 el = dz / sqrtf(px * px + py * py);
                CHECK(lo <= el + 1e-6f);
                CHECK(hi >= el - 1e-6f);
            }
    }
    /* a valley floor 2000 below, 4..6 cells away: the floor is the near edge's elevation, not the far edge's */
    CHECK(fabsf(osk_horiz_elev_floor(-2000.0f, 16384.0f, 24576.0f) - (-2000.0f / 16384.0f)) < 1e-6f);
    /* a block top 3000 below the camera, 16..24 cells away: its top is the far edge's elevation */
    CHECK(fabsf(osk_horiz_elev_top(-3000.0f, 65536.0f, 98304.0f) - (-3000.0f / 98304.0f)) < 1e-6f);
}

/* Skyrim's fade range (00472d50 + 00c6b620 + 00c6ba40). */
static void fade_range(void) {
    const f32 grid = 2048.0f * 4.0f; /* detail_radius 2: N = 5 */
    /* r = 200: far = 10 r = 2000, near = 1200; exit (score 0.3) = 1200 + 0.7 * 800, enter (0.7) = 1200 + 0.3 * 800 */
    OskFadeRange f = osk_fade_range(200.0f, grid, 0, 5.0f, 0.0f);
    CHECK(fabsf(f.exit - 5.0f * 1760.0f) < 0.01f && fabsf(f.enter - 5.0f * 1440.0f) < 0.01f);
    CHECK(fabsf(f.exit - 5.0f * 0.88f * 2000.0f) < 0.01f && fabsf(f.enter - 5.0f * 0.72f * 2000.0f) < 0.01f);
    /* tiny ref: near floored at 500, far raised to 1000 */
    f = osk_fade_range(20.0f, grid, 0, 1.0f, 0.0f);
    CHECK(fabsf(f.exit - 850.0f) < 0.01f && fabsf(f.enter - 650.0f) < 0.01f);
    /* far 900 (r = 90): near 540 >= 500, far stays */
    f = osk_fade_range(90.0f, grid, 0, 1.0f, 0.0f);
    CHECK(fabsf(f.exit - (540.0f + 0.7f * 360.0f)) < 0.01f);
    /* big ref: the grid caps far at 2048 (N - 1) - r */
    f = osk_fade_range(2000.0f, grid, 0, 1.0f, 0.0f);
    CHECK(fabsf(f.exit - 0.88f * (grid - 2000.0f)) < 0.05f);
    /* what has a distant version never goes: a mountain (r = 4300) stood 4250 units away and was gone with the 3 x 3 cells' grid */
    OskFadeRange capped = osk_fade_range(100.0f, grid, 0, 1.0f, 0.0f), vwd = osk_fade_range(100.0f, grid, 1, 1.0f, 0.0f);
    CHECK(fabsf(capped.exit - 0.88f * 1000.0f) < 0.05f);
    CHECK(vwd.exit >= OSK_FADE_NEVER && vwd.enter >= OSK_FADE_NEVER);
    f = osk_fade_range(4300.0f, OSK_FADE_GRID, 0, 5.0f, 0.0f);
    CHECK(f.exit >= OSK_FADE_NEVER && f.enter >= OSK_FADE_NEVER);
    /* explicit range_hyst override: enter = hyst * exit */
    f = osk_fade_range(200.0f, grid, 0, 5.0f, 0.84f);
    CHECK(fabsf(f.enter - 0.84f * f.exit) < 0.01f);
    for (f32 r = 1.0f; r < 9000.0f; r *= 1.3f) {
        f = osk_fade_range(r, grid, r > 3000.0f, 5.0f, 0.0f);
        CHECK((f.enter < f.exit || f.enter >= OSK_FADE_NEVER) && f.enter > 0.0f);
    }
}

/* Fade-in clock: dt based (1.2 s whatever the frame rate), and a ref coming back while fading out in the first frames
 * after boot (clock still small) gets a valid stamp — the old W.frame + 1 - age underflowed into RANGE_FO_BIT. */
static void fade_in_clock(void) {
    const f32 dts[3] = {1.0f / 60.0f, 1.0f / 30.0f, 1.0f / 20.0f};
    for (int k = 0; k < 3; k++) {
        u32 clock = 0, stamp = osk_fade_in_stamp(clock, 0u), n = 0;
        while (osk_fade_in_progress(clock, stamp) < 65536u && n < 1000u) clock += osk_fade_clock_step(dts[k], 1.2f), n++;
        const f32 t = (f32)n * dts[k];
        CHECK(t > 1.15f && t < 1.25f);
    }
    CHECK(osk_fade_clock_step(1.0f, 1.2f) == 6554u); /* a 1 s hitch moves at most 0.1 */
    for (u32 clock = 0; clock < 70000u; clock += 997u)
        for (u32 vis = 0; vis < 65536u; vis += 4099u) {
            const u32 st = osk_fade_in_stamp(clock, vis);
            CHECK(!(st & 0x80000000u) && st >= 2u);
            const u32 p = osk_fade_in_progress(clock, st);
            CHECK(p + 2u >= vis && p <= vis + 2u); /* resumes at the visibility it had */
        }
}

int main(void) {
    static const f32 fixed[][3] = {{8, 16, 32}, {6, 12, 32}, {5, 8, 32}, {0, 0, 0}, {1, 2, 4}, {100, 100, 100}, {4, 8, 16}, {1.0f, 2.5f, 6.0f}};
    u32 cases = 0, leaves = 0, l4_near = 0;
    for (int it = 0; it < 4000; it++) {
        f32 sw[3];
        if (it < 8 * 200) memcpy(sw, fixed[it % 8], sizeof sw);
        else for (int k = 0; k < 3; k++) sw[k] = rnd_range(0.0f, 40.0f);
        f32 cam_x = rnd_range(-30.0f, 30.0f), cam_y = rnd_range(-30.0f, 30.0f);
        s32 px = (s32)cam_x + (s32)rnd_below(3) - 1, py = (s32)cam_y + (s32)rnd_below(3) - 1; /* prediction offset */
        run_case(sw, cam_x, cam_y, px, py, it & 1);
        cases++;
        leaves += T.n;
        for (u32 i = 0; i < T.n; i++) l4_near += T.leaves[i].level == 4;
    }
    /* sanity: the camera's own neighbourhood ended at L4 */
    memset(&T, 0, sizeof T);
    run_case((const f32[3]){5, 8, 32}, 0.5f, 0.5f, 0, 0, 0);
    int l4_at_cam = 0;
    for (u32 i = 0; i < T.n; i++)
        if (T.leaves[i].level == 4 && overlaps(T.leaves[i].x, T.leaves[i].y, 4, 0, 0, 0, 0)) l4_at_cam = 1;
    CHECK(l4_at_cam);
    CHECK(g_kept_whole > 0); /* the hole-avoidance path was exercised by the sparse cases */
    /* Decoupled L16 object LOD (.bto) under unsplit L32 terrain: emitted only when L32 stays whole & L32 .bto absent */
    {
        static u32 obj_n, obj_l16;
        struct ObjCtx { u32 *n, *l16; } octx = {&obj_n, &obj_l16};
        (void)octx;
        OskLodSelect ds;
        memset(&ds, 0, sizeof ds);
        ds.cam_x = 0.5f; ds.cam_y = 0.5f;
        ds.switch_cells[0] = 1.25f; ds.switch_cells[1] = 2.8f; ds.switch_cells[2] = 7.0f;
        ds.obj_radius_cells = 70.0f;
        ds.near_x0 = -1; ds.near_y0 = -1; ds.near_x1 = 1; ds.near_y1 = 1;
        /* Use static helper callbacks: emulate Tamriel (L32 kind 1 missing, L16 kind 1 present). */
        memset(&T, 0, sizeof T);
        T.sparse = 0;
        ds.has = has_cb;
        ds.emit = emit_cb;
        /* When has_cb returns 1 for L32 kind 1, emit_obj must NOT fire (L32 .bto exists). */
        ds.emit_obj = emit_cb;
        for (s32 by = -64; by < 64; by += 32)
            for (s32 bx = -64; bx < 64; bx += 32) osk_lod_select_block(&ds, 32, bx, by);
        for (int y = 0; y < SPAN; y++)
            for (int x = 0; x < SPAN; x++) CHECK(T.cover[y][x] == 1); /* exact tiling, zero duplicate emissions */
        /* When L32 kind 1 is missing (Tamriel), decoupled L16 .bto fires for unsplit L32 blocks within obj_radius_cells */
        g_decoupled_l16 = g_decoupled_other = 0;
        memset(&T, 0, sizeof T);
        ds.has = has_tamriel_cb;
        ds.emit_obj = emit_decoupled_cb;
        for (s32 by = -64; by < 64; by += 32)
            for (s32 bx = -64; bx < 64; bx += 32) osk_lod_select_block(&ds, 32, bx, by);
        CHECK(g_decoupled_l16 > 0 && g_decoupled_other == 0);
        for (int y = 0; y < SPAN; y++)
            for (int x = 0; x < SPAN; x++) CHECK(T.cover[y][x] == 1); /* terrain tiling stays exact */
    }
    horizon_bounds();
    fade_range();
    fade_in_clock();
    printf("lod_select: %u cases, %u leaves (%u L4, %u kept whole over missing terrain), invariants hold\n", cases, leaves,
           l4_near, g_kept_whole);
    return 0;
}
