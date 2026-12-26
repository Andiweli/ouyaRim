/* Mixer thread side. No allocation, no logging, no locks, no file access. */
#include "audio/adpcm.h"
#include "audio/audio_internal.h"
#include "audio/mix.h"
#include "core/profile.h"

#include <math.h>
#include <string.h>

#define NO_BLOCK 0xffffffffu

/* Everything that comes from the game side passes here once: a NaN or an infinity in a gain, a filter or a fade
 * would otherwise stay in the voice's (or the room's) state for good. */
static f32 sane(f32 v, f32 lo, f32 hi, f32 instead)
{
    if (v != v)
        return instead;
    return v < lo ? lo : (v > hi ? hi : v);
}

/* One step of a 1-pole low-pass, rounded away from 0: it always arrives. (Rounded down, a tail hung a few steps below
 * the signal, the reverb's feedback kept it there, and a silent room was left with an offset that never went away.) */
static inline s32 lpf_step(s32 y, s32 x, s32 alpha_q15)
{
    const s32 p = (x - y) * alpha_q15;
    return y + ((p + (32767 & ~(p >> 31))) >> 15);
}
/* x * g (Q15) rounded towards 0: with g < 1 every pass through the loop is strictly smaller, down to exactly 0. */
static inline s32 decay_q15(s32 x, s32 g)
{
    const s32 p = x * g;
    return (p + (32767 & (p >> 31))) >> 15;
}

static s32 q15(f32 g)
{
    if (!(g > 0.0f))
        return 0;
    return g >= 1.0f ? 32767 : (s32)(g * 32767.0f + 0.5f);
}

static void set_targets(OskMixVoice *v)
{
    f32 l, r;
    if (v->channels == 1) {
        osk_audio_pan_gains(v->pan, &l, &r);
    } else { /* stereo sources: balance, unity at centre */
        l = v->pan > 0.0f ? 1.0f - v->pan : 1.0f;
        r = v->pan < 0.0f ? 1.0f + v->pan : 1.0f;
    }
    v->tl = q15(v->volume * l);
    v->tr = q15(v->volume * r);
}

/* A panned stereo source fades the far side out; fold its channels together by the same amount so the part
 * recorded on that side is still heard. */
static s32 fold_target(const OskMixVoice *v) { return v->channels == 2 ? q15(fabsf(v->pan)) : 0; }

static void set_step(OskMixVoice *v)
{
    double s = (double)v->rate / (double)OSK_AUDIO_RATE * (double)v->pitch;
    if (!(s > 1.0 / 64.0))
        s = 1.0 / 64.0;
    if (s > 4.0)
        s = 4.0;
    v->step = (u64)(s * 4294967296.0);
}

/* The voice stops sounding right now, perhaps in the middle of a wave: hand its last output to the declick
 * residual, which glides to 0 in a few ms, instead of jumping there. If it sounds again it ramps in from 0. */
static void cut_voice(OskAudio *a, OskMixVoice *v)
{
    for (int c = 0; c < 2; c++) {
        a->declick[c] += v->last[c] * 256;
        v->last[c] = 0;
    }
    v->gl = v->gr = 0;
}

static void release_voice(OskAudio *a, u32 slot)
{
    OskMixVoice *v = &a->mix[slot];
    if (v->state == VOICE_IDLE)
        return;
    cut_voice(a, v);
    if (v->cache)
        atomic_fetch_sub_explicit(&v->cache->refs, 1, memory_order_release);
    if (v->stream) {
        atomic_store_explicit(&v->stream->released, 1, memory_order_release);
        osk_sem_signal(&a->io_wake, 1);
    }
    v->cache = NULL;
    v->stream = NULL;
    atomic_store_explicit(&a->level[slot], 0u, memory_order_relaxed);
    v->state = VOICE_IDLE;
    atomic_store_explicit(&a->done_gen[slot], v->gen, memory_order_release);
}

static void run_commands(OskAudio *a)
{
    u32 tail = atomic_load_explicit(&a->qtail, memory_order_relaxed);
    u32 head = atomic_load_explicit(&a->qhead, memory_order_acquire);
    for (; tail != head; tail++) {
        const OskCmd *c = &a->queue[tail % OSK_AUDIO_QUEUE];
        OskMixVoice *v = &a->mix[c->slot];
        if (c->type == CMD_PAUSE) {
            for (u32 i = 0; i < OSK_AUDIO_VOICES; i++)
                if (a->mix[i].state == VOICE_PLAY && (c->gen & ~a->pause_mask & (1u << a->mix[i].category)))
                    cut_voice(a, &a->mix[i]);
            a->pause_mask = c->gen;
            continue;
        }
        if (c->type == CMD_REVERB) {
            a->reverb_mix.wet = sane(c->a, 0.0f, 1.0f, 0.0f);
            a->reverb_mix.early_wet = sane(c->e, 0.0f, 1.0f, 0.0f);
            if (a->reverb_mix.wet > 0.0f || a->reverb_mix.early_wet > 0.0f) { /* "off" keeps the old room's shape while its wet signal fades */
                a->reverb_mix.decay = sane(c->b, 0.05f, OSK_REVERB_DECAY_MAX, 0.5f);
                a->reverb_mix.damping = sane(c->c, 0.0f, 1.0f, 0.35f);
                a->reverb_mix.delay_ms = sane(c->d, 0.0f, 140.0f, 20.0f);
                a->reverb_mix.early_delay_ms = sane(c->f, 0.0f, 70.0f, 8.0f);
                a->reverb_mix.diffusion = sane(c->g, 0.0f, 1.0f, 0.65f);
                a->reverb_mix.hf_ref_hz = sane(c->i, 0.0f, 20000.0f, 5000.0f);
                a->reverb_mix.hf_decay = sane(c->j, 0.1f, 1.0f, 1.0f);
            }
            a->reverb_mix.transition_sec = sane(c->h, 0.0f, 30.0f, 0.0f);
            const s32 tgt_wet_q23 = (s32)(a->reverb_mix.wet * 32767.0f) << 8;
            const s32 tgt_early_q23 = (s32)(a->reverb_mix.early_wet * 32767.0f) << 8;
            const f32 tsec = a->reverb_mix.transition_sec > 0.001f ? a->reverb_mix.transition_sec : 0.015f;
            s32 ramp_samples = (s32)(tsec * (f32)OSK_AUDIO_RATE);
            if (ramp_samples < 64) ramp_samples = 64;
            a->rev_wet_step_q15 = (tgt_wet_q23 - a->rev_wet_acc) / ramp_samples;
            if (a->rev_wet_step_q15 == 0 && tgt_wet_q23 != a->rev_wet_acc)
                a->rev_wet_step_q15 = tgt_wet_q23 > a->rev_wet_acc ? 1 : -1;
            a->rev_early_step = (tgt_early_q23 - a->rev_early_acc) / ramp_samples;
            if (a->rev_early_step == 0 && tgt_early_q23 != a->rev_early_acc)
                a->rev_early_step = tgt_early_q23 > a->rev_early_acc ? 1 : -1;
            continue;
        }
        if (c->type == CMD_START) {
            release_voice(a, c->slot); /* stolen */
            v->state = VOICE_WAIT;
            v->gen = c->gen;
            v->category = c->category;
            v->reverb_send_pct = c->reverb_send_pct;
            v->loop_req = c->loop;
            v->loop_start_sec = c->e;
            v->loop_end_sec = c->f;
            v->loop_remaining = c->loop_count;
            v->cache = c->cache >= 0 ? &a->cache[c->cache] : NULL;
            v->stream = c->stream >= 0 ? &a->streams[c->stream] : NULL;
            v->volume = sane(c->a, 0.0f, 1.0f, 0.0f);
            v->pan = sane(c->b, -1.0f, 1.0f, 0.0f);
            v->pitch = sane(c->c, 1.0f / 64.0f, 4.0f, 1.0f);
            v->lpf = 1.0f;
            v->lpf_state[0] = v->lpf_state[1] = 0;
            v->fade_target = 1.0f;
            const f32 fade_in = sane(c->d, 0.0f, 60.0f, 0.0f);
            v->fade = fade_in > 0.0f ? 0.0f : 1.0f;
            v->fade_rate = fade_in > 0.0f ? 1.0f / (fade_in * (f32)OSK_AUDIO_RATE) : 0.0f;
            continue;
        }
        if (v->state == VOICE_IDLE || v->gen != c->gen)
            continue;
        switch (c->type) {
        case CMD_STOP:
            if (!(c->a > 0.0f) || v->state == VOICE_WAIT || (a->pause_mask & (1u << v->category))) {
                release_voice(a, c->slot);
            } else {
                v->fade_target = 0.0f;
                v->fade_rate = 1.0f / (sane(c->a, 0.0f, 60.0f, 0.0f) * (f32)OSK_AUDIO_RATE);
            }
            break;
        case CMD_GAIN:
            v->volume = sane(c->a, 0.0f, 1.0f, 0.0f);
            v->pan = sane(c->b, -1.0f, 1.0f, 0.0f);
            if (c->c > 0.0f)
                v->lpf = sane(c->c, 0.0f, 1.0f, 1.0f);
            if (v->state == VOICE_PLAY)
                set_targets(v);
            break;
        case CMD_PITCH:
            v->pitch = sane(c->a, 1.0f / 64.0f, 4.0f, 1.0f);
            if (v->state == VOICE_PLAY)
                set_step(v);
            break;
        default:
            break;
        }
    }
    atomic_store_explicit(&a->qtail, tail, memory_order_release);
}

/* Moves a waiting voice to PLAY once its data has arrived. */
static void try_start(OskAudio *a, u32 slot)
{
    OskMixVoice *v = &a->mix[slot];
    const OskSoundHeader *h;
    if (v->stream) {
        int s = atomic_load_explicit(&v->stream->state, memory_order_acquire);
        if (s == STREAM_FAILED)
            release_voice(a, slot);
        if (s != STREAM_ACTIVE)
            return;
        h = &v->stream->hdr;
        v->data = NULL;
    } else {
        int s = atomic_load_explicit(&v->cache->state, memory_order_acquire);
        if (s == CACHE_FAILED)
            release_voice(a, slot);
        if (s != CACHE_READY)
            return;
        h = (const OskSoundHeader *)v->cache->data;
        v->data = v->cache->data + h->data_offset;
    }
    int authored = (h->flags & OSK_SOUND_F_LOOP) != 0;
    v->channels = h->channels;
    v->rate = h->sample_rate;
    v->block_bytes = h->block_bytes;
    v->block_frames = h->block_frames;
    v->total_frames = h->num_frames;
    v->loop = v->loop_req < 0 ? authored : v->loop_req;
    v->loop_start = authored ? h->loop_start : 0;
    v->end = (v->loop && authored) ? h->loop_end : h->num_frames;
    /* MUST LNAM mid-track loop cue points (seconds -> frames). */
    if (v->loop_end_sec > v->loop_start_sec && h->sample_rate > 0) {
        u32 ls = (u32)(v->loop_start_sec * (f32)h->sample_rate + 0.5f);
        u32 le = (u32)(v->loop_end_sec * (f32)h->sample_rate + 0.5f);
        if (le > h->num_frames) le = h->num_frames;
        if (ls < le) {
            v->loop = 1;
            v->loop_start = ls;
            v->end = le;
        }
    }
    if (v->loop_start >= v->end) /* an empty loop would never hand out a frame, and never return */
        v->loop_start = 0;
    v->frame = 0;
    v->block = NO_BLOCK;
    v->decoded = 0;
    v->phase = 0;
    v->lpf_cur = v->lpf;
    v->fold = fold_target(v);
    v->ncarry = 0;
    set_step(v);
    set_targets(v);
    /* No attack ramp: percussive one-shots must not be softened. */
    f32 f = sqrtf(v->fade);
    v->gl = (s32)((f32)v->tl * f);
    v->gr = (s32)((f32)v->tr * f);
    v->state = VOICE_PLAY;
    atomic_store_explicit(&a->start_gen[slot], v->gen, memory_order_release);
}

/* Reads `n` source frames. `skip` advances without decoding (silent voices). Returns frames
 * produced; fewer than n means end of a one-shot or a stream underrun. */
static u32 read_source(OskMixVoice *v, s16 *l, s16 *r, u32 n, int skip)
{
    u32 done = 0;
    while (done < n) {
        if (v->frame >= v->end) {
            if (!v->loop)
                break;
            if (v->loop_remaining > 0) {
                if (--v->loop_remaining == 0) {
                    /* Finite LNAM loop count finished: play natural outro to total_frames. */
                    v->loop = 0;
                    v->end = v->total_frames;
                    if (v->frame >= v->end)
                        break;
                    continue;
                }
            }
            v->frame = v->loop_start;
            v->block = NO_BLOCK; /* streams deliver the loop's first block again */
        }
        u32 b = v->frame / v->block_frames;
        if (b != v->block) {
            u32 group = v->block_bytes * v->channels;
            if (v->stream) {
                if (!osk_stream_ring_pop(&v->stream->ring, v->blk_copy))
                    break;
                v->blk = v->blk_copy;
            } else {
                v->blk = v->data + (size_t)b * group;
            }
            v->block = b;
            v->decoded = 0;
        }
        u32 off = v->frame - b * v->block_frames;
        u32 count = v->block_frames - off;
        if (count > n - done)
            count = n - done;
        if (count > v->end - v->frame)
            count = v->end - v->frame;
        if (!skip) {
            if (!v->decoded) {
                for (u32 c = 0; c < v->channels; c++)
                    osk_ima_decode_block(v->blk + c * v->block_bytes, v->block_bytes, v->pcm[c]);
                v->decoded = 1;
            }
            memcpy(l + done, v->pcm[0] + off, count * sizeof(s16));
            if (v->channels == 2)
                memcpy(r + done, v->pcm[1] + off, count * sizeof(s16));
        }
        v->frame += count;
        done += count;
    }
    return done;
}

/* Below 1.0 so that (s16 - s16) * alpha fits in 32 bits. */
static s32 lpf_q15(f32 lpf) { return lpf >= 0.999f ? 32735 : q15(lpf); }

static void mix_voice(OskAudio *a, u32 slot, u32 n)
{
    OskMixVoice *v = &a->mix[slot];

    f32 step = v->fade_rate * (f32)n;
    if (v->fade < v->fade_target)
        v->fade = v->fade + step >= v->fade_target ? v->fade_target : v->fade + step;
    else if (v->fade > v->fade_target)
        v->fade = v->fade - step <= v->fade_target ? v->fade_target : v->fade - step;
    f32 f = v->fade >= 1.0f ? 1.0f : sqrtf(v->fade); /* equal power crossfades */
    s32 gl = (s32)((f32)v->tl * f), gr = (s32)((f32)v->tr * f);
    /* issue 4: voice lines are decoded even when unheard (muted, far): their level moves the speaker's mouth */
    int silent = !(v->gl | v->gr | gl | gr) && v->category != OSK_SCAT_VOICE;

    u64 total = v->phase + v->step * n;
    u32 consumed = (u32)(total >> 32);
    u32 last = (u32)((v->phase + v->step * (n - 1)) >> 32) + 1;
    u32 top = last > consumed ? last : consumed; /* highest scratch index needed */
    u32 need = top + 1 - v->ncarry;
    u32 channels = v->channels;

    if (!silent)
        for (u32 c = 0; c < channels; c++)
            memcpy(a->src[c], v->carry[c], v->ncarry * sizeof(s16));
    u32 got = read_source(v, a->src[0] + v->ncarry, a->src[1] + v->ncarry, need, silent);
    int ended = 0, starved = 0;
    if (got < need) {
        if (!v->loop && v->frame >= v->end)
            ended = 1;
        else if (v->stream && osk_stream_ring_finished(&v->stream->ring))
            ended = 1;
        else if (v->stream && atomic_load_explicit(&v->stream->state, memory_order_acquire) == STREAM_FAILED)
            ended = 1;
        else {
            atomic_fetch_add_explicit(&a->underruns, 1, memory_order_relaxed);
            starved = 1;
        }
        if (!silent)
            for (u32 c = 0; c < channels; c++) {
                s16 *dst = a->src[c] + v->ncarry + got;
                s32 y = starved && v->ncarry + got ? dst[-1] : 0; /* starved: glide to 0, do not drop there */
                for (u32 i = 0; i < need - got; i++) {
                    y -= y / 32;
                    dst[i] = (s16)(y > 31 || y < -31 ? y : 0);
                }
            }
    }

    if (!silent) {
        for (u32 c = 0; c < channels; c++) {
            osk_mix_resample(a->res[c], a->src[c], n, v->phase, v->step);
            v->carry[c][0] = a->src[c][consumed];
            v->carry[c][1] = top > consumed ? a->src[c][consumed + 1] : 0;
            /* Lightweight 1-pole wall-occlusion low-pass filter when occluded (lpf < 0.999). The coefficient ramps
             * over the grain, and the state follows the signal while bypassed, so a door closing does not click. */
            if (v->lpf < 0.999f || v->lpf_cur < 0.999f) {
                s32 alpha = lpf_q15(v->lpf_cur) * 256;
                const s32 inc = (lpf_q15(v->lpf) * 256 - alpha) / (s32)n;
                s32 y = v->lpf_state[c];
                for (u32 i = 0; i < n; i++) {
                    alpha += inc;
                    y = lpf_step(y, a->res[c][i], alpha >> 8);
                    a->res[c][i] = (s16)y;
                }
                v->lpf_state[c] = y;
            } else {
                v->lpf_state[c] = a->res[c][n - 1];
            }
        }
        const s32 fold = fold_target(v);
        if (fold | v->fold) {
            s32 f_q23 = v->fold * 256;
            const s32 inc = (fold - v->fold) * 256 / (s32)n;
            for (u32 i = 0; i < n; i++) {
                f_q23 += inc;
                const s32 d = ((a->res[1][i] - a->res[0][i]) * (f_q23 >> 8)) >> 16;
                a->res[0][i] = (s16)(a->res[0][i] + d);
                a->res[1][i] = (s16)(a->res[1][i] - d);
            }
            v->fold = fold;
        }
        if (v->category == OSK_SCAT_VOICE) { /* issue 4: the speaker's mouth follows this peak */
            s32 pk = 0;
            for (u32 i = 0; i < n; i++) {
                const s32 x = a->res[0][i] < 0 ? -a->res[0][i] : a->res[0][i];
                if (x > pk) pk = x;
            }
            atomic_store_explicit(&a->level[slot], (u32)pk, memory_order_relaxed);
        }
        /* Per-voice SOPM reverb send % routing (Music/UI always dry-only; world voices split by reverb_send_pct). */
        const u32 send_pct = (v->category == OSK_SCAT_MUSIC || v->category == OSK_SCAT_UI) ? 0u : v->reverb_send_pct;
        if (send_pct == 0u) {
            osk_mix_add(a->acc_dry[0], a->res[0], n, v->gl, gl);
            osk_mix_add(a->acc_dry[1], a->res[channels - 1], n, v->gr, gr);
        } else if (send_pct >= 100u) {
            osk_mix_add(a->acc[0], a->res[0], n, v->gl, gl);
            osk_mix_add(a->acc[1], a->res[channels - 1], n, v->gr, gr);
        } else {
            const s32 s_q15 = (s32)((send_pct * 32767u) / 100u);
            const s32 wl0 = (v->gl * s_q15) >> 15, wl1 = (gl * s_q15) >> 15;
            const s32 wr0 = (v->gr * s_q15) >> 15, wr1 = (gr * s_q15) >> 15;
            osk_mix_add(a->acc[0], a->res[0], n, wl0, wl1);
            osk_mix_add(a->acc[1], a->res[channels - 1], n, wr0, wr1);
            osk_mix_add(a->acc_dry[0], a->res[0], n, v->gl - wl0, gl - wl1);
            osk_mix_add(a->acc_dry[1], a->res[channels - 1], n, v->gr - wr0, gr - wr1);
        }
        v->last[0] = (a->res[0][n - 1] * gl) >> 15;
        v->last[1] = (a->res[channels - 1][n - 1] * gr) >> 15;
    } else {
        memset(v->carry, 0, sizeof v->carry);
        v->lpf_state[0] = v->lpf_state[1] = 0;
        v->last[0] = v->last[1] = 0;
    }
    v->lpf_cur = v->lpf;
    v->ncarry = top - consumed + 1;
    v->phase = total & 0xffffffffu;
    v->gl = gl;
    v->gr = gr;
    if (starved)
        cut_voice(a, v); /* ramps in again when the data is back */

    if (ended || (v->fade_target <= 0.0f && v->fade <= 0.0f && !(gl | gr)))
        release_voice(a, slot);
}

/* One of the room's levels over the next n samples, on its way to what the room asks for. */
static void level_ramp(s32 *acc, s32 step, f32 want, u32 n, f32 out[2])
{
    const s32 to = (s32)(want * 32767.0f) << 8;
    const s64 next = (s64)*acc + (s64)step * n;
    out[0] = (f32)*acc * (1.0f / (32767.0f * 256.0f));
    *acc = step > 0 ? (next > to ? to : (s32)next) : step < 0 ? (next < to ? to : (s32)next) : *acc;
    out[1] = (f32)*acc * (1.0f / (32767.0f * 256.0f));
}

/* Forgets the room's sound, not the room: it fills again from what plays now. */
static void reset_room(OskAudio *a)
{
    osk_room_reset(&a->room);
    atomic_fetch_add_explicit(&a->healed, 1, memory_order_relaxed);
}

static int within(s32 v, s32 lo, s32 hi) { return v >= lo && v <= hi; }

/* Before each buffer: whatever feeds back or carries over must be a value the mixer can have written itself. If it is
 * not (a stray write, a fault yet unknown), that voice or the room starts afresh instead of staying broken until the
 * player leaves the cell. A few dozen compares; nothing here is ever true in a sound state (tests/audio_soak.c). */
static void heal(OskAudio *a)
{
    for (u32 i = 0; i < OSK_AUDIO_VOICES; i++) {
        OskMixVoice *v = &a->mix[i];
        if (v->state != VOICE_PLAY)
            continue;
        int bad = !within(v->gl, 0, 32767) || !within(v->gr, 0, 32767) || !within(v->tl, 0, 32767) || !within(v->tr, 0, 32767) ||
                  !within(v->fold, 0, 32767) || v->ncarry > 2u || !v->step || v->step > (4ull << 32) || (v->phase >> 32);
        for (int c = 0; c < 2; c++)
            bad |= !within(v->lpf_state[c], -32768, 32767) || !within(v->last[c], -32768, 32767);
        bad |= !(v->fade >= 0.0f && v->fade <= 1.0f) || !(v->fade_rate >= 0.0f) || !(v->fade_target >= 0.0f && v->fade_target <= 1.0f) ||
               !(v->lpf >= 0.0f && v->lpf <= 1.0f) || !(v->lpf_cur >= 0.0f && v->lpf_cur <= 1.0f);
        if (!bad)
            continue;
        const int stopping = v->fade_target == 0.0f;
        v->volume = sane(v->volume, 0.0f, 1.0f, 0.0f);
        v->pan = sane(v->pan, -1.0f, 1.0f, 0.0f);
        v->pitch = sane(v->pitch, 1.0f / 64.0f, 4.0f, 1.0f);
        v->lpf = v->lpf_cur = 1.0f;
        v->lpf_state[0] = v->lpf_state[1] = v->last[0] = v->last[1] = 0;
        v->carry[0][0] = v->carry[0][1] = v->carry[1][0] = v->carry[1][1] = 0;
        v->ncarry = 0;
        v->phase = 0;
        v->fade = v->fade_target = stopping ? 0.0f : 1.0f;
        v->fade_rate = 0.0f;
        v->gl = v->gr = 0; /* ramps in from silence */
        v->fold = fold_target(v);
        set_step(v);
        set_targets(v);
        atomic_fetch_add_explicit(&a->healed, 1, memory_order_relaxed);
    }
    OskAudioReverb *r = &a->reverb_mix;
    const s32 full = 32767 * 256;
    int bad = !(r->wet >= 0.0f && r->wet <= 1.0f) || !(r->early_wet >= 0.0f && r->early_wet <= 1.0f) ||
              !(r->decay >= 0.0f && r->decay <= OSK_REVERB_DECAY_MAX) || !(r->damping >= 0.0f && r->damping <= 1.0f) ||
              !(r->diffusion >= 0.0f && r->diffusion <= 1.0f) || !(r->delay_ms >= 0.0f && r->delay_ms <= 140.0f) ||
              !(r->early_delay_ms >= 0.0f && r->early_delay_ms <= 70.0f) || !(r->hf_ref_hz >= 0.0f && r->hf_ref_hz <= 20000.0f) ||
              !(r->hf_decay >= 0.0f && r->hf_decay <= 1.0f);
    if (bad) { /* the room itself: the game side sends its own again */
        memset(r, 0, sizeof *r);
        atomic_store_explicit(&a->room_lost, 1, memory_order_release);
    }
    bad |= !within(a->rev_wet_acc, 0, full) || !within(a->rev_early_acc, 0, full);
    if (bad) {
        a->rev_wet_acc = (s32)(r->wet * 32767.0f) << 8;
        a->rev_early_acc = (s32)(r->early_wet * 32767.0f) << 8;
        a->rev_wet_step_q15 = a->rev_early_step = 0;
        reset_room(a);
    }
    for (int c = 0; c < 2; c++) /* every voice cut at full level in one buffer is the most there can be */
        if (!within(a->declick[c], -(s32)OSK_AUDIO_VOICES * 32768 * 512, (s32)OSK_AUDIO_VOICES * 32767 * 512)) {
            a->declick[c] = 0;
            atomic_fetch_add_explicit(&a->healed, 1, memory_order_relaxed);
        }
}

void osk_audio_render(s16 *out, u32 frames)
{
    OskAudio *a = osk_audio_state;
    u64 t0 = osk_time_us();
    heal(a);
    run_commands(a);
    u32 active = 0;
    int streaming = 0;
    while (frames) {
        u32 n = frames > OSK_AUDIO_MAX_GRAIN ? OSK_AUDIO_MAX_GRAIN : frames;
        memset(a->acc[0], 0, n * sizeof(s32));
        memset(a->acc[1], 0, n * sizeof(s32));
        memset(a->acc_dry[0], 0, n * sizeof(s32));
        memset(a->acc_dry[1], 0, n * sizeof(s32));
        active = 0;
        for (u32 i = 0; i < OSK_AUDIO_VOICES; i++) {
            OskMixVoice *v = &a->mix[i];
            if (v->state == VOICE_WAIT)
                try_start(a, i);
            if (v->state != VOICE_PLAY || (a->pause_mask & (1u << v->category)))
                continue;
            streaming |= v->stream != NULL;
            mix_voice(a, i, n);
            active++;
        }
        /* The room (room.h): what the voices send there comes back as reflections and a tail. */
        if (a->reverb_mix.wet > 0.001f || a->reverb_mix.early_wet > 0.001f || a->rev_wet_acc > 255 || a->rev_early_acc > 255) {
            const OskAudioReverb *v = &a->reverb_mix;
            const OskRoomShape shape = { v->decay, 1.0f - v->damping, v->hf_ref_hz, v->hf_decay, v->early_delay_ms, v->delay_ms, v->diffusion };
            f32 late[2], early[2];
            level_ramp(&a->rev_wet_acc, a->rev_wet_step_q15, v->wet, n, late);
            level_ramp(&a->rev_early_acc, a->rev_early_step, v->early_wet, n, early);
            if (!osk_room_run(&a->room, &shape, a->acc[0], a->acc[1], n, late, early))
                atomic_fetch_add_explicit(&a->healed, 1, memory_order_relaxed);
        } else if (a->room.running) {
            osk_room_reset(&a->room);
        }
        for (u32 c = 0; c < 2; c++) {
            s32 y = a->declick[c];
            if (!y)
                continue;
            for (u32 i = 0; i < n; i++) { /* time constant 128 samples = 2.7 ms */
                a->acc_dry[c][i] += y / 256;
                y -= y / 128;
            }
            a->declick[c] = y >= 256 || y <= -256 ? y : 0;
        }
        /* Sum dry-only Music & UI buses after interior reverb. */
        for (u32 i = 0; i < n; i++) {
            a->acc[0][i] += a->acc_dry[0][i];
            a->acc[1][i] += a->acc_dry[1][i];
        }
        osk_mix_output(out, a->acc[0], a->acc[1], n);
        out += 2 * n;
        frames -= n;
    }
    if (streaming)
        osk_sem_signal(&a->io_wake, 1);

    u32 us = (u32)(osk_time_us() - t0);
    atomic_store_explicit(&a->active, active, memory_order_relaxed);
    atomic_store_explicit(&a->mix_last, us, memory_order_relaxed);
    if (us > atomic_load_explicit(&a->mix_peak, memory_order_relaxed))
        atomic_store_explicit(&a->mix_peak, us, memory_order_relaxed);
    atomic_fetch_add_explicit(&a->mix_total, us, memory_order_relaxed);
    atomic_fetch_add_explicit(&a->grains, 1, memory_order_relaxed);
}
