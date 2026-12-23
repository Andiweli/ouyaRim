/* The screen effects of imagespace modifiers that need the finished picture: radial blur, blur and double vision (osk_gfx_post). While
 * one is in effect the world's scene ends before the HUD, the picture is read at half its size with the original's taps (post_f.cg), and
 * a second scene on the same display buffer lays that over it (post_mix_f.cg) before the fades and the HUD. */
#include "gfx/vita/gfx_internal.h"

#define POST_W (GFX_W / 2)
#define POST_H (GFX_H / 2)

static struct {
    SceGxmRenderTarget *rt;
    GfxMem mem;
    SceGxmColorSurface surf;
    SceGxmTexture tex;
    int prog, mix, failed;
} P;

void osk_gfx_post(const OskPostFx *fx) {
    if (fx) g_gfx.post = *fx;
    else memset(&g_gfx.post, 0, sizeof g_gfx.post);
}

int gfx_post_wanted(void) {
    const OskPostFx *f = &g_gfx.post;
    return !P.failed && g_gfx.fade < 1.0f && ((f->strength > 1e-3f && f->up > 1e-3f) || f->blur > 0.01f || f->twice > 1e-4f);
}

/* at osk_gfx_init: a blow blurs the screen in the middle of a fight, no time for it then */
void gfx_post_init(void) {
    SceGxmRenderTargetParams rp;
    memset(&rp, 0, sizeof rp);
    rp.width = POST_W;
    rp.height = POST_H;
    rp.scenesPerFrame = 1;
    rp.multisampleMode = SCE_GXM_MULTISAMPLE_NONE;
    rp.driverMemBlock = -1;
    P.failed = 1;
    P.prog = gfx_program_get("post_v", "post_f", GFX_VL_CLEAR, GFX_BLEND_NONE);
    P.mix = gfx_program_get("post_v", "post_mix_f", GFX_VL_CLEAR, GFX_BLEND_ALPHA);
    if (P.prog < 0 || P.mix < 0 || sceGxmCreateRenderTarget(&rp, &P.rt) < 0) return;
    const u32 size = POST_W * POST_H * 4u;
    if (gfx_mem_alloc(size, 256, GFX_POOL_CDRAM, &P.mem) < 0 && gfx_mem_alloc(size, 256, GFX_POOL_MAIN, &P.mem) < 0) return;
    if (sceGxmColorSurfaceInit(&P.surf, SCE_GXM_COLOR_FORMAT_A8B8G8R8, SCE_GXM_COLOR_SURFACE_LINEAR, SCE_GXM_COLOR_SURFACE_SCALE_NONE,
                               SCE_GXM_OUTPUT_REGISTER_SIZE_32BIT, POST_W, POST_H, POST_W, P.mem.ptr) < 0 ||
        sceGxmTextureInitLinear(&P.tex, P.mem.ptr, SCE_GXM_TEXTURE_FORMAT_U8U8U8U8_ABGR, POST_W, POST_H, 0) < 0)
        return;
    sceGxmTextureSetMinFilter(&P.tex, SCE_GXM_TEXTURE_FILTER_LINEAR);
    sceGxmTextureSetMagFilter(&P.tex, SCE_GXM_TEXTURE_FILTER_LINEAR);
    sceGxmTextureSetUAddrMode(&P.tex, SCE_GXM_TEXTURE_ADDR_CLAMP);
    sceGxmTextureSetVAddrMode(&P.tex, SCE_GXM_TEXTURE_ADDR_CLAMP);
    P.failed = 0;
}

void gfx_post_shutdown(void) {
    if (P.rt) sceGxmDestroyRenderTarget(P.rt);
    if (P.mem.ptr) gfx_mem_free_now(&P.mem);
    memset(&P, 0, sizeof P);
}

static void screen(int prog, const SceGxmTexture *src) {
    SceGxmContext *ctx = g_gfx.ctx;
    const OskPostFx *f = &g_gfx.post;
    const GfxProgram *p = gfx_program(prog);
    void *vb = NULL;
    gfx_set_program(prog);
    sceGxmSetCullMode(ctx, SCE_GXM_CULL_NONE);
    sceGxmSetFrontDepthFunc(ctx, SCE_GXM_DEPTH_FUNC_ALWAYS);
    sceGxmSetFrontDepthWriteEnable(ctx, SCE_GXM_DEPTH_WRITE_DISABLED);
    if (sceGxmReserveVertexDefaultUniformBuffer(ctx, &vb) < 0 || !vb || !p->model.param) return;
    /* a blur of 1 is a Gaussian of 1.5 of these pixels; beyond 1 it grows */
    const f32 spread = f->blur > 0.01f ? 1.6f * (f->blur > 1.0f ? f->blur : 1.0f) : 0.0f, blur = f->twice > 1e-4f || f->blur > 1.0f ? 1.0f : f->blur;
    const f32 m[12] = {f->strength * 0.5f, f->up, f->start, f->down, f->center[0], f->center[1], f->down_start, f->twice,
                       spread / GFX_W, spread / GFX_H, 1.0f - blur, 2.0f * GFX_W / 2.5f};
    memcpy((f32 *)vb + p->model.offset, m, sizeof m);
    sceGxmSetFragmentTexture(ctx, 0, src);
    sceGxmSetVertexStream(ctx, 0, g_gfx.clear_tri);
    sceGxmDraw(ctx, GFX_TRIS, SCE_GXM_INDEX_FORMAT_U16, (const u16 *)g_gfx.clear_tri + 12, 3);
}

/* Between the world's scene and the HUD's (osk_gfx_end_frame): no scene is open. */
void gfx_post_copy(void) {
    SceGxmTexture t;
    if (sceGxmTextureInitLinear(&t, g_gfx.disp_mem[g_gfx.back].ptr, SCE_GXM_TEXTURE_FORMAT_U8U8U8U8_ABGR, g_gfx.disp_stride[g_gfx.back],
                                g_gfx.rh, 0) < 0)
        return;
    sceGxmTextureSetMinFilter(&t, SCE_GXM_TEXTURE_FILTER_LINEAR);
    sceGxmTextureSetMagFilter(&t, SCE_GXM_TEXTURE_FILTER_LINEAR);
    sceGxmTextureSetUAddrMode(&t, SCE_GXM_TEXTURE_ADDR_CLAMP);
    sceGxmTextureSetVAddrMode(&t, SCE_GXM_TEXTURE_ADDR_CLAMP);
    if (sceGxmBeginScene(g_gfx.ctx, 0, P.rt, NULL, NULL, NULL, &P.surf, NULL) < 0) return;
    sceGxmSetViewport(g_gfx.ctx, POST_W * 0.5f, POST_W * 0.5f, POST_H * 0.5f, -POST_H * 0.5f, 0.0f, 1.0f);
    gfx_state_reset();
    screen(P.prog, &t);
    sceGxmEndScene(g_gfx.ctx, NULL, NULL);
}

void gfx_post_mix(void) {
    screen(P.mix, &P.tex);
    gfx_state_reset();
}
