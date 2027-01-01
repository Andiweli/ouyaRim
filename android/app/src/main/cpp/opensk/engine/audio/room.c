#include "audio/room.h"
#include "audio/audio.h"

#include <math.h>
#include <string.h>

#define RATE 24000.f
#define TWO (OSK_AUDIO_RATE == 48000u) /* one step of the room for two samples, else for one */
/* 25 to 37 ms, no two with a common divisor */
static const u16 k_len[OSK_ROOM_LINES] = {607, 647, 691, 739, 773, 811, 853, 881};
static const u16 k_ap[5] = {113, 239, 307, 127, 149};
static const f32 k_mean = 750.f / RATE;
/* the reflections of each side: when (ms after the first) and how loud; their energy is 1 */
static const f32 k_tap_ms[2][5] = {{0.f, 4.9f, 9.7f, 15.7f, 23.3f}, {1.7f, 6.1f, 11.9f, 18.1f, 26.9f}};
static const f32 k_tap[5] = {.62f, -.48f, .41f, -.35f, .30f};
static const f32 k_side[2][OSK_ROOM_LINES] = {{1, 1, -1, -1, 1, 1, -1, -1}, {1, -1, -1, 1, 1, -1, -1, 1}};

void osk_room_reset(OskRoom *m) { memset(m, 0, sizeof *m); }

static f32 feedback(f32 seconds, f32 decay_sec) { return powf(10.f, -3.f * seconds / (decay_sec > .05f ? decay_sec : .05f)); }
f32 osk_room_tail(f32 decay_sec) {
    const f32 g = feedback(k_mean, decay_sec);
    return sqrtf(.125f / (1.f - g * g));
}

static inline f32 allpass(f32 *buf, u32 w, u32 len, f32 g, f32 x) {
    const f32 d = buf[(w - len) & 511u], v = x + g * d;
    buf[w & 511u] = v;
    return d - g * v;
}

/* The low-pass each way through the lines, so that the tail at the turn's frequency dies away in hf_decay of the time. */
static f32 air_step(f32 turn, const OskRoomShape *s) {
    const f32 r = s->hf_decay > .1f ? s->hf_decay : .1f;
    if (r > .97f) return 1.f;
    const f32 h = feedback(k_mean * (1.f / r - 1.f), s->decay_sec), b = 1.f - h * h, a = 1.f - h * h * cosf(turn);
    const f32 k = b > 1e-4f ? 1.f - (a - sqrtf(a * a - b * b)) / b : 1.f;
    return k < .05f ? .05f : k;
}

int osk_room_run(OskRoom *m, const OskRoomShape *s, s32 *l, s32 *r, u32 n, const f32 late[2], const f32 early[2]) {
    u32 heard = 0;
    for (u32 i = 0; i < n && !heard; i++) heard = (u32)(l[i] | r[i]);
    if (!m->running && !heard) return 1;
    u32 ed = (u32)(s->early_ms * (RATE * .001f)), ld = (u32)(s->late_ms * (RATE * .001f)), tap[2][5];
    if (ed < 2u) ed = 2u;
    if (ed > 1700u) ed = 1700u;
    if (ld < 2u) ld = 2u;
    if (ld > 3500u) ld = 3500u;
    f32 g[OSK_ROOM_LINES];
    for (u32 k = 0; k < OSK_ROOM_LINES; k++) g[k] = feedback((f32)k_len[k] / RATE, s->decay_sec);
    const f32 mean = feedback(k_mean, s->decay_sec), sq = sqrtf(1.f - mean * mean), diff = .3f + .35f * s->diffusion;
    const f32 ref = s->hf_ref_hz > 200.f ? (s->hf_ref_hz < 9000.f ? s->hf_ref_hz : 9000.f) : 5000.f, turn = 6.2831853f * ref / RATE;
    const f32 kf = 1.f - expf(-turn), air = air_step(turn, s);
    if (!m->running) {
        osk_room_reset(m);
        memcpy(m->g, g, sizeof g);
        m->norm = sq, m->hf = s->hf, m->k = kf, m->diff = diff, m->air = air;
        m->early = ed, m->late = ld, m->running = 1;
    }
    /* another room while this one still sounds: its measures glide, the delays cross over within this grain */
    for (u32 k = 0; k < OSK_ROOM_LINES; k++) m->g[k] += (g[k] - m->g[k]) * .2f;
    m->norm += (sq - m->norm) * .2f, m->hf += (s->hf - m->hf) * .2f, m->k += (kf - m->k) * .2f;
    m->diff += (diff - m->diff) * .2f, m->air += (air - m->air) * .2f;
    const u32 oe = m->early, ol = m->late;
    const int cross = oe != ed || ol != ld;
    for (int c = 0; c < 2; c++)
        for (int k = 0; k < 5; k++) tap[c][k] = (u32)(k_tap_ms[c][k] * (RATE * .001f));
    const u32 pairs = TWO ? (n + 1u) / 2u : n;
    const f32 step = 1.f / (f32)pairs, ka = m->k, hf = m->hf, df = m->diff, out = m->norm, thin = m->air;
    f32 most = 0.f, mix = 0.f, shelf = m->shelf;
    u32 w = m->w;
    for (u32 p = 0; p < pairs; p++, w++) {
        const u32 i = TWO ? p * 2u : p, j = TWO && i + 1u < n ? i + 1u : i;
        f32 x = .25f * ((f32)l[i] + (f32)l[j] + (f32)r[i] + (f32)r[j]);
        mix += step;
        shelf += ka * (x - shelf);
        x = shelf + hf * (x - shelf);
        m->pre[w & (OSK_ROOM_PRE - 1u)] = x;
#define PRE(d) m->pre[(w - (d)) & (OSK_ROOM_PRE - 1u)]
        f32 e[2] = {0.f, 0.f}, in = PRE(ld);
        for (int c = 0; c < 2; c++)
            for (int k = 0; k < 5; k++) e[c] += k_tap[k] * PRE(ed + tap[c][k]);
        if (cross) {
            f32 o[2] = {0.f, 0.f};
            for (int c = 0; c < 2; c++)
                for (int k = 0; k < 5; k++) o[c] += k_tap[k] * PRE(oe + tap[c][k]);
            e[0] = o[0] + (e[0] - o[0]) * mix, e[1] = o[1] + (e[1] - o[1]) * mix;
            in = PRE(ol) + (in - PRE(ol)) * mix;
        }
        e[0] = allpass(m->ap[3], w, k_ap[3], df, e[0]);
        e[1] = allpass(m->ap[4], w, k_ap[4], df, e[1]);
        in = allpass(m->ap[0], w, k_ap[0], df, in);
        in = allpass(m->ap[1], w, k_ap[1], df, in);
        in = allpass(m->ap[2], w, k_ap[2], df, in) * .35355339f;
        f32 v[OSK_ROOM_LINES], sum = 0.f, a = 0.f, b = 0.f;
        for (u32 k = 0; k < OSK_ROOM_LINES; k++) {
            const f32 d = m->line[k][(w - k_len[k]) & (OSK_ROOM_LINE - 1u)];
            a += k_side[0][k] * d, b += k_side[1][k] * d;
            m->lp[k] += thin * (d - m->lp[k]);
            v[k] = m->lp[k] * m->g[k];
            sum += v[k];
        }
        sum *= 2.f / (f32)OSK_ROOM_LINES;
        for (u32 k = 0; k < OSK_ROOM_LINES; k++) m->line[k][w & (OSK_ROOM_LINE - 1u)] = in * (k & 1u ? -1.f : 1.f) + v[k] - sum;
        const f32 lw = late[0] + (late[1] - late[0]) * mix, ew = early[0] + (early[1] - early[0]) * mix;
        const f32 ol0 = a * out * lw + e[0] * ew, or0 = b * out * lw + e[1] * ew;
        if (TWO) l[i] += (s32)(.5f * (m->last[0] + ol0)), r[i] += (s32)(.5f * (m->last[1] + or0));
        else l[i] += (s32)ol0, r[i] += (s32)or0;
        if (j != i) l[j] += (s32)ol0, r[j] += (s32)or0;
        m->last[0] = ol0, m->last[1] = or0;
        const f32 sz = fabsf(a) + fabsf(b) + fabsf(sum) + fabsf(e[0]) + fabsf(x) + fabsf(in);
        if (!(sz <= most)) most = sz; /* (a NaN in the lines is in every sample from then on, the last too) */
    }
    m->w = w, m->shelf = shelf, m->early = ed, m->late = ld;
    if (!(most < 4e6f)) { osk_room_reset(m); return 0; }
    /* nothing to hear for as long as the longest way through: at rest until the next sound */
    m->quiet = heard || most > .05f ? 0u : m->quiet + pairs;
    if (m->quiet > OSK_ROOM_PRE + OSK_ROOM_LINE) osk_room_reset(m);
    return 1;
}
