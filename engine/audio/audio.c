/* Game-thread side: lifecycle, resident cache, voice allocation, descriptors, music, volumes. */
#include "audio/audio_internal.h"
#include "audio/soundscape.h"
#include "audio/device.h"
#include "core/log.h"

#include <math.h>
#include <string.h>

OskAudio *osk_audio_state;
static f32 s_cat_duck[OSK_SCAT_COUNT];
static f32 s_underwater;

static int mixer_thread(void *arg)
{
    OskAudio *a = arg;
    u32 grain = a->cfg.grain, which = 0;
    int open = 0;
    while (!atomic_load(&a->quit)) {
        if (!open) {
            if (osk_audio_device_open(grain) < 0) {
                atomic_fetch_add(&a->device_errors, 1);
                osk_thread_sleep_us(100000);
                continue;
            }
            open = 1;
        }
        osk_audio_render(a->out[which], grain);
        if (osk_audio_device_write(a->out[which]) < 0) {
            /* e.g. after suspend/resume: reopen, never spin */
            atomic_fetch_add(&a->device_errors, 1);
            osk_audio_device_close();
            open = 0;
            osk_thread_sleep_us(50000);
        }
        which ^= 1;
    }
    if (open)
        osk_audio_device_close();
    return 0;
}

OskResult osk_audio_init(const OskAudioConfig *cfg)
{
    if (osk_audio_state)
        return OSK_ERR_BUSY;
    OskAudioConfig c = { 0 };
    if (cfg)
        c = *cfg;
    else
        c.threaded = 1;
    if (!c.grain)
        c.grain = 512;
    if (!c.memory_bytes)
        c.memory_bytes = 6u * 1024 * 1024;
    if (!c.streams)
        c.streams = 6;
    if (!c.stream_chunk_bytes)
        c.stream_chunk_bytes = 16u * 1024;
    if (!c.stream_chunks)
        c.stream_chunks = 4;
    if (!c.stream_threshold)
        c.stream_threshold = 192u * 1024;
    if ((c.grain & 63) || c.grain > OSK_AUDIO_MAX_GRAIN || c.streams > OSK_AUDIO_MAX_STREAMS ||
        c.stream_chunks < 2 || c.stream_chunks > OSK_STREAM_MAX_CHUNKS ||
        c.stream_chunk_bytes < OSK_SOUND_MAX_CHANNELS * OSK_SOUND_BLOCK_BYTES) {
        OSK_LOGE("audio: bad configuration");
        return OSK_ERR_GENERIC;
    }

    OskVmemBlock block;
    OskResult r = osk_vmem_alloc_tagged(OSK_VMEM_MAIN_CACHED, c.memory_bytes, OSK_MEM_AUDIO, &block);
    if (r != OSK_OK) {
        OSK_LOGE("audio: cannot allocate %u bytes", (unsigned)c.memory_bytes);
        return r;
    }
    OskHeap *heap = osk_heap_create(block.base, block.size);
    OskAudio *a = heap ? osk_heap_alloc(heap, sizeof *a, 64) : NULL;
    if (!a) {
        osk_vmem_free(&block);
        return OSK_ERR_NOMEM;
    }
    memset(a, 0, sizeof *a);
    a->cfg = c;
    a->block = block;
    a->heap = heap;
    int ok = 1;
    for (u32 i = 0; i < c.streams; i++) {
        a->streams[i].buf = osk_heap_alloc(heap, (size_t)c.stream_chunk_bytes * c.stream_chunks, 64);
        ok &= a->streams[i].buf != NULL;
    }
    for (int i = 0; i < 2; i++) {
        a->out[i] = osk_heap_alloc(heap, (size_t)c.grain * 4, 64);
        ok &= a->out[i] != NULL;
    }
    if (!ok) {
        OSK_LOGE("audio: budget too small for %u streams", (unsigned)c.streams);
        osk_vmem_free(&block);
        return OSK_ERR_NOMEM;
    }
    a->master = 1.0f;
    for (int i = 0; i < OSK_SCAT_COUNT; i++) {
        a->category_volume[i] = 1.0f;
        s_cat_duck[i] = 1.0f;
    }
    s_underwater = 0.0f;
    a->listener.forward[1] = 1.0f;
    a->listener.up[2] = 1.0f;
    a->rng = 0x9e3779b9u;
    osk_sem_init(&a->io_wake, 0);
    osk_audio_state = a;

    if (c.threaded) {
        a->io_thread = osk_thread_create("osk_audio_io", osk_audio_io_thread, a, OSK_PRIO_LOW, OSK_CORE_ANY, 0);
        a->mix_thread = osk_thread_create("osk_audio_mix", mixer_thread, a, OSK_PRIO_HIGH, OSK_CORE_2, 0);
        if (!a->io_thread || !a->mix_thread) {
            osk_audio_shutdown();
            return OSK_ERR_GENERIC;
        }
    }
    return OSK_OK;
}

void osk_audio_shutdown(void)
{
    OskAudio *a = osk_audio_state;
    if (!a)
        return;
    osk_soundscape_shutdown();
    atomic_store(&a->quit, 1);
    osk_sem_signal(&a->io_wake, 4);
    if (a->mix_thread)
        osk_thread_join(a->mix_thread);
    if (a->io_thread)
        osk_thread_join(a->io_thread);
    for (u32 i = 0; i < a->pak_count; i++)
        osk_file_close(&a->paks[i].file);
    osk_sem_destroy(&a->io_wake);
    OskVmemBlock block = a->block;
    osk_audio_state = NULL;
    for (int i = 0; i < OSK_SCAT_COUNT; i++)
        s_cat_duck[i] = 1.0f;
    s_underwater = 0.0f;
    osk_vmem_free(&block);
}

static int push(OskAudio *a, const OskCmd *c)
{
    u32 head = atomic_load_explicit(&a->qhead, memory_order_relaxed);
    if (head - atomic_load_explicit(&a->qtail, memory_order_acquire) >= OSK_AUDIO_QUEUE) {
        atomic_fetch_add(&a->dropped, 1);
        return 0;
    }
    a->queue[head % OSK_AUDIO_QUEUE] = *c;
    atomic_store_explicit(&a->qhead, head + 1, memory_order_release);
    return 1;
}

/* ---- resident cache ---- */

static int evict_one(OskAudio *a)
{
    OskCacheEntry *victim = NULL;
    for (u32 i = 0; i < OSK_AUDIO_CACHE_SLOTS; i++) {
        OskCacheEntry *c = &a->cache[i];
        int s = atomic_load_explicit(&c->state, memory_order_acquire);
        if ((s != CACHE_READY && s != CACHE_FAILED) || atomic_load_explicit(&c->refs, memory_order_acquire))
            continue;
        if (!victim || c->stamp < victim->stamp)
            victim = c;
    }
    if (!victim)
        return 0;
    osk_heap_free(a->heap, victim->data);
    victim->data = NULL;
    victim->key = 0;
    atomic_store(&victim->state, CACHE_FREE);
    return 1;
}

static int cache_get(OskAudio *a, u64 key, const OskPakEntry *e, OskAudioPak *pak)
{
    int free_slot = -1;
    for (u32 i = 0; i < OSK_AUDIO_CACHE_SLOTS; i++) {
        OskCacheEntry *c = &a->cache[i];
        int s = atomic_load_explicit(&c->state, memory_order_acquire);
        if (s == CACHE_FREE) {
            if (free_slot < 0)
                free_slot = (int)i;
        } else if (c->key == key && s != CACHE_FAILED) {
            c->stamp = ++a->stamp;
            return (int)i;
        }
    }
    if (free_slot < 0) {
        if (!evict_one(a))
            return -1;
        return cache_get(a, key, e, pak);
    }
    u8 *data;
    while (!(data = osk_heap_alloc(a->heap, e->size, 16))) {
        if (!evict_one(a)) {
            OSK_LOGW("audio: no memory for a %u byte sound", (unsigned)e->size);
            return -1;
        }
    }
    OskCacheEntry *c = &a->cache[free_slot];
    c->key = key;
    c->data = data;
    c->size = e->size;
    c->pak = pak;
    c->offset = e->offset;
    c->stamp = ++a->stamp;
    atomic_store(&c->refs, 0);
    atomic_store_explicit(&c->state, CACHE_LOADING, memory_order_release);
    osk_sem_signal(&a->io_wake, 1);
    return free_slot;
}

OskResult osk_audio_prefetch(u64 key)
{
    OskAudio *a = osk_audio_state;
    OskAudioPak *pak;
    const OskPakEntry *e = a ? osk_audio_pak_find(key, &pak) : NULL;
    if (!e)
        return OSK_ERR_NOT_FOUND;
    if (e->size > a->cfg.stream_threshold)
        return OSK_OK; /* streamed at play time */
    return cache_get(a, key, e, pak) < 0 ? OSK_ERR_NOMEM : OSK_OK;
}

/* ---- voices ---- */

static int slot_busy(OskAudio *a, u32 i)
{
    return a->game[i].gen && atomic_load_explicit(&a->done_gen[i], memory_order_acquire) != a->game[i].gen;
}

static OskGameVoice *lookup(OskVoice h, u32 *slot)
{
    OskAudio *a = osk_audio_state;
    u32 i = h & 0xff;
    if (!a || !h || i >= OSK_AUDIO_VOICES || a->game[i].gen != (h >> 8) || !slot_busy(a, i))
        return NULL;
    *slot = i;
    return &a->game[i];
}

/* Final volume, pan and occlusion low-pass of a voice from its settings and the listener. */
static void voice_mix(OskAudio *a, const OskGameVoice *g, f32 *volume, f32 *pan, f32 *lpf)
{
    f32 v = g->volume * a->master * a->category_volume[g->category] * s_cat_duck[g->category];
    *pan = g->pan;
    *lpf = 1.0f;
    if (g->positional) {
        f32 att;
        osk_audio_spatialize(&a->listener, g->pos, &g->atten, &att, pan);
        v *= att;
        if (a->occ_fn && v > 0.0f) {
            f32 occ = a->occ_fn(a->occ_user, a->listener.pos, g->pos);
            if (occ > 0.0f) {
                v *= osk_audio_occlusion_gain(occ);
                *lpf = osk_audio_occlusion_lpf(occ);
            }
        }
    }
    if (s_underwater > 0.001f && g->category != OSK_SCAT_UI && g->category != OSK_SCAT_MUSIC) {
        v *= (1.0f - 0.35f * s_underwater);
        f32 uw_lpf = 1.0f - 0.85f * s_underwater;
        if (uw_lpf < *lpf)
            *lpf = uw_lpf;
    }
    *volume = v;
}

static f32 effective_pitch(const OskAudio *a, const OskGameVoice *g)
{
    f32 p = g->pitch;
    if (g->positional) {
        const int moving = (g->vel[0] != 0.0f || g->vel[1] != 0.0f || g->vel[2] != 0.0f ||
                            a->listener_vel[0] != 0.0f || a->listener_vel[1] != 0.0f || a->listener_vel[2] != 0.0f);
        if (moving)
            p *= osk_audio_doppler_pitch(a->listener.pos, a->listener_vel, g->pos, g->vel, 1.0f);
    }
    return p;
}

static void send_gain(OskAudio *a, u32 slot)
{
    OskGameVoice *g = &a->game[slot];
    f32 v, pan, lpf;
    voice_mix(a, g, &v, &pan, &lpf);
    if (fabsf(v - g->sent_volume) >= 1.0f / 512.0f || fabsf(pan - g->sent_pan) >= 1.0f / 128.0f ||
        fabsf(lpf - g->sent_lpf) >= 1.0f / 64.0f || (v == 0.0f && g->sent_volume != 0.0f)) {
        OskCmd c = { .type = CMD_GAIN, .slot = (u8)slot, .gen = g->gen, .cache = -1, .stream = -1, .a = v, .b = pan, .c = lpf };
        if (push(a, &c)) {
            g->sent_volume = v;
            g->sent_pan = pan;
            g->sent_lpf = lpf;
        }
    }
    f32 ep = effective_pitch(a, g);
    if (fabsf(ep - g->sent_pitch) >= 1.0f / 256.0f) {
        OskCmd cp = { .type = CMD_PITCH, .slot = (u8)slot, .gen = g->gen, .cache = -1, .stream = -1, .a = ep };
        if (push(a, &cp))
            g->sent_pitch = ep;
    }
}

void osk_audio_default_params(OskPlayParams *p)
{
    memset(p, 0, sizeof *p);
    p->volume = 1.0f;
    p->pitch = 1.0f;
    p->priority = 128;
    p->loop = -1;
    osk_audio_default_attenuation(&p->atten);
}

static int pick_slot(OskAudio *a, u8 priority)
{
    int victim = -1;
    f32 victim_score = 0.0f;
    for (u32 i = 0; i < OSK_AUDIO_VOICES; i++) {
        if (!slot_busy(a, i))
            return (int)i;
        const OskGameVoice *g = &a->game[i];
        if (!g->stopping && (g->category == OSK_SCAT_MUSIC || g->priority > priority))
            continue;
        f32 score = (f32)g->priority * 2.0f + g->sent_volume; /* priority first, then loudness */
        if (victim < 0 || score < victim_score) {
            victim = (int)i;
            victim_score = score;
        }
    }
    if (victim >= 0)
        atomic_fetch_add(&a->stolen, 1);
    return victim;
}

OskVoice osk_audio_play(u64 key, const OskPlayParams *params)
{
    OskAudio *a = osk_audio_state;
    if (!a)
        return 0;
    OskPlayParams p;
    if (params)
        p = *params;
    else
        osk_audio_default_params(&p);
    if (p.category >= OSK_SCAT_COUNT)
        p.category = OSK_SCAT_SFX;
    OskAudioPak *pak;
    const OskPakEntry *e = osk_audio_pak_find(key, &pak);
    if (!e)
        return 0;

    OskGameVoice g = { 0 };
    g.category = p.category;
    g.priority = p.priority;
    g.positional = p.positional;
    g.volume = p.volume;
    g.pan = p.pan;
    g.pitch = p.pitch;
    memcpy(g.pos, p.pos, sizeof g.pos);
    g.atten = p.atten;
    f32 volume, pan, lpf;
    voice_mix(a, &g, &volume, &pan, &lpf);
    /* out of earshot: distance and the sound's own level only. The player's volume settings (mute.txt, a category
     * at 0) must not change what plays: voices time scene lines and lip sync, silent or not. */
    f32 heard = g.volume;
    if (p.positional) {
        f32 att, hp;
        osk_audio_spatialize(&a->listener, g.pos, &g.atten, &att, &hp);
        heard *= att;
    }
    if (p.positional && p.loop == 0 && heard <= 0.0f) {
        atomic_fetch_add(&a->rejected, 1);
        return 0;
    }

    /* Check the queue first (2 slots when occluded LPF follows START) so no cache reference or stream slot can leak. */
    const u32 need_slots = (lpf < 0.999f) ? 2u : 1u;
    if (atomic_load(&a->qhead) - atomic_load(&a->qtail) + need_slots > OSK_AUDIO_QUEUE) {
        atomic_fetch_add(&a->dropped, 1);
        return 0;
    }
    int stream = p.stream || p.category == OSK_SCAT_MUSIC || e->size > a->cfg.stream_threshold;
    int stream_slot = -1, cache_slot = -1;
    if (stream) {
        for (u32 i = 0; i < a->cfg.streams && stream_slot < 0; i++)
            if (atomic_load_explicit(&a->streams[i].state, memory_order_acquire) == STREAM_FREE)
                stream_slot = (int)i;
        if (stream_slot < 0) {
            atomic_fetch_add(&a->rejected, 1);
            return 0;
        }
    }
    int slot = pick_slot(a, p.priority);
    if (slot < 0) {
        atomic_fetch_add(&a->rejected, 1);
        return 0;
    }
    if (stream) {
        OskStream *s = &a->streams[stream_slot];
        s->pak = pak;
        s->offset = e->offset;
        s->size = e->size;
        s->loop_override = p.loop;
        atomic_store(&s->released, 0);
        atomic_store_explicit(&s->state, STREAM_REQUESTED, memory_order_release);
        osk_sem_signal(&a->io_wake, 1);
    } else {
        cache_slot = cache_get(a, key, e, pak);
        if (cache_slot < 0) {
            atomic_fetch_add(&a->rejected, 1);
            return 0;
        }
        atomic_fetch_add(&a->cache[cache_slot].refs, 1);
    }

    u32 gen = (a->game[slot].gen + 1) & 0xffffff;
    g.gen = gen ? gen : 1;
    g.sent_volume = volume;
    g.sent_pan = pan;
    g.sent_lpf = lpf;
    g.sent_pitch = effective_pitch(a, &g);
    a->game[slot] = g;
    OskCmd c = { .type = CMD_START, .slot = (u8)slot, .category = p.category, .loop = p.loop, .gen = g.gen,
                 .cache = (s16)cache_slot, .stream = (s16)stream_slot,
                 .a = volume, .b = pan, .c = g.sent_pitch, .d = p.fade_in };
    push(a, &c); /* space was checked above; this thread is the only producer */
    if (lpf < 0.999f) {
        OskCmd cg = { .type = CMD_GAIN, .slot = (u8)slot, .gen = g.gen, .cache = -1, .stream = -1, .a = volume, .b = pan, .c = lpf };
        push(a, &cg);
    }
    return (g.gen << 8) | (u32)slot;
}

void osk_audio_stop(OskVoice h, f32 fade)
{
    u32 slot;
    OskGameVoice *g = lookup(h, &slot);
    if (!g)
        return;
    OskCmd c = { .type = CMD_STOP, .slot = (u8)slot, .gen = g->gen, .cache = -1, .stream = -1, .a = fade };
    push(osk_audio_state, &c);
    g->stopping = 1; /* first in line for stealing while it fades */
    g->priority = 0;
}

void osk_audio_set_volume(OskVoice h, f32 volume)
{
    u32 slot;
    OskGameVoice *g = lookup(h, &slot);
    if (g) {
        g->volume = volume;
        send_gain(osk_audio_state, slot);
    }
}

void osk_audio_set_pitch(OskVoice h, f32 pitch)
{
    u32 slot;
    OskGameVoice *g = lookup(h, &slot);
    if (g && g->pitch != pitch) {
        g->pitch = pitch;
        f32 ep = effective_pitch(osk_audio_state, g);
        OskCmd c = { .type = CMD_PITCH, .slot = (u8)slot, .gen = g->gen, .cache = -1, .stream = -1, .a = ep };
        if (push(osk_audio_state, &c))
            g->sent_pitch = ep;
    }
}

void osk_audio_set_position(OskVoice h, const f32 pos[3])
{
    u32 slot;
    OskGameVoice *g = lookup(h, &slot);
    if (g)
        memcpy(g->pos, pos, sizeof g->pos); /* applied by the next osk_audio_update */
}

void osk_audio_set_velocity(OskVoice h, const f32 vel[3])
{
    u32 slot;
    OskGameVoice *g = lookup(h, &slot);
    if (g) {
        if (vel) memcpy(g->vel, vel, sizeof g->vel);
        else memset(g->vel, 0, sizeof g->vel);
    }
}

void osk_audio_set_listener_velocity(const f32 vel[3])
{
    OskAudio *a = osk_audio_state;
    if (!a) return;
    if (vel) memcpy(a->listener_vel, vel, sizeof a->listener_vel);
    else memset(a->listener_vel, 0, sizeof a->listener_vel);
}

void osk_audio_set_reverb(const OskAudioReverb *rev)
{
    OskAudio *a = osk_audio_state;
    if (!a) return;
    OskAudioReverb r = { 0 };
    if (rev) {
        r.wet = rev->wet < 0.0f ? 0.0f : (rev->wet > 1.0f ? 1.0f : rev->wet);
        r.decay = rev->decay < 0.0f ? 0.0f : (rev->decay > 0.85f ? 0.85f : rev->decay);
        r.damping = rev->damping < 0.0f ? 0.0f : (rev->damping > 1.0f ? 1.0f : rev->damping);
        r.delay_ms = rev->delay_ms < 8.0f ? 28.0f : (rev->delay_ms > 60.0f ? 60.0f : rev->delay_ms);
    }
    a->reverb_game = r;
    OskCmd c = { .type = CMD_REVERB, .cache = -1, .stream = -1, .a = r.wet, .b = r.decay, .c = r.damping, .d = r.delay_ms };
    push(a, &c);
}

void osk_audio_get_reverb(OskAudioReverb *out)
{
    if (!out) return;
    if (osk_audio_state) *out = osk_audio_state->reverb_game;
    else memset(out, 0, sizeof *out);
}

void osk_audio_set_occlusion_fn(OskAudioOcclusionFn fn, void *user)
{
    OskAudio *a = osk_audio_state;
    if (!a) return;
    a->occ_fn = fn;
    a->occ_user = user;
}

int osk_audio_is_playing(OskVoice h)
{
    u32 slot;
    return lookup(h, &slot) != NULL;
}

int osk_audio_voice_state(OskVoice h)
{
    OskAudio *a = osk_audio_state;
    if (!h)
        return OSK_VOICE_NONE;
    u32 slot;
    if (!a || !lookup(h, &slot))
        return OSK_VOICE_DONE;
    return atomic_load_explicit(&a->start_gen[slot], memory_order_acquire) == a->game[slot].gen ? OSK_VOICE_PLAYING
                                                                                                 : OSK_VOICE_PENDING;
}

f32 osk_audio_voice_level(OskVoice h)
{
    OskAudio *a = osk_audio_state;
    u32 slot;
    if (!a || !h || !lookup(h, &slot))
        return 0.0f;
    return (f32)atomic_load_explicit(&a->level[slot], memory_order_relaxed) * (1.0f / 32767.0f);
}

static f32 header_seconds(const OskSoundHeader *h, u32 payload_size)
{
    if (h->magic != OSK_SOUND_MAGIC || h->version != OSK_SOUND_VERSION || !h->sample_rate || !h->num_frames ||
        (u64)h->data_offset + h->data_size > payload_size)
        return -1.0f;
    return (f32)((double)h->num_frames / (double)h->sample_rate);
}

static f32 clip_duration(u64 key, int allow_io)
{
    OskAudio *a = osk_audio_state;
    if (!a || !key)
        return -1.0f;
    u32 h = (u32)(key ^ (key >> 29) ^ (key >> 47)) & (OSK_AUDIO_DUR_CACHE - 1);
    if (a->dur_cache[h].key == key)
        return a->dur_cache[h].seconds;
    OskAudioPak *pak;
    const OskPakEntry *e = osk_audio_pak_find(key, &pak);
    if (!e || e->size < sizeof(OskSoundHeader))
        return -1.0f;
    f32 sec = -1.0f;
    for (u32 i = 0; i < OSK_AUDIO_CACHE_SLOTS; i++) { /* resident: no IO */
        OskCacheEntry *c = &a->cache[i];
        if (c->key == key && atomic_load_explicit(&c->state, memory_order_acquire) == CACHE_READY) {
            sec = header_seconds((const OskSoundHeader *)c->data, c->size);
            break;
        }
    }
    if (sec < 0.0f) {
        for (u32 i = 0; i < a->cfg.streams; i++) { /* active stream: header already read by IO thread */
            OskStream *s = &a->streams[i];
            if (atomic_load_explicit(&s->state, memory_order_acquire) == STREAM_ACTIVE &&
                s->pak == pak && s->offset == e->offset && s->size == e->size) {
                sec = header_seconds(&s->hdr, s->size);
                break;
            }
        }
    }
    if (sec < 0.0f) {
        if (!allow_io)
            return -1.0f;
        OskSoundHeader sh;
        if (osk_file_read_at(&pak->file, e->offset, &sh, sizeof sh) != (s64)sizeof sh)
            return -1.0f;
        a->dur_reads++;
        sec = header_seconds(&sh, e->size);
    }
    if (sec >= 0.0f) {
        a->dur_cache[h].key = key;
        a->dur_cache[h].seconds = sec;
    }
    return sec;
}

f32 osk_audio_clip_duration(u64 key) { return clip_duration(key, 1); }

f32 osk_audio_clip_duration_cached(u64 key) { return clip_duration(key, 0); }

int osk_audio_clip_exists(u64 key)
{
    OskAudioPak *pak;
    return osk_audio_state && key && osk_audio_pak_find(key, &pak) != NULL;
}

void osk_audio_update(const OskAudioListener *listener)
{
    OskAudio *a = osk_audio_state;
    if (!a)
        return;
    if (listener)
        a->listener = *listener;
    for (u32 i = 0; i < OSK_AUDIO_VOICES; i++)
        if (slot_busy(a, i))
            send_gain(a, i);
}

void osk_audio_set_master_volume(f32 v)
{
    if (osk_audio_state) {
        osk_audio_state->master = v;
        osk_audio_update(NULL);
    }
}

void osk_audio_set_category_volume(u32 category, f32 v)
{
    if (osk_audio_state && category < OSK_SCAT_COUNT) {
        osk_audio_state->category_volume[category] = v;
        osk_audio_update(NULL);
    }
}

void osk_audio_set_category_duck(u32 category, f32 scale)
{
    OskAudio *a = osk_audio_state;
    if (!a || category >= OSK_SCAT_COUNT)
        return;
    if (scale < 0.0f) scale = 0.0f;
    if (scale > 1.0f) scale = 1.0f;
    if (fabsf(s_cat_duck[category] - scale) < 1e-4f)
        return;
    s_cat_duck[category] = scale;
    for (u32 i = 0; i < OSK_AUDIO_VOICES; i++)
        if (slot_busy(a, i) && a->game[i].category == category)
            send_gain(a, i);
}

void osk_audio_set_underwater(f32 depth)
{
    OskAudio *a = osk_audio_state;
    if (!a)
        return;
    if (depth < 0.0f) depth = 0.0f;
    if (depth > 1.0f) depth = 1.0f;
    if (fabsf(s_underwater - depth) < 1e-4f)
        return;
    s_underwater = depth;
    for (u32 i = 0; i < OSK_AUDIO_VOICES; i++)
        if (slot_busy(a, i) && a->game[i].category != OSK_SCAT_UI && a->game[i].category != OSK_SCAT_MUSIC)
            send_gain(a, i);
}

void osk_audio_set_paused(u32 mask)
{
    OskCmd c = { .type = CMD_PAUSE, .gen = mask, .cache = -1, .stream = -1 };
    if (osk_audio_state)
        push(osk_audio_state, &c);
}

/* ---- music ---- */

OskVoice osk_audio_music_play_ex(u64 key, f32 fade_in, f32 fade_out, int loop)
{
    OskAudio *a = osk_audio_state;
    if (!a)
        return 0;
    if (a->music_key == key && osk_audio_is_playing(a->music))
        return a->music;
    OskPlayParams p;
    osk_audio_default_params(&p);
    p.category = OSK_SCAT_MUSIC;
    p.priority = 255;
    p.stream = 1;
    p.loop = loop ? 1 : 0;
    p.fade_in = fade_in;
    OskVoice v = osk_audio_play(key, &p);
    if (!v)
        return 0; /* keep the old track rather than going silent */
    osk_audio_stop(a->music, fade_out);
    a->music = v;
    a->music_key = key;
    return v;
}

OskVoice osk_audio_music_play(u64 key, f32 crossfade, int loop)
{
    return osk_audio_music_play_ex(key, crossfade, crossfade, loop);
}

void osk_audio_music_stop(f32 fade)
{
    OskAudio *a = osk_audio_state;
    if (!a)
        return;
    osk_audio_stop(a->music, fade);
    a->music = 0;
    a->music_key = 0;
}

/* ---- descriptors ---- */

static const OskSoundDesc *bank_descs(const OskAudio *a, const OskSoundBankHeader **h)
{
    *h = (const OskSoundBankHeader *)a->bank;
    return (const OskSoundDesc *)(a->bank + (*h)->desc_offset);
}

static const OskSoundDesc *desc_by_form(const OskSoundDesc *d, u32 n, u32 form)
{
    u32 lo = 0, hi = n;
    while (lo < hi) {
        u32 mid = lo + (hi - lo) / 2;
        if (d[mid].form_id < form)
            lo = mid + 1;
        else
            hi = mid;
    }
    return lo < n && d[lo].form_id == form ? &d[lo] : NULL;
}

const OskSoundDesc *osk_audio_find_desc(u32 form)
{
    OskAudio *a = osk_audio_state;
    if (!a || !a->bank)
        return NULL;
    const OskSoundBankHeader *h;
    const OskSoundDesc *d = bank_descs(a, &h);
    const OskSoundDesc *hit = desc_by_form(d, h->desc_count, form);
    if (hit)
        return hit;
    const OskSoundAlias *al = (const OskSoundAlias *)(a->bank + h->alias_offset);
    u32 lo = 0, hi = h->alias_count;
    while (lo < hi) {
        u32 mid = lo + (hi - lo) / 2;
        if (al[mid].soun_form_id < form)
            lo = mid + 1;
        else
            hi = mid;
    }
    return lo < h->alias_count && al[lo].soun_form_id == form && al[lo].desc_index < h->desc_count
               ? &d[al[lo].desc_index]
               : NULL;
}

const OskSoundDesc *osk_audio_find_desc_by_name(const char *name)
{
    OskAudio *a = osk_audio_state;
    if (!a || !a->bank)
        return NULL;
    const OskSoundBankHeader *h;
    const OskSoundDesc *d = bank_descs(a, &h);
    u32 hash = osk_sound_name_hash(name);
    for (u32 i = 0; i < h->desc_count; i++)
        if (d[i].edid_hash == hash)
            return &d[i];
    return NULL;
}

static f32 rand01(OskAudio *a)
{
    a->rng ^= a->rng << 13;
    a->rng ^= a->rng >> 17;
    a->rng ^= a->rng << 5;
    return (f32)(a->rng >> 8) * (1.0f / 16777216.0f);
}

OskVoice osk_audio_play_desc(const OskSoundDesc *d, const f32 pos[3], f32 volume)
{
    return osk_audio_play_desc_ex(d, pos, volume, 0.0f);
}

OskVoice osk_audio_play_desc_ex(const OskSoundDesc *d, const f32 pos[3], f32 volume, f32 fade_in)
{
    OskAudio *a = osk_audio_state;
    if (!a || !a->bank || !d || !d->file_count)
        return 0;
    const OskSoundBankHeader *h = (const OskSoundBankHeader *)a->bank;
    if ((u64)d->first_file + d->file_count > h->file_count)
        return 0;
    const u64 *files = (const u64 *)(a->bank + h->file_offset);
    u32 pick = (u32)(rand01(a) * (f32)d->file_count);
    if (pick >= d->file_count)
        pick = d->file_count - 1u;

    OskPlayParams p;
    osk_audio_default_params(&p);
    f32 db = (f32)d->static_atten_cdb * 0.01f + (f32)d->db_var * rand01(a);
    p.volume = volume * powf(10.0f, -db / 20.0f);
    p.pitch = 1.0f + ((f32)d->freq_shift_pct + (f32)d->freq_var_pct * (rand01(a) * 2.0f - 1.0f)) * 0.01f;
    p.category = d->category;
    p.priority = d->priority;
    p.loop = (d->flags & OSK_SDESC_LOOP) ? 1 : 0;
    p.fade_in = fade_in;
    if (pos && (d->flags & OSK_SDESC_3D)) {
        p.positional = 1;
        memcpy(p.pos, pos, sizeof p.pos);
        p.atten.min_distance = d->min_distance;
        p.atten.max_distance = d->max_distance;
        memcpy(p.atten.curve, d->curve, sizeof p.atten.curve);
    }
    return osk_audio_play(files[d->first_file + pick], &p);
}

void osk_audio_get_stats(OskAudioStats *out)
{
    OskAudio *a = osk_audio_state;
    memset(out, 0, sizeof *out);
    if (!a)
        return;
    out->active_voices = atomic_load(&a->active);
    for (u32 i = 0; i < a->cfg.streams; i++)
        out->active_streams += atomic_load(&a->streams[i].state) != STREAM_FREE;
    out->underruns = atomic_load(&a->underruns);
    out->dropped_commands = atomic_load(&a->dropped);
    out->rejected_plays = atomic_load(&a->rejected);
    out->stolen_voices = atomic_load(&a->stolen);
    out->load_errors = atomic_load(&a->load_errors);
    out->device_errors = atomic_load(&a->device_errors);
    out->grains = atomic_load(&a->grains);
    out->mix_us_last = atomic_load(&a->mix_last);
    out->mix_us_peak = atomic_load(&a->mix_peak);
    out->mix_us_total = atomic_load(&a->mix_total);
    for (u32 i = 0; i < OSK_AUDIO_CACHE_SLOTS; i++)
        if (atomic_load(&a->cache[i].state) != CACHE_FREE) {
            out->cache_sounds++;
            out->cache_bytes += a->cache[i].size;
        }
    OskHeapStats hs;
    osk_heap_stats(a->heap, &hs);
    out->memory_used = (u32)hs.used;
    out->memory_bytes = (u32)a->block.size;
    out->clip_header_reads = a->dur_reads;
}
