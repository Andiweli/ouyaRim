/* audio/device.h on OpenSL ES. The mixer has two buffers and fills one again as soon as write() returns, while OpenSL still
 * plays from the memory it was given: every grain is copied into a ring of our own. The ring is ~85 ms long, because Android
 * 4.1's own mixer fetches in large steps; write() waits for a free place, which is the pacing the mixer wants. */
#include "audio/device.h"
#include "core/log.h"
#include "osk_native.h"

#include <SLES/OpenSLES.h>
#include <SLES/OpenSLES_Android.h>
#include <semaphore.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <unistd.h>
#include <sys/syscall.h>

#define RING 8u /* grains of 512 frames */
#define MAX_GRAIN 1024u

static SLObjectItf s_eng_o, s_mix_o, s_play_o;
static SLPlayItf s_play;
static SLAndroidSimpleBufferQueueItf s_q;
static sem_t s_free;
static s16 s_ring[RING][MAX_GRAIN * 2];
static u32 s_grain, s_next, s_written;
static volatile u32 s_empty; /* times the queue ran dry */

/* audiotest.txt: keeps the first DUMP_S seconds after its delay (seconds, in the file) and writes them to audiotest.pcm. */
#define DUMP_S 20u
static s16 *s_dump;
static u32 s_dump_at, s_dump_n;
static void dump(const s16 *buf) {
    if (!s_dump || s_written * s_grain < s_dump_at) return;
    if (s_dump_n + s_grain <= DUMP_S * 48000u) {
        memcpy(s_dump + s_dump_n * 2, buf, s_grain * 4u);
        s_dump_n += s_grain;
        return;
    }
    FILE *f = fopen("ux0:data/opensk/audiotest.pcm", "wb");
    if (f) fwrite(s_dump, 4, s_dump_n, f), fclose(f);
    OSK_LOGI("audio: audiotest.pcm written, queue ran dry %u times", s_empty);
    free(s_dump);
    s_dump = NULL;
}
static volatile int s_ready, s_paused;

static void done(SLAndroidSimpleBufferQueueItf q, void *ctx) {
    SLAndroidSimpleBufferQueueState st;
    (void)ctx;
    if ((*q)->GetState(q, &st) == SL_RESULT_SUCCESS && !st.count) s_empty++;
    sem_post(&s_free);
}

int osk_audio_device_open(u32 grain) {
    SLEngineItf eng;
    if (grain > MAX_GRAIN) return -10;
    s_grain = grain, s_next = 0;
    sem_init(&s_free, 0, RING);
    setpriority(PRIO_PROCESS, (id_t)syscall(__NR_gettid), -16); /* the mixer thread opens the device: Android's urgent audio */
    if (!s_written) {
        FILE *f = fopen("ux0:data/opensk/audiotest.txt", "r");
        u32 t = 0;
        if (f) {
            if (fscanf(f, "%u", &t) == 1) s_dump_at = t * 48000u, s_dump = malloc(DUMP_S * 48000u * 4u);
            fclose(f);
        }
    }
    if (slCreateEngine(&s_eng_o, 0, NULL, 0, NULL, NULL) != SL_RESULT_SUCCESS) return -1;
    if ((*s_eng_o)->Realize(s_eng_o, SL_BOOLEAN_FALSE) != SL_RESULT_SUCCESS) return -2;
    if ((*s_eng_o)->GetInterface(s_eng_o, SL_IID_ENGINE, &eng) != SL_RESULT_SUCCESS) return -3;
    if ((*eng)->CreateOutputMix(eng, &s_mix_o, 0, NULL, NULL) != SL_RESULT_SUCCESS) return -4;
    if ((*s_mix_o)->Realize(s_mix_o, SL_BOOLEAN_FALSE) != SL_RESULT_SUCCESS) return -5;
    SLDataLocator_AndroidSimpleBufferQueue lq = {SL_DATALOCATOR_ANDROIDSIMPLEBUFFERQUEUE, RING};
    SLDataFormat_PCM fmt = {SL_DATAFORMAT_PCM, 2, SL_SAMPLINGRATE_48, SL_PCMSAMPLEFORMAT_FIXED_16, SL_PCMSAMPLEFORMAT_FIXED_16,
                            SL_SPEAKER_FRONT_LEFT | SL_SPEAKER_FRONT_RIGHT, SL_BYTEORDER_LITTLEENDIAN};
    SLDataSource src = {&lq, &fmt};
    SLDataLocator_OutputMix lm = {SL_DATALOCATOR_OUTPUTMIX, s_mix_o};
    SLDataSink snk = {&lm, NULL};
    const SLInterfaceID ids[1] = {SL_IID_ANDROIDSIMPLEBUFFERQUEUE};
    const SLboolean req[1] = {SL_BOOLEAN_TRUE};
    if ((*eng)->CreateAudioPlayer(eng, &s_play_o, &src, &snk, 1, ids, req) != SL_RESULT_SUCCESS) return -6;
    if ((*s_play_o)->Realize(s_play_o, SL_BOOLEAN_FALSE) != SL_RESULT_SUCCESS) return -7;
    if ((*s_play_o)->GetInterface(s_play_o, SL_IID_PLAY, &s_play) != SL_RESULT_SUCCESS) return -8;
    if ((*s_play_o)->GetInterface(s_play_o, SL_IID_ANDROIDSIMPLEBUFFERQUEUE, &s_q) != SL_RESULT_SUCCESS) return -9;
    (*s_q)->RegisterCallback(s_q, done, NULL);
    s_ready = 1;
    (*s_play)->SetPlayState(s_play, s_paused ? SL_PLAYSTATE_PAUSED : SL_PLAYSTATE_PLAYING);
    return 0;
}

int osk_audio_device_write(const s16 *buf) {
    if (!s_ready) return -1;
    while (sem_wait(&s_free)) {}
    s16 *b = s_ring[s_next];
    s_next = (s_next + 1) % RING;
    memcpy(b, buf, s_grain * 4u);
    s_written++;
    dump(b);
    if ((*s_q)->Enqueue(s_q, b, s_grain * 4u) != SL_RESULT_SUCCESS) {
        sem_post(&s_free);
        return -2;
    }
    return 0;
}

void osk_audio_device_close(void) {
    s_ready = 0;
    if (s_play_o) (*s_play_o)->Destroy(s_play_o);
    if (s_mix_o) (*s_mix_o)->Destroy(s_mix_o);
    if (s_eng_o) (*s_eng_o)->Destroy(s_eng_o);
    s_play_o = s_mix_o = s_eng_o = NULL;
}

void osk_android_audio_pause(int on) {
    s_paused = on;
    if (s_ready) (*s_play)->SetPlayState(s_play, on ? SL_PLAYSTATE_PAUSED : SL_PLAYSTATE_PLAYING);
}
