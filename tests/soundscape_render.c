/* Host tool: runs the soundscape on converted data (sounds/music/soundscape/env .osk) along a scripted walk
 * and renders the mix to a 48 kHz WAV; prints soundscape stats and HOST mixer cost.
 *   soundscape_render <data dir> <out.wav> [--hour H] [--weather FORMID] [--seconds S] [--baseline]
 *       [--x X --y Y] [--speed U_PER_S] [--heading RAD]
 * --baseline renders only the old placeholder (one looping exploration track) for a cost comparison.
 * Listener height: the z of the nearest emitter in the soundscape table within 4000 units (no collision
 * here), else 0. */
#include "audio/audio.h"
#include "audio/soundscape.h"
#include "core/profile.h"
#include "env/env.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static FILE *g_out;
static u32 g_frames;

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

/* Reads one payload from an OSKP file (8-aligned malloc). */
static void *read_payload(const char *path, u64 key, u32 *size)
{
    FILE *f = fopen(path, "rb");
    if (!f)
        return NULL;
    OskPakHeader h;
    void *out = NULL;
    if (fread(&h, sizeof h, 1, f) == 1 && h.magic == OSK_PAK_MAGIC) {
        OskPakEntry *e = malloc(sizeof *e * h.entry_count);
        fseeko(f, (off_t)h.toc_offset, SEEK_SET);
        if (e && fread(e, sizeof *e, h.entry_count, f) == h.entry_count)
            for (u32 i = 0; i < h.entry_count; i++)
                if (e[i].key == key) {
                    out = malloc(e[i].size);
                    fseeko(f, (off_t)e[i].offset, SEEK_SET);
                    if (fread(out, 1, e[i].size, f) != e[i].size) {
                        free(out);
                        out = NULL;
                    }
                    *size = e[i].size;
                }
        free(e);
    }
    fclose(f);
    return out;
}

int main(int argc, char **argv)
{
    if (argc < 3) {
        fprintf(stderr, "usage: soundscape_render <data dir> <out.wav> [--hour H] [--weather ID] [--seconds S] "
                        "[--baseline] [--x X --y Y] [--speed S] [--heading RAD]\n");
        return 2;
    }
    char root[512], p[600];
    snprintf(root, sizeof root, "%s/", argv[1]);
    f32 hour = 12.0f, seconds = 60.0f, x = 21600.0f, y = -45600.0f, speed = 100.0f, heading = 0.35f;
    u32 weather = 0;
    int baseline = 0;
    for (int i = 3; i < argc; i++) {
        if (!strcmp(argv[i], "--hour") && i + 1 < argc) hour = (f32)atof(argv[++i]);
        else if (!strcmp(argv[i], "--weather") && i + 1 < argc) weather = (u32)strtoul(argv[++i], NULL, 16);
        else if (!strcmp(argv[i], "--seconds") && i + 1 < argc) seconds = (f32)atof(argv[++i]);
        else if (!strcmp(argv[i], "--x") && i + 1 < argc) x = (f32)atof(argv[++i]);
        else if (!strcmp(argv[i], "--y") && i + 1 < argc) y = (f32)atof(argv[++i]);
        else if (!strcmp(argv[i], "--speed") && i + 1 < argc) speed = (f32)atof(argv[++i]);
        else if (!strcmp(argv[i], "--heading") && i + 1 < argc) heading = (f32)atof(argv[++i]);
        else if (!strcmp(argv[i], "--baseline")) baseline = 1;
    }

    OskAudioConfig c = {0};
    c.threaded = 0;
    if (osk_audio_init(&c) != OSK_OK)
        return 1;
    static const char *packs[] = {"sounds.osk", "music.osk", "voices.osk"};
    for (u32 i = 0; i < 3; i++) {
        snprintf(p, sizeof p, "%s%s", root, packs[i]);
        osk_audio_mount(p);
    }

    /* environment from env.osk (weather, rain, thunder, hour) */
    OskEnv env;
    OskEnvState es;
    int env_ok = 0;
    u32 env_size = 0;
    snprintf(p, sizeof p, "%senv.osk", root);
    void *env_payload = read_payload(p, osk_path_key(OSK_ENV_KEY_PATH), &env_size);
    if (env_payload && osk_env_init(&env, env_payload, env_size) == OSK_OK &&
        osk_env_set_exterior(&env, 0x3C) == OSK_OK) {
        osk_env_set_time(&env, hour, 0);
        osk_env_set_timescale(&env, 20.0f);
        osk_env_set_position(&env, x, y);
        if (weather)
            osk_env_force_weather(&env, weather, 1);
        osk_env_evaluate(&env, &es);
        env_ok = 1;
    } else {
        fprintf(stderr, "env.osk not usable: clear weather, fixed hour\n");
    }

    /* listener height from nearby emitters */
    f32 z = 0.0f;
    {
        u32 sz = 0;
        snprintf(p, sizeof p, "%ssoundscape.osk", root);
        void *t = read_payload(p, OSK_SSC_KEY, &sz);
        if (t && osk_soundscape_table_valid(t, sz)) {
            u32 n;
            const OskSscEmitter *e = (const OskSscEmitter *)osk_ssc_section(t, OSK_SSC_SEC_EMITTERS, &n);
            f32 best = 4000.0f * 4000.0f;
            for (u32 i = 0; i < n; i++) {
                f32 dx = e[i].pos[0] - x, dy = e[i].pos[1] - y, d2 = dx * dx + dy * dy;
                if (d2 < best) best = d2, z = e[i].pos[2];
            }
        }
        free(t);
    }

    g_out = fopen(argv[2], "wb");
    if (!g_out)
        return 1;
    wav_header();
    OskAudioListener l = {{x, y, z}, {sinf(heading), cosf(heading), 0}, {0, 0, 1}};
    OskSoundscapeInput in = {0};
    in.data_root = root;
    in.listener = &l;
    in.world_form_id = 0x3C;
    in.hour = hour;
    in.player_active = 1;
    in.grounded = 1;
    if (baseline) {
        int night = hour < 5.5f || hour >= 20.f;
        osk_audio_music_play(osk_path_key(night ? "music/explore/mus_explore_night_05.xwm"
                                                : "music/explore/mus_explore_day_01.xwm"), 3.0f, 1);
    }
    static s16 buf[2 * 800];
    const f32 dt = 1.0f / 60.0f;
    u64 ss_us = 0, ss_peak = 0;
    u32 frames = 0, max_voices = 0;
    char last_track[64] = "";
    for (f32 t = 0; t < seconds; t += dt) {
        /* walk forward, turning slowly so the path stays inside the village */
        const f32 h = heading + 0.6f * sinf(t * 0.05f);
        l.forward[0] = sinf(h);
        l.forward[1] = cosf(h);
        l.pos[0] += l.forward[0] * speed * dt;
        l.pos[1] += l.forward[1] * speed * dt;
        in.player_vel[0] = l.forward[0] * speed;
        in.player_vel[1] = l.forward[1] * speed;
        memcpy(in.player_pos, l.pos, sizeof in.player_pos);
        in.player_pos[2] -= 100.0f;
        in.dt = dt;
        if (env_ok) {
            osk_env_set_position(&env, l.pos[0], l.pos[1]);
            osk_env_update(&env, dt, &es);
            in.env = &es;
        }
        osk_audio_update(&l);
        if (!baseline) {
            u64 t0 = osk_time_us();
            osk_soundscape_update(&in);
            u64 us = osk_time_us() - t0;
            ss_us += us;
            if (us > ss_peak) ss_peak = us;
        }
        while (osk_audio_pump_io()) {
        }
        osk_audio_render(buf, 800);
        fwrite(buf, 4, 800, g_out);
        g_frames += 800;
        frames++;
        OskAudioStats as;
        osk_audio_get_stats(&as);
        if (as.active_voices > max_voices) max_voices = as.active_voices;
        OskSoundscapeStats st;
        osk_soundscape_get_stats(&st);
        if (!baseline && strcmp(st.music_track, last_track)) {
            printf("t=%6.1fs hour %5.2f music %s / %s\n", (double)t, (double)(env_ok ? es.hour : hour), st.music_type,
                   st.music_track);
            snprintf(last_track, sizeof last_track, "%s", st.music_track);
        }
    }
    wav_header();
    fclose(g_out);
    OskAudioStats as;
    osk_audio_get_stats(&as);
    OskSoundscapeStats st;
    osk_soundscape_get_stats(&st);
    printf("rendered %.1f s to %s (%s)\n", (double)g_frames / 48000.0, argv[2], baseline ? "baseline" : "soundscape");
    printf("HOST mixer: %u render calls of 800 frames, avg %.1f us, peak %u us; max voices %u; underruns %u, "
           "load errors %u, rejected %u\n",
           as.grains, as.grains ? (double)as.mix_us_total / as.grains : 0.0, as.mix_us_peak, max_voices, as.underruns,
           as.load_errors, as.rejected_plays);
    if (!baseline)
        printf("HOST soundscape update: avg %.1f us, peak %llu us; tracks %u silences %u; regions %u beds %u "
               "one-shots %u; emitters started %u; footsteps %u; weather %08x\n",
               frames ? (double)ss_us / frames : 0.0, (unsigned long long)ss_peak, st.music_tracks_started,
               st.music_silences, st.region_count, st.beds_active, st.oneshots_played, st.emitters_started,
               st.footsteps, env_ok ? (unsigned)es.weather_form_id : 0u);
    osk_audio_shutdown();
    free(env_payload);
    return 0;
}
