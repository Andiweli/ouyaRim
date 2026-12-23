/* The scene's brightness for the eye adaptation (engine/env/env.c), read from the finished pictures on the CPU.
 *
 * Skyrim averages the lit scene before its grade, every frame. Here only the graded picture is in memory, a frame or two old,
 * so each picture is turned back with the grade it was DRAWN with: turning it back with the newest grade made the eye's own
 * change look like a change of the scene (HARDWARE, 13d7176d: the measured light of one and the same picture fell from 386 to
 * 306 of 1000 while the exposure rose), and holding one measurement for four frames moved the exposure in jerks.
 * A quarter of the points is read each frame, at other places than the three frames before; the mean of the last four quarters
 * is the measurement. A still view measures the same luma every time.
 * A point the contrast has pushed to black was anything from 0 up to the light the grade turns to 0. Read as that light, as it
 * was at first, it made dark places too bright: at the word walls' contrast of 3 every black point measured 1.1 times the
 * pivot, so the pivot rose, more points went black, and the picture stayed black (HARDWARE, 26b68d2c). It counts as half, but
 * as no more than the whole scene did while little of it was black: half was still 0.8 of the pivot at a word wall, and with the
 * lit floor on top that held 0.80 where the light was 0.60, the floor black but for specks (HARDWARE, 63eafc51; now 0.64, as dim as the original).
 * Two things a finished picture cannot tell, HARDWARE 7a051574 (the user: "it brightens too much, then goes down"):
 *  - the picture measured is six frames old. A turn from the ground to the sky was shown at the ground's exposure for 0.1 s and
 *    only then began to brighten, where the original measures the very picture it is about to show;
 *  - a pixel at full white hides how bright it is. While the eye's jump had the sky at white the measured light fell from 0.69 to
 *    0.58, came back, and the exposure wobbled with it. The same with black, looking down again.
 * So the light is remembered by the direction it came from (OskLumaMap, some 6 degrees a cell, all around the eye). What the
 * remembered light says about the view being drawn against the one measured is added to the measurement, and a white or
 * black pixel counts as what was last seen there. A view that stands still is the plain measurement.
 * Header-only, no Vita code. Unit test: tests/gfx_test_luma.c. */
#ifndef OSK_GFX_LUMA_H
#define OSK_GFX_LUMA_H

#include <math.h>
#include <string.h>
#include <osk/types.h>

#define OSK_LUMA_GX 32u /* points of one quarter; each is the mean of OSK_LUMA_RUN neighbouring pixels */
#define OSK_LUMA_GY 9u
#define OSK_LUMA_RUN 4u
#define OSK_LUMA_PHASES 4u
#define OSK_LUMA_RING 8u

#define OSK_LUMA_POINTS (OSK_LUMA_GX * OSK_LUMA_GY)
#define OSK_LUMA_MAP 32u    /* cells a side of the octahedral map */
#define OSK_LUMA_BANDS 8u   /* heights over the horizon: what a direction not seen lately is taken for */
#define OSK_LUMA_FAR 2000.0f /* units walked after which a remembered direction is old */
#define OSK_LUMA_NEAR 100.0f /* ... and until which it says what is behind the black */
#define OSK_LUMA_JUMP 1500.0f /* moved this far in one frame: another place, nothing is remembered */
#define OSK_LUMA_WHITE 0.12f /* a white pixel nothing is known about counts as this much above white */

typedef struct OskLumaView { f32 right[3], up[3], back[3], tx, ty, pos[3]; } OskLumaView; /* tx, ty = tan of half the field of view */

/* One quarter as read, of each point: the mean luma as shown, how much of it is white, how much is black (channels weighted
 * like the luma), all 0..255; lit = not black all over. */
typedef struct OskLumaRead { u32 frame, phase, lit; u8 lum[OSK_LUMA_POINTS], white[OSK_LUMA_POINTS], black[OSK_LUMA_POINTS]; } OskLumaRead;

typedef struct OskLumaMeter {
    struct { u32 frame; f32 gain, add, keep, veil; OskLumaView v; u8 set; } g[OSK_LUMA_RING]; /* what each frame was drawn with */
    f32 scene[OSK_LUMA_PHASES], shown[OSK_LUMA_PHASES];
    OskLumaView view[OSK_LUMA_PHASES]; /* what each quarter looked at */
    u32 n; /* quarters read so far */
    f32 walked, pos[3];
    f32 cell[OSK_LUMA_MAP * OSK_LUMA_MAP], cell_at[OSK_LUMA_MAP * OSK_LUMA_MAP]; /* light (< 0: never seen), `walked` when seen */
    u8 guess[OSK_LUMA_MAP * OSK_LUMA_MAP]; /* 1 = only ever seen white: the least it can be */
    f32 band[OSK_LUMA_BANDS];
    f32 clear; /* the scene's light when little of the picture was last black (< 0: not yet) */
    u8 mapped; /* the map is set up */
} OskLumaMeter;

/* view, proj: OskFrameView's (row-major; the rows of view are right, up and back) */
static inline void osk_luma_view(OskLumaView *v, const f32 view[16], const f32 proj[16], const f32 pos[3]) {
    memcpy(v->right, view, 12);
    memcpy(v->up, view + 4, 12);
    memcpy(v->back, view + 8, 12);
    v->tx = proj[0] != 0.0f ? 1.0f / fabsf(proj[0]) : 1.0f;
    v->ty = proj[5] != 0.0f ? 1.0f / fabsf(proj[5]) : 1.0f;
    memcpy(v->pos, pos, 12);
}

/* The map cell and the height band seen at (x, y) of the picture, -1..1 with y up. */
static inline u32 osk_luma_cell(const OskLumaView *v, f32 x, f32 y, u32 *band) {
    f32 d[3];
    x *= v->tx, y *= v->ty;
    for (int i = 0; i < 3; i++) d[i] = v->right[i] * x + v->up[i] * y - v->back[i];
    const f32 k = 1.0f / (fabsf(d[0]) + fabsf(d[1]) + fabsf(d[2]) + 1e-6f), z = d[2] * k;
    f32 a = d[0] * k, b = d[1] * k;
    if (z < 0.0f) { /* the lower half is folded over the corners */
        const f32 fa = (1.0f - fabsf(b)) * (a < 0.0f ? -1.0f : 1.0f), fb = (1.0f - fabsf(a)) * (b < 0.0f ? -1.0f : 1.0f);
        a = fa, b = fb;
    }
    int i = (int)((a * 0.5f + 0.5f) * (f32)OSK_LUMA_MAP), j = (int)((b * 0.5f + 0.5f) * (f32)OSK_LUMA_MAP);
    int h = (int)((z * 0.5f + 0.5f) * (f32)OSK_LUMA_BANDS);
    const int top = (int)OSK_LUMA_MAP - 1;
    i = i < 0 ? 0 : i > top ? top : i, j = j < 0 ? 0 : j > top ? top : j;
    *band = (u32)(h < 0 ? 0 : h >= (int)OSK_LUMA_BANDS ? (int)OSK_LUMA_BANDS - 1 : h);
    return (u32)j * OSK_LUMA_MAP + (u32)i;
}

/* What is remembered of that cell, else of its height, else of the nearest height towards the horizon (< 0: nothing). */
static inline f32 osk_luma_known_light(const OskLumaMeter *m, u32 cell, u32 band) {
    if (m->cell[cell] >= 0.0f && m->walked - m->cell_at[cell] < OSK_LUMA_FAR) return m->cell[cell];
    while (m->band[band] < 0.0f && band != OSK_LUMA_BANDS / 2u && band != OSK_LUMA_BANDS / 2u - 1u) band += band < OSK_LUMA_BANDS / 2u ? 1u : ~0u;
    return m->band[band];
}

/* The mean light remembered of a view; directions nobody has looked in count as `none`. */
static inline f32 osk_luma_recall(const OskLumaMeter *m, const OskLumaView *v, f32 none) {
    f32 sum = 0.0f;
    for (u32 j = 0; j < 8u; j++)
        for (u32 i = 0; i < 12u; i++) {
            u32 band;
            const u32 c = osk_luma_cell(v, ((f32)i + 0.5f) / 6.0f - 1.0f, 1.0f - ((f32)j + 0.5f) / 4.0f, &band);
            const f32 l = osk_luma_known_light(m, c, band);
            sum += l >= 0.0f ? l : none;
        }
    return sum / 96.0f;
}

/* Frame `frame` is drawn with this grade (OskFrameView.grade: out = grade.xyz * c + grade.w), seen so. The first view of a frame counts. */
static inline void osk_luma_note(OskLumaMeter *m, u32 frame, const f32 grade[3][4], const OskLumaView *view) {
    static const f32 w[3] = {0.2125f, 0.7154f, 0.0721f};
    const u32 i = frame % OSK_LUMA_RING;
    if (m->g[i].set && m->g[i].frame == frame) return;
    f32 gain = 0.0f, add = 0.0f;
    for (int r = 0; r < 3; r++) {
        gain += w[r] * (grade[r][0] + grade[r][1] + grade[r][2]);
        add += w[r] * grade[r][3];
    }
    m->g[i].frame = frame;
    m->g[i].gain = gain;
    m->g[i].add = add;
    m->g[i].keep = 1.0f;
    m->g[i].veil = 0.0f;
    m->g[i].v = *view;
    m->g[i].set = 1;
}
/* ... and then covered by the imagespace fade colour (rgba) and the black fade over it: picture = out * keep + veil. */
static inline void osk_luma_cover(OskLumaMeter *m, u32 frame, const f32 over[4], f32 black) {
    const u32 i = frame % OSK_LUMA_RING;
    if (!m->g[i].set || m->g[i].frame != frame) return;
    m->g[i].keep = (1.0f - over[3]) * (1.0f - black);
    m->g[i].veil = (0.2125f * over[0] + 0.7154f * over[1] + 0.0721f * over[2]) * over[3] * (1.0f - black);
}

/* First pixel of point (i, j) of a quarter in a w x h picture. */
static inline void osk_luma_point(u32 phase, u32 i, u32 j, u32 w, u32 h, u32 *x, u32 *y) {
    *x = ((8u * i + ((phase * 5u + j * 3u) & 7u)) * w + w / 2u) / (8u * OSK_LUMA_GX);
    *y = ((2u * (OSK_LUMA_PHASES * j + phase) + 1u) * h) / (2u * OSK_LUMA_PHASES * OSK_LUMA_GY);
    if (*x + OSK_LUMA_RUN > w) *x = w - OSK_LUMA_RUN;
}

/* 1 = it is known how picture `frame` was drawn, and it was not hidden behind a fade. */
static inline int osk_luma_known(const OskLumaMeter *m, u32 frame) {
    const u32 i = frame % OSK_LUMA_RING;
    return m->g[i].set && m->g[i].frame == frame && m->g[i].keep >= 0.1f && m->g[i].gain >= 0.05f;
}

static inline void osk_luma_forget(OskLumaMeter *m) {
    for (u32 c = 0; c < OSK_LUMA_MAP * OSK_LUMA_MAP; c++) m->cell[c] = -1.0f;
    for (u32 h = 0; h < OSK_LUMA_BANDS; h++) m->band[h] = -1.0f;
    m->walked = 0.0f;
    m->clear = -1.0f;
    m->mapped = 1;
}

/* A quarter of a picture osk_luma_known knows. */
static inline void osk_luma_add(OskLumaMeter *m, const OskLumaRead *q) {
    const u32 e = q->frame % OSK_LUMA_RING, p = q->phase;
    const OskLumaView *v = &m->g[e].v;
    const f32 inv = 1.0f / m->g[e].gain, keep = 1.0f / m->g[e].keep, veil = m->g[e].veil, add = m->g[e].add;
    f32 moved = 0.0f;
    for (int i = 0; i < 3; i++) moved += fabsf(v->pos[i] - m->pos[i]);
    if (!m->mapped || moved > OSK_LUMA_JUMP) osk_luma_forget(m);
    else m->walked += moved;
    memcpy(m->pos, v->pos, sizeof m->pos);
    const f32 floor = add < 0.0f ? -add * inv : 0.0f; /* anything up to this is shown black */
    f32 sum = 0.0f;
    u32 lums = 0, blacks = 0;
    for (u32 j = 0, k = 0; j < OSK_LUMA_GY; j++)
        for (u32 i = 0; i < OSK_LUMA_GX; i++, k++) {
            u32 x, y, h;
            osk_luma_point(p, i, j, 1024u, 1024u, &x, &y);
            const u32 c = osk_luma_cell(v, (f32)x / 512.0f - 1.0f, 1.0f - (f32)y / 512.0f, &h);
            const f32 was = osk_luma_known_light(m, c, h), old = m->cell[c];
            const f32 white = (f32)q->white[k] * (1.0f / 255.0f), black = (f32)q->black[k] * (1.0f / 255.0f) * floor;
            f32 l = (((f32)q->lum[k] / 255.0f - veil) * keep - add) * inv;
            if (l < 0.0f) l = 0.0f;
            lums += q->lum[k], blacks += q->black[k];
            if (white > 0.0f) { /* at least l */
                const f32 least = l + OSK_LUMA_WHITE * keep * inv * white;
                const int seen = old >= 0.0f && !m->guess[c];
                f32 e = seen && was > 0.8f * l ? (was > l ? was : l) : was > least ? was : least;
                if (e > least) e = least + (e - least) * 0.9999f; /* it may have got darker behind the white: forget in a minute */
                l = e;
                if (!seen) m->cell[c] = l, m->cell_at[c] = m->walked, m->guess[c] = 1;
            } else if (black > 0.0f) { /* l - black .. l; far above that is some other thing that was seen there: nothing is known */
                const f32 least = l - black, half = l - 0.5f * black;
                f32 g = m->clear < 0.0f || m->clear > half ? half : m->clear > least ? m->clear : least;
                const f32 g0 = g;
                /* what was seen there from about here; from farther off only if it was no lighter than that */
                if (was >= 0.0f && was < 1.25f * l && (was < g || (old >= 0.0f && !m->guess[c] && m->walked - m->cell_at[c] < OSK_LUMA_NEAR)))
                    g = was > l ? l + (g - l) * (was / l - 1.0f) * 4.0f : was > least ? was : least; /* lighter: a brighter spot beside it */
                if (g0 < half && old > g0) m->cell[c] = old + (g0 - old) * 0.1f; /* only its brighter spots are still seen: they alone made it lighter and lighter */
                l = g;
            } else {
                m->cell[c] = old < 0.0f || m->guess[c] || m->walked - m->cell_at[c] >= OSK_LUMA_FAR ? l : old + (l - old) * 0.5f;
                m->cell_at[c] = m->walked;
                m->guess[c] = 0;
                m->band[h] = m->band[h] < 0.0f ? l : m->band[h] + (l - m->band[h]) * 0.01f;
            }
            sum += l;
        }
    const f32 shown = (f32)lums / (255.0f * (f32)OSK_LUMA_POINTS), scene = sum / (f32)OSK_LUMA_POINTS;
    if (blacks < 38u * OSK_LUMA_POINTS) m->clear = scene; /* under 15 % */
    const f32 was = m->scene[p], d = scene > was ? scene - was : was - scene;
    m->shown[p] = shown;
    m->scene[p] = scene;
    m->view[p] = *v;
    if (!m->n || d > 0.02f + 0.1f * was) { /* another view: the older quarters know nothing of it (the original measures all of every picture) */
        for (u32 o = 0; o < OSK_LUMA_PHASES; o++) m->scene[o] = scene, m->shown[o] = shown, m->view[o] = *v;
    }
    m->n++;
}

/* The mean luminance before the grade of the scene seen in `now` (NULL: of the last pictures); -1 = none measured yet.
 * *shown = the pictures' own. */
static inline f32 osk_luma_scene(const OskLumaMeter *m, const OskLumaView *now, f32 *shown) {
    const u32 n = m->n ? OSK_LUMA_PHASES : 0u;
    f32 s = 0.0f, o = 0.0f;
    for (u32 i = 0; i < n; i++) s += m->scene[i], o += m->shown[i];
    if (shown) *shown = n ? o / (f32)n : -1.0f;
    if (!n) return -1.0f;
    s /= (f32)n;
    if (!now || !m->mapped) return s;
    f32 far = 0.0f;
    for (int i = 0; i < 3; i++) far += fabsf(now->pos[i] - m->pos[i]);
    if (far > OSK_LUMA_JUMP) return s;
    f32 here = -1.0f, there = 0.0f, more = 0.0f;
    for (u32 i = 0; i < n; i++) {
        const OskLumaView *v = &m->view[i];
        f32 turn = 0.0f;
        for (int a = 0; a < 3; a++) turn += fabsf(now->back[a] - v->back[a]) + fabsf(now->up[a] - v->up[a]);
        turn = (turn - 0.01f) * 20.0f; /* nothing under half a degree, all of it from some two degrees on */
        if (turn <= 0.0f) continue;
        if (here < 0.0f) here = osk_luma_recall(m, now, s);
        if (!i || memcmp(v, v - 1, sizeof *v) || there <= 0.0f) there = osk_luma_recall(m, v, s);
        more += (here - there) * (turn < 1.0f ? turn : 1.0f);
    }
    s += more / (f32)n;
    return s > 0.0f ? s : 0.0f;
}

#endif
