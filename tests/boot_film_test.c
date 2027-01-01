/* The film before the title (app/vita/boot_film.c) with a made-up sceAvPlayer: the pictures on the screen, the sound, every way
 * it ends, and that the renderer then has the video memory it has without a film. */
#include <psp2/audioout.h>
#include <psp2/avplayer.h>
#include <psp2/ctrl.h>
#include <psp2/display.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/sysmodule.h>

#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "core/profile.h"
#include "core_check.h"
#include "gfx/gfx.h"
#include "gxc.h"

/* ---- the display, looked at on its way ------------------------------------------------------------------------------- */
static const u32 *s_screen;
static u32 s_shown;
static int screen_set(const SceDisplayFrameBuf *fb, SceDisplaySetBufSync sync) {
    CHECK(fb->size == sizeof *fb && fb->base && fb->base != s_screen && sync == SCE_DISPLAY_SETBUF_NEXTFRAME); /* never the one that is shown */
    CHECK(fb->width == 960 && fb->height == 544 && fb->pitch == 960 && fb->pixelformat == SCE_DISPLAY_PIXELFORMAT_A8B8G8R8);
    s_screen = (const u32 *)fb->base;
    s_shown++;
    return 0;
}
#define sceDisplaySetFrameBuf screen_set
#define BOOT_FILM_START_MS 600u
#define BOOT_FILM_STILL_MS 200u
#define BOOT_FILM_HUNG_MS 400u
#include "../engine/app/vita/boot_film.c"
#undef sceDisplaySetFrameBuf

/* ---- the made-up player: P.pictures of them, one every 5 ms, blocks of sound alongside ---------------------------------- */
static struct {
    u32 w, h, pictures, decoder_kb; /* what the film is and what the decoder asks for */
    int no_module, no_player, no_source, hang, stop_at; /* what goes wrong; pictures end at stop_at without an end */
    SceAvPlayerInitData d;
    u8 *frames, *decoder, *heap;
    u64 t0;
    atomic_uint given, blocks, sound_out, ports, closed, heap_live;
    int rate, grain, mode, type;
    s16 pcm[2048];
} P;
static atomic_uint s_pad;

int sceSysmoduleLoadModule(SceSysmoduleModuleId id) { return id == SCE_SYSMODULE_AVPLAYER && !P.no_module ? 0 : -1; }
int sceSysmoduleUnloadModule(SceSysmoduleModuleId id) { (void)id; return 0; }
SceAvPlayerHandle sceAvPlayerInit(SceAvPlayerInitData *d) {
    P.d = *d;
    return P.no_player ? (int)SCE_AVPLAYER_ERROR_OUT_OF_MEMORY : (int)0x81000000; /* an address, negative as a number */
}
int sceAvPlayerAddSource(SceAvPlayerHandle h, const char *name) {
    (void)h;
    CHECK(!strcmp(name, "ux0:data/opensk/intro.mp4"));
    if (P.no_source) return -1;
    P.heap = (u8 *)P.d.memoryReplacement.allocate(NULL, 64, 1u << 20);
    CHECK(P.heap && !((uintptr_t)P.heap & 63u));
    /* as on the Vita: two pictures in one piece, then the decoder's own; refused, it stays silent */
    CHECK(P.d.numOutputVideoFrameBuffers == 2);
    if (!(P.frames = (u8 *)P.d.memoryReplacement.allocateTexture(NULL, 128, 3u * P.w * P.h))) return 0;
    if (!(P.decoder = (u8 *)P.d.memoryReplacement.allocateTexture(NULL, 1u << 20, P.decoder_kb << 10))) return 0;
    CHECK(!((uintptr_t)P.frames & 127u) && !((uintptr_t)P.decoder & ((1u << 20) - 1u)));
    P.d.eventReplacement.eventCallback(NULL, 3, 0, NULL);
    P.t0 = osk_time_us();
    return 0;
}
static u32 due(void) { return P.t0 ? (u32)((osk_time_us() - P.t0) / 5000u) : 0u; }
SceBool sceAvPlayerGetVideoData(SceAvPlayerHandle h, SceAvPlayerFrameInfo *f) {
    (void)h;
    while (P.hang == 1 && atomic_load(&P.given) >= 2u) usleep(1000);
    const u32 n = atomic_load(&P.given), at = due();
    if (!P.t0 || n >= P.pictures || (P.stop_at && n >= (u32)P.stop_at) || at < n + 1u) return SCE_FALSE;
    u8 *p = P.frames + (n & 1u) * (P.w * P.h * 3u / 2u);
    memset(p, 235, P.w * P.h);               /* white */
    memset(p, 16, P.w * P.h / 2);            /* the upper half black */
    memset(p + P.w * P.h, 128, P.w * P.h / 2);
    p[0] = (u8)(16 + n + 1);                 /* which picture */
    p[P.w * P.h - 1] = 81;                   /* pure red: 81, 90, 240 */
    p[P.w * P.h + P.w * P.h / 2 - 2] = 90;
    p[P.w * P.h + P.w * P.h / 2 - 1] = 240;
    f->pData = p;
    f->details.video.width = P.w;
    f->details.video.height = P.h;
    atomic_store(&P.given, n + 1u);
    return SCE_TRUE;
}
SceBool sceAvPlayerGetAudioData(SceAvPlayerHandle h, SceAvPlayerFrameInfo *f) {
    (void)h;
    if (!P.t0 || atomic_load(&P.blocks) >= P.pictures) return SCE_FALSE;
    const u32 n = atomic_fetch_add(&P.blocks, 1);
    for (u32 i = 0; i < 2048; i++) P.pcm[i] = (s16)n;
    f->pData = (u8 *)P.pcm;
    f->details.audio.channelCount = 2;
    f->details.audio.sampleRate = 44100;
    f->details.audio.size = sizeof P.pcm;
    return SCE_TRUE;
}
SceBool sceAvPlayerIsActive(SceAvPlayerHandle h) { (void)h; return P.stop_at || atomic_load(&P.given) < P.pictures; }
int sceAvPlayerStop(SceAvPlayerHandle h) { (void)h; return 0; }
int sceAvPlayerClose(SceAvPlayerHandle h) {
    (void)h;
    while (P.hang == 2) usleep(1000);
    if (P.frames) P.d.memoryReplacement.deallocateTexture(NULL, P.frames);
    if (P.decoder) P.d.memoryReplacement.deallocateTexture(NULL, P.decoder);
    if (P.heap) P.d.memoryReplacement.deallocate(NULL, P.heap);
    atomic_fetch_add(&P.closed, 1);
    return 0;
}
int sceAudioOutOpenPort(SceAudioOutPortType type, int len, int freq, SceAudioOutMode mode) {
    P.type = type, P.grain = len, P.rate = freq, P.mode = mode;
    atomic_fetch_add(&P.ports, 1);
    return 3;
}
int sceAudioOutOutput(int port, const void *buf) {
    CHECK(port == 3 && ((const s16 *)buf)[0] == (s16)atomic_load(&P.sound_out)); /* in turn, none left out */
    atomic_fetch_add(&P.sound_out, 1);
    usleep(3000);
    return 0;
}
int sceAudioOutReleasePort(int port) { CHECK(port == 3); atomic_fetch_sub(&P.ports, 1); return 0; }
int sceCtrlPeekBufferPositiveExt2(int port, SceCtrlData *pad, int n) { (void)n; pad->buttons = atomic_load(&s_pad); return port ? -1 : 0; }
int sceCtrlPeekBufferPositive(int port, SceCtrlData *pad, int n) { return sceCtrlPeekBufferPositiveExt2(port, pad, n); }

/* ---- cases ------------------------------------------------------------------------------------------------------------- */
static char s_dir[] = "/tmp/osk_film_XXXXXX";
static u32 s_cdram2_kb, s_budget[3];

static void film_is(u32 pictures) {
    static const GxcOptions o = {.files = s_dir, .cdram_kb = 112u << 10};
    gxc_reset(&o);
    memset(&P, 0, sizeof P);
    P.w = 960, P.h = 544, P.pictures = pictures, P.decoder_kb = 11u << 10; /* MEASURED */
    atomic_store(&s_pad, 0);
    s_screen = NULL;
    s_shown = 0;
}
static u32 mem_free(int phycont) { /* KB */
    SceKernelFreeMemorySizeInfo i;
    memset(&i, 0, sizeof i);
    i.size = sizeof i;
    CHECK(sceKernelGetFreeMemorySize(&i) >= 0);
    return (u32)(phycont ? i.size_phycont : i.size_cdram) >> 10;
}
static u32 cdram_free(void) { return mem_free(0); }
static u32 ms_since(u64 t) { return (u32)((osk_time_us() - t) / 1000u); }

/* the renderer beside the film: its pools and budgets as without one */
static void quiet(const char *msg) { (void)msg; }
static void renderer(u32 held) {
    OskGfxConfig c = {0};
    OskGfxAudit a;
    u32 b[3];
    c.boot_cdram_bytes = held;
    c.log_fn = quiet;
    CHECK(osk_gfx_init(&c) == OSK_OK);
    osk_gfx_suggest_budgets(&b[0], &b[1], &b[2]);
    if (held) {
        const u32 *const film = s_screen;
        osk_boot_film_wait(0);
        CHECK(s_screen == film || s_shown > 1);
        osk_gfx_boot_over(osk_boot_film_free);
    }
    osk_gfx_audit(&a, 0);
    CHECK(a.pool_kb[0] == a.cdram2_kb + (80u << 10)); /* the 80 MB in one piece */
    if (!s_cdram2_kb) s_cdram2_kb = a.cdram2_kb, memcpy(s_budget, b, sizeof b);
    CHECK(a.cdram2_kb == s_cdram2_kb && !memcmp(b, s_budget, sizeof b));
    osk_gfx_begin_frame();
    osk_gfx_end_frame();
    osk_gfx_shutdown();
}

int main(void) {
    char path[64];
    CHECK(mkdtemp(s_dir));
    snprintf(path, sizeof path, "%s/intro.mp4", s_dir);
    static const char k_film[] = "ux0:data/opensk/intro.mp4";

    /* no file: nothing is touched */
    film_is(10);
    u32 all = cdram_free();
    CHECK(osk_boot_film_start(k_film) == 0 && !P.d.basePriority && !s_shown && cdram_free() == all);
    renderer(0);
    CHECK(s_cdram2_kb > 1024u);
    fclose(fopen(path, "wb"));

    /* the whole film */
    film_is(40);
    u32 held = osk_boot_film_start(k_film);
    CHECK(held == 15u << 20 && mem_free(1) == 24u << 10 && s_shown >= 1u);
    CHECK(s_screen[1] == 0xFF000000u && s_screen[0] != 0xFF000000u && s_screen[543 * 960] == 0xFFFFFFFFu);
    const u32 red = s_screen[544 * 960 - 1];
    CHECK((red & 255u) > 250u && (red >> 8 & 255u) < 4u && (red >> 16 & 255u) < 4u);
    renderer(held);
    CHECK(atomic_load(&P.given) == 40u && P.closed == 1u && s_shown == 41u); /* and a black one */
    CHECK(P.sound_out > 20u && !P.ports && P.rate == 44100 && P.grain == 1024 && P.type == SCE_AUDIO_OUT_PORT_TYPE_BGM && P.mode == SCE_AUDIO_OUT_MODE_STEREO);
    CHECK(cdram_free() == all && mem_free(1) == 26u << 10);
    osk_boot_film_wait(0); /* once is enough, twice does no harm */

    /* a button that was down from the start ends nothing, the next one does; the black picture stays until boot_over */
    film_is(4000);
    atomic_store(&s_pad, SCE_CTRL_CROSS);
    held = osk_boot_film_start(k_film);
    usleep(60000);
    CHECK(held && P.closed == 0u);
    atomic_store(&s_pad, 0);
    usleep(20000);
    atomic_store(&s_pad, SCE_CTRL_START);
    osk_boot_film_wait(0);
    CHECK(P.closed == 1u && P.given < 200u && s_screen[543 * 960] == 0u && cdram_free() == all - (held >> 10));
    osk_boot_film_free();
    CHECK(cdram_free() == all);

    /* ended from outside, for a message on the screen */
    film_is(4000);
    held = osk_boot_film_start(k_film);
    osk_boot_film_wait(1);
    CHECK(held && P.closed == 1u && s_screen[0] == 0u);
    osk_boot_film_free();

    /* smaller: in the middle of the screen */
    film_is(3);
    P.w = 640, P.h = 368, P.decoder_kb = 5u << 10;
    held = osk_boot_film_start(k_film);
    CHECK(held == 9u << 20 && s_screen[(88 + 367) * 960 + 160] == 0xFFFFFFFFu && s_screen[(88 + 367) * 960 + 159] == 0u && s_screen[(88 + 368) * 960 + 160] == 0u);
    osk_boot_film_wait(0);
    osk_boot_film_free();

    /* no film, and the memory is back at once: each way it can go wrong */
    for (int k = 0; k < 8; k++) {
        SceUID taken = -1;
        film_is(k == 3 ? 0 : 40);
        if (k == 0) P.no_module = 1;
        if (k == 1) P.no_player = 1;
        if (k == 2) P.no_source = 1;           /* 3: a file without pictures */
        if (k == 4) P.w = 1280, P.h = 720;     /* the size of the original */
        if (k == 5) P.decoder_kb = 17u << 10;  /* a decoder that wants more than there is */
        if (k == 6) taken = sceKernelAllocMemBlock("else", SCE_KERNEL_MEMBLOCK_TYPE_USER_CDRAM_RW, 2u << 20, NULL); /* the renderer would not fit beside it */
        if (k == 7) taken = sceKernelAllocMemBlock("else", SCE_KERNEL_MEMBLOCK_TYPE_USER_MAIN_PHYCONT_NC_RW, 25u << 20, NULL); /* no contiguous memory */
        const u32 video = cdram_free(), contiguous = mem_free(1);
        const u64 t = osk_time_us();
        CHECK(osk_boot_film_start(k_film) == 0 && ms_since(t) < 1000u && !s_shown);
        CHECK(cdram_free() == video && mem_free(1) == contiguous && P.closed == (k >= 2 ? 1u : 0u) && !P.ports);
        osk_boot_film_wait(0);
        if (taken >= 0) sceKernelFreeMemBlock(taken);
    }

    /* it stands still in the middle: over after a while */
    film_is(40);
    P.stop_at = 5;
    held = osk_boot_film_start(k_film);
    const u64 t = osk_time_us();
    osk_boot_film_wait(0);
    CHECK(held && P.given == 5u && P.closed == 1u && ms_since(t) < 1000u);
    osk_boot_film_free();

    /* the player never comes back: the game goes on, its memory stays where it is. Last, its threads live on. */
    for (int k = 2; k >= 1; k--) {
        film_is(40);
        P.hang = k;
        held = osk_boot_film_start(k_film);
        const u64 h = osk_time_us();
        osk_boot_film_wait(0);
        osk_boot_film_free();
        CHECK(held && ms_since(h) < 2000u && cdram_free() == all - (held >> 10));
        if (k == 2) { /* let it go for the next case */
            P.hang = 0;
            while (!P.closed) usleep(1000);
            usleep(20000);
        }
    }
    CHECK(gxc_faults_total() == 0);
    unlink(path);
    rmdir(s_dir);
    puts("boot film: ok");
    fflush(stdout);
    _exit(0);
}
