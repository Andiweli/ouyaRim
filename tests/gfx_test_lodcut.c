/* Host test: T-LODHOLE per-cell cut of object LOD blocks.
 * 1. The fragment mask decode (inc_common.cg osk_lod_cut_hidden, C mirror osk_lodcut_hidden_ref in gfx_drawblock.h)
 *    gives exactly the mask bit for every one of the 65536 masks x 16 cells, at cell centres and near cell edges, also
 *    when exp2 is rounded a few ulps either way (the USSE exp2 need not be exact).
 * 2. Outside the block footprint a fragment takes the nearest edge cell.
 * 3. The vertex rows (osk_drawblock_lodcut_rows) map a quantised position to ((W (S q + B)).xy - origin) / cell. */
#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include "common/draw.h"
#include "gfx/gfx_drawblock.h"
#include <osk/world.h>

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

static f32 exp2_exact(f32 x) { return exp2f(x); }
static f32 exp2_lo(f32 x) { return nextafterf(nextafterf(nextafterf(exp2f(x), 0.0f), 0.0f), 0.0f); }
static f32 exp2_hi(f32 x) { return nextafterf(nextafterf(nextafterf(exp2f(x), 4.0f), 4.0f), 4.0f); }

static void mask_rows(u32 mask, f32 rows[4]) { /* as world.c lod_emit */
    for (u32 r = 0; r < 4; r++) rows[r] = (f32)((mask >> (r * 4u)) & 0xFu);
}

int main(void) {
    f32 (*const fns[3])(f32) = {exp2_exact, exp2_lo, exp2_hi};
    static const f32 offs[3] = {0.5f, 0.001f, 0.999f}; /* centre, just inside the low / high edge */
    u32 bad = 0;
    for (u32 mask = 0; mask < 65536u; mask++) {
        f32 rows[4];
        mask_rows(mask, rows);
        for (u32 cell = 0; cell < 16u; cell++) {
            const int want = (int)((mask >> cell) & 1u);
            const f32 cx = (f32)(cell & 3u), cy = (f32)(cell >> 2);
            for (int f = 0; f < 3; f++)
                for (int o = 0; o < 3; o++) {
                    int got = osk_lodcut_hidden_ref(cx + offs[o], cy + offs[(o + 1) % 3], rows, fns[f]) > 0.25f;
                    if (got != want && bad++ < 8) printf("mask %04x cell %u exp2 %d off %d: got %d want %d\n", mask, cell, f, o, got, want);
                }
        }
    }
    CHECK(bad == 0);

    { /* outside the footprint: nearest edge cell */
        f32 rows[4];
        mask_rows(1u << 0 | 1u << 15, rows); /* cells (0,0) and (3,3) hidden */
        CHECK(osk_lodcut_hidden_ref(-0.4f, -2.0f, rows, exp2_exact) > 0.25f);   /* SW of the block -> (0,0) */
        CHECK(osk_lodcut_hidden_ref(4.7f, 5.0f, rows, exp2_exact) > 0.25f);     /* NE -> (3,3) */
        CHECK(osk_lodcut_hidden_ref(4.7f, -1.0f, rows, exp2_exact) < 0.25f);    /* SE -> (3,0) visible */
        CHECK(osk_lodcut_hidden_ref(-3.0f, 3.5f, rows, exp2_exact) < 0.25f);    /* NW -> (0,3) visible */
    }

    { /* vertex rows: identity world (.bto vertices are world space) and a translated/rotated one */
        const f32 S[3] = {1.048f, 1.0514f, 0.349f}, B[3] = {-33000.5f, -41000.25f, 2000.0f};
        const f32 origin[2] = {-8.0f * OSK_CELL_SIZE, -12.0f * OSK_CELL_SIZE};
        const f32 c = 0.70710678f;
        const f32 W[12] = {c, -c, 0, 1234.0f, c, c, 0, -567.0f, 0, 0, 1, 10.0f};
        const f32 *ws[2] = {NULL, W};
        f32 maxe = 0.0f;
        for (int w = 0; w < 2; w++) {
            f32 out[8];
            osk_drawblock_lodcut_rows(out, ws[w], S, B, origin, 1.0f / OSK_CELL_SIZE);
            for (int k = 0; k < 200; k++) {
                const f32 q[3] = {(f32)(k * 331 % 32767 - 16000), (f32)(k * 977 % 32767 - 16000), (f32)(k * 13 % 4000)};
                f32 p[3], wp[2];
                for (int a = 0; a < 3; a++) p[a] = S[a] * q[a] + B[a];
                for (int r = 0; r < 2; r++) {
                    const f32 *row = ws[w] ? ws[w] + r * 4 : (r == 0 ? (const f32[4]){1, 0, 0, 0} : (const f32[4]){0, 1, 0, 0});
                    wp[r] = row[0] * p[0] + row[1] * p[1] + row[2] * p[2] + row[3];
                    f32 want = (wp[r] - origin[r]) / OSK_CELL_SIZE;
                    f32 got = out[r * 4] * q[0] + out[r * 4 + 1] * q[1] + out[r * 4 + 2] * q[2] + out[r * 4 + 3];
                    f32 e = fabsf(got - want);
                    if (e > maxe) maxe = e;
                }
            }
        }
        printf("lodcut rows: max |error| %.2e cells (%.3f units)\n", (double)maxe, (double)(maxe * OSK_CELL_SIZE));
        CHECK(maxe < 1e-3f); /* < 4 units at the cell edges */
    }

    { /* the draw item stays 32 B on the Vita (4-byte pointers): lod_cut shares the bones slot */
        CHECK(offsetof(OskDrawItem, lod_cut) == offsetof(OskDrawItem, bones));
        CHECK(sizeof(OskLodCut) == 32);
    }
    printf("%s\n", fails ? "FAILED" : "OK");
    return fails ? 1 : 0;
}
