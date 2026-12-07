/* Host cost of the audio inner loops and of full mixer grains. Numbers are HOST numbers: they rank
 * alternatives and catch regressions; they say nothing absolute about a Cortex-A9. */
#include "audio/audio.h"
#include "audio/mix.h"
#include "audio_fixture.h"
#include "core/profile.h"

static s16 gen(u32 i, u32 c) { return (s16)(9000.0 * sin((double)i * 0.07 + c) + (double)((i * 7919u) % 2001u) - 1000.0); }

int main(void)
{
    enum { N = 512, IT = 200000 };
    static s16 src[N * 5], dst[N], out[2 * N];
    static s32 acc[2][N];
    for (u32 i = 0; i < N * 5; i++)
        src[i] = gen(i, 0);
#ifdef OSK_AUDIO_NEON
    const char *simd = "NEON";
#else
    const char *simd = "scalar";
#endif
    printf("HOST build, mix_add uses %s; times per call of %d frames\n", simd, N);
#define TIME(label, stmt)                                                        \
    do {                                                                         \
        u64 t0 = osk_time_us();                                                  \
        for (int it = 0; it < IT; it++) {                                        \
            stmt;                                                                \
            __asm__ volatile("" : : : "memory");                                 \
        }                                                                        \
        printf("  %-24s %7.1f ns\n", label, (double)(osk_time_us() - t0) * 1000.0 / IT); \
    } while (0)
    TIME("mix_add (SIMD)", osk_mix_add(acc[0], src, N, 1000, 30000));
    TIME("mix_add (scalar)", osk_mix_add_scalar(acc[0], src, N, 1000, 30000));
    TIME("mix_output (SIMD)", osk_mix_output(out, acc[0], acc[1], N));
    TIME("mix_output (scalar)", osk_mix_output_scalar(out, acc[0], acc[1], N));
    TIME("resample 32k->48k", osk_mix_resample(dst, src, N, 0, (u64)(32000.0 / 48000.0 * 4294967296.0)));

    static u8 blk[OSK_SOUND_BLOCK_BYTES];
    FixSound s = fix_sound(1, 32000, 1, OSK_SOUND_BLOCK_FRAMES, 0, 0, gen);
    memcpy(blk, s.payload + sizeof(OskSoundHeader), sizeof blk);
    static s16 pcm[OSK_SOUND_BLOCK_FRAMES];
    u64 t0 = osk_time_us();
    for (int it = 0; it < IT; it++) {
        osk_ima_decode_block(blk, OSK_SOUND_BLOCK_BYTES, pcm);
        __asm__ volatile("" : : "r"(pcm) : "memory");
    }
    printf("  %-24s %7.2f ns/sample\n", "IMA decode", (double)(osk_time_us() - t0) * 1000.0 / IT / OSK_SOUND_BLOCK_FRAMES);

    /* whole mixer: 32 looping mono 32 kHz voices, then 2 stereo streams + 14 voices */
    FixSound f[2] = { fix_sound(osk_path_key("sound/m.wav"), 32000, 1, 64000, 0, 64000, gen),
                      fix_sound(osk_path_key("music/s.xwm"), 22050, 2, 400000, 0, 400000, gen) };
    if (!fix_write_pak("audio_bench.osk", f, 2))
        return 1;
    for (int scenario = 0; scenario < 3; scenario++) {
        OskAudioConfig c = { 0 };
        if (osk_audio_init(&c) != OSK_OK || osk_audio_mount("audio_bench.osk") != OSK_OK)
            return 1;
        OskPlayParams p;
        osk_audio_default_params(&p);
        u32 mono = scenario == 0 ? 32 : scenario == 1 ? 14 : 0;
        u32 streams = scenario == 0 ? 0 : scenario == 1 ? 2 : 1;
        for (u32 i = 0; i < streams; i++) {
            p.stream = 1;
            osk_audio_play(osk_path_key("music/s.xwm"), &p);
        }
        p.stream = 0;
        for (u32 i = 0; i < mono; i++) {
            p.volume = 0.05f;
            p.pitch = 0.9f + 0.006f * (f32)i;
            osk_audio_play(osk_path_key("sound/m.wav"), &p);
        }
        static s16 buf[2 * N];
        const int grains = 20000;
        u64 mix = 0;
        for (int g = 0; g < grains; g++) {
            while (osk_audio_pump_io()) {
            }
            u64 a = osk_time_us();
            osk_audio_render(buf, N);
            mix += osk_time_us() - a;
        }
        OskAudioStats st;
        osk_audio_get_stats(&st);
        double us = (double)mix / grains;
        printf("  %2u mono + %u stereo stream: %6.1f us per %d-frame grain = %.2f%% of one HOST core (underruns %u)\n",
               mono, streams, us, N, us / (N / 48000.0 * 1e6) * 100.0, st.underruns);
        osk_audio_shutdown();
    }
    remove("audio_bench.osk");
    return 0;
}
