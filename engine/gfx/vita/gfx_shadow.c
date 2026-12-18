/* Real-time Blurred Exponential Variance Shadow Map (512x512 F16F16_GR + 2-pass separable Gaussian blur
 * + hardware LINEAR filtering -> zero staircase blocks, zero crawling, 1-tap non-dependent receiver!)
 * and dynamic macro sun-visibility map upload (128x128 U8_RRRR triple-buffered) for PS Vita SceGxm. */
#include <math.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>

#include <psp2/io/fcntl.h>

#include "gfx_internal.h"
#include "shaders/shader_abi.h"

#define SH_MAX_CASTERS 1024u
#define SH_KEEP_ON_FULL (SH_MAX_CASTERS / 2u) /* best casters kept when the candidate buffer fills (>= any draw cap) */
#define SH_SUNMAP_MAX  128u

static const f32 k_id34[12] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
static const f32 k_sh_bias = 0.85f; /* casters' inward normal offset, world units */

typedef struct ShCaster {
    u32 item_idx;
    f32 score;
    f32 dist_cam;
    u8 bucket; /* 0 = opaque static, 1 = alpha-test static, 2 = skinned */
} ShCaster;

static int cmp_caster_score(const void *a, const void *b) {
    const f32 sa = ((const ShCaster *)a)->score;
    const f32 sb = ((const ShCaster *)b)->score;
    return (sa < sb) ? -1 : (sa > sb ? 1 : 0);
}

/* FP16 packed clear value for z = 1.0 in Negative EVSM F16F16_GR (K=4):
 * R = exp2(-2.0) = 0.25h (0x3400), G = 0.0625h (0x2C00). */
#define SH_EVSM_CLEAR_PX 0x2C003400u

static struct {
    int ready;
    u32 quality;           /* 0 = off, 1 = low (256), 2 = med (512), 3 = high (512 60Hz) */
    u32 res;               /* caster shadow map width/height (512) */
    u32 blur_res;          /* blurred EVSM output width/height (256: 4x faster blur + 4x better L2 cache!) */
    f32 radius;            /* ortho half-extent in Skyrim units */
    u32 max_draws;
    int allow_at;          /* cast alpha-tested foliage/trees into shadow map */

    SceGxmRenderTarget *rt;
    SceGxmRenderTarget *blur_rt;
    SceGxmColorSurface color;
    SceGxmColorSurface blur_color[GFX_FRAMES_IN_FLIGHT]; /* triple-buffered -> ZERO GPU read/write shadow flicker! */
    SceGxmDepthStencilSurface depth;
    GfxMem map_mem;                                     /* 512x512 F16F16_GR caster EVSM buffer (1 MB) */
    GfxMem depth_mem;                                   /* dedicated 256x256 S8D24 depth (never aliases main scene depth!) */
    GfxMem blur_mem[GFX_FRAMES_IN_FLIGHT];              /* 3x 256x256 F16F16_GR blurred EVSM buffers (768 KB) */
    SceGxmTexture map_tex;                              /* F16F16_00GR hardware LINEAR clamped */
    SceGxmTexture blur_tex[GFX_FRAMES_IN_FLIGHT];       /* F16F16_00GR hardware LINEAR clamped */
    u32 cur_blur;                                       /* live blur slot matching S.tex_vp_crw */

    GfxMem clear_mem;      /* clear triangle VB + IB + OskShMaterial + 8x8 EVSM/U8 fallbacks */
    const void *clear_vb;
    const u16 *clear_ib;
    const void *clear_mat;
    SceGxmTexture white_f16;
    SceGxmTexture white_u8;

    /* Triple-buffered 128x128 U8_RRRR dynamic macro sun-visibility map */
    GfxMem sun_mem[GFX_FRAMES_IN_FLIGHT];
    SceGxmTexture sun_tex[GFX_FRAMES_IN_FLIGHT];
    u32 sun_w, sun_h;
    f32 sun_ox, sun_oy, sun_span, sun_strength;
    u32 sun_gen;
    u32 sun_slot_gen[GFX_FRAMES_IN_FLIGHT];
    u8 sun_cpu[SH_SUNMAP_MAX * SH_SUNMAP_MAX];
    int sun_valid;

    /* Shadow caster & blur programs */
    int prog_op[2];        /* [0] STATIC, [1] STATIC_NM */
    int prog_at[2];        /* [0] STATIC, [1] STATIC_NM */
    int prog_skin;         /* SKINNED (64 bones) */
    int prog_skin_b1;      /* SKINNED 1-bone rigid (48 B) */
    int prog_skin_b4w2;    /* SKINNED <=4 bones, <=2 weights (192 B) */
    int prog_skin_b4;      /* SKINNED <=4 bones (192 B) */
    int prog_skin_b24;     /* SKINNED <=24 bones (1152 B) */
    int prog_terr;         /* TERRAIN (grounds EVSM blur -> linear 1-f penumbra!) */
    int prog_blur;         /* shadow_blur_v + shadow_blur_f */

    /* Pending inputs for gfx_shadow_render() (set before osk_gfx_begin_frame) */
    const OskFrameView *in_view;
    const OskDrawList *in_list;

    /* Per-frame computed shadow transform (live = matches blur_tex; pend = matches map_mem awaiting blur) */
    int active;
    int pending_blur;
    int pending_promote;
    u32 pend_blur_slot;
    u32 pend_blur_frame;        /* frame whose begin_frame submitted the deferred blur scene */
    int has_hold_sun;
    u32 last_render_frame;
    f32 hold_sun[3];            /* quantized/held sun dir (Skyrim fSunUpdateThreshold) -> zero idle grid drift */
    f32 last_sun[3];
    f32 last_fwd[2];            /* camera XY forward at last caster pass (detects in-place yaw turns) */
    volatile int want_casters_now;
    f32 strength;
    f32 ndc_vp_crw[3][4];       /* camera-relative world -> (ndc_x, ndc_y, ndc_z) for current caster pass */
    f32 pend_tex_vp_crw[3][4];  /* transform of S.map_mem awaiting blur */
    f32 pend_cam_pos[3];
    f32 pend_light_r[3], pend_light_u[3], pend_center_crw[3];
    f32 tex_vp_crw[3][4];       /* live transform matching S.blur_tex (used by main scene) */
    f32 cam_pos[3];
    f32 light_r[3], light_u[3], light_l[3], center_crw[3];
    f32 center_world[3]; /* promoted box centre in world space (cam_pos + center_crw): gfx_shadow_sphere_in_box */
    f32 z_min, z_max;
} S;

/* Game-thread view of the caster cadence (osk_gfx_shadow_wants_casters runs while the render thread is inside
 * gfx_shadow_render under T-RT): one 64-bit word, published with release after every change, so the reader never sees
 * a half-updated active / pending / last-frame triple. Low 32 bits: last_render_frame; high: SH_PUB_* mode. */
enum { SH_PUB_NEVER = 0, SH_PUB_ALWAYS = 1, SH_PUB_CADENCE = 2 };
static atomic_ullong s_pub;

static void shadow_publish(void) {
    u32 mode;
    if (!S.ready || !S.rt || S.quality == 0u) mode = SH_PUB_NEVER;
    else if (S.want_casters_now || !S.active || S.quality >= 3u) mode = SH_PUB_ALWAYS;
    else if (S.pending_blur) mode = SH_PUB_NEVER;
    else mode = SH_PUB_CADENCE;
    atomic_store_explicit(&s_pub, ((unsigned long long)mode << 32) | S.last_render_frame, memory_order_release);
}

static u32 read_quality_toggle(void) {
    const char *env = getenv("OSK_SHADOW_QUALITY");
    if (env && env[0]) {
        u32 q = (u32)strtoul(env, NULL, 10);
        return q > 3u ? 3u : q;
    }
    SceUID fd = sceIoOpen("ux0:data/opensk/shadow_quality.txt", SCE_O_RDONLY, 0);
    if (fd >= 0) {
        char buf[16] = {0};
        sceIoRead(fd, buf, sizeof buf - 1);
        sceIoClose(fd);
        u32 q = (u32)strtoul(buf, NULL, 10);
        return q > 3u ? 3u : q;
    }
    return 2u; /* Default: Medium (512x512, opaque + foliage + actors) */
}

static void apply_quality_params(u32 q) {
    S.quality = q > 3u ? 3u : q;
    switch (S.quality) {
    case 0: S.res = 0;   S.blur_res = 0;   S.radius = 0.0f;    S.max_draws = 0;   S.allow_at = 0; break;
    case 1: S.res = 256; S.blur_res = 256; S.radius = 1000.0f; S.max_draws = 140; S.allow_at = 0; break;
    case 3: S.res = 512; S.blur_res = 512; S.radius = 1500.0f; S.max_draws = 360; S.allow_at = 1; break;
    default: S.res = 256; S.blur_res = 256; S.radius = 960.0f; S.max_draws = 96; S.allow_at = 1; break;
    }
}

static void setup_rt(void) {
    if (S.rt) {
        sceGxmDestroyRenderTarget(S.rt);
        S.rt = NULL;
    }
    if (S.blur_rt) {
        sceGxmDestroyRenderTarget(S.blur_rt);
        S.blur_rt = NULL;
    }
    if (S.map_mem.ptr) {
        gfx_mem_free_now(&S.map_mem);
        memset(&S.map_mem, 0, sizeof S.map_mem);
    }
    if (S.depth_mem.ptr) {
        gfx_mem_free_now(&S.depth_mem);
        memset(&S.depth_mem, 0, sizeof S.depth_mem);
    }
    for (u32 b = 0; b < GFX_FRAMES_IN_FLIGHT; b++) {
        if (S.blur_mem[b].ptr) {
            gfx_mem_free_now(&S.blur_mem[b]);
            memset(&S.blur_mem[b], 0, sizeof S.blur_mem[b]);
        }
    }
    /* Nothing rendered for the old size is valid any more: no live/pending blur slot, no held light basis. The next
     * gfx_shadow_render sees !active and renders casters + blur in the same frame. */
    S.cur_blur = 0;
    S.pend_blur_slot = 0;
    S.active = 0;
    S.pending_blur = 0;
    S.pending_promote = 0;
    S.has_hold_sun = 0;
    if (S.res == 0) return;

    SceGxmRenderTargetParams rp;
    memset(&rp, 0, sizeof rp);
    rp.width = (u16)S.res;
    rp.height = (u16)S.res;
    rp.scenesPerFrame = 1;
    rp.multisampleMode = SCE_GXM_MULTISAMPLE_NONE;
    rp.driverMemBlock = -1;
    if (sceGxmCreateRenderTarget(&rp, &S.rt) < 0) {
        GFX_LOGE("shadow: sceGxmCreateRenderTarget(%u) failed", (unsigned)S.res);
        S.rt = NULL;
        return;
    }

    SceGxmRenderTargetParams brp;
    memset(&brp, 0, sizeof brp);
    brp.width = (u16)S.blur_res;
    brp.height = (u16)S.blur_res;
    brp.scenesPerFrame = 1;
    brp.multisampleMode = SCE_GXM_MULTISAMPLE_NONE;
    brp.driverMemBlock = -1;
    if (sceGxmCreateRenderTarget(&brp, &S.blur_rt) < 0) {
        GFX_LOGE("shadow: blur sceGxmCreateRenderTarget(%u) failed", (unsigned)S.blur_res);
        sceGxmDestroyRenderTarget(S.rt);
        S.rt = NULL;
        return;
    }

    const u32 bytes = S.res * S.res * 4u;            /* 512x512 F16F16_GR = 1 MB */
    const u32 bbytes = S.blur_res * S.blur_res * 4u; /* 256x256 F16F16_GR = 256 KB x3 */
    int alloc_ok = (gfx_mem_alloc(bytes, 256, GFX_POOL_CDRAM, &S.map_mem) == 0 ||
                    gfx_mem_alloc(bytes, 256, GFX_POOL_MAIN, &S.map_mem) == 0);
    for (u32 b = 0; alloc_ok && b < GFX_FRAMES_IN_FLIGHT; b++) {
        alloc_ok = (gfx_mem_alloc(bbytes, 256, GFX_POOL_CDRAM, &S.blur_mem[b]) == 0 ||
                    gfx_mem_alloc(bbytes, 256, GFX_POOL_MAIN, &S.blur_mem[b]) == 0);
    }
    if (!alloc_ok) {
        GFX_LOGE("shadow: failed to allocate EVSM maps (%u+%ux3 KB)", (unsigned)(bytes >> 10), (unsigned)(bbytes >> 10));
        if (S.map_mem.ptr) { gfx_mem_free_now(&S.map_mem); memset(&S.map_mem, 0, sizeof S.map_mem); }
        for (u32 b = 0; b < GFX_FRAMES_IN_FLIGHT; b++)
            if (S.blur_mem[b].ptr) { gfx_mem_free_now(&S.blur_mem[b]); memset(&S.blur_mem[b], 0, sizeof S.blur_mem[b]); }
        sceGxmDestroyRenderTarget(S.blur_rt);
        sceGxmDestroyRenderTarget(S.rt);
        S.blur_rt = S.rt = NULL;
        return;
    }

    /* Clear initial contents of all buffers to z = 1.0 EVSM moments (clear border stays clear forever) */
    u32 *p0 = (u32 *)S.map_mem.ptr;
    for (u32 i = 0; i < S.res * S.res; i++) p0[i] = SH_EVSM_CLEAR_PX;
    for (u32 b = 0; b < GFX_FRAMES_IN_FLIGHT; b++) {
        u32 *p1 = (u32 *)S.blur_mem[b].ptr;
        for (u32 i = 0; i < S.blur_res * S.blur_res; i++) p1[i] = SH_EVSM_CLEAR_PX;
    }

    int init_ok = (sceGxmColorSurfaceInit(&S.color, SCE_GXM_COLOR_FORMAT_F16F16_GR, SCE_GXM_COLOR_SURFACE_SWIZZLED,
                                          SCE_GXM_COLOR_SURFACE_SCALE_NONE, SCE_GXM_OUTPUT_REGISTER_SIZE_32BIT,
                                          S.res, S.res, S.res, S.map_mem.ptr) == 0 &&
                   sceGxmTextureInitSwizzled(&S.map_tex, S.map_mem.ptr, SCE_GXM_TEXTURE_FORMAT_F16F16_00GR, S.res, S.res, 1) == 0);
    for (u32 b = 0; init_ok && b < GFX_FRAMES_IN_FLIGHT; b++) {
        init_ok = (sceGxmColorSurfaceInit(&S.blur_color[b], SCE_GXM_COLOR_FORMAT_F16F16_GR, SCE_GXM_COLOR_SURFACE_SWIZZLED,
                                          SCE_GXM_COLOR_SURFACE_SCALE_NONE, SCE_GXM_OUTPUT_REGISTER_SIZE_32BIT,
                                          S.blur_res, S.blur_res, S.blur_res, S.blur_mem[b].ptr) == 0 &&
                   sceGxmTextureInitSwizzled(&S.blur_tex[b], S.blur_mem[b].ptr, SCE_GXM_TEXTURE_FORMAT_F16F16_00GR,
                                             S.blur_res, S.blur_res, 1) == 0);
    }
    if (!init_ok) {
        GFX_LOGE("shadow: swizzled surface/tex init failed (%u -> %u)", (unsigned)S.res, (unsigned)S.blur_res);
        gfx_mem_free_now(&S.map_mem); memset(&S.map_mem, 0, sizeof S.map_mem);
        for (u32 b = 0; b < GFX_FRAMES_IN_FLIGHT; b++) {
            gfx_mem_free_now(&S.blur_mem[b]); memset(&S.blur_mem[b], 0, sizeof S.blur_mem[b]);
        }
        sceGxmDestroyRenderTarget(S.blur_rt);
        sceGxmDestroyRenderTarget(S.rt);
        S.blur_rt = S.rt = NULL;
        return;
    }

    const u32 dw = OSK_ALIGN_UP(S.res, SCE_GXM_TILE_SIZEX);
    const u32 dh = OSK_ALIGN_UP(S.res, SCE_GXM_TILE_SIZEY);
    void *dptr = g_gfx.depth_mem.ptr;
    if (gfx_mem_alloc(4u * dw * dh, SCE_GXM_DEPTHSTENCIL_SURFACE_ALIGNMENT, GFX_POOL_MAIN, &S.depth_mem) == 0)
        dptr = S.depth_mem.ptr;
    sceGxmDepthStencilSurfaceInit(&S.depth, SCE_GXM_DEPTH_STENCIL_FORMAT_S8D24,
                                  SCE_GXM_DEPTH_STENCIL_SURFACE_TILED, dw, dptr, NULL);
    sceGxmDepthStencilSurfaceSetBackgroundDepth(&S.depth, 1.0f);
    sceGxmDepthStencilSurfaceSetBackgroundStencil(&S.depth, 0);

    sceGxmTextureSetMinFilter(&S.map_tex, SCE_GXM_TEXTURE_FILTER_LINEAR);
    sceGxmTextureSetMagFilter(&S.map_tex, SCE_GXM_TEXTURE_FILTER_LINEAR);
    sceGxmTextureSetUAddrMode(&S.map_tex, SCE_GXM_TEXTURE_ADDR_CLAMP);
    sceGxmTextureSetVAddrMode(&S.map_tex, SCE_GXM_TEXTURE_ADDR_CLAMP);

    for (u32 b = 0; b < GFX_FRAMES_IN_FLIGHT; b++) {
        sceGxmTextureSetMinFilter(&S.blur_tex[b], SCE_GXM_TEXTURE_FILTER_LINEAR);
        sceGxmTextureSetMagFilter(&S.blur_tex[b], SCE_GXM_TEXTURE_FILTER_LINEAR);
        sceGxmTextureSetUAddrMode(&S.blur_tex[b], SCE_GXM_TEXTURE_ADDR_CLAMP);
        sceGxmTextureSetVAddrMode(&S.blur_tex[b], SCE_GXM_TEXTURE_ADDR_CLAMP);
    }
}

int gfx_shadow_init(void) {
    memset(&S, 0, sizeof S);
    S.prog_op[0] = S.prog_op[1] = S.prog_at[0] = S.prog_at[1] = S.prog_skin = S.prog_terr = S.prog_blur = -1;
    S.prog_skin_b1 = S.prog_skin_b4w2 = S.prog_skin_b4 = S.prog_skin_b24 = -1;

    apply_quality_params(read_quality_toggle());

    /* Small shared GPU block for clear triangle VB (60B), IB (6B), OskShMaterial (128B), EVSM & U8 fallbacks */
    if (gfx_mem_alloc(1024, 64, GFX_POOL_MAIN, &S.clear_mem) < 0) {
        GFX_LOGE("shadow: failed to allocate clear/fallback memory");
        return -1;
    }
    u8 *base = (u8 *)S.clear_mem.ptr;
    memset(base, 0, 1024);

    /* Clear triangle in OSK_VF_STATIC (20 B stride): pos s16x3 at 0, normal s8x3 at 8 */
    static const s16 k_clear_pos[3][3] = {{-1, -1, 1}, {3, -1, 1}, {-1, 3, 1}};
    for (int i = 0; i < 3; i++) {
        s16 *vp = (s16 *)(base + (u32)i * 20u);
        vp[0] = k_clear_pos[i][0];
        vp[1] = k_clear_pos[i][1];
        vp[2] = k_clear_pos[i][2];
    }
    S.clear_vb = base;

    u16 *ci = (u16 *)(base + 64);
    ci[0] = 0; ci[1] = 1; ci[2] = 2;
    S.clear_ib = ci;

    OskShMaterial *cm = (OskShMaterial *)(base + 128);
    cm->v[OSK_M_POS_SCALE][0] = 1.0f;
    cm->v[OSK_M_POS_SCALE][1] = 1.0f;
    cm->v[OSK_M_POS_SCALE][2] = 1.0f;
    cm->v[OSK_M_POS_BIAS][3]  = 1.0f;
    S.clear_mat = cm;

    u32 *wf16 = (u32 *)(base + 256);
    for (int i = 0; i < 64; i++) wf16[i] = SH_EVSM_CLEAR_PX;
    sceGxmTextureInitLinear(&S.white_f16, wf16, SCE_GXM_TEXTURE_FORMAT_F16F16_00GR, 8, 8, 1);
    sceGxmTextureSetMinFilter(&S.white_f16, SCE_GXM_TEXTURE_FILTER_LINEAR);
    sceGxmTextureSetMagFilter(&S.white_f16, SCE_GXM_TEXTURE_FILTER_LINEAR);
    sceGxmTextureSetUAddrMode(&S.white_f16, SCE_GXM_TEXTURE_ADDR_CLAMP);
    sceGxmTextureSetVAddrMode(&S.white_f16, SCE_GXM_TEXTURE_ADDR_CLAMP);

    u8 *wu8 = base + 512;
    memset(wu8, 255, 64);
    sceGxmTextureInitLinear(&S.white_u8, wu8, SCE_GXM_TEXTURE_FORMAT_U8_RRRR, 8, 8, 1);
    sceGxmTextureSetMinFilter(&S.white_u8, SCE_GXM_TEXTURE_FILTER_LINEAR);
    sceGxmTextureSetMagFilter(&S.white_u8, SCE_GXM_TEXTURE_FILTER_LINEAR);
    sceGxmTextureSetUAddrMode(&S.white_u8, SCE_GXM_TEXTURE_ADDR_CLAMP);
    sceGxmTextureSetVAddrMode(&S.white_u8, SCE_GXM_TEXTURE_ADDR_CLAMP);

    /* Triple-buffered 128x128 U8_RRRR macro sun-visibility map in CDRAM (16 KB x 3 = 48 KB) */
    const u32 sm_bytes = SH_SUNMAP_MAX * SH_SUNMAP_MAX;
    for (u32 i = 0; i < GFX_FRAMES_IN_FLIGHT; i++) {
        if (gfx_mem_alloc(sm_bytes, 64, GFX_POOL_CDRAM, &S.sun_mem[i]) == 0 ||
            gfx_mem_alloc(sm_bytes, 64, GFX_POOL_MAIN, &S.sun_mem[i]) == 0) {
            memset(S.sun_mem[i].ptr, 255, sm_bytes);
            sceGxmTextureInitLinear(&S.sun_tex[i], S.sun_mem[i].ptr, SCE_GXM_TEXTURE_FORMAT_U8_RRRR,
                                    SH_SUNMAP_MAX, SH_SUNMAP_MAX, 1);
            sceGxmTextureSetMinFilter(&S.sun_tex[i], SCE_GXM_TEXTURE_FILTER_LINEAR);
            sceGxmTextureSetMagFilter(&S.sun_tex[i], SCE_GXM_TEXTURE_FILTER_LINEAR);
            sceGxmTextureSetUAddrMode(&S.sun_tex[i], SCE_GXM_TEXTURE_ADDR_CLAMP);
            sceGxmTextureSetVAddrMode(&S.sun_tex[i], SCE_GXM_TEXTURE_ADDR_CLAMP);
        }
    }
    memset(S.sun_cpu, 255, sizeof S.sun_cpu);

    /* Prewarm shadow caster & separable blur programs */
    S.prog_op[0] = gfx_program_get("shadow_v", "shadow_f", GFX_VL_STATIC, GFX_BLEND_SHADOW_F16);
    S.prog_op[1] = gfx_program_get("shadow_v", "shadow_f", GFX_VL_STATIC_NM, GFX_BLEND_SHADOW_F16);
    S.prog_at[0] = gfx_program_get("shadow_at_v", "shadow_at_f", GFX_VL_STATIC, GFX_BLEND_SHADOW_F16);
    S.prog_at[1] = gfx_program_get("shadow_at_v", "shadow_at_f", GFX_VL_STATIC_NM, GFX_BLEND_SHADOW_F16);
    S.prog_skin      = gfx_program_get("shadow_skin_v", "shadow_f", GFX_VL_SKINNED, GFX_BLEND_SHADOW_F16);
    S.prog_skin_b1   = gfx_program_get("shadow_skin_b1_v", "shadow_f", GFX_VL_SKINNED, GFX_BLEND_SHADOW_F16);
    S.prog_skin_b4w2 = gfx_program_get("shadow_skin_b4w2_v", "shadow_f", GFX_VL_SKINNED, GFX_BLEND_SHADOW_F16);
    S.prog_skin_b4   = gfx_program_get("shadow_skin_b4_v", "shadow_f", GFX_VL_SKINNED, GFX_BLEND_SHADOW_F16);
    S.prog_skin_b24  = gfx_program_get("shadow_skin_b24_v", "shadow_f", GFX_VL_SKINNED, GFX_BLEND_SHADOW_F16);
    S.prog_terr  = gfx_program_get("shadow_v", "shadow_f", GFX_VL_TERRAIN, GFX_BLEND_SHADOW_F16);
    S.prog_blur  = gfx_program_get("shadow_blur_v", "shadow_blur_f", GFX_VL_STATIC, GFX_BLEND_SHADOW_F16);

    setup_rt();
    S.ready = 1;
    shadow_publish();
    GFX_LOGI("shadow: init OK (quality %u, %ux%u F16F16_GR Blurred EVSM LINEAR, radius %.0f u, max %u draws, at=%d, macro sunmap 128x128)",
             (unsigned)S.quality, (unsigned)S.res, (unsigned)S.res, (double)S.radius,
             (unsigned)S.max_draws, S.allow_at);
    return 0;
}

void gfx_shadow_shutdown(void) {
    if (!S.ready) return;
    if (S.rt) sceGxmDestroyRenderTarget(S.rt);
    if (S.blur_rt) sceGxmDestroyRenderTarget(S.blur_rt);
    /* the GPU is idle here (gfx shutdown finishes it first): free the maps and the clear / sun blocks now */
    gfx_mem_free_now(&S.map_mem);
    gfx_mem_free_now(&S.depth_mem);
    gfx_mem_free_now(&S.clear_mem);
    for (u32 b = 0; b < GFX_FRAMES_IN_FLIGHT; b++) {
        gfx_mem_free_now(&S.blur_mem[b]);
        gfx_mem_free_now(&S.sun_mem[b]);
    }
    memset(&S, 0, sizeof S);
    shadow_publish();
}

void osk_gfx_set_shadow_quality(u32 quality) {
    if (!S.ready) return;
    if (quality > 3u) quality = 3u;
    if (quality == S.quality) return;
    osk_gfx_rt_sync();
    sceGxmFinish(g_gfx.ctx);
    apply_quality_params(quality);
    setup_rt();
    shadow_publish();
}

void osk_gfx_set_sunmap(const u8 *pixels, u32 w, u32 h, f32 ox, f32 oy, f32 span, f32 strength, u32 gen) {
    if (!S.ready || !pixels || w != SH_SUNMAP_MAX || h != SH_SUNMAP_MAX || span < 1.0f) {
        S.sun_valid = 0;
        S.sun_strength = 0.0f;
        return;
    }
    if (gen != S.sun_gen || !S.sun_valid) {
        memcpy(S.sun_cpu, pixels, SH_SUNMAP_MAX * SH_SUNMAP_MAX);
        S.sun_gen = gen;
    }
    S.sun_w = w;
    S.sun_h = h;
    S.sun_ox = ox;
    S.sun_oy = oy;
    S.sun_span = span;
    S.sun_strength = strength;
    S.sun_valid = (strength > 0.001f);
}

void gfx_shadow_set_inputs(const OskFrameView *view, const OskDrawList *list) {
    S.in_view = view;
    S.in_list = list;
}

void osk_gfx_shadow_prepare(const OskFrameView *view, const OskDrawList *list) {
    gfx_shadow_set_inputs(view, list);
}

static void cross3(const f32 a[3], const f32 b[3], f32 o[3]) {
    o[0] = a[1] * b[2] - a[2] * b[1];
    o[1] = a[2] * b[0] - a[0] * b[2];
    o[2] = a[0] * b[1] - a[1] * b[0];
}

static void norm3(f32 v[3]) {
    f32 l = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    if (l > 1e-6f) { f32 inv = 1.0f / l; v[0] *= inv; v[1] *= inv; v[2] *= inv; }
}

static f32 dot3(const f32 a[3], const f32 b[3]) {
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

/* Compose 3x4 light NDC matrix with 3x4 CRW model matrix -> 3x4 result */
static void mul34_34(const f32 A[3][4], const f32 B[12], f32 out[12]) {
    for (int r = 0; r < 3; r++) {
        const f32 a0 = A[r][0], a1 = A[r][1], a2 = A[r][2], a3 = A[r][3];
        out[r * 4 + 0] = a0 * B[0] + a1 * B[4] + a2 * B[8];
        out[r * 4 + 1] = a0 * B[1] + a1 * B[5] + a2 * B[9];
        out[r * 4 + 2] = a0 * B[2] + a1 * B[6] + a2 * B[10];
        out[r * 4 + 3] = a0 * B[3] + a1 * B[7] + a2 * B[11] + a3;
    }
}

/* 4x4 double-precision Gauss-Jordan inversion for exact Inv(ViewProj_CRW). Returns 1 on success. */
static int invert4x4_d(const double M[16], double inv[16]) {
    double a[4][8];
    for (int r = 0; r < 4; r++) {
        for (int c = 0; c < 4; c++) {
            a[r][c] = M[r * 4 + c];
            a[r][c + 4] = (r == c) ? 1.0 : 0.0;
        }
    }
    for (int col = 0; col < 4; col++) {
        int piv = col;
        double best = fabs(a[col][col]);
        for (int r = col + 1; r < 4; r++) {
            double v = fabs(a[r][col]);
            if (v > best) { best = v; piv = r; }
        }
        if (best < 1e-18) return 0;
        if (piv != col) {
            for (int c = 0; c < 8; c++) { double t = a[col][c]; a[col][c] = a[piv][c]; a[piv][c] = t; }
        }
        double d = 1.0 / a[col][col];
        for (int c = 0; c < 8; c++) a[col][c] *= d;
        for (int r = 0; r < 4; r++) {
            if (r == col) continue;
            double f = a[r][col];
            for (int c = 0; c < 8; c++) a[r][c] -= f * a[col][c];
        }
    }
    for (int r = 0; r < 4; r++)
        for (int c = 0; c < 4; c++) inv[r * 4 + c] = a[r][c + 4];
    return 1;
}

static void build_light_matrices(const OskFrameView *v, int force_sun) {
    /* Hold sun direction constant across tiny per-frame GameHour ticks (Skyrim fSunUpdateThreshold) so the
     * light-space basis (R, U, L) and world texel grid stay bit-for-bit locked -> zero idle/walking shimmer! */
    f32 L[3] = {v->sun_dir[0], v->sun_dir[1], v->sun_dir[2]};
    norm3(L);
    if (!S.has_hold_sun || force_sun ||
        fabsf(L[0] - S.hold_sun[0]) + fabsf(L[1] - S.hold_sun[1]) + fabsf(L[2] - S.hold_sun[2]) > 0.0045f) {
        memcpy(S.hold_sun, L, 12);
        S.has_hold_sun = 1;
    } else {
        memcpy(L, S.hold_sun, 12);
    }
    f32 up0[3] = {0.0f, 0.0f, 1.0f};
    if (fabsf(L[2]) > 0.98f) { up0[0] = 0.0f; up0[1] = 1.0f; up0[2] = 0.0f; }

    f32 R[3], U[3];
    cross3(up0, L, R);
    norm3(R);
    cross3(L, R, U);
    norm3(U);

    /* Gentle forward bias (0.16*rad) keeps the shadow box centered around the player with minimal yaw swing! */
    f32 fwd_x = -v->view[8], fwd_y = -v->view[9];
    f32 fl = sqrtf(fwd_x * fwd_x + fwd_y * fwd_y);
    if (fl > 1e-4f) { fwd_x /= fl; fwd_y /= fl; }
    else { fwd_x = 0.0f; fwd_y = 0.0f; }

    const f32 rad = S.radius;
    f32 center_abs[3] = {
        v->cam_pos[0] + fwd_x * (rad * 0.16f),
        v->cam_pos[1] + fwd_y * (rad * 0.16f),
        v->cam_pos[2]
    };

    /* Snap center in light-space to EXACT inset output texels so BOTH the caster map (S.res) and
     * blurred output (S.blur_res) stay 100% world-locked with zero sub-texel shimmer when walking. */
    const f32 inner_res = (f32)(S.res - 4u);
    const f32 inner_snap = inner_res * ((f32)S.blur_res / (f32)S.res);
    const f32 texel = (2.0f * rad) / inner_snap;
    f32 cx = floorf(dot3(R, center_abs) / texel + 0.5f) * texel;
    f32 cy = floorf(dot3(U, center_abs) / texel + 0.5f) * texel;
    f32 cz = floorf(dot3(L, center_abs) / 8.0f + 0.5f) * 8.0f;

    f32 C_abs[3] = {
        R[0] * cx + U[0] * cy + L[0] * cz,
        R[1] * cx + U[1] * cy + L[1] * cz,
        R[2] * cx + U[2] * cy + L[2] * cz
    };
    f32 C_crw[3] = {C_abs[0] - v->cam_pos[0], C_abs[1] - v->cam_pos[1], C_abs[2] - v->cam_pos[2]};

    /* 3400 u depth span (-1800..+1600): tall towers (Helgen Tower, Dragonsreach) & cliffs above camera never clip */
    const f32 z_min = -1800.0f;
    const f32 z_max =  1600.0f;
    const f32 inv_r = 1.0f / rad;
    const f32 inv_z = 1.0f / (z_max - z_min);

    const f32 cr = dot3(R, C_crw), cu = dot3(U, C_crw), cl = dot3(L, C_crw);

    /* NDC: x in [-1,1], y in [-1,1], z in [0,1] (0 = closer to sun, 1 = further) */
    S.ndc_vp_crw[0][0] = R[0] * inv_r;  S.ndc_vp_crw[0][1] = R[1] * inv_r;  S.ndc_vp_crw[0][2] = R[2] * inv_r;  S.ndc_vp_crw[0][3] = -cr * inv_r;
    S.ndc_vp_crw[1][0] = U[0] * inv_r;  S.ndc_vp_crw[1][1] = U[1] * inv_r;  S.ndc_vp_crw[1][2] = U[2] * inv_r;  S.ndc_vp_crw[1][3] = -cu * inv_r;
    S.ndc_vp_crw[2][0] = -L[0] * inv_z; S.ndc_vp_crw[2][1] = -L[1] * inv_z; S.ndc_vp_crw[2][2] = -L[2] * inv_z; S.ndc_vp_crw[2][3] = (cl - z_min) * inv_z;

    /* Texture UV + depth: u = 0.5*scale*ndc_x + 0.5, v = -0.5*scale*ndc_y + 0.5 (inset by 2 texels for clear border) */
    const f32 uv_scale = 0.5f * inner_res / (f32)S.res;
    for (int i = 0; i < 4; i++) {
        S.pend_tex_vp_crw[0][i] =  uv_scale * S.ndc_vp_crw[0][i];
        S.pend_tex_vp_crw[1][i] = -uv_scale * S.ndc_vp_crw[1][i];
        S.pend_tex_vp_crw[2][i] =  S.ndc_vp_crw[2][i];
    }
    S.pend_tex_vp_crw[0][3] += 0.5f;
    S.pend_tex_vp_crw[1][3] += 0.5f;

    memcpy(S.pend_cam_pos, v->cam_pos, 12);
    memcpy(S.pend_light_r, R, 12);
    memcpy(S.pend_light_u, U, 12);
    memcpy(S.light_l, L, 12);
    memcpy(S.pend_center_crw, C_crw, 12);
    S.z_min = z_min;
    S.z_max = z_max;
}

static void promote_blur_slot(void) {
    /* A deferred blur was submitted in frame pend_blur_frame's begin_frame, before that frame's main scene. Once that
     * frame has retired its fragments are done; until then this frame's main-scene vertex work (uShadowMap is sampled
     * per vertex) must not overtake them on the SGX543 (TA of a later scene can run beside an earlier scene's 3D): the
     * blur scene set the fragment dependency, the main scene waits on it (a no-op in practice: the blur ran a frame ago). */
    if (S.pending_promote && (s32)(osk_gfx_completed_frame() - S.pend_blur_frame) < 0) g_gfx.shadow_wait = 1;
    S.cur_blur = S.pend_blur_slot;
    memcpy(S.tex_vp_crw, S.pend_tex_vp_crw, sizeof S.tex_vp_crw);
    memcpy(S.cam_pos, S.pend_cam_pos, sizeof S.cam_pos);
    memcpy(S.light_r, S.pend_light_r, sizeof S.light_r);
    memcpy(S.light_u, S.pend_light_u, sizeof S.light_u);
    memcpy(S.center_crw, S.pend_center_crw, sizeof S.center_crw);
    for (int a = 0; a < 3; a++) S.center_world[a] = S.cam_pos[a] + S.center_crw[a];
    S.active = 1;
    S.pending_promote = 0;
}

static void run_blur_pass(int promote_now) {
    SceGxmContext *ctx = g_gfx.ctx;
    GfxProgram *bp = (S.prog_blur >= 0) ? gfx_program(S.prog_blur) : NULL;
    if (!bp || !bp->vp || !bp->fp) return;
    OskShFrame *b_ub = (OskShFrame *)gfx_frame_alloc(sizeof(OskShFrame), 16);
    if (!b_ub) return;

    memset(b_ub, 0, sizeof *b_ub);
    /* 5-tap isotropic Gaussian (center 0.24 + 4 rotated diagonal bilinear taps): velvety Skyrim edges!
     * Draw across the FULL blur_res viewport (uv_scale = 0.5) so 100% of every TBDR edge tile is written
     * (never leaving uninitialized SGX tile RAM in border pixels); S.map_tex already has a 2-texel clear ring. */
    b_ub->v[OSK_F_SHADOW_PARAMS][0] = ((S.res <= 256u) ? 0.90f : ((S.blur_res < S.res) ? 0.85f : 1.18f)) / (f32)S.res;
    b_ub->v[OSK_F_SHADOW_PARAMS][2] = 0.5f;

    const u32 next_blur = (S.cur_blur + 1u) % GFX_FRAMES_IN_FLIGHT;
    /* Promoted now: this frame's main scene samples the result in its vertex shaders (uShadowMap), whose work may start
     * before this scene's fragments finish. The dependency makes the main scene's vertex work wait for them
     * (osk_gfx_begin_frame: SCE_GXM_SCENE_VERTEX_WAIT_FOR_DEPENDENCY); deferred promotion needs no wait. */
    /* Deferred promotion sets the dependency too: next frame's main scene waits on it if this frame has not retired. */
    sceGxmBeginScene(ctx, SCE_GXM_SCENE_FRAGMENT_SET_DEPENDENCY, S.blur_rt, NULL, NULL, NULL,
                     &S.blur_color[next_blur], NULL);
    if (promote_now) g_gfx.shadow_wait = 1;
    sceGxmSetViewport(ctx, S.blur_res * 0.5f, S.blur_res * 0.5f, S.blur_res * 0.5f, -(f32)S.blur_res * 0.5f, 0.0f, 1.0f);
    sceGxmSetTwoSidedEnable(ctx, SCE_GXM_TWO_SIDED_DISABLED);
    sceGxmSetCullMode(ctx, SCE_GXM_CULL_NONE);
    sceGxmSetFrontDepthFunc(ctx, SCE_GXM_DEPTH_FUNC_ALWAYS);
    sceGxmSetFrontDepthWriteEnable(ctx, SCE_GXM_DEPTH_WRITE_DISABLED);
    sceGxmSetVertexProgram(ctx, bp->vp);
    sceGxmSetFragmentProgram(ctx, bp->fp);
    sceGxmSetVertexUniformBuffer(ctx, OSK_UB_FRAME, b_ub);
    sceGxmSetFragmentTexture(ctx, 0, &S.map_tex);
    sceGxmSetVertexStream(ctx, 0, S.clear_vb);
    sceGxmDraw(ctx, GFX_TRIS, SCE_GXM_INDEX_FORMAT_U16, S.clear_ib, 3);
    sceGxmEndScene(ctx, NULL, NULL);

    S.pend_blur_slot = next_blur;
    S.pend_blur_frame = g_gfx.frame;
    S.pending_blur = 0;
    if (promote_now) {
        promote_blur_slot();
    } else {
        /* Defer promotion by 1 frame so this frame's main scene TA vertex shaders (uShadowMap) never stall
         * waiting for S.blur_rt's 3D pass to drain! */
        S.pending_promote = 1;
    }
}

static void shadow_render(void);

void gfx_shadow_render(void) {
    shadow_render();
    shadow_publish();
}

static void shadow_render(void) {
    /* Sync triple-buffered macro sunmap into this frame's GPU slot */
    const u32 slot = g_gfx.frame % GFX_FRAMES_IN_FLIGHT;
    if (S.sun_valid && S.sun_mem[slot].ptr && S.sun_slot_gen[slot] != S.sun_gen) {
        memcpy(S.sun_mem[slot].ptr, S.sun_cpu, SH_SUNMAP_MAX * SH_SUNMAP_MAX);
        S.sun_slot_gen[slot] = S.sun_gen;
    }

    const OskFrameView *view = S.in_view;
    const OskDrawList *list = S.in_list;
    S.in_view = NULL;
    S.in_list = NULL;

    if (!S.ready || !S.rt || !view || !list || S.quality == 0 || view->interior || view->world_map ||
        (g_gfx.dbg & OSK_GFX_DBG_SKIP_ALL)) {
        S.active = 0;
        S.strength = 0.0f;
        S.pending_blur = S.pending_promote = 0; /* a stale map is never blurred or promoted after a pause */
        return;
    }

    /* Smooth dawn/dusk fade: zero shadow cost at night or horizon */
    const f32 sz = view->sun_dir[2];
    const f32 sun_lum = view->sun_color[0] + view->sun_color[1] + view->sun_color[2];
    if (sz <= 0.05f || sun_lum <= 0.02f) {
        S.active = 0;
        S.pending_blur = S.pending_promote = 0;
        return;
    }
    f32 str = (sz - 0.05f) * (1.0f / 0.11f);
    if (str > 1.0f) str = 1.0f;
    /* Night: the directional light is moonlight (env keeps it >= 37 degrees up) and still casts. Its shadows are
     * already faint in absolute terms, so the strength only eases toward 0.6 with the light rather than to zero;
     * near-black light (sum <= 0.02) still skips the pass. */
    if (sun_lum < 0.15f) {
        const f32 k = sun_lum * (1.0f / 0.15f);
        str *= 0.6f + 0.4f * k;
    }
    if (str <= 0.01f) {
        S.active = 0;
        S.pending_blur = S.pending_promote = 0;
        return;
    }

    /* last frame's blur first: the movement tests below compare with the box it was rendered for */
    if (S.pending_promote) promote_blur_slot();
    /* Double-buffered staggered EVSM cadence (quality 1-2):
     *   - During dynamic vehicle/cart riding (shadow_dynamic_near), boot, teleport, or quality 3:
     *     render casters + 5-tap blur in the SAME frame (0-frame lag -> shadows glued tightly to moving cart & riders!).
     *   - Otherwise (walking/standing): clean 2-frame cadence (Frame 0 casters, Frame 1 blur) -> even GPU load! */
    const f32 dcx = S.active ? (view->cam_pos[0] - S.cam_pos[0]) : 9999.0f;
    const f32 dcy = S.active ? (view->cam_pos[1] - S.cam_pos[1]) : 9999.0f;
    const f32 dcz = S.active ? (view->cam_pos[2] - S.cam_pos[2]) : 9999.0f;
    const f32 dc2 = dcx * dcx + dcy * dcy + dcz * dcz;
    const f32 ds = S.active ? (fabsf(view->sun_dir[0] - S.last_sun[0]) +
                               fabsf(view->sun_dir[1] - S.last_sun[1]) +
                               fabsf(view->sun_dir[2] - S.last_sun[2])) : 9.0f;
    f32 fwd_x = -view->view[8], fwd_y = -view->view[9];
    f32 fl = sqrtf(fwd_x * fwd_x + fwd_y * fwd_y);
    if (fl > 1e-4f) { fwd_x /= fl; fwd_y /= fl; }
    else { fwd_x = S.last_fwd[0]; fwd_y = S.last_fwd[1]; }
    const f32 fdot = S.active ? (fwd_x * S.last_fwd[0] + fwd_y * S.last_fwd[1]) : 0.0f;
    const int turned = S.active && (fdot < 0.90f); /* > ~25 deg yaw turn (spiral tower stairs fresh, gentle cart curves smooth) */
    const int jumped = (!S.active || dc2 > 450.0f * 450.0f || ds > 0.02f);
    const int sync_same_frame = (jumped || S.quality >= 3u);

    if (S.pending_blur && !sync_same_frame && S.quality <= 2u) {
        u64 t0 = gfx_time_us();
        run_blur_pass(0);
        S.strength = str;
        S.last_render_frame = g_gfx.frame;
        g_gfx_extra_building.shadow_draws = 1;
        g_gfx_extra_building.shadow_tris = 1;
        g_gfx_extra_building.shadow_us = (u32)(gfx_time_us() - t0);
        return;
    }
    /* Smart world-locked temporal cadence (quality 1-2):
     *   - Boot / teleport / quality 3: immediate same-frame casters + blur.
     *   - Fast camera spin (> 35 deg): 4-frame cadence so newly revealed casters catch up immediately.
     *   - Cart ride (shadow_dynamic_near): smooth 7-frame cadence (~8.5 Hz, <1.5 texel delta, zero 20 Hz hitching).
     *   - Moving (walking/flying): 6-frame cadence; stationary camera & sun: 12-frame background NPC refresh. */
    if (!sync_same_frame && S.active && S.quality <= 2u) {
        const int cam_still = (!turned && dc2 < 6.0f * 6.0f && ds < 0.002f);
        const u32 min_gap = turned ? 4u : (list->shadow_dynamic_near ? 7u : (cam_still ? 12u : 6u));
        if ((g_gfx.frame - S.last_render_frame) < min_gap) {
            S.strength = str;
            g_gfx_extra_building.shadow_draws = 0;
            g_gfx_extra_building.shadow_tris = 0;
            g_gfx_extra_building.shadow_us = 0;
            return;
        }
    }

    /* Never fall back to camera-frustum-culled list->items once a valid frustum-independent shadow map exists!
     * Request frustum-independent casters for the very next frame and hold the valid shadow map for 1 frame. */
    if (S.active && (!list->shadow_casters || list->shadow_caster_count == 0)) {
        S.want_casters_now = 1;
        S.strength = str;
        g_gfx_extra_building.shadow_draws = 0;
        g_gfx_extra_building.shadow_tris = 0;
        g_gfx_extra_building.shadow_us = 0;
        return;
    }
    S.want_casters_now = 0;

    u64 t0 = gfx_time_us();
    build_light_matrices(view, jumped);

    /* Filter FRUSTUM-INDEPENDENT casters into 3 state-sorted buckets (0=opaque static, 1=alpha-test static, 2=skinned).
     * Never depends on camera frustum / PVS / occlusion culling -> shadows stay rock-solid when turning away! */
    static ShCaster casters[SH_MAX_CASTERS];
    u32 bcount[3] = {0, 0, 0};
    u32 total_casters = 0;

    const f32 rad = S.radius;
    const f32 cam0 = view->cam_pos[0], cam1 = view->cam_pos[1], cam2 = view->cam_pos[2];
    const OskDrawItem *items = (list->shadow_casters && list->shadow_caster_count > 0) ? list->shadow_casters : list->items;
    const u32 count = (list->shadow_casters && list->shadow_caster_count > 0) ? list->shadow_caster_count : list->count;

    /* When more candidates than SH_MAX_CASTERS pass the light-box tests (dense towns), keep the best SH_KEEP_ON_FULL by
     * score and admit later ones only if they beat the worst kept: the old cut kept the first 1024 in list order, which
     * dropped nearby houses that happened to come late in the list. */
    int have_cut = 0;
    f32 score_cut = 0.0f;
    for (u32 i = 0; i < count; i++) {
        const OskDrawItem *it = &items[i];
        if (it->pass != OSK_PASS_OPAQUE && it->pass != OSK_PASS_ALPHA_TEST && it->pass != OSK_PASS_TERRAIN) continue;
        if (it->lod || it->particles) continue;
        const GfxMeshObj *m = gfx_mesh_fast(it->mesh);
        if (!m || m->synth || it->submesh >= m->sub_count) continue;
        if (m->is_terrain) {
            /* Terrain receives near EVSM shadows from buildings/trees/actors and macro shadows from uSunMap;
             * omit terrain as a near EVSM caster to prevent 256x256 blurred slope self-shadowing blotches on roads/ground! */
            continue;
        }
        if (m->layout != GFX_VL_STATIC && m->layout != GFX_VL_STATIC_NM && m->layout != GFX_VL_SKINNED) continue;

        /* World sphere bounds for fast light-frustum & minimum-size culling (no world: identity, as the draw loop) */
        const f32 *W = it->world ? it->world : k_id34;
        f32 sx = sqrtf(W[0] * W[0] + W[4] * W[4] + W[8] * W[8]);
        f32 r = m->sphere[3] * (sx > 0.01f ? sx : 1.0f);
        if (m->layout == GFX_VL_SKINNED) {
            if (r < 64.0f) r = 128.0f; /* skinned actors use conservative actor radius */
        } else {
            if (r < 50.0f) continue;   /* skip tiny clutter (cups, plates, pebbles, small bushes) */
        }

        const f32 wx = W[0] * m->sphere[0] + W[1] * m->sphere[1] + W[2] * m->sphere[2] + W[3] - cam0;
        const f32 wy = W[4] * m->sphere[0] + W[5] * m->sphere[1] + W[6] * m->sphere[2] + W[7] - cam1;
        const f32 wz = W[8] * m->sphere[0] + W[9] * m->sphere[1] + W[10] * m->sphere[2] + W[11] - cam2;
        const f32 dx = wx - S.pend_center_crw[0], dy = wy - S.pend_center_crw[1], dz = wz - S.pend_center_crw[2];

        const f32 lx = S.pend_light_r[0] * dx + S.pend_light_r[1] * dy + S.pend_light_r[2] * dz;
        if (fabsf(lx) > rad + r) continue;
        const f32 ly = S.pend_light_u[0] * dx + S.pend_light_u[1] * dy + S.pend_light_u[2] * dz;
        if (fabsf(ly) > rad + r) continue;
        const f32 lz = -(S.light_l[0] * dx + S.light_l[1] * dy + S.light_l[2] * dz);
        if (lz > S.z_max + r || lz < S.z_min - 4500.0f) continue;

        const GfxSubDraw *sd = &m->subs[it->submesh];
        const f32 dcam = sqrtf(wx * wx + wy * wy + wz * wz);
        const f32 mh = (m->bmax[2] - m->bmin[2]) * (sx > 0.01f ? sx : 1.0f);
        u8 bucket;
        f32 score;
        if (m->layout == GFX_VL_SKINNED) {
            /* Near actors cast with every visible part (head, hair, hands, helmets: a 450-index floor dropped the
             * FaceGen head and drew headless shadows); farther ones keep only the major torso/armour/horse
             * submeshes so actors never steal shadow slots from buildings. Eyes never cast. */
            const int is_large = r > 180.0f; /* dragon/giant/mammoth */
            if (sd->xtex == GFX_XTEX_EYE) continue;
            const u32 min_idx = dcam < 640.0f ? 72u : 450u;
            if (!is_large && (dcam > 920.0f || sd->index_count < min_idx)) continue;
            bucket = 2;
            /* small parts (head, hands, hair) rank as if 250 u farther: a nearby actor's body still wins the slot */
            score = (is_large ? -80000.0f : -50000.0f) + dcam + (sd->index_count < 450u ? 250.0f : 0.0f);
        } else if (it->pass == OSK_PASS_ALPHA_TEST && !(sd->program_solid > 0)) {
            /* Only tall trees/eaves/arches (height >= 240 u) cast shadows. Large building thatch eaves (r >= 220 u)
             * are ~90% solid straw and cast an identical smooth blurred-EVSM porch shadow in opaque bucket 0 with
             * zero TBDR discard/texture cost! Tall pine canopies stay in alpha-tested bucket 1. */
            if (!S.allow_at || r < 58.0f || mh < 240.0f || dcam > 850.0f) continue;
            if (sd->index_count < 18u) continue;
            const f32 r_cap = r > 900.0f ? 900.0f : r;
            const f32 mh_cap = mh > 900.0f ? 900.0f : mh;
            if (r >= 220.0f) {
                bucket = 0;
                score = -100000.0f + dcam - r_cap * 0.8f - mh_cap * 1.2f;
            } else {
                bucket = 1;
                score = -60000.0f + dcam - r_cap * 0.8f - mh_cap * 1.2f;
            }
        } else {
            /* Skip flat ground/road slabs (height < 24 u) and tiny trim submeshes (< 24 indices) or LOD-culled
             * submeshes so empty/tiny draws never consume caster cap slots! */
            if (mh < 24.0f || sd->index_count < 24u) continue;
            if (m->lod_levels > 0 && m->lod_ranges) {
                const u32 lvl = (dcam < 150.0f && m->lod_levels > 1u) ? 1u : (u32)(m->lod_levels - 1u);
                if (m->lod_ranges[lvl * m->sub_count + it->submesh].index_count < 3u) continue;
            }
            bucket = 0;
            /* Major buildings/towers/walls/porches (mh >= 96 u) rank by distance with capped size bonus so
             * nearby houses & roofs ALWAYS beat distant mountains/cliffs 3000-8000 u away! */
            const f32 r_cap = r > 900.0f ? 900.0f : r;
            const f32 mh_cap = mh > 900.0f ? 900.0f : mh;
            score = (mh >= 96.0f ? -100000.0f : 0.0f) + dcam - r_cap * 0.8f - mh_cap * 1.2f;
        }
        if (have_cut && score >= score_cut) continue;
        if (total_casters == SH_MAX_CASTERS) {
            qsort(casters, total_casters, sizeof(ShCaster), cmp_caster_score);
            total_casters = SH_KEEP_ON_FULL;
            score_cut = casters[total_casters - 1u].score;
            have_cut = 1;
            bcount[0] = bcount[1] = bcount[2] = 0;
            for (u32 k = 0; k < total_casters; k++) bcount[casters[k].bucket]++;
            if (score >= score_cut) continue;
        }
        casters[total_casters].item_idx = i;
        casters[total_casters].score = score;
        casters[total_casters].dist_cam = dcam;
        casters[total_casters].bucket = bucket;
        total_casters++;
        bcount[bucket]++;
    }

    /* Focused caster budget (52 cart / 72 walking at quality 1-2): buildings/roofs/eaves rank in top 40 via -100000
     * priority. Quality 3 (high, 512 map, 1500 u box) gets its configured budget (S.max_draws = 360): the 72 clamp
     * left most of its larger box without casters. */
    const u32 q_cap = S.quality >= 3u ? S.max_draws : (list->shadow_dynamic_near ? 52u : 72u);
    const u32 draw_cap = S.max_draws > q_cap ? q_cap : S.max_draws;
    const u32 skin_cap = S.quality >= 3u ? 32u : (list->shadow_dynamic_near ? 12u : 16u); /* heads / hands of the nearest actors */
    const u32 at_cap = S.quality >= 3u ? 16u : 6u; /* nearest tall pine canopies (building eaves are zero-discard bucket 0) */
    if (total_casters > 1u) {
        qsort(casters, total_casters, sizeof(ShCaster), cmp_caster_score);
        u32 keep = 0, skin_kept = 0, at_kept = 0;
        bcount[0] = bcount[1] = bcount[2] = 0;
        for (u32 i = 0; i < total_casters && keep < draw_cap; i++) {
            if (casters[i].bucket == 2) {
                if (skin_kept >= skin_cap) continue;
                skin_kept++;
            } else if (casters[i].bucket == 1) {
                if (at_kept >= at_cap) continue;
                at_kept++;
            }
            if (keep != i) casters[keep] = casters[i];
            bcount[casters[keep].bucket]++;
            keep++;
        }
        total_casters = keep;
    }

    /* Begin shadow map scene */
    SceGxmContext *ctx = g_gfx.ctx;
    sceGxmBeginScene(ctx, 0, S.rt, NULL, NULL, NULL, &S.color, &S.depth);
    sceGxmSetViewport(ctx, S.res * 0.5f, S.res * 0.5f, S.res * 0.5f, -(f32)S.res * 0.5f, 0.0f, 1.0f);
    sceGxmSetTwoSidedEnable(ctx, SCE_GXM_TWO_SIDED_DISABLED);
    sceGxmSetFrontDepthBias(ctx, 0, 0);

    /* Allocate small shadow frame UB carrying caster normal-offset bias */
    OskShFrame *sh_ub = (OskShFrame *)gfx_frame_alloc(sizeof(OskShFrame), 16);
    if (!sh_ub) {
        sceGxmEndScene(ctx, NULL, NULL);
        return;
    }
    memset(sh_ub, 0, sizeof *sh_ub);
    sh_ub->v[OSK_F_SHADOW_PARAMS][3] = k_sh_bias; /* subtle inward normal-offset keeps thin planks solid with zero wall acne
                                                   * (every caster takes it as uShBias, scaled per ref) */
    sceGxmSetVertexUniformBuffer(ctx, OSK_UB_FRAME, sh_ub);
    sceGxmSetFragmentUniformBuffer(ctx, OSK_UB_FRAME, sh_ub);

    /* Clear F16_R color target to 1.0h via fullscreen triangle */
    GfxProgram *cp = gfx_program(S.prog_op[0]);
    if (cp && cp->vp && cp->fp) {
        sceGxmSetVertexProgram(ctx, cp->vp);
        sceGxmSetFragmentProgram(ctx, cp->fp);
        sceGxmSetCullMode(ctx, SCE_GXM_CULL_NONE);
        sceGxmSetFrontDepthFunc(ctx, SCE_GXM_DEPTH_FUNC_ALWAYS);
        sceGxmSetFrontDepthWriteEnable(ctx, SCE_GXM_DEPTH_WRITE_DISABLED);
        sceGxmSetVertexUniformBuffer(ctx, OSK_UB_MATERIAL, S.clear_mat);
        void *vb = NULL;
        if (sceGxmReserveVertexDefaultUniformBuffer(ctx, &vb) >= 0 && vb && cp->model.param) {
            memcpy((float *)vb + cp->model.offset, k_id34, sizeof k_id34);
            gfx_uniform_write(vb, &cp->shbias, &k_sh_bias, 1);
        }
        sceGxmSetVertexStream(ctx, 0, S.clear_vb);
        sceGxmDraw(ctx, GFX_TRIS, SCE_GXM_INDEX_FORMAT_U16, S.clear_ib, 3);
    }

    /* Inset caster viewport by 2 texels so the outer 2-texel ring stays 1.0h (CLAMP -> lit outside shadow box). */
    const f32 half_in = ((f32)S.res - 4.0f) * 0.5f;
    sceGxmSetViewport(ctx, S.res * 0.5f, half_in, S.res * 0.5f, -half_in, 0.0f, 1.0f);

    /* Depth test/write ON for all casters */
    sceGxmSetFrontDepthFunc(ctx, SCE_GXM_DEPTH_FUNC_LESS_EQUAL);
    sceGxmSetFrontDepthWriteEnable(ctx, SCE_GXM_DEPTH_WRITE_ENABLED);
    const SceGxmCullMode cull_back = (g_gfx.cfg.flags & OSK_GFX_F_FRONT_CW) ? SCE_GXM_CULL_CCW : SCE_GXM_CULL_CW;

    int cur_prog = S.prog_op[0];
    int cur_cull = -1; /* 0 = back, 1 = none */
    const void *cur_mat = S.clear_mat;
    const SceGxmTexture *cur_tex0 = NULL;
    u32 draws = 0, tris = 0;

    for (u8 b = 0; b < 3 && draws < S.max_draws; b++) {
        if (!bcount[b]) continue;
        for (u32 ci = 0; ci < total_casters && draws < S.max_draws; ci++) {
            if (casters[ci].bucket != b) continue;
            const OskDrawItem *it = &items[casters[ci].item_idx];
            const GfxMeshObj *m = gfx_mesh_fast(it->mesh);
            if (!m) continue;

            /* Build CRW model matrix (folding model_bias if present) then compose LightNDC_CRW * Model_CRW */
            f32 mcrw[12];
            if (it->world) memcpy(mcrw, it->world, sizeof mcrw);
            else memcpy(mcrw, k_id34, sizeof mcrw);
            if (m->has_model_bias) {
                const f32 *mb = m->model_bias;
                mcrw[3]  += mcrw[0] * mb[0] + mcrw[1] * mb[1] + mcrw[2]  * mb[2];
                mcrw[7]  += mcrw[4] * mb[0] + mcrw[5] * mb[1] + mcrw[6]  * mb[2];
                mcrw[11] += mcrw[8] * mb[0] + mcrw[9] * mb[1] + mcrw[10] * mb[2];
            }
            mcrw[3]  -= cam0;
            mcrw[7]  -= cam1;
            mcrw[11] -= cam2;
            f32 light_model[12];
            mul34_34(S.ndc_vp_crw, mcrw, light_model);
            /* normal offset in object units: k_sh_bias in the world whatever the ref's scale (0 for a degenerate one) */
            const f32 osc = sqrtf(mcrw[0] * mcrw[0] + mcrw[4] * mcrw[4] + mcrw[8] * mcrw[8]);
            const f32 sh_bias = osc > 1e-4f ? k_sh_bias / osc : 0.0f;

            /* Distance-based caster LOD: 256x256 blurred EVSM (~7 u/texel) uses coarsest LOD for shadow silhouettes. */
            const OskMeshLodRange *lod_row = NULL;
            const f32 dcam = casters[ci].dist_cam;
            if (m->lod_levels > 0 && m->lod_ranges) {
                u32 lvl = (b == 0 && dcam < 150.0f && m->lod_levels > 1u) ? 1u : (u32)(m->lod_levels - 1u);
                lod_row = m->lod_ranges + lvl * m->sub_count;
            }

            const int nm_idx = (m->layout == GFX_VL_STATIC_NM) ? 1 : 0;
            /* Each OskDrawItem represents ONE submesh (it->submesh): never loop over all submeshes
             * (that drew alpha-tested tree branches as solid opaque triangles via the trunk's opaque item!). */
            const u32 si = it->submesh;
            if (si >= m->sub_count) continue;
            {
                const GfxSubDraw *d = &m->subs[si];
                if (d->program < 0 || !d->mat_ub) continue;

                const u16 *ib = d->ib;
                u32 ic = d->index_count;
                if (lod_row) {
                    const OskMeshLodRange *lr = &lod_row[si];
                    if (lr->index_count == 0) continue;
                    ib = m->lod_ib + lr->index_first;
                    ic = lr->index_count;
                }
                if (ic < 3) continue;

                int pid;
                if (m->is_terrain) {
                    pid = S.prog_terr;
                } else if (b == 2) {
                    if (d->bone_count == 1u && S.prog_skin_b1 >= 0) pid = S.prog_skin_b1;
                    else if (d->bone_count <= 4u && d->max_weights <= 2u && S.prog_skin_b4w2 >= 0) pid = S.prog_skin_b4w2;
                    else if (d->bone_count <= 4u && S.prog_skin_b4 >= 0) pid = S.prog_skin_b4;
                    else if (d->bone_count <= 24u && S.prog_skin_b24 >= 0) pid = S.prog_skin_b24;
                    else pid = S.prog_skin;
                } else if (b == 1 && !(d->program_solid > 0)) {
                    pid = S.prog_at[nm_idx];
                } else {
                    pid = S.prog_op[nm_idx];
                }
                if (pid < 0) continue;
                GfxProgram *p = gfx_program(pid);
                if (!p || !p->vp || !p->fp) continue;

                if (pid != cur_prog) {
                    sceGxmSetVertexProgram(ctx, p->vp);
                    sceGxmSetFragmentProgram(ctx, p->fp);
                    cur_prog = pid;
                }
                const int want_none = (d->state & GFX_ST_TWO_SIDED) ? 1 : 0;
                if (want_none != cur_cull) {
                    sceGxmSetCullMode(ctx, want_none ? SCE_GXM_CULL_NONE : cull_back);
                    cur_cull = want_none;
                }
                if (d->mat_ub != cur_mat) {
                    sceGxmSetVertexUniformBuffer(ctx, OSK_UB_MATERIAL, d->mat_ub);
                    if (b == 1) sceGxmSetFragmentUniformBuffer(ctx, OSK_UB_MATERIAL, d->mat_ub);
                    cur_mat = d->mat_ub;
                } else if (b == 1) {
                    sceGxmSetFragmentUniformBuffer(ctx, OSK_UB_MATERIAL, d->mat_ub);
                }
                if (b == 1 && !(d->program_solid > 0)) {
                    const SceGxmTexture *t = gfx_texture_get(d->diffuse);
                    if (t != cur_tex0) {
                        sceGxmSetFragmentTexture(ctx, 0, t);
                        cur_tex0 = t;
                    }
                }

                void *vb = NULL;
                if (sceGxmReserveVertexDefaultUniformBuffer(ctx, &vb) < 0 || !vb) continue;
                gfx_uniform_write(vb, &p->shbias, &sh_bias, 1);
                if (p->model.param) {
                    if (b == 2 && d->bone_count == 1u && it->bones && !p->bones.param) {
                        const float *B = it->bones;
                        float *out = (float *)vb + p->model.offset;
                        for (int r = 0; r < 3; r++) {
                            const float m0 = light_model[r * 4 + 0], m1 = light_model[r * 4 + 1],
                                        m2 = light_model[r * 4 + 2], m3 = light_model[r * 4 + 3];
                            out[r * 4 + 0] = m0 * B[0] + m1 * B[4] + m2 * B[8];
                            out[r * 4 + 1] = m0 * B[1] + m1 * B[5] + m2 * B[9];
                            out[r * 4 + 2] = m0 * B[2] + m1 * B[6] + m2 * B[10];
                            out[r * 4 + 3] = m0 * B[3] + m1 * B[7] + m2 * B[11] + m3;
                        }
                    } else {
                        memcpy((float *)vb + p->model.offset, light_model, sizeof light_model);
                    }
                }
                if (b == 2 && p->bones.param) {
                    float *bo = (float *)vb + p->bones.offset;
                    u32 cap = p->bones_cap ? p->bones_cap : OSK_SKIN_PALETTE;
                    u32 nb = d->bone_count ? d->bone_count : 1u;
                    if (nb > cap) nb = cap;
                    if (!p->model.param) {
                        /* Pre-compose LightNDC_CRW * M_crw * bone[j] directly into uBones (zero uModel!) */
                        if (it->bones) {
                            for (u32 j = 0; j < nb; j++) mul34_34((const f32 (*)[4])light_model, it->bones + j * 12u, bo + j * 12u);
                        } else {
                            for (u32 j = 0; j < nb; j++) memcpy(bo + j * 12u, light_model, sizeof light_model);
                        }
                    } else if (it->bones) {
                        memcpy(bo, it->bones, nb * 12u * sizeof(float));
                    } else {
                        for (u32 j = 0; j < nb; j++) memcpy(bo + j * 12u, k_id34, sizeof k_id34);
                    }
                    if (cap <= 4u && nb < cap) memset(bo + nb * 12u, 0, (cap - nb) * 12u * sizeof(float)); /* inc_common: unused slots */
                }

                sceGxmSetVertexStream(ctx, 0, d->vb);
                sceGxmDraw(ctx, GFX_TRIS, SCE_GXM_INDEX_FORMAT_U16, ib, ic);
                draws++;
                tris += ic / 3u;
            }
        }
    }

    sceGxmEndScene(ctx, NULL, NULL);

    S.last_render_frame = g_gfx.frame;
    memcpy(S.last_sun, view->sun_dir, sizeof S.last_sun);
    S.last_fwd[0] = fwd_x;
    S.last_fwd[1] = fwd_y;
    S.strength = str;
    if (sync_same_frame) {
        /* Immediate same-frame blur & promote on boot / teleport / quality 3 -> 0-frame lag! */
        run_blur_pass(1);
    } else {
        /* Staggered 3-frame pipeline: Frame 0 casters, Frame 1 blur (no main-scene RAW hazard!), Frame 2 promote */
        S.pending_blur = 1;
    }
    g_gfx_extra_building.shadow_draws = draws;
    g_gfx_extra_building.shadow_tris = tris;
    g_gfx_extra_building.shadow_us = (u32)(gfx_time_us() - t0);
}

void gfx_shadow_fill_frame(OskShFrame *f, const OskFrameView *v) {
    /* Default: neutral (no near shadow, no macro shadow) */
    for (int r = 0; r < 3; r++) memset(f->v[OSK_F_SHADOW_M + r], 0, 16);
    memset(f->v[OSK_F_SHADOW_PARAMS], 0, 16);
    for (int r = 0; r < 2; r++) memset(f->v[OSK_F_SUNMAP_M + r], 0, 16);
    memset(f->v[OSK_F_SUNMAP_PARAMS], 0, 16);

    if (!S.ready || v->interior || v->world_map) return;

    const int need_near = (S.active && S.res > 0 && S.strength > 0.001f);
    const int need_macro = (S.sun_valid && S.sun_span > 1.0f && S.sun_strength > 0.001f);
    if (!need_near && !need_macro) return;

    /* Invert ViewProj_CRW (already stored in f->v[OSK_F_VIEWPROJ + 0..3]) in double precision */
    double vp_d[16], inv_d[16];
    for (int r = 0; r < 4; r++)
        for (int c = 0; c < 4; c++) vp_d[r * 4 + c] = (double)f->v[OSK_F_VIEWPROJ + r][c];
    if (!invert4x4_d(vp_d, inv_d)) return;

    if (need_near) {
        /* Adjust tex_vp_crw if camera moved slightly between prepare and submit (normally identical) */
        const double dcx = (double)v->cam_pos[0] - (double)S.cam_pos[0];
        const double dcy = (double)v->cam_pos[1] - (double)S.cam_pos[1];
        const double dcz = (double)v->cam_pos[2] - (double)S.cam_pos[2];
        double sh[3][4];
        for (int r = 0; r < 3; r++) {
            sh[r][0] = (double)S.tex_vp_crw[r][0];
            sh[r][1] = (double)S.tex_vp_crw[r][1];
            sh[r][2] = (double)S.tex_vp_crw[r][2];
            sh[r][3] = (double)S.tex_vp_crw[r][3] + sh[r][0] * dcx + sh[r][1] * dcy + sh[r][2] * dcz;
        }
        /* M_shadow = sh * inv(ViewProj_CRW) */
        for (int r = 0; r < 3; r++) {
            for (int c = 0; c < 4; c++) {
                double s = 0.0;
                for (int k = 0; k < 4; k++) s += sh[r][k] * inv_d[k * 4 + c];
                f->v[OSK_F_SHADOW_M + r][c] = (f32)s;
            }
        }
        f->v[OSK_F_SHADOW_PARAMS][0] = 0.95f / (f32)S.res; /* EVSM 5-tap Gaussian blur radius */
        f->v[OSK_F_SHADOW_PARAMS][1] = 0.0012f;            /* Flat-ground EVSM bias (~4 u: tight boot/cart contact) */
        f->v[OSK_F_SHADOW_PARAMS][2] = S.strength;         /* near shadow strength (0..1) */
        f->v[OSK_F_SHADOW_PARAMS][3] = 0.0070f;            /* Grazing-slope EVSM bias (~24 u at ndl=0: zero tower/stair acne!) */
    }

    if (need_macro) {
        /* SunMapUV_CRW: u = (wp_crw.x + cam.x - ox) / span, v = (wp_crw.y + cam.y - oy) / span */
        const double inv_s = 1.0 / (double)S.sun_span;
        double sm[2][4] = {
            {inv_s, 0.0, 0.0, ((double)v->cam_pos[0] - (double)S.sun_ox) * inv_s},
            {0.0, inv_s, 0.0, ((double)v->cam_pos[1] - (double)S.sun_oy) * inv_s}
        };
        for (int r = 0; r < 2; r++) {
            for (int c = 0; c < 4; c++) {
                double s = 0.0;
                for (int k = 0; k < 4; k++) s += sm[r][k] * inv_d[k * 4 + c];
                f->v[OSK_F_SUNMAP_M + r][c] = (f32)s;
            }
        }
        f->v[OSK_F_SUNMAP_PARAMS][0] = S.sun_strength;
    }
}

void gfx_shadow_bind_textures(void) {
    if (!S.ready || !g_gfx.ctx) return;
    const u32 slot = g_gfx.frame % GFX_FRAMES_IN_FLIGHT;
    const SceGxmTexture *sh_t = (S.active && S.rt) ? &S.blur_tex[S.cur_blur] : &S.white_f16;
    const SceGxmTexture *sm_t = (S.sun_valid && S.sun_mem[slot].ptr) ? &S.sun_tex[slot] : &S.white_u8;
    sceGxmSetFragmentTexture(g_gfx.ctx, 6, sh_t);
    sceGxmSetVertexTexture(g_gfx.ctx, 0, sm_t);
    sceGxmSetVertexTexture(g_gfx.ctx, 1, sh_t);
}

int gfx_shadow_active(void) {
    return S.ready && S.active && S.res > 0 && S.strength > 0.001f;
}

int osk_gfx_shadow_wants_casters(void) {
    const unsigned long long w = atomic_load_explicit(&s_pub, memory_order_acquire);
    const u32 mode = (u32)(w >> 32), last = (u32)w;
    if (mode != SH_PUB_CADENCE) return mode == SH_PUB_ALWAYS;
    /* Conservative +2 frame lead for 1-frame render-thread pipelining so caster frames are never starved. */
    return (__atomic_load_n(&g_gfx.frame, __ATOMIC_RELAXED) - last) + 2u >= 4u;
}

/* World position: the box is the promoted one (S.center_crw is relative to S.cam_pos, the camera of the frame it was
 * rendered for, not this frame's) */
int gfx_shadow_sphere_in_box(f32 world_x, f32 world_y, f32 world_z, f32 r) {
    if (!S.active || S.res == 0) return 0;
    const f32 dx = world_x - S.center_world[0];
    const f32 dy = world_y - S.center_world[1];
    const f32 dz = world_z - S.center_world[2];
    /* Shader edge feather reaches exactly 0 at 0.46 / (0.5 * 252/256) * radius = 0.9346 * radius;
     * 0.96 * radius + r gives +25 u safety outside zero-edge while eliminating the old +280 u dead ring (~45% area). */
    const f32 lim = S.radius * 0.96f + r;
    const f32 lx = S.light_r[0] * dx + S.light_r[1] * dy + S.light_r[2] * dz;
    if (fabsf(lx) > lim) return 0;
    const f32 ly = S.light_u[0] * dx + S.light_u[1] * dy + S.light_u[2] * dz;
    return fabsf(ly) <= lim;
}

int gfx_sunmap_sphere_in_box(f32 world_x, f32 world_y, f32 r) {
    if (!S.sun_valid || S.sun_span < 1.0f) return 0;
    const f32 pad = r + 512.0f;
    return world_x >= S.sun_ox - pad && world_x <= S.sun_ox + S.sun_span + pad &&
           world_y >= S.sun_oy - pad && world_y <= S.sun_oy + S.sun_span + pad;
}
