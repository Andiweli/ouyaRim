/* Imagespace modifiers at run time (see imod.h). */
#include "app/imod.h"

#include <osk/records.h>
#include <osk/records_magic.h>

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "core/fidelity.h"
#include "core/log.h"

#define IMOD_MAX 16

typedef struct Inst {
    u32 form;
    const OskRecImad *rec;
    f32 t;          /* seconds since applied */
    f32 strength;
    f32 xfade;      /* 0..1 cross-fade weight */
    f32 xfade_rate; /* per second (+ in, - out, 0 = steady) */
    f32 at[3];      /* the place it is about */
    u8 has_at;
    u8 by_xfade;    /* applied with ApplyCrossFade (RemoveCrossFade takes it away) */
} Inst;

static struct {
    const void *table;
    Inst inst[IMOD_MAX];
    u32 n;
} M;

void osk_imod_init(const void *table) {
    memset(&M, 0, sizeof M);
    M.table = table;
}

void osk_imod_reset(void) { M.n = 0; }

static Inst *find(u32 form) {
    for (u32 i = 0; i < M.n; i++)
        if (M.inst[i].form == form) return &M.inst[i];
    return NULL;
}

static void drop(Inst *x) { *x = M.inst[--M.n]; }

static Inst *apply(u32 form, f32 strength) {
    const OskRecImad *r = M.table ? (const OskRecImad *)osk_rec_find(M.table, form) : NULL;
    if (!r) {
        char b[48];
        snprintf(b, sizeof b, "imad.missing %08X", (unsigned)form);
        osk_fid_note("fallback", b);
        return NULL;
    }
    Inst *x = find(form);
    if (!x) {
        if (M.n == IMOD_MAX) { osk_fid_note("budget", "imad.instances"); return NULL; }
        x = &M.inst[M.n++];
    }
    memset(x, 0, sizeof *x);
    x->form = form;
    x->rec = r;
    x->strength = strength;
    x->xfade = 1.f;
    return x;
}

void osk_imod_trigger(u32 form, f32 strength, const f32 at[3], int once) {
    const OskRecImad *r = M.table && form ? (const OskRecImad *)osk_rec_find(M.table, form) : NULL;
    osk_trace("imod", "trigger %08X %.2f", (unsigned)form, (double)strength);
    if (!r || (once && find(form))) return;
    Inst *x = &M.inst[M.n];
    if (M.n < IMOD_MAX) M.n++;
    else { /* the one of its own that is nearest its end makes room */
        x = NULL;
        for (u32 i = 0; i < M.n; i++)
            if ((M.inst[i].rec->flags & 1u) && (!x || M.inst[i].rec->duration - M.inst[i].t < x->rec->duration - x->t)) x = &M.inst[i];
        if (!x) return;
    }
    memset(x, 0, sizeof *x);
    x->form = form, x->rec = r, x->strength = strength, x->xfade = 1.f;
    if (at) memcpy(x->at, at, sizeof x->at), x->has_at = 1;
}

u32 osk_imod_live(u32 form) {
    u32 n = 0;
    for (u32 i = 0; i < M.n; i++) n += M.inst[i].form == form;
    return n;
}

void osk_imod_op(int op, u32 form, u32 other, f32 value) {
    Inst *x;
    osk_trace("imod", "op %d %08X %08X %.2f", op, (unsigned)form, (unsigned)other, (double)value);
    switch (op) {
    case OSK_IMOD_APPLY:
        apply(form, value > 0.f ? value : 1.f);
        break;
    case OSK_IMOD_REMOVE:
        if ((x = find(form)) != NULL) drop(x);
        break;
    case OSK_IMOD_POPTO:
        if ((x = find(form)) != NULL) drop(x);
        if (other) apply(other, value > 0.f ? value : 1.f);
        break;
    case OSK_IMOD_APPLY_XFADE: {
        const f32 rate = 1.f / (value > 0.01f ? value : 0.01f);
        for (u32 i = 0; i < M.n; i++) /* one cross-faded modifier at a time: the last one fades out */
            if (M.inst[i].by_xfade && M.inst[i].form != form) M.inst[i].xfade_rate = -rate;
        if ((x = apply(form, 1.f)) != NULL) {
            x->by_xfade = 1;
            x->xfade = 0.f;
            x->xfade_rate = rate;
        }
        break;
    }
    case OSK_IMOD_REMOVE_XFADE: {
        const f32 rate = 1.f / (value > 0.01f ? value : 0.01f);
        for (u32 i = 0; i < M.n; i++)
            if (M.inst[i].by_xfade) M.inst[i].xfade_rate = -rate;
        break;
    }
    default: break;
    }
}

/* Track value at u (0..1); returns 0 when the modifier has no such track. */
static int sample(const OskRecImad *r, u32 track, f32 u, f32 v[4]) {
    const OskRecImadKey *k = (const OskRecImadKey *)osk_rec_list(M.table, r->keys, 6);
    u32 a = 0, n = 0;
    for (u32 i = 0; i < r->keys.count; i++) {
        if (k[i].track != track) continue;
        if (!n) a = i;
        n++;
    }
    if (!n) return 0;
    k += a;
    if (u <= k[0].time || n == 1) { memcpy(v, k[0].v, 16); return 1; }
    for (u32 i = 1; i < n; i++)
        if (u <= k[i].time) {
            const f32 span = k[i].time - k[i - 1].time, f = span > 1e-6f ? (u - k[i - 1].time) / span : 1.f;
            for (int c = 0; c < 4; c++) v[c] = k[i - 1].v[c] + (k[i].v[c] - k[i - 1].v[c]) * f;
            return 1;
        }
    memcpy(v, k[n - 1].v, 16);
    return 1;
}

static f32 unit(f32 x) { return x < 0.f ? 0.f : x > 1.f ? 1.f : x; }
/* Where a place is on the screen, 0..1; what is beside or behind the camera is at the edge it is nearer to (0xcb59b0). */
static void on_screen(const f32 vp[16], const f32 at[3], f32 out[2]) {
    f32 c[4];
    for (int i = 0; i < 4; i++) c[i] = vp[i * 4] * at[0] + vp[i * 4 + 1] * at[1] + vp[i * 4 + 2] * at[2] + vp[i * 4 + 3];
    const f32 w = fabsf(c[3]) > 1e-3f ? 1.f / fabsf(c[3]) : 1e3f;
    out[0] = unit(0.5f + 0.5f * c[0] * w);
    out[1] = unit(0.5f - 0.5f * c[1] * w);
    if (c[3] < 0.f && out[0] > 0.f) out[0] = 1.f;
}

/* The radial blur of one modifier: the strongest in effect has the say over ramps and middle. */
static void radial(const Inst *x, f32 u, f32 w, const f32 *vp, OskPostFx *p) {
    const OskRecImad *r = x->rec;
    f32 v[4];
    if (!sample(r, OSK_IMAD_RADIAL, u, v) || v[0] * w <= p->strength) return;
    p->strength = v[0] * w;
    p->up = sample(r, OSK_IMAD_RADIAL_UP, u, v) ? v[0] : 0.f;
    p->start = sample(r, OSK_IMAD_RADIAL_START, u, v) ? v[0] : 0.f;
    p->down = sample(r, OSK_IMAD_RADIAL_DOWN, u, v) ? v[0] : 0.f;
    p->down_start = sample(r, OSK_IMAD_RADIAL_DOWN_START, u, v) ? v[0] : 0.f;
    p->center[0] = p->center[1] = 0.5f;
    if (sample(r, OSK_IMAD_RADIAL_CENTER, u, v)) p->center[0] = v[0], p->center[1] = v[1];
    if (x->has_at && vp && (r->flags & OSK_IMAD_F_TARGET)) on_screen(vp, x->at, p->center);
}

u32 osk_imod_update(f32 dt, const f32 view_proj[16], OskEnvImod *out, f32 overlay[4], OskPostFx *post) {
    memset(out, 0, sizeof *out);
    memset(post, 0, sizeof *post);
    for (int i = 0; i < OSK_ENV_IM_COUNT; i++) out->mult[i] = 1.f;
    overlay[0] = overlay[1] = overlay[2] = overlay[3] = 0.f;
    static const struct { u32 track; int env; } kMap[] = {
        {OSK_IMAD_SATURATION, OSK_ENV_IM_SATURATION}, {OSK_IMAD_BRIGHTNESS, OSK_ENV_IM_BRIGHTNESS},
        {OSK_IMAD_CONTRAST, OSK_ENV_IM_CONTRAST},     {OSK_IMAD_SUNLIGHT, OSK_ENV_IM_SUNLIGHT},
        {OSK_IMAD_SKY, OSK_ENV_IM_SKY},               {OSK_IMAD_EYE_ADAPT, OSK_ENV_IM_EYE_ADAPT},
        {OSK_IMAD_BLOOM_SCALE, OSK_ENV_IM_BLOOM_SCALE}};
    static const struct { u32 track; const char *name; } kNoPass[] = {
        {OSK_IMAD_DOF, "imad.depth_of_field"}, {OSK_IMAD_MOTION, "imad.motion_blur"},
        {OSK_IMAD_BLOOM_RADIUS, "imad.bloom_radius"}, {OSK_IMAD_BLOOM_THRESHOLD, "imad.bloom_threshold"},
        {OSK_IMAD_LUM_MIN, "imad.target_lum"}, {OSK_IMAD_LUM_MAX, "imad.target_lum"}};
    f32 tint_w = 0.f, tint_keep = 1.f, fade_w = 0.f, fade_keep = 1.f;
    u32 live = 0;
    for (u32 i = 0; i < M.n;) {
        Inst *x = &M.inst[i];
        x->t += dt;
        if (x->xfade_rate != 0.f) {
            x->xfade += x->xfade_rate * dt;
            if (x->xfade >= 1.f) x->xfade = 1.f, x->xfade_rate = 0.f;
        }
        const int animatable = (x->rec->flags & 1u) != 0;
        if (x->xfade <= 0.f || (animatable && x->t >= x->rec->duration)) { drop(x); continue; }
        i++;
        live++;
        const f32 u = animatable && x->rec->duration > 0.f ? x->t / x->rec->duration : 0.f;
        const f32 w = x->strength * x->xfade;
        f32 v[4];
        for (u32 m = 0; m < OSK_ARRAY_COUNT(kMap); m++)
            if (sample(x->rec, kMap[m].track, u, v)) {
                out->mult[kMap[m].env] *= 1.f + (v[0] - 1.f) * w;
                out->add[kMap[m].env] += v[1] * w;
            }
        if (sample(x->rec, OSK_IMAD_TINT, u, v) && v[3] > 0.f) {
            const f32 a = v[3] * w;
            for (int c = 0; c < 3; c++) out->tint[c] += v[c] * a;
            tint_w += a;
            tint_keep *= 1.f - (a > 1.f ? 1.f : a);
        }
        if (sample(x->rec, OSK_IMAD_FADE, u, v) && v[3] > 0.f) {
            const f32 a = v[3] * w;
            for (int c = 0; c < 3; c++) overlay[c] += v[c] * a;
            fade_w += a;
            fade_keep *= 1.f - (a > 1.f ? 1.f : a);
        }
        radial(x, u, w, view_proj, post);
        if (sample(x->rec, OSK_IMAD_BLUR, u, v)) post->blur = fmaxf(post->blur, v[0] * w); /* the strongest (0xc9fc70) */
        if (sample(x->rec, OSK_IMAD_DOUBLE, u, v)) post->twice = fmaxf(post->twice, v[0] * w);
        for (u32 m = 0; m < OSK_ARRAY_COUNT(kNoPass); m++)
            if (sample(x->rec, kNoPass[m].track, u, v) && fabsf(v[0]) > 1e-3f && (kNoPass[m].track < OSK_IMAD_EYE_ADAPT || fabsf(v[0] - 1.f) > 1e-3f || fabsf(v[1]) > 1e-3f))
                OSK_APPROX(kNoPass[m].name);
    }
    if (tint_w > 0.f) {
        for (int c = 0; c < 3; c++) out->tint[c] /= tint_w;
        out->tint[3] = 1.f - tint_keep;
    }
    if (fade_w > 0.f) {
        for (int c = 0; c < 3; c++) overlay[c] /= fade_w;
        overlay[3] = 1.f - fade_keep;
    }
    out->active = live != 0;
    return live;
}
