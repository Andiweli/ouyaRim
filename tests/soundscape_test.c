/* Soundscape runtime on synthetic data: music sequencing (time of day, silence, combat, cell/region
 * selection), region beds and one-shots, weather beds, positional emitters, footsteps by material, table
 * validation. The mixer runs synchronously on the null device (threaded = 0). */
#include "audio/audio.h"
#include "audio/soundscape.h"
#include "audio_fixture.h"
#include "core_check.h"
#include "env/env.h"

#include <osk/collision.h>

enum { D_BED = 0x100, D_ONE, D_FIRE, D_STEP_DIRT, D_STEP_STONE, D_RAIN, D_COUNT_ = 6 };
#define K(n) osk_path_key(n)
#define WEATHER_RAIN 0xAAAAu
#define WEATHER_CLEAR 0xBBBBu
#define STONE_CRC 3741512247u

static s16 gen_tone(u32 i, u32 c) { return (s16)(6000.0 * sin((double)i * 0.05 + c)); }

static const char *sound_paths[D_COUNT_] = {"sound/t/bed.wav", "sound/t/one.wav", "sound/t/fire.wav",
                                            "sound/t/dirt.wav", "sound/t/stone.wav", "sound/t/rain.wav"};

static void write_paks(const char *dir)
{
    char p[512];
    /* sounds + descriptor bank */
    FixSound s[D_COUNT_ + 1];
    for (u32 i = 0; i < D_COUNT_; i++) {
        int loop = i == 0 || i == 2 || i == 5;
        s[i] = fix_sound(K(sound_paths[i]), 32000, 1, loop ? 32000 : 6000, 0, loop ? 32000 : 0, gen_tone);
    }
    static u8 bank[sizeof(OskSoundBankHeader) + D_COUNT_ * sizeof(OskSoundDesc) + D_COUNT_ * 8];
    OskSoundBankHeader *bh = (OskSoundBankHeader *)bank;
    bh->magic = OSK_SOUND_BANK_MAGIC;
    bh->version = OSK_SOUND_BANK_VERSION;
    bh->header_size = sizeof *bh;
    bh->desc_count = D_COUNT_;
    bh->desc_offset = sizeof *bh;
    bh->file_count = D_COUNT_;
    bh->file_offset = sizeof *bh + D_COUNT_ * sizeof(OskSoundDesc);
    bh->alias_offset = sizeof bank;
    for (u32 i = 0; i < D_COUNT_; i++) {
        OskSoundDesc d = {0};
        d.form_id = D_BED + i;
        d.first_file = i;
        d.file_count = 1;
        d.category = i >= 3 && i <= 4 ? OSK_SCAT_SFX : OSK_SCAT_AMBIENT;
        d.flags = (i == 0 || i == 2 || i == 5) ? OSK_SDESC_LOOP : 0;
        if (i == 1 || i == 2 || i == 3 || i == 4) d.flags |= OSK_SDESC_3D;
        d.min_distance = 100;
        d.max_distance = i == 1 ? 3000.0f : 1000.0f;
        memcpy(d.curve, (u8[5]){100, 50, 20, 5, 0}, 5);
        d.priority = 128;
        memcpy(bank + bh->desc_offset + i * sizeof d, &d, sizeof d);
        u64 key = K(sound_paths[i]);
        memcpy(bank + bh->file_offset + i * 8, &key, 8);
    }
    s[D_COUNT_] = (FixSound){OSK_SOUND_BANK_KEY, bank, sizeof bank};
    snprintf(p, sizeof p, "%s/ss_sounds.osk", dir);
    CHECK(fix_write_pak(p, s, D_COUNT_ + 1));
    /* music: 2 s stereo tracks */
    const char *m[] = {"music/t/day1.xwm", "music/t/day2.xwm", "music/t/night1.xwm", "music/t/combat.xwm"};
    FixSound ms[4];
    for (u32 i = 0; i < 4; i++) ms[i] = fix_sound(K(m[i]), 22050, 2, 44100, 0, 0, gen_tone);
    snprintf(p, sizeof p, "%s/ss_music.osk", dir);
    CHECK(fix_write_pak(p, ms, 4));
}

/* ---- synthetic OSSC table ---- */
static u64 mask_range(f32 from, f32 to) /* [from, to) with wrap */
{
    u64 m = 0;
    for (int h = 0; h < 48; h++) {
        f32 t = h * 0.5f + 0.25f;
        int in = from <= to ? (t >= from && t < to) : (t >= from || t < to);
        if (in) m |= 1ull << h;
    }
    return m;
}

static _Alignas(8) u8 g_table[8192];
static u32 g_table_size;

static void build_table(void)
{
    OskSscMusicType types[2] = {{0}};
    OskSscTrack tracks[5] = {{0}};
    u32 refs[16], nref = 0;
    const char *tn[5] = {"T_Day1", "T_Day2", "T_Night1", "T_Silent3", "T_Combat"};
    const char *tk[5] = {"music/t/day1.xwm", "music/t/day2.xwm", "music/t/night1.xwm", NULL, "music/t/combat.xwm"};
    for (u32 i = 0; i < 5; i++) {
        tracks[i].form_id = 0x500 + i;
        tracks[i].key = tk[i] ? K(tk[i]) : 0;
        tracks[i].type = tk[i] ? OSK_SSC_TRK_SINGLE : OSK_SSC_TRK_SILENT;
        tracks[i].duration = tk[i] ? 0.0f : 3.0f;
        tracks[i].hour_mask = OSK_SSC_ALL_HOURS;
        strcpy(tracks[i].name, tn[i]);
    }
    tracks[0].hour_mask = tracks[1].hour_mask = mask_range(5, 22);
    tracks[2].hour_mask = mask_range(22, 5);
    types[0] = (OskSscMusicType){.form_id = 0x600, .flags = OSK_SSC_MUSF_CYCLE, .fade = 1.0f, .first_track = nref,
                                 .track_count = 4, .kind = OSK_SSC_MUS_TOWN};
    strcpy(types[0].name, "MUSTownTest");
    refs[nref++] = 0, refs[nref++] = 1, refs[nref++] = 2, refs[nref++] = 3;
    types[1] = (OskSscMusicType){.form_id = 0x601, .flags = OSK_SSC_MUSF_CYCLE | OSK_SSC_MUSF_DUCKS,
                                 .first_track = nref, .track_count = 1, .kind = OSK_SSC_MUS_COMBAT};
    strcpy(types[1].name, "MUSCombat");
    refs[nref++] = 4;
    OskSscRegion regions[1] = {{.form_id = 0x700, .world = 0x3C, .music_type = OSK_SSC_NONE, .first_sound = 0,
                                .sound_count = 2, .priority = 50}};
    OskSscRegionSound rs[2] = {
        {.hour_mask = OSK_SSC_ALL_HOURS, .sound = D_BED, .flags = 0xF, .chance = 1.0f},
        {.hour_mask = mask_range(20, 6), .sound = D_ONE, .flags = 0xF, .chance = 0.5f}, /* night one-shot */
    };
    OskSscWeatherSound ws[1] = {{WEATHER_RAIN, D_RAIN, OSK_SSC_WS_PRECIP}};
    u32 region_ref = nref;
    refs[nref++] = 0;
    OskSscCell cells[2] = {
        {.form_id = 0x800, .world = 0x3C, .grid_x = 5, .grid_y = -11, .music_type = 0, .flags = OSK_SSC_CELL_TOWN, .first_region = region_ref,
         .region_count = 1, .first_emitter = 0, .emitter_count = 1},
        {.form_id = 0x801, .world = 0x3C, .grid_x = 8, .grid_y = -11, .music_type = OSK_SSC_NONE,
         .first_region = region_ref, .region_count = 1, .first_emitter = 1, .emitter_count = 0},
    };
    OskSscEmitter em[1] = {{{5 * 4096 + 2000, -11 * 4096 + 2000, 0}, D_FIRE, 0x900, OSK_SSC_EMIT_SOUN, 0}};
    OskSscFootstep fs[2] = {{0, D_STEP_DIRT, D_STEP_DIRT, D_STEP_DIRT}, {STONE_CRC, D_STEP_STONE, D_STEP_STONE, D_STEP_STONE}};

    OskSscHeader h = {0};
    h.magic = OSK_SSC_MAGIC;
    h.version = OSK_SSC_VERSION;
    h.header_size = sizeof h;
    h.world_music_type[0] = 0x3C;
    h.world_music_type[1] = OSK_SSC_NONE;
    u32 off = sizeof h;
#define PUT(S_, arr, n)                                    \
    off = (off + 7u) & ~7u;                                \
    h.sec[S_].offset = off;                                \
    h.sec[S_].count = (n);                                 \
    memcpy(g_table + off, arr, sizeof(arr[0]) * (n));      \
    off += sizeof(arr[0]) * (n);
    PUT(OSK_SSC_SEC_MUSIC_TYPES, types, 2);
    PUT(OSK_SSC_SEC_TRACKS, tracks, 5);
    PUT(OSK_SSC_SEC_REFS, refs, nref);
    PUT(OSK_SSC_SEC_REGIONS, regions, 1);
    PUT(OSK_SSC_SEC_REGION_SOUNDS, rs, 2);
    PUT(OSK_SSC_SEC_WEATHER_SOUNDS, ws, 1);
    PUT(OSK_SSC_SEC_CELLS, cells, 2);
    PUT(OSK_SSC_SEC_EMITTERS, em, 1);
    PUT(OSK_SSC_SEC_FOOTSTEPS, fs, 2);
#undef PUT
    memcpy(g_table, &h, sizeof h);
    g_table_size = (off + 7u) & ~7u;
}

/* ---- driver ---- */
static OskAudioListener g_l = {{0, 0, 0}, {0, 1, 0}, {0, 0, 1}};
static OskSoundscapeInput g_in;
static OskEnvState g_env;

static void run(f32 seconds)
{
    static s16 buf[2 * 1024];
    const f32 dt = 1.0f / 60.0f;
    for (f32 t = 0; t < seconds; t += dt) {
        g_in.dt = dt;
        osk_audio_update(&g_l);
        osk_soundscape_update(&g_in);
        while (osk_audio_pump_io()) {
        }
        osk_audio_render(buf, 800); /* 1/60 s at 48 kHz */
    }
}

static void place(f32 x, f32 y)
{
    g_l.pos[0] = g_in.player_pos[0] = x;
    g_l.pos[1] = g_in.player_pos[1] = y;
}

static void test_runtime(const char *dir)
{
    OskAudioConfig c = {0};
    c.threaded = 0;
    CHECK(osk_audio_init(&c) == OSK_OK);
    char p[512];
    snprintf(p, sizeof p, "%s/ss_sounds.osk", dir);
    CHECK(osk_audio_mount(p) == OSK_OK);
    snprintf(p, sizeof p, "%s/ss_music.osk", dir);
    CHECK(osk_audio_mount(p) == OSK_OK);
    build_table();
    CHECK(osk_soundscape_table_valid(g_table, g_table_size));
    CHECK(osk_soundscape_init_table(g_table, g_table_size) == OSK_OK);

    memset(&g_in, 0, sizeof g_in);
    memset(&g_env, 0, sizeof g_env);
    g_in.listener = &g_l;
    g_in.world_form_id = 0x3C;
    g_in.env = &g_env;
    g_env.hour = 12.0f;
    g_env.weather_form_id = WEATHER_CLEAR;
    g_env.transition = 1.0f;
    g_env.weather_flags = 1; /* pleasant */
    place(5 * 4096 + 200, -11 * 4096 + 200);

    /* day in the town cell: day tracks or the silence only */
    OskSoundscapeStats st;
    int seen_day = 0, seen_night = 0, seen_silent = 0;
    for (int i = 0; i < 40; i++) {
        run(0.5f);
        osk_soundscape_get_stats(&st);
        CHECK(!strcmp(st.music_type, "MUSTownTest"));
        seen_day += !strncmp(st.music_track, "T_Day", 5);
        seen_night += !strcmp(st.music_track, "T_Night1");
        seen_silent += !strcmp(st.music_track, "T_Silent3");
    }
    CHECK(seen_day > 0 && seen_night == 0);
    CHECK(st.music_tracks_started >= 3); /* 2 s tracks over 20 s, with 3 s silences */
    printf("  day: tracks started %u, silences %u, seen silent %d\n", st.music_tracks_started, st.music_silences,
           seen_silent);
    CHECK(st.beds_active == 1); /* region bed */
    CHECK(st.oneshots_played == 0); /* night-only one-shot */
    CHECK(st.emitters_in_range == 0);

    /* night: the next pick is the night track or the silence */
    g_env.hour = 23.0f;
    seen_day = seen_night = 0;
    run(6.0f);
    for (int i = 0; i < 30; i++) {
        run(0.5f);
        osk_soundscape_get_stats(&st);
        seen_day += !strncmp(st.music_track, "T_Day", 5);
        seen_night += !strcmp(st.music_track, "T_Night1");
    }
    CHECK(seen_night > 0 && seen_day == 0);
    CHECK(st.oneshots_played > 0); /* chance 0.5 per 4 s roll over ~21 s */
    printf("  night: one-shots %u\n", st.oneshots_played);

    /* rain: weather precipitation bed joins the region bed */
    g_env.weather_form_id = WEATHER_RAIN;
    g_env.weather_flags = 4;
    g_env.rain = 1.0f;
    run(1.0f);
    osk_soundscape_get_stats(&st);
    CHECK(st.beds_active == 2);
    g_env.weather_form_id = WEATHER_CLEAR;
    g_env.weather_flags = 1;
    g_env.rain = 0.0f;
    run(4.0f);
    osk_soundscape_get_stats(&st);
    CHECK(st.beds_active == 1);

    /* emitter: in range near the fire, released when walking away */
    place(5 * 4096 + 1800, -11 * 4096 + 1900);
    run(1.0f);
    osk_soundscape_get_stats(&st);
    CHECK(st.emitters_in_range == 1 && st.emitters_active == 1);
    place(5 * 4096 + 3500, -11 * 4096 + 3500);
    run(1.0f);
    osk_soundscape_get_stats(&st);
    CHECK(st.emitters_in_range == 0 && st.emitters_active == 0);

    /* combat overrides, back to town afterwards */
    g_in.in_combat = 1;
    run(1.0f);
    osk_soundscape_get_stats(&st);
    CHECK(!strcmp(st.music_type, "MUSCombat"));
    g_in.in_combat = 0;
    run(1.0f);
    osk_soundscape_get_stats(&st);
    CHECK(!strcmp(st.music_type, "MUSTownTest"));

    /* a cell without cell/region/world music: music stops */
    place(8 * 4096 + 100, -11 * 4096 + 100);
    run(1.0f);
    osk_soundscape_get_stats(&st);
    CHECK(!strcmp(st.music_type, ""));

    /* footsteps: walking 100 u/s for 10 s -> ~1000 / 60 steps; running 350 u/s -> ~3500 / 110 */
    g_in.player_active = 1;
    g_in.grounded = 1;
    g_in.player_vel[0] = 100.0f;
    u32 f0 = st.footsteps;
    run(10.0f);
    osk_soundscape_get_stats(&st);
    u32 walk = st.footsteps - f0;
    g_in.player_vel[0] = 350.0f;
    g_in.ground_material = STONE_CRC;
    f0 = st.footsteps;
    run(10.0f);
    osk_soundscape_get_stats(&st);
    u32 runs = st.footsteps - f0;
    printf("  footsteps: walk %u, run %u\n", walk, runs);
    CHECK(walk >= 14 && walk <= 19);
    CHECK(runs >= 29 && runs <= 34);
    g_in.grounded = 0;
    f0 = st.footsteps;
    run(2.0f);
    osk_soundscape_get_stats(&st);
    CHECK(st.footsteps == f0); /* airborne */

    OskAudioStats as;
    osk_audio_get_stats(&as);
    CHECK(as.load_errors == 0);
    osk_audio_shutdown();
    osk_soundscape_get_stats(&st);
    CHECK(!st.enabled);
}

static void test_validation(void)
{
    build_table();
    CHECK(osk_soundscape_table_valid(g_table, g_table_size));
    CHECK(!osk_soundscape_table_valid(g_table, 16));
    OskSscHeader *h = (OskSscHeader *)g_table;
    u32 saved = h->sec[OSK_SSC_SEC_EMITTERS].count;
    h->sec[OSK_SSC_SEC_EMITTERS].count = 100000;
    CHECK(!osk_soundscape_table_valid(g_table, g_table_size));
    h->sec[OSK_SSC_SEC_EMITTERS].count = saved;
    OskSscCell *c = (OskSscCell *)(g_table + h->sec[OSK_SSC_SEC_CELLS].offset);
    c[0].emitter_count = 5; /* beyond the emitter section */
    CHECK(!osk_soundscape_table_valid(g_table, g_table_size));
}

static void test_colshape_material(void)
{
    /* minimal part: OskColShape header (56 B) with tri_count 3, ext at 64, materials, tri materials */
    static _Alignas(8) u8 part[256];
    memset(part, 0, sizeof part);
    u32 v;
    v = 3; memcpy(part + 8, &v, 4);   /* tri_count */
    v = 64; memcpy(part + 52, &v, 4); /* ext_offset */
    OskColShapeExt x = {0};
    x.magic = OSK_COLEXT_MAGIC;
    x.version = OSK_COLEXT_VERSION;
    x.material_count = 2;
    x.material_offset = 128;
    x.tri_material_offset = 136;
    memcpy(part + 64, &x, sizeof x);
    u32 mats[2] = {3106094762u, STONE_CRC};
    memcpy(part + 128, mats, 8);
    part[136] = 0, part[137] = 1, part[138] = 1;
    CHECK(osk_soundscape_colshape_material(part, sizeof part, 0) == 3106094762u);
    CHECK(osk_soundscape_colshape_material(part, sizeof part, 2) == STONE_CRC);
    CHECK(osk_soundscape_colshape_material(part, sizeof part, 3) == 0);
    CHECK(osk_soundscape_colshape_material(part, 100, 0) == 0);
}

int main(void)
{
    const char *dir = getenv("TMPDIR");
    char d[512];
    snprintf(d, sizeof d, "%s", dir && *dir ? dir : "/tmp");
    size_t n = strlen(d);
    if (n && d[n - 1] == '/') d[n - 1] = 0;
    write_paks(d);
    test_validation();
    test_colshape_material();
    test_runtime(d);
    printf("soundscape: ok\n");
    return 0;
}
