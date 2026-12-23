/* The eye adaptation's measurement (gfx/gfx_luma.h). */
#include "gfx/gfx_luma.h"
#include <math.h>
#include <stdio.h>

static int fails;
#define CHECK(x) do { if (!(x)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #x); fails++; } } while (0)

/* A grey grade: picture = k * scene + pivot part, as finish_grade's at contrast 1.2. */
static void grade(f32 g[3][4], f32 k) {
    memset(g, 0, 12 * sizeof(f32));
    for (int i = 0; i < 3; i++) g[i][i] = 1.2f * k, g[i][3] = -0.05f;
}

/* A picture that is the same all over. */
static void flat(OskLumaRead *q, u32 f, f32 shown) {
    q->frame = f, q->phase = f & 3u, q->lit = 1;
    shown = shown < 0 ? 0 : shown > 1 ? 1 : shown;
    for (u32 k = 0; k < OSK_LUMA_POINTS; k++) { /* the levels in between, spread */
        const u32 l = (u32)(shown * 255.0f + ((f32)((k * 7u) % 32u) + 0.5f) / 32.0f);
        q->lum[k] = (u8)(l < 255u ? l : 255u), q->white[k] = l > 250u ? 255 : 0, q->black[k] = l < 2u ? 255 : 0;
    }
}
/* Looking `pitch` radians up, to the north. */
static OskLumaView look(f32 pitch) {
    const OskLumaView v = {{1, 0, 0}, {0, -sinf(pitch), cosf(pitch)}, {0, -cosf(pitch), -sinf(pitch)}, 0.8f, 0.45f, {0, 0, 0}};
    return v;
}

/* One frame: drawn with exposure k; measured two frames later. */
static f32 frame(OskLumaMeter *m, u32 f, f32 k, const f32 *scene, f32 black) {
    static f32 ks[4], bs[4];
    f32 g[3][4];
    const f32 none[4] = {0, 0, 0, 0};
    grade(g, k);
    const OskLumaView v = look(0);
    osk_luma_note(m, f, (const f32(*)[4])g, &v);
    osk_luma_cover(m, f, none, black);
    ks[f & 3u] = k, bs[f & 3u] = black;
    if (f >= 2 && osk_luma_known(m, f - 2)) {
        const f32 shown = (1.2f * ks[(f - 2) & 3u] * scene[f - 2] - 0.05f) * (1.0f - bs[(f - 2) & 3u]);
        OskLumaRead q;
        flat(&q, f - 2, shown);
        osk_luma_add(m, &q);
    }
    return osk_luma_scene(m, &v, NULL);
}

int main(void) {
    static f32 scene[400];
    /* a still scene under a moving exposure and a fade: one and the same luma throughout */
    OskLumaMeter m;
    memset(&m, 0, sizeof m);
    for (int i = 0; i < 400; i++) scene[i] = 0.3f;
    CHECK(osk_luma_scene(&m, NULL, NULL) < 0);
    for (u32 f = 0; f < 200; f++) {
        const f32 L = frame(&m, f, 1.0f + 0.35f * sinf(0.2f * (f32)f), scene, f > 100 && f < 140 ? 0.02f * (f32)(f - 100) : 0.0f);
        if (f >= 2) CHECK(fabsf(L - 0.3f) < 1e-3f);
    }
    /* the light doubles from one frame to the next: it is there with the first picture that shows it, never past the new value, and stays */
    memset(&m, 0, sizeof m);
    for (int i = 0; i < 400; i++) scene[i] = i < 50 ? 0.2f : 0.4f;
    f32 last = 0.2f;
    for (u32 f = 0; f < 100; f++) {
        const f32 L = frame(&m, f, f < 53 ? 1.0f : 1.3f, scene, 0);
        if (f < 2) continue;
        CHECK(L >= last - 1e-3f && L < 0.401f);
        last = L;
        if (f > 53) CHECK(fabsf(L - 0.4f) < 1e-3f);
    }
    /* a slow change is averaged over the four quarters: no jump */
    memset(&m, 0, sizeof m);
    for (int i = 0; i < 400; i++) scene[i] = 0.3f + 0.0005f * (f32)i;
    last = 0.3f;
    for (u32 f = 0; f < 200; f++) {
        const f32 L = frame(&m, f, 1.0f, scene, 0);
        if (f > 2) CHECK(L >= last - 1e-3f && L - last < 0.0025f);
        if (f >= 2) last = L;
    }
    /* one nobody knows and one behind a fade do not count */
    CHECK(osk_luma_known(&m, 199) && !osk_luma_known(&m, 5));
    f32 g[3][4];
    const f32 none[4] = {0, 0, 0, 0};
    grade(g, 1);
    const OskLumaView v0 = look(0);
    osk_luma_note(&m, 200, (const f32(*)[4])g, &v0);
    osk_luma_cover(&m, 200, none, 0.95f);
    CHECK(!osk_luma_known(&m, 200));
    /* a dark room (nine tenths at 0.05, a tenth at 0.9: mean 0.135) while a word wall turns the contrast to 3 and the light to
     * 0.6 about the measured light itself: the pivot must come back to the room's, not climb until everything is black */
    memset(&m, 0, sizeof m);
    f32 pivot = 0.6f, ps[4] = {0};
    for (u32 f = 0; f < 600; f++) {
        memset(g, 0, sizeof g);
        for (int i = 0; i < 3; i++) g[i][i] = 1.8f, g[i][3] = -2.0f * pivot;
        osk_luma_note(&m, f, (const f32(*)[4])g, &v0);
        osk_luma_cover(&m, f, none, 0);
        ps[f & 3u] = pivot;
        if (f < 2 || !osk_luma_known(&m, f - 2)) continue;
        const f32 off = -2.0f * ps[(f - 2) & 3u];
        f32 lo = 1.8f * 0.05f + off, hi = 1.8f * 0.9f + off;
        lo = lo < 0 ? 0 : lo, hi = hi < 0 ? 0 : hi > 1 ? 1 : hi;
        OskLumaRead q;
        flat(&q, f - 2, 0.5f);
        for (u32 k = 0; k < OSK_LUMA_POINTS; k++) {
            const f32 l = k % 10u ? lo : hi;
            q.lum[k] = (u8)(l * 255.0f + 0.5f), q.white[k] = l > 0.98f ? 255 : 0, q.black[k] = l <= 0 ? 255 : 0;
        }
        osk_luma_add(&m, &q);
        pivot += (osk_luma_scene(&m, &v0, NULL) - pivot) * 0.1f;
    }
    CHECK(pivot > 0.05f && pivot < 0.25f);
    /* a word wall as one walks up to it: a wall of 0.3 over a floor of 0.5 to 1.4 (mean 0.56), first plainly graded, then at that
     * contrast, with the tonemap's 0.7: the pivot stays by the scene's light and the brighter half of the floor stays in sight */
    memset(&m, 0, sizeof m);
    pivot = 0.56f;
    f32 lit = 0;
    f32 ks[4] = {0};
    for (u32 f = 0; f < 600; f++) {
        const f32 t = f < 60 ? 0.0f : 1.0f, c = 1.0f + 2.0f * t, k = c * (1.0f - 0.4f * t) * 0.7f;
        OskLumaView v = v0;
        v.pos[1] = f < 60 ? 0.0f : 300.0f; /* the directions seen from afar say little up here */
        memset(g, 0, sizeof g);
        for (int i = 0; i < 3; i++) g[i][i] = k, g[i][3] = (1.0f - c) * pivot;
        osk_luma_note(&m, f, (const f32(*)[4])g, &v);
        osk_luma_cover(&m, f, none, 0);
        ps[f & 3u] = g[0][3], ks[f & 3u] = k;
        if (f < 2 || !osk_luma_known(&m, f - 2)) continue;
        OskLumaRead q;
        flat(&q, f - 2, 0.5f);
        lit = 0;
        for (u32 n = 0; n < OSK_LUMA_POINTS; n++) { /* from afar the floor is where the wall will be */
            const u32 at = f < 62 ? OSK_LUMA_POINTS - 1u - n : n;
            const f32 x = at < OSK_LUMA_POINTS * 6u / 10u + 20u ? 0.3f : 0.5f + 0.9f * (f32)((at * 11u) % 32u) / 32.0f;
            const f32 l = ks[(f - 2) & 3u] * x + ps[(f - 2) & 3u], o = l < 0 ? 0 : l > 1 ? 1 : l;
            q.lum[n] = (u8)(o * 255.0f + 0.5f), q.white[n] = o > 0.98f ? 255 : 0, q.black[n] = o <= 0 ? 255 : 0;
            lit += o > 0.02f;
        }
        osk_luma_add(&m, &q);
        pivot += (osk_luma_scene(&m, &v, NULL) - pivot) * 0.1f;
    }
    printf("wall: pivot %.3f, lit %.0f of %u\n", (double)pivot, (double)lit, OSK_LUMA_POINTS);
    CHECK(pivot > 0.35f && pivot < 0.65f && lit > 0.15f * (f32)OSK_LUMA_POINTS);
    /* From the ground (0.1) up to a sky of 0.7 and back, each picture measured six frames late, with the exposure following as in
     * env.c. The first time up nothing is known; from then on the light is there with the first frame of a turn, and it stays the
     * sky's own while the picture is white all over. */
    memset(&m, 0, sizeof m);
    f32 fast = 0, slow = 0, ls[OSK_LUMA_RING] = {0};
    f32 gs[OSK_LUMA_RING][2] = {{0}};
    for (u32 f = 0; f < 480; f++) {
        const u32 leg = f / 80u, t = f % 80u;
        const f32 L = leg & 1u ? 0.7f : 0.1f;
        const OskLumaView v = look(leg & 1u ? 1.2f : -1.2f);
        if (f >= 6 && osk_luma_known(&m, f - 6)) {
            OskLumaRead q;
            const u32 o = (f - 6) & 7u;
            flat(&q, f - 6, gs[o][0] * ls[o] + gs[o][1]);
            osk_luma_add(&m, &q);
        }
        const f32 got = osk_luma_scene(&m, &v, NULL);
        if (f >= 6 && leg >= 2) CHECK(fabsf(got - L) < 0.03f + (t < 8 ? 0.03f : 0.0f));
        if (got >= 0.0f) {
            if (slow <= 0.0f) fast = slow = got;
            fast += (got - fast) * 0.2f, slow += (got - slow) * 0.048f;
        }
        const f32 k = slow > 0.0f ? fast / slow : 1.0f;
        memset(g, 0, sizeof g);
        for (int i = 0; i < 3; i++) g[i][i] = 1.2f * k, g[i][3] = -0.2f * slow;
        gs[f & 7u][0] = 1.2f * k, gs[f & 7u][1] = -0.2f * slow, ls[f & 7u] = L;
        osk_luma_note(&m, f, (const f32(*)[4])g, &v);
        osk_luma_cover(&m, f, none, 0);
    }
    /* another place: nothing of it is taken along */
    OskLumaView away = look(1.2f);
    away.pos[0] = 50000.0f;
    CHECK(fabsf(osk_luma_scene(&m, &away, NULL) - osk_luma_scene(&m, NULL, NULL)) < 1e-6f);
    /* the four quarters together: every point inside the picture, all different, spread evenly */
    static unsigned char hit[544][960];
    u32 left = 0, top = 0;
    for (u32 p = 0; p < OSK_LUMA_PHASES; p++)
        for (u32 j = 0; j < OSK_LUMA_GY; j++)
            for (u32 i = 0; i < OSK_LUMA_GX; i++) {
                u32 x, y;
                osk_luma_point(p, i, j, 960, 544, &x, &y);
                CHECK(x + OSK_LUMA_RUN <= 960 && y < 544);
                CHECK(!hit[y][x]);
                hit[y][x] = 1;
                left += x < 480, top += y < 272;
            }
    CHECK(left == 576 && top == 576);
    if (!fails) printf("luma: ok\n");
    return fails != 0;
}
