#include "fx/body_fx.h"

#include <math.h>
#include <string.h>

f32 osk_body_fx_alpha(f32 prev, f32 dt, f32 t, int ending, f32 in, f32 hold, f32 out, f32 full, f32 rest) {
    if (ending && t > in + hold) {
        if (out <= 0.f) return 0.f;
        const f32 r = (rest != 0.f ? rest : full) / out, a = prev - dt * (r > OSK_BODY_FX_MIN_FADE ? r : OSK_BODY_FX_MIN_FADE);
        return a > 0.f ? a : 0.f;
    }
    if (t < in) {
        const f32 a = prev + full * (dt / in);
        return a < full ? a : full;
    }
    t -= in;
    if (t < hold) return full;
    if (t - hold < out) {
        const f32 a = prev - dt / out * fabsf(full - rest);
        return a > rest ? a : rest;
    }
    return rest;
}

void osk_body_fx_start(OskBodyFx *x, const OskRecEfsh *e) {
    memset(x, 0, sizeof *x);
    x->d = &e->d;
    if (x->d->fill_alpha_fade_in <= 0.f) x->fill_a = x->d->fill_full_alpha;
    if (x->d->edge_alpha_fade_in <= 0.f) x->edge_a = x->d->edge_full_alpha;
}

int osk_body_fx_step(OskBodyFx *x, f32 dt) {
    const OskRecEfshData *d = x->d;
    x->t += dt;
    x->fill_a = osk_body_fx_alpha(x->fill_a, dt, x->t, x->ending, d->fill_alpha_fade_in, d->fill_full_alpha_time, d->fill_alpha_fade_out,
                                  d->fill_full_alpha, d->fill_persistent_alpha);
    x->edge_a = osk_body_fx_alpha(x->edge_a, dt, x->t, x->ending, d->edge_alpha_fade_in, d->edge_full_alpha_time, d->edge_alpha_fade_out,
                                  d->edge_full_alpha, d->edge_persistent_alpha);
    for (int k = 0; k < 2; k++) { /* (kept small: half precision on the way to the pixels) */
        x->uv[k] += dt * (k ? d->fill_anim_speed_v : d->fill_anim_speed_u);
        x->uv[k] -= floorf(x->uv[k]);
    }
    return !x->ending || x->fill_a > 0.f || x->edge_a > 0.f ||
           x->t <= fmaxf(d->fill_alpha_fade_in + d->fill_full_alpha_time, d->edge_alpha_fade_in + d->edge_full_alpha_time);
}

static f32 pulse(f32 a, f32 amp, f32 freq, f32 t) {
    a += a * amp * cosf(6.2831853f * freq * t);
    return a < 0.f ? 0.f : a > 1.f ? 1.f : a;
}

f32 osk_body_fx_holes(const OskRecEfshData *d, f32 t) {
    const f32 a = d->holes_start_time, b = d->holes_end_time;
    f32 k = b == a ? 0.f : (t - a) / (b - a);
    k = k < 0.f ? 0.f : k > 1.f ? 1.f : k;
    const f32 v = floorf(d->holes_start_value + (d->holes_end_value - d->holes_start_value) * k + 0.5f);
    return v < 0.f ? 0.f : v > 255.f ? 255.f : v;
}

int osk_body_fx_look(const OskBodyFx *x, const OskRecEfsh *e, OskMembrane *out) {
    const OskRecEfshData *d = x->d;
    memset(out, 0, sizeof *out);
    out->fill[3] = pulse(x->fill_a, d->fill_alpha_pulse_amp, d->fill_alpha_pulse_freq, x->t);
    out->edge[3] = pulse(x->edge_a, d->edge_alpha_pulse_amp, d->edge_alpha_pulse_freq, x->t);
    out->flags = d->flags;
    out->holes_at = e->texture_key[OSK_EFSH_TEX_HOLES] ? osk_body_fx_holes(d, x->t) : 255.f;
    if ((d->flags & OSK_EFSH_F_NO_MEMBRANE) || (out->fill[3] <= 0.f && out->edge[3] <= 0.f)) {
        out->flags |= OSK_EFSH_F_NO_MEMBRANE;
        return out->holes_at < 255.f;
    }
    /* the three colours, each at its own time */
    const u8 *key[3] = {d->fill_color, d->fill_color2, d->fill_color3};
    const f32 *at = OSK_F3(d->fill_color_time);
    f32 t = x->t > at[2] ? at[2] : x->t;
    if (t < at[0]) t = at[0];
    u32 hi = 0;
    while (hi < 2 && at[hi] < t) hi++;
    const u32 lo = hi ? hi - 1 : 0;
    const f32 k = at[hi] != at[lo] ? (t - at[lo]) / (at[hi] - at[lo]) : 0.f;
    for (int c = 0; c < 3; c++) {
        out->fill[c] = ((f32)key[lo][c] + ((f32)key[hi][c] - (f32)key[lo][c]) * k) / 255.f;
        out->edge[c] = ((f32)d->edge_color[c] - (d->flags & OSK_EFSH_F_EDGE_INVERSE ? 255.f : 0.f)) / 255.f;
    }
    out->scale = d->fill_color_scale[lo] + (d->fill_color_scale[hi] - d->fill_color_scale[lo]) * k;
    const int sized = e->data_size >= offsetof(OskRecEfshData, fill_tex_scale_v) + 4u; /* older records have none */
    out->uv[0] = sized ? d->fill_tex_scale_u : 1.f;
    out->uv[1] = sized ? d->fill_tex_scale_v : 1.f;
    out->uv[2] = x->uv[0], out->uv[3] = x->uv[1];
    out->falloff = d->edge_falloff;
    out->src = (u8)d->membrane_src_blend, out->dst = (u8)d->membrane_dst_blend;
    return 1;
}
