/* On-device audio check. No graphics: listen, then read ux0:data/opensk/audio_bench_log.txt. */
#include "audio/audio.h"
#include "core/log.h"
#include "core/mem.h"
#include "core/profile.h"
#include "platform/platform.h"
#include "platform/thread.h"

#include <psp2/audiodec.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/sysmodule.h>

#include <math.h>

static void log_stats(const char *phase)
{
    static u64 last_total;
    static u32 last_grains;
    OskAudioStats s;
    osk_audio_get_stats(&s);
    u32 grains = s.grains - last_grains;
    OSK_LOGI("[%s] voices %u streams %u grains %u mix avg %u us peak %u us underruns %u load_err %u dev_err %u "
             "rejected %u stolen %u cache %u sounds %u KiB, memory %u/%u KiB",
             phase, s.active_voices, s.active_streams, grains,
             grains ? (unsigned)((s.mix_us_total - last_total) / grains) : 0u, s.mix_us_peak, s.underruns,
             s.load_errors, s.device_errors, s.rejected_plays, s.stolen_voices, s.cache_sounds, s.cache_bytes / 1024,
             s.memory_used / 1024, s.memory_bytes / 1024);
    last_total = s.mix_us_total;
    last_grains = s.grains;
}

/* Runs `ms` of 60 Hz updates; `orbit` (optional) circles the listener at 400 units. */
static void run(u32 ms, OskVoice orbit)
{
    static f32 angle;
    for (u32 t = 0; t < ms; t += 16) {
        if (orbit) {
            angle += 0.03f;
            const f32 pos[3] = { 400.0f * sinf(angle), 400.0f * cosf(angle), 0.0f };
            osk_audio_set_position(orbit, pos);
        }
        osk_audio_update(NULL);
        osk_platform_keep_awake();
        osk_log_tick();
        osk_thread_sleep_us(16000);
    }
}

/* Codec-decision evidence: can this process set up the hardware MP3 decoder at all? */
static void probe_audiodec(void)
{
    int load = sceSysmoduleLoadModule(SCE_SYSMODULE_AUDIOCODEC);
    SceAudiodecInitParam init = { 0 };
    init.mp3.size = sizeof init.mp3;
    init.mp3.totalStreams = 1;
    u64 t0 = osk_time_us();
    int lib = sceAudiodecInitLibrary(SCE_AUDIODEC_TYPE_MP3, &init);
    static SceAudiodecInfo info;
    static SceAudiodecCtrl ctrl;
    info.mp3.size = sizeof info.mp3;
    info.mp3.ch = 2;
    info.mp3.version = SCE_AUDIODEC_MP3_MPEG_VERSION_1;
    ctrl.size = sizeof ctrl;
    ctrl.pInfo = &info;
    ctrl.wordLength = SCE_AUDIODEC_WORD_LENGTH_16BITS;
    int dec = sceAudiodecCreateDecoder(&ctrl, SCE_AUDIODEC_TYPE_MP3);
    u64 t1 = osk_time_us();
    OSK_LOGI("[audiodec probe] sysmodule 0x%08x, init MP3 0x%08x, create decoder 0x%08x, %u us", (unsigned)load,
             (unsigned)lib, (unsigned)dec, (unsigned)(t1 - t0));
    if (dec >= 0)
        sceAudiodecDeleteDecoder(&ctrl);
    if (lib >= 0)
        sceAudiodecTermLibrary(SCE_AUDIODEC_TYPE_MP3);
}

int main(void)
{
    osk_platform_init();
    osk_log_set_file("ux0:data/opensk/audio_bench_log.txt");
    osk_platform_set_clocks(444, 0, 0);
    probe_audiodec();
    if (osk_audio_init(NULL) != OSK_OK) {
        OSK_LOGE("audio init failed");
        goto out;
    }
    char path[256];
    const char *paks[3] = { "sounds.osk", "music.osk", "voices.osk" };
    for (int i = 0; i < 3; i++)
        if (osk_platform_path(path, sizeof path, paks[i]))
            osk_audio_mount(path);

    OSK_LOGI("music");
    if (!osk_audio_music_play(osk_path_key("music/explore/mus_explore_day_01.xwm"), 1.0f, 1))
        OSK_LOGE("music track not found");
    run(4000, 0);
    log_stats("music");

    OSK_LOGI("2D ambience + orbiting 3D fire");
    const OskSoundDesc *amb = osk_audio_find_desc_by_name("AMBrCricketsForestPineNight05LP");
    const OskSoundDesc *fire = osk_audio_find_desc_by_name("FXFireLarge01LPSD");
    const f32 at[3] = { 400, 0, 0 };
    OskVoice a = osk_audio_play_desc(amb, NULL, 0.6f);
    OskVoice f = osk_audio_play_desc(fire, at, 1.0f);
    OSK_LOGI("descriptors: ambience %p voice %u, fire %p voice %u", (const void *)amb, a, (const void *)fire, f);
    run(5000, f);
    log_stats("ambience");

    OSK_LOGI("voice line + UI clicks + crossfade");
    OskPlayParams p;
    osk_audio_default_params(&p);
    p.category = OSK_SCAT_VOICE;
    p.priority = 250;
    OskVoice line = osk_audio_play(osk_path_key("sound/voice/skyrim.esm/femalechild/mq102a__0002c44a_1.fuz"), &p);
    OSK_LOGI("voice line %u", line);
    for (int i = 0; i < 5; i++) {
        osk_audio_play_desc(osk_audio_find_desc_by_name("UIMenuOKSD"), NULL, 1.0f);
        run(500, f);
    }
    osk_audio_music_play(osk_path_key("music/explore/mus_explore_night_05.xwm"), 3.0f, 1);
    run(4000, f);
    log_stats("voice+crossfade");

    OSK_LOGI("stress: 32 voices");
    for (u32 i = 0; i < OSK_AUDIO_VOICES; i++) {
        const f32 pos[3] = { (f32)((int)(i % 8) - 4) * 100.0f, 200.0f, 0 };
        osk_audio_play_desc(fire, pos, 0.3f);
    }
    run(1000, f);
    log_stats("stress warmup");
    run(5000, f);
    log_stats("stress");

    osk_audio_music_stop(0.5f);
    run(700, 0);
    osk_audio_shutdown();
    OSK_LOGI("done");
out:
    osk_log_shutdown();
    osk_platform_shutdown();
    sceKernelExitProcess(0);
    return 0;
}
