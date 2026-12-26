/* Software occlusion buffer (T-O1). See occlusion.h for the exactness argument. */
#include "world/occlusion.h"

#include <math.h>
#include <string.h>

#define TILE 8
#define TILES_W ((OSK_OCC_MAX_W + TILE - 1) / TILE)
#define TILES_H ((OSK_OCC_MAX_H + TILE - 1) / TILE)

static struct {
    u32 w, h, tw, th;
    f32 vp[16];
    f32 cam[3];
    f32 near_w;
    f32 sx, sy, ox, oy; /* ndc -> buffer: X = x_ndc * sx + ox, Y = y_ndc * sy + oy (sy < 0: y down) */
    OskOccStats st;
    f32 buf[OSK_OCC_MAX_W * OSK_OCC_MAX_H];
    f32 tile_min[TILES_W * TILES_H];
} O = {.w = 128, .h = 72};

void osk_occ_set_resolution(u32 w, u32 h) {
    O.w = w < 8 ? 8 : (w > OSK_OCC_MAX_W ? OSK_OCC_MAX_W : w);
    O.h = h < 8 ? 8 : (h > OSK_OCC_MAX_H ? OSK_OCC_MAX_H : h);
}

void osk_occ_get_resolution(u32 *w, u32 *h) {
    if (w) *w = O.w;
    if (h) *h = O.h;
}

const OskOccStats *osk_occ_stats(void) { return &O.st; }

const f32 *osk_occ_buffer(u32 *w, u32 *h) {
    if (w) *w = O.w;
    if (h) *h = O.h;
    return O.buf;
}

void osk_occ_begin(const f32 view_proj[16], const f32 cam[3], f32 near_w) {
    memcpy(O.vp, view_proj, sizeof O.vp);
    O.cam[0] = cam[0], O.cam[1] = cam[1], O.cam[2] = cam[2];
    O.near_w = near_w > 1e-3f ? near_w : 1e-3f;
    O.tw = (O.w + TILE - 1) / TILE;
    O.th = (O.h + TILE - 1) / TILE;
    O.sx = 0.5f * (f32)O.w;
    O.ox = 0.5f * (f32)O.w;
    O.sy = -0.5f * (f32)O.h;
    O.oy = 0.5f * (f32)O.h;
    memset(&O.st, 0, sizeof O.st);
    memset(O.buf, 0, sizeof(f32) * O.w * O.h);
}

static void compose(f32 m[16], const f32 *world) { /* m = VP * [world; 0 0 0 1] */
    if (!world) {
        memcpy(m, O.vp, sizeof(f32) * 16);
        return;
    }
    for (int r = 0; r < 4; r++) {
        const f32 *v = O.vp + r * 4;
        for (int c = 0; c < 4; c++)
            m[r * 4 + c] = v[0] * world[c] + v[1] * world[4 + c] + v[2] * world[8 + c] + (c == 3 ? v[3] : 0.f);
    }
}

/* clip-space corners (x, y, w) of box mn..mx under m: corner k has x from bit 0, y bit 1, z bit 2 */
static void corners(const f32 m[16], const f32 mn[3], const f32 mx[3], f32 c[8][3]) {
    f32 base[3], ax[3][3];
    static const int rows[3] = {0, 1, 3};
    for (int i = 0; i < 3; i++) {
        const f32 *row = m + rows[i] * 4;
        base[i] = row[0] * mn[0] + row[1] * mn[1] + row[2] * mn[2] + row[3];
        ax[0][i] = row[0] * (mx[0] - mn[0]);
        ax[1][i] = row[1] * (mx[1] - mn[1]);
        ax[2][i] = row[2] * (mx[2] - mn[2]);
    }
    for (int k = 0; k < 8; k++)
        for (int i = 0; i < 3; i++)
            c[k][i] = base[i] + ((k & 1) ? ax[0][i] : 0.f) + ((k & 2) ? ax[1][i] : 0.f) + ((k & 4) ? ax[2][i] : 0.f);
}

/* camera in the object space of world (general 3x3 inverse); 0 when singular */
static int cam_object(const f32 *w, f32 out[3]) {
    if (!w) {
        out[0] = O.cam[0], out[1] = O.cam[1], out[2] = O.cam[2];
        return 1;
    }
    f32 a = w[0], b = w[1], c = w[2], d = w[4], e = w[5], f = w[6], g = w[8], h = w[9], i = w[10];
    f32 A = e * i - f * h, B = -(d * i - f * g), C = d * h - e * g;
    f32 det = a * A + b * B + c * C;
    if (det == 0.f) return 0;
    f32 inv = 1.0f / det;
    f32 p[3] = {O.cam[0] - w[3], O.cam[1] - w[7], O.cam[2] - w[11]};
    out[0] = (A * p[0] + (-(b * i - c * h)) * p[1] + (b * f - c * e) * p[2]) * inv;
    out[1] = (B * p[0] + (a * i - c * g) * p[1] + (-(a * f - c * d)) * p[2]) * inv;
    out[2] = (C * p[0] + (-(a * h - b * g)) * p[1] + (a * e - b * d) * p[2]) * inv;
    return 1;
}

/* Corner indices of the 6 faces (any 3 non-collinear corners give the plane): -x, +x, -y, +y, -z, +z */
static const u8 k_face[6][3] = {{0, 2, 4}, {1, 3, 5}, {0, 1, 4}, {2, 3, 6}, {0, 1, 2}, {4, 5, 6}};

int osk_occ_add_box(const f32 *world, const f32 mn[3], const f32 mx[3]) {
    O.st.boxes_in++;
    f32 m[16], c[8][3];
    compose(m, world);
    corners(m, mn, mx, c);
    for (int k = 0; k < 8; k++)
        if (c[k][2] < O.near_w) { O.st.boxes_near++; return 0; }
    f32 co[3];
    if (!cam_object(world, co)) return 0;
    int front[6] = {co[0] < mn[0], co[0] > mx[0], co[1] < mn[1], co[1] > mx[1], co[2] < mn[2], co[2] > mx[2]};
    if (!(front[0] | front[1] | front[2] | front[3] | front[4] | front[5])) { O.st.boxes_inside++; return 0; }
    /* projected corners */
    f32 X[8], Y[8], I[8];
    for (int k = 0; k < 8; k++) {
        f32 iw = 1.0f / c[k][2];
        X[k] = c[k][0] * iw * O.sx + O.ox;
        Y[k] = c[k][1] * iw * O.sy + O.oy;
        I[k] = iw;
    }
    /* front-face 1/w planes: iw = pa * X + pb * Y + pc (double precision fit through 3 corners) */
    f32 pa[3], pb[3], pc[3];
    int np = 0;
    for (int f = 0; f < 6; f++) {
        if (!front[f]) continue;
        const u8 *q = k_face[f];
        double x0 = X[q[0]], y0 = Y[q[0]], x1 = X[q[1]], y1 = Y[q[1]], x2 = X[q[2]], y2 = Y[q[2]];
        double det = (x1 - x0) * (y2 - y0) - (x2 - x0) * (y1 - y0);
        if (det == 0.0) return 0; /* a strictly front face never projects to a line; refuse rather than guess */
        double d1 = (double)I[q[1]] - I[q[0]], d2 = (double)I[q[2]] - I[q[0]];
        double a = (d1 * (y2 - y0) - d2 * (y1 - y0)) / det;
        double b = (d2 * (x1 - x0) - d1 * (x2 - x0)) / det;
        pa[np] = (f32)a;
        pb[np] = (f32)b;
        pc[np] = (f32)((double)I[q[0]] - a * x0 - b * y0);
        np++;
    }
    /* silhouette = convex hull of the 8 projected corners (monotone chain) */
    int ord[8];
    for (int k = 0; k < 8; k++) ord[k] = k;
    for (int i = 1; i < 8; i++) { /* insertion sort by X, then Y */
        int v = ord[i], j = i - 1;
        while (j >= 0 && (X[ord[j]] > X[v] || (X[ord[j]] == X[v] && Y[ord[j]] > Y[v]))) { ord[j + 1] = ord[j]; j--; }
        ord[j + 1] = v;
    }
    int hull[17], nh = 0;
#define CROSS(o, a, b) ((X[a] - X[o]) * (Y[b] - Y[o]) - (Y[a] - Y[o]) * (X[b] - X[o]))
    for (int i = 0; i < 8; i++) {
        while (nh >= 2 && CROSS(hull[nh - 2], hull[nh - 1], ord[i]) <= 0.f) nh--;
        hull[nh++] = ord[i];
    }
    for (int i = 6, lo = nh + 1; i >= 0; i--) {
        while (nh >= lo && CROSS(hull[nh - 2], hull[nh - 1], ord[i]) <= 0.f) nh--;
        hull[nh++] = ord[i];
    }
#undef CROSS
    nh--; /* the last point repeats the first */
    if (nh < 3) return 0;
    /* edges: inside when ea * X + eb * Y + ec >= 0 */
    f32 ea[16], eb[16], ec[16];
    f32 minx = 3.4e38f, maxx = -3.4e38f, miny = 3.4e38f, maxy = -3.4e38f;
    for (int i = 0; i < nh; i++) {
        int p = hull[i], q = hull[(i + 1) % nh];
        ea[i] = -(Y[q] - Y[p]);
        eb[i] = X[q] - X[p];
        ec[i] = -(ea[i] * X[p] + eb[i] * Y[p]);
        minx = X[p] < minx ? X[p] : minx;
        maxx = X[p] > maxx ? X[p] : maxx;
        miny = Y[p] < miny ? Y[p] : miny;
        maxy = Y[p] > maxy ? Y[p] : maxy;
    }
    /* candidate pixels: squares [x, x+1] x [y, y+1] inside the hull's bounding box */
    s32 py0 = (s32)ceilf(miny), py1 = (s32)floorf(maxy) - 1;
    s32 px0 = (s32)ceilf(minx), px1 = (s32)floorf(maxx) - 1;
    if (py0 < 0) py0 = 0;
    if (px0 < 0) px0 = 0;
    if (py1 > (s32)O.h - 1) py1 = (s32)O.h - 1;
    if (px1 > (s32)O.w - 1) px1 = (s32)O.w - 1;
    if (py0 > py1 || px0 > px1) return 0;
    O.st.boxes_raster++;
    for (s32 py = py0; py <= py1; py++) {
        f32 y = (f32)py;
        /* x range where all 4 corners of the square satisfy every edge: the worst corner is
         * X = x + (a < 0), Y = y + (b < 0) */
        f32 lo = (f32)px0, hi = (f32)px1;
        int empty = 0;
        for (int e = 0; e < nh; e++) {
            f32 a = ea[e], b = eb[e];
            f32 k = b * (y + (b < 0.f ? 1.f : 0.f)) + ec[e] + (a < 0.f ? a : 0.f);
            if (a > 0.f) { f32 t = -k / a; if (t > lo) lo = t; }
            else if (a < 0.f) { f32 t = -k / a; if (t < hi) hi = t; }
            else if (k < 0.f) { empty = 1; break; }
        }
        if (empty || lo > hi) continue;
        s32 xa = (s32)ceilf(lo), xb = (s32)floorf(hi);
        if (xa < px0) xa = px0;
        if (xb > px1) xb = px1;
        if (xa > xb) continue;
        /* per plane: value at the minimising corner of the first square, then + a per pixel */
        f32 v0[3];
        for (int p = 0; p < np; p++)
            v0[p] = pa[p] * ((f32)xa + (pa[p] < 0.f ? 1.f : 0.f)) + pb[p] * (y + (pb[p] < 0.f ? 1.f : 0.f)) + pc[p];
        f32 *row = O.buf + (u32)py * O.w;
        for (s32 px = xa; px <= xb; px++) {
            f32 v = v0[0];
            for (int p = 1; p < np; p++) v = v0[p] < v ? v0[p] : v;
            if (v > row[px]) row[px] = v;
            for (int p = 0; p < np; p++) v0[p] += pa[p];
        }
        O.st.pixels_written += (u32)(xb - xa + 1);
    }
    return 1;
}

void osk_occ_finish(void) {
    for (u32 ty = 0; ty < O.th; ty++)
        for (u32 tx = 0; tx < O.tw; tx++) {
            u32 x0 = tx * TILE, y0 = ty * TILE, x1 = x0 + TILE, y1 = y0 + TILE;
            if (x1 > O.w) x1 = O.w;
            if (y1 > O.h) y1 = O.h;
            f32 mn = 3.4e38f;
            for (u32 y = y0; y < y1; y++) {
                const f32 *row = O.buf + y * O.w;
                for (u32 x = x0; x < x1; x++) mn = row[x] < mn ? row[x] : mn;
            }
            O.tile_min[ty * O.tw + tx] = mn;
        }
}

int osk_occ_test_obb(const f32 *world, const f32 mn[3], const f32 mx[3]) {
    O.st.tests++;
    f32 m[16], c[8][3];
    compose(m, world);
    corners(m, mn, mx, c);
    f32 minx = 3.4e38f, maxx = -3.4e38f, miny = 3.4e38f, maxy = -3.4e38f, maxi = 0.f;
    for (int k = 0; k < 8; k++) {
        f32 w = c[k][2];
        if (w < O.near_w) { O.st.near_visible++; return 0; }
        f32 iw = 1.0f / w;
        f32 x = c[k][0] * iw * O.sx + O.ox, y = c[k][1] * iw * O.sy + O.oy;
        minx = x < minx ? x : minx;
        maxx = x > maxx ? x : maxx;
        miny = y < miny ? y : miny;
        maxy = y > maxy ? y : maxy;
        maxi = iw > maxi ? iw : maxi;
    }
    /* every pixel whose square touches [minx, maxx] x [miny, maxy] */
    f32 fx0 = floorf(minx), fx1 = floorf(maxx), fy0 = floorf(miny), fy1 = floorf(maxy);
    if (fx1 < 0.f || fy1 < 0.f || fx0 > (f32)(O.w - 1) || fy0 > (f32)(O.h - 1)) return 0; /* off-screen: frustum's job */
    s32 x0 = fx0 < 0.f ? 0 : (s32)fx0, y0 = fy0 < 0.f ? 0 : (s32)fy0;
    s32 x1 = fx1 > (f32)(O.w - 1) ? (s32)O.w - 1 : (s32)fx1, y1 = fy1 > (f32)(O.h - 1) ? (s32)O.h - 1 : (s32)fy1;
    /* tile level: every overlapped tile entirely nearer -> hidden */
    u32 tx0 = (u32)x0 / TILE, tx1 = (u32)x1 / TILE, ty0 = (u32)y0 / TILE, ty1 = (u32)y1 / TILE;
    int all = 1;
    for (u32 ty = ty0; ty <= ty1 && all; ty++)
        for (u32 tx = tx0; tx <= tx1; tx++)
            if (!(O.tile_min[ty * O.tw + tx] > maxi)) { all = 0; break; }
    if (all) {
        O.st.hiz_accepts++;
        O.st.hidden++;
        return 1;
    }
    for (s32 y = y0; y <= y1; y++) {
        const f32 *row = O.buf + (u32)y * O.w;
        for (s32 x = x0; x <= x1; x++)
            if (!(row[x] > maxi)) return 0;
    }
    O.st.hidden++;
    return 1;
}
