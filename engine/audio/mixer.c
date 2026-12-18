/* Mixer thread side. No allocation, no logging, no locks, no file access. */
#include "audio/adpcm.h"
#include "audio/audio_internal.h"
#include "audio/mix.h"
#include "core/profile.h"

#include <math.h>
#include <string.h>

#define NO_BLOCK 0xffffffffu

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

static void set_step(OskMixVoice *v)
{
    double s = (double)v->rate / (double)OSK_AUDIO_RATE * (double)v->pitch;
    if (!(s > 1.0 / 64.0))
        s = 1.0 / 64.0;
    if (s > 4.0)
        s = 4.0;
    v->step = (u64)(s * 4294967296.0);
}

static void release_voice(OskAudio *a, u32 slot)
{
    OskMixVoice *v = &a->mix[slot];
    if (v->state == VOICE_IDLE)
        return;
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
            a->pause_mask = c->gen;
            continue;
        }
        if (c->type == CMD_REVERB) {
            a->reverb_mix.wet = c->a;
            a->reverb_mix.decay = c->b;
            a->reverb_mix.damping = c->c;
            a->reverb_mix.delay_ms = c->d;
            if (c->a <= 0.0f) {
                memset(a->rev_buf, 0, sizeof a->rev_buf);
                a->rev_lpf[0] = a->rev_lpf[1] = 0;
                a->rev_wet_q15 = 0;
            }
            continue;
        }
        if (c->type == CMD_START) {
            release_voice(a, c->slot); /* stolen */
            v->state = VOICE_WAIT;
            v->gen = c->gen;
            v->category = c->category;
            v->loop_req = c->loop;
            v->cache = c->cache >= 0 ? &a->cache[c->cache] : NULL;
            v->stream = c->stream >= 0 ? &a->streams[c->stream] : NULL;
            v->volume = c->a;
            v->pan = c->b;
            v->pitch = c->c;
            v->lpf = 1.0f;
            v->lpf_state[0] = v->lpf_state[1] = 0;
            v->fade_target = 1.0f;
            v->fade = c->d > 0.0f ? 0.0f : 1.0f;
            v->fade_rate = c->d > 0.0f ? 1.0f / (c->d * (f32)OSK_AUDIO_RATE) : 0.0f;
            continue;
        }
        if (v->state == VOICE_IDLE || v->gen != c->gen)
            continue;
        switch (c->type) {
        case CMD_STOP:
            if (c->a <= 0.0f || v->state == VOICE_WAIT || (a->pause_mask & (1u << v->category))) {
                release_voice(a, c->slot);
            } else {
                v->fade_target = 0.0f;
                v->fade_rate = 1.0f / (c->a * (f32)OSK_AUDIO_RATE);
            }
            break;
        case CMD_GAIN:
            v->volume = c->a;
            v->pan = c->b;
            if (c->c > 0.0f)
                v->lpf = c->c;
            if (v->state == VOICE_PLAY)
                set_targets(v);
            break;
        case CMD_PITCH:
            v->pitch = c->a;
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
    v->loop = v->loop_req < 0 ? authored : v->loop_req;
    v->loop_start = authored ? h->loop_start : 0;
    v->end = (v->loop && authored) ? h->loop_end : h->num_frames;
    v->frame = 0;
    v->block = NO_BLOCK;
    v->decoded = 0;
    v->phase = 0;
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
    int ended = 0;
    if (got < need) {
        if (!v->loop && v->frame >= v->end)
            ended = 1;
        else if (v->stream && osk_stream_ring_finished(&v->stream->ring))
            ended = 1;
        else if (v->stream && atomic_load_explicit(&v->stream->state, memory_order_acquire) == STREAM_FAILED)
            ended = 1;
        else
            atomic_fetch_add_explicit(&a->underruns, 1, memory_order_relaxed);
        if (!silent)
            for (u32 c = 0; c < channels; c++)
                memset(a->src[c] + v->ncarry + got, 0, (need - got) * sizeof(s16));
    }

    if (!silent) {
        for (u32 c = 0; c < channels; c++) {
            osk_mix_resample(a->res[c], a->src[c], n, v->phase, v->step);
            v->carry[c][0] = a->src[c][consumed];
            v->carry[c][1] = top > consumed ? a->src[c][consumed + 1] : 0;
            /* Lightweight 1-pole wall-occlusion low-pass filter when occluded (lpf < 0.999) */
            if (v->lpf < 0.999f) {
                const s32 alpha = (s32)(v->lpf * 32768.0f);
                s32 y = v->lpf_state[c];
                for (u32 i = 0; i < n; i++) {
                    y += ((a->res[c][i] - y) * alpha) >> 15;
                    a->res[c][i] = (s16)y;
                }
                v->lpf_state[c] = y;
            }
        }
        if (v->category == OSK_SCAT_VOICE) { /* issue 4: the speaker's mouth follows this peak */
            s32 pk = 0;
            for (u32 i = 0; i < n; i++) {
                const s32 x = a->res[0][i] < 0 ? -a->res[0][i] : a->res[0][i];
                if (x > pk) pk = x;
            }
            atomic_store_explicit(&a->level[slot], (u32)pk, memory_order_relaxed);
        }
        /* Exclude Music and UI buses from interior reverb by routing them to acc_dry. */
        const int dry_only = (v->category == OSK_SCAT_MUSIC || v->category == OSK_SCAT_UI);
        s32 *dst_l = dry_only ? a->acc_dry[0] : a->acc[0];
        s32 *dst_r = dry_only ? a->acc_dry[1] : a->acc[1];
        osk_mix_add(dst_l, a->res[0], n, v->gl, gl);
        osk_mix_add(dst_r, a->res[channels - 1], n, v->gr, gr);
    } else {
        memset(v->carry, 0, sizeof v->carry);
    }
    v->ncarry = top - consumed + 1;
    v->phase = total & 0xffffffffu;
    v->gl = gl;
    v->gr = gr;

    if (ended || (v->fade_target <= 0.0f && v->fade <= 0.0f && !(gl | gr)))
        release_voice(a, slot);
}

void osk_audio_render(s16 *out, u32 frames)
{
    OskAudio *a = osk_audio_state;
    u64 t0 = osk_time_us();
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
        /* Lightweight stereo feedback comb + low-pass interior reverb (ASPC/REVB) on world buses only (not Music/UI). */
        if (a->reverb_mix.wet > 0.001f || a->rev_wet_q15 > 0) {
            u32 delay = (u32)(a->reverb_mix.delay_ms * ((f32)OSK_AUDIO_RATE * 0.001f));
            if (delay < 256u) delay = 256u;
            if (delay >= OSK_AUDIO_REVERB_MAX_SAMPLES) delay = OSK_AUDIO_REVERB_MAX_SAMPLES - 1u;
            const s32 target_wet = (s32)(a->reverb_mix.wet * 32767.0f);
            const s32 start_wet = a->rev_wet_q15;
            const s32 delta_wet = target_wet - start_wet;
            const s32 dec_q15 = (s32)(a->reverb_mix.decay * 32767.0f);
            const s32 damp_q15 = (s32)((1.0f - a->reverb_mix.damping * 0.75f) * 32767.0f);
            u32 wp = a->rev_pos;
            for (u32 i = 0; i < n; i++) {
                const s32 wet_q15 = start_wet + (s32)(((s64)delta_wet * (s64)(i + 1u)) / (s64)n);
                const u32 rp0 = (wp + OSK_AUDIO_REVERB_MAX_SAMPLES - delay) % OSK_AUDIO_REVERB_MAX_SAMPLES;
                const u32 rp1 = (wp + OSK_AUDIO_REVERB_MAX_SAMPLES - (delay - 97u)) % OSK_AUDIO_REVERB_MAX_SAMPLES;
                const s32 tap0 = a->rev_buf[0][rp0], tap1 = a->rev_buf[1][rp1];
                a->rev_lpf[0] += ((tap0 - a->rev_lpf[0]) * damp_q15) >> 15;
                a->rev_lpf[1] += ((tap1 - a->rev_lpf[1]) * damp_q15) >> 15;
                s32 dry0 = a->acc[0][i] >> 15, dry1 = a->acc[1][i] >> 15;
                s32 fb0 = dry0 + ((a->rev_lpf[1] * dec_q15) >> 15);
                s32 fb1 = dry1 + ((a->rev_lpf[0] * dec_q15) >> 15);
                if (fb0 > 32767) fb0 = 32767; else if (fb0 < -32768) fb0 = -32768;
                if (fb1 > 32767) fb1 = 32767; else if (fb1 < -32768) fb1 = -32768;
                a->rev_buf[0][wp] = (s16)fb0;
                a->rev_buf[1][wp] = (s16)fb1;
                a->acc[0][i] += a->rev_lpf[0] * wet_q15;
                a->acc[1][i] += a->rev_lpf[1] * wet_q15;
                wp = (wp + 1u) % OSK_AUDIO_REVERB_MAX_SAMPLES;
            }
            a->rev_pos = wp;
            a->rev_wet_q15 = target_wet;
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
