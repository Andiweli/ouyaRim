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
    printf("lod_select: %u cases, %u leaves (%u L4, %u kept whole over missing terrain), invariants hold\n", cases, leaves,
           l4_near, g_kept_whole);
    return 0;
}
