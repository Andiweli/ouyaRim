#include "audio/spatial.h"

#include <math.h>

#define PAN_FULL_DISTANCE 128.0f /* ~1.8 m: closer than this the pan is progressively centred */

void osk_audio_default_attenuation(OskAttenuation *a)
{
    static const u8 curve[5] = { 100, 50, 20, 5, 0 };
    a->min_distance = 150.0f;
    a->max_distance = 4096.0f;
    for (int i = 0; i < 5; i++)
        a->curve[i] = curve[i];
}

f32 osk_audio_attenuate(const OskAttenuation *a, f32 distance)
{
    if (distance <= a->min_distance)
        return (f32)a->curve[0] * 0.01f;
    if (!(distance < a->max_distance) || a->max_distance <= a->min_distance)
        return 0.0f;
    f32 t = (distance - a->min_distance) / (a->max_distance - a->min_distance) * 4.0f;
    int i = (int)t;
    if (i > 3)
        i = 3;
    f32 f = t - (f32)i;
    return ((f32)a->curve[i] + ((f32)a->curve[i + 1] - (f32)a->curve[i]) * f) * 0.01f;
}

void osk_audio_pan_gains(f32 pan, f32 *l, f32 *r)
{
    if (pan < -1.0f)
        pan = -1.0f;
    if (pan > 1.0f)
        pan = 1.0f;
    f32 angle = (pan + 1.0f) * 0.78539816339f; /* 0..pi/2 */
    *l = cosf(angle);
    *r = sinf(angle);
}

void osk_audio_spatialize(const OskAudioListener *l, const f32 pos[3], const OskAttenuation *a,
                          f32 *gain, f32 *pan)
{
    f32 d[3] = { pos[0] - l->pos[0], pos[1] - l->pos[1], pos[2] - l->pos[2] };
    f32 dist = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    *gain = osk_audio_attenuate(a, dist);
    /* right = forward x up */
    const f32 *f = l->forward, *u = l->up;
    f32 right[3] = { f[1] * u[2] - f[2] * u[1], f[2] * u[0] - f[0] * u[2], f[0] * u[1] - f[1] * u[0] };
    f32 side = d[0] * right[0] + d[1] * right[1] + d[2] * right[2];
    f32 denom = dist > PAN_FULL_DISTANCE ? dist : PAN_FULL_DISTANCE;
    f32 p = side / denom;
    *pan = p < -1.0f ? -1.0f : (p > 1.0f ? 1.0f : p);
}

f32 osk_audio_doppler_pitch(const f32 listener_pos[3], const f32 listener_vel[3],
                            const f32 emitter_pos[3], const f32 emitter_vel[3], f32 doppler_scale)
{
    if (!listener_pos || !emitter_pos || doppler_scale <= 0.0f)
        return 1.0f;
    f32 d[3] = { emitter_pos[0] - listener_pos[0], emitter_pos[1] - listener_pos[1], emitter_pos[2] - listener_pos[2] };
    f32 dist = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    if (dist < 1.0f)
        return 1.0f;
    f32 inv = 1.0f / dist;
    f32 u[3] = { d[0] * inv, d[1] * inv, d[2] * inv };
    f32 vl = listener_vel ? (listener_vel[0] * u[0] + listener_vel[1] * u[1] + listener_vel[2] * u[2]) : 0.0f;
    f32 ve = emitter_vel ? (emitter_vel[0] * u[0] + emitter_vel[1] * u[1] + emitter_vel[2] * u[2]) : 0.0f;
    const f32 c = OSK_AUDIO_SPEED_OF_SOUND;
    f32 num = c + vl * doppler_scale;
    f32 den = c + ve * doppler_scale;
    if (den < c * 0.25f)
        den = c * 0.25f;
    f32 r = num / den;
    if (r < 0.5f)
        r = 0.5f;
    if (r > 2.0f)
        r = 2.0f;
    return r;
}

f32 osk_audio_occlusion_gain(f32 occlusion)
{
    if (occlusion <= 0.0f)
        return 1.0f;
    if (occlusion >= 1.0f)
        return 0.35f;
    return 1.0f - 0.65f * occlusion;
}

f32 osk_audio_occlusion_lpf(f32 occlusion)
{
    if (occlusion <= 0.0f)
        return 1.0f; /* bypass */
    if (occlusion > 1.0f)
        occlusion = 1.0f;
    /* 1-pole LPF alpha: 1.0 (unmuffled) down to 0.12 (~950 Hz cutoff at 48 kHz) */
    return 1.0f - 0.88f * occlusion;
}
