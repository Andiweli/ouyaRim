/* Positional audio maths (pure functions, any thread). Coordinates: Skyrim units, Z up, right-handed. */
#ifndef OSK_AUDIO_SPATIAL_H
#define OSK_AUDIO_SPATIAL_H

#include <osk/types.h>

typedef struct OskAudioListener {
    f32 pos[3];
    f32 forward[3]; /* unit */
    f32 up[3];      /* unit */
} OskAudioListener;

typedef struct OskAttenuation {
    f32 min_distance, max_distance;
    u8 curve[5]; /* volume percent at 5 evenly spaced points from min to max */
} OskAttenuation;

/* Used when a sound has no SOPM data. */
void osk_audio_default_attenuation(OskAttenuation *a);
/* 1 inside min_distance, curve[] interpolated up to max_distance, 0 beyond. */
f32 osk_audio_attenuate(const OskAttenuation *a, f32 distance);
/* Constant-power pan law, pan in [-1 (left), +1 (right)]: l^2 + r^2 = 1. */
void osk_audio_pan_gains(f32 pan, f32 *l, f32 *r);
/* Distance gain and pan of an emitter relative to the listener. The pan collapses to centre as the
 * emitter approaches the listener so sources "inside the head" do not jump between ears. */
void osk_audio_spatialize(const OskAudioListener *l, const f32 pos[3], const OskAttenuation *a,
                          f32 *gain, f32 *pan);

/* Skyrim units speed of sound (~343 m/s * 70 u/m). */
#define OSK_AUDIO_SPEED_OF_SOUND 24000.0f
/* Doppler pitch multiplier for moving listener/emitter, clamped to [0.5, 2.0]. */
f32 osk_audio_doppler_pitch(const f32 listener_pos[3], const f32 listener_vel[3],
                            const f32 emitter_pos[3], const f32 emitter_vel[3], f32 doppler_scale);
/* Occlusion gain multiplier for wall/door occlusion factor in [0 (clear) .. 1 (occluded)]. */
f32 osk_audio_occlusion_gain(f32 occlusion);
/* Low-pass smoothing coefficient alpha in (0..1] for 1-pole wall-muffling filter at 48 kHz (1.0 = bypass). */
f32 osk_audio_occlusion_lpf(f32 occlusion);

#endif
