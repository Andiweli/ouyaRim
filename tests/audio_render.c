/* Host tool: renders the runtime's output from converted packs to a 48 kHz WAV, for listening and
 * for comparison against the source assets.
 *   audio_render <pak dir> <out.wav>              demo scene (music, ambience, 3D fire, voice, UI)
 *   audio_render <pak dir> <out.wav> <path> <s>   one sound/music path, `s` seconds, unmodified */
#include "audio/audio.h"
#include "core/log.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static FILE *g_out;
static u32 g_frames;

static void render(f32 seconds, OskVoice orbit)
{
    static f32 angle;
    static s16 buf[2 * 512];
    for (u32 n = (u32)(seconds * 48000.0f / 512.0f); n; n--) {
        if (orbit) {
            angle += 0.02f;
            const f32 pos[3] = { 400.0f * sinf(angle), 400.0f * cosf(angle), 0.0f };
            osk_audio_set_position(orbit, pos);
        }
        osk_audio_update(NULL);
        while (osk_audio_pump_io()) {
        }
        osk_audio_render(buf, 512);
        fwrite(buf, 4, 512, g_out);
        g_frames += 512;
    }
}

static void wav_header(void)
{
    u32 data = g_frames * 4, riff = data + 36, fmt = 16, rate = 48000, bps = 192000;
    u16 pcm = 1, ch = 2, align = 4, bits = 16;
    fseek(g_out, 0, SEEK_SET);
    fwrite("RIFF", 1, 4, g_out);
    fwrite(&riff, 4, 1, g_out);
    fwrite("WAVEfmt ", 1, 8, g_out);
    fwrite(&fmt, 4, 1, g_out);
    fwrite(&pcm, 2, 1, g_out);
    fwrite(&ch, 2, 1, g_out);
    fwrite(&rate, 4, 1, g_out);
    fwrite(&bps, 4, 1, g_out);
    fwrite(&align, 2, 1, g_out);
    fwrite(&bits, 2, 1, g_out);
    fwrite("data", 1, 4, g_out);
    fwrite(&data, 4, 1, g_out);
}

int main(int argc, char **argv)
{
    if (argc != 3 && argc != 5) {
        fprintf(stderr, "usage: audio_render <pak dir> <out.wav> [<path> <seconds>]\n");
        return 2;
    }
    OskAudioConfig c = { 0 };
    if (osk_audio_init(&c) != OSK_OK)
        return 1;
    char path[1024];
    const char *paks[3] = { "sounds.osk", "music.osk", "voices.osk" };
    for (int i = 0; i < 3; i++) {
        snprintf(path, sizeof path, "%s/%s", argv[1], paks[i]);
        osk_audio_mount(path);
    }
    g_out = fopen(argv[2], "wb");
    if (!g_out)
        return 1;
    wav_header();
    if (argc == 5) {
        OskPlayParams p;
        osk_audio_default_params(&p);
        p.pan = 0.0f;
        if (!osk_audio_play(osk_path_key(argv[3]), &p)) {
            fprintf(stderr, "not found: %s\n", argv[3]);
            return 1;
        }
        render((f32)atof(argv[4]), 0);
    } else {
        osk_audio_music_play(osk_path_key("music/explore/mus_explore_day_01.xwm"), 1.0f, 1);
        render(4, 0);
        const f32 at[3] = { 400, 0, 0 };
        osk_audio_play_desc(osk_audio_find_desc_by_name("AMBrCricketsForestPineNight05LP"), NULL, 0.6f);
        OskVoice fire = osk_audio_play_desc(osk_audio_find_desc_by_name("FXFireLarge01LPSD"), at, 1.0f);
        render(6, fire);
        OskPlayParams p;
        osk_audio_default_params(&p);
        p.category = OSK_SCAT_VOICE;
        osk_audio_play(osk_path_key("sound/voice/skyrim.esm/femalechild/mq102a__0002c44a_1.fuz"), &p);
        for (int i = 0; i < 5; i++) {
            osk_audio_play_desc(osk_audio_find_desc_by_name("UIMenuOKSD"), NULL, 1.0f);
            render(1, fire);
        }
        osk_audio_music_play(osk_path_key("music/explore/mus_explore_night_05.xwm"), 3.0f, 1);
        render(6, fire);
    }
    wav_header();
    fclose(g_out);
    OskAudioStats s;
    osk_audio_get_stats(&s);
    printf("%.1f s rendered, underruns %u, load errors %u, rejected %u\n", g_frames / 48000.0, s.underruns,
           s.load_errors, s.rejected_plays);
    osk_audio_shutdown();
    return 0;
}
