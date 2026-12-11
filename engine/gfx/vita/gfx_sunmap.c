/* T-SUNMAP: the sun's shadows. What stands around the player is drawn from the sun's side into a depth picture, a share
 * of it per frame (OskSunMapFrame); once it is whole the vertex programs that light with the sun look their vertex up in
 * it (inc_common.cg osk_sun_vis), so a shadow costs no fragment work. Two pictures: one in use, one being drawn. */
#include <math.h>
#include <string.h>

#include "gfx_internal.h"
#include "shaders/shader_abi.h"

#define SM_SIZE 512u
#define SM_BIAS 20.0f  /* world units a surface may lie behind what the picture shows and still be lit */
#define SM_SOFT 24.0f  /* ... and then this far until it is fully shaded */
#define SM_FADE0 0.50f /* shares of the half width, along the view: the shadows fade out between them */
#define SM_FADE1 0.66f

static struct {
    int state; /* 0 not made, 1 ready, -1 no memory */
    SceGxmRenderTarget *rt;
    SceGxmColorSurface none;
    struct {
        GfxMem mem;
        SceGxmDepthStencilSurface depth;
        SceGxmTexture tex;
        f32 rows[3][4], half;
    } pic[2];
    GfxMem lit_mem;
    SceGxmTexture lit;      /* nothing in the way anywhere */
    u32 front, valid;
    u32 drawing, serial;    /* a picture is under way; the last share drawn */
    u32 done_frame;         /* the frame that finished the back picture, 0 = none waits */
    OskSunMapFrame next;
    u32 has_next;
    u32 draws, shares;
} M;

static void tex_init(SceGxmTexture *t, const void *px, u32 w, u32 h) {
    sceGxmTextureInitLinear(t, px, SCE_GXM_TEXTURE_FORMAT_U16_RRRR, w, h, 1);
    sceGxmTextureSetMinFilter(t, SCE_GXM_TEXTURE_FILTER_POINT);
    sceGxmTextureSetMagFilter(t, SCE_GXM_TEXTURE_FILTER_POINT);
    sceGxmTextureSetUAddrMode(t, SCE_GXM_TEXTURE_ADDR_CLAMP);
    sceGxmTextureSetVAddrMode(t, SCE_GXM_TEXTURE_ADDR_CLAMP);
}

static int make(void) {
    if (M.state) return M.state > 0;
    M.state = -1;
    SceGxmRenderTargetParams rp;
    memset(&rp, 0, sizeof rp);
    rp.width = rp.height = SM_SIZE;
    rp.scenesPerFrame = 1;
    rp.multisampleMode = SCE_GXM_MULTISAMPLE_NONE;
    rp.driverMemBlock = -1;
    if (sceGxmCreateRenderTarget(&rp, &M.rt) < 0) return 0;
    sceGxmColorSurfaceInitDisabled(&M.none);
    for (u32 i = 0; i < 2; i++) {
        if (gfx_mem_alloc(SM_SIZE * SM_SIZE * 2u, 256, GFX_POOL_CDRAM, &M.pic[i].mem)) {
            GFX_LOGI("sun map: no memory for the shadows");
            return 0;
        }
        sceGxmDepthStencilSurfaceInit(&M.pic[i].depth, SCE_GXM_DEPTH_STENCIL_FORMAT_D16, SCE_GXM_DEPTH_STENCIL_SURFACE_LINEAR,
                                      SM_SIZE, M.pic[i].mem.ptr, NULL);
        sceGxmDepthStencilSurfaceSetBackgroundDepth(&M.pic[i].depth, 1.0f);
        sceGxmDepthStencilSurfaceSetForceStoreMode(&M.pic[i].depth, SCE_GXM_DEPTH_STENCIL_FORCE_STORE_ENABLED);
        tex_init(&M.pic[i].tex, M.pic[i].mem.ptr, SM_SIZE, SM_SIZE);
    }
    M.state = 1;
    GFX_LOGI("sun map: 2 x %u x %u", SM_SIZE, SM_SIZE);
    return 1;
}

void osk_gfx_sun_map(const OskSunMapFrame *f) {
    if (!f || !f->serial || f->serial == M.serial || (M.has_next && M.next.serial == f->serial)) return;
    M.next = *f;
    M.has_next = 1;
}

static void draw_list(const OskSunMapFrame *f) {
    static const f32 k_id[12] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
    SceGxmContext *ctx = g_gfx.ctx;
    sceGxmSetCullMode(ctx, SCE_GXM_CULL_NONE);
    sceGxmSetFrontDepthFunc(ctx, SCE_GXM_DEPTH_FUNC_LESS_EQUAL);
    sceGxmSetFrontDepthWriteEnable(ctx, SCE_GXM_DEPTH_WRITE_ENABLED);
    sceGxmSetFrontDepthBias(ctx, 0, 0);
    int cur = -1, frag = 1;
    for (u32 pass = 0; pass < 2; pass++) /* the shapes without holes first */
        for (u32 i = 0; i < f->draws.count; i++) {
            const OskDrawItem *it = &f->draws.items[i];
            if ((it->pass == OSK_PASS_ALPHA_TEST) != pass) continue;
            const GfxMeshObj *m = gfx_mesh_get(it->mesh);
            if (!m || it->submesh >= m->sub_count) continue;
            const GfxSubDraw *d = &m->subs[it->submesh];
            if (!d->vb || !d->ib || !d->index_count || d->program < 0) continue;
            const int cut = pass && d->mat_ub && m->layout != GFX_VL_TERRAIN;
            if (m->layout == GFX_VL_SKINNED) continue;
            const int prog = cut ? gfx_program_get("sunmap_v", "sunmap_f", m->layout, GFX_BLEND_DEPTH_ONLY)
                                 : gfx_program_get("sunmap_solid_v", "sunmap_solid_f", m->layout, GFX_BLEND_DEPTH_ONLY);
            if (prog < 0) continue;
            if (prog != cur) {
                gfx_set_program(prog);
                if (cut != frag) sceGxmSetFrontFragmentProgramEnable(ctx, cut ? SCE_GXM_FRAGMENT_PROGRAM_ENABLED : SCE_GXM_FRAGMENT_PROGRAM_DISABLED);
                cur = prog;
                frag = cut;
            }
            const GfxProgram *p = gfx_program(prog);
            const SceGxmProgramParameter *u = sceGxmProgramFindParameterByName(p->vgxp, "uCast");
            void *vb = NULL;
            if (!u || sceGxmReserveVertexDefaultUniformBuffer(ctx, &vb) < 0 || !vb) continue;
            const f32 *W = it->world ? it->world : k_id, *S = m->pos_scale, *B = m->has_model_bias ? m->model_bias : m->pos_bias;
            f32 o[12];
            for (int r = 0; r < 3; r++) {
                const f32 *k = f->rows[r];
                f32 t = k[3] + k[0] * W[3] + k[1] * W[7] + k[2] * W[11];
                for (int c = 0; c < 3; c++) {
                    const f32 a = k[0] * W[c] + k[1] * W[4 + c] + k[2] * W[8 + c];
                    o[r * 4 + c] = a * S[c];
                    t += a * B[c];
                }
                o[r * 4 + 3] = t;
            }
            memcpy((f32 *)vb + sceGxmProgramParameterGetResourceIndex(u), o, sizeof o);
            if (cut) {
                sceGxmSetVertexUniformBuffer(ctx, OSK_UB_MATERIAL, d->mat_ub);
                sceGxmSetFragmentUniformBuffer(ctx, OSK_UB_MATERIAL, d->mat_ub);
                const SceGxmTexture *t = gfx_texture_get(d->diffuse);
                if (t) sceGxmSetFragmentTexture(ctx, 0, t);
            }
            sceGxmSetVertexStream(ctx, 0, d->vb);
            sceGxmDraw(ctx, GFX_TRIS, SCE_GXM_INDEX_FORMAT_U16, d->ib, d->index_count);
            M.draws++;
        }
    if (!frag) sceGxmSetFrontFragmentProgramEnable(ctx, SCE_GXM_FRAGMENT_PROGRAM_ENABLED);
}

/* osk_gfx_begin_frame, before the screen's own scene */
void gfx_sunmap_render(void) {
    if (M.done_frame && osk_gfx_completed_frame() >= M.done_frame) {
        M.front ^= 1u;
        M.valid = 1;
        M.done_frame = 0;
    }
    if (!M.has_next) return;
    M.has_next = 0;
    const OskSunMapFrame *f = &M.next;
    const u32 follows = f->serial == M.serial + 1u;
    M.serial = f->serial;
    if (f->begin) {
        M.drawing = 1;
        M.draws = M.shares = 0;
        if (f->fresh) M.valid = M.done_frame = 0;
    }
    else if (!follows) M.drawing = 0; /* a share was lost */
    if (!M.drawing || M.done_frame || !make()) { M.drawing = 0; return; }
    const u32 b = M.front ^ 1u;
    if (f->begin) {
        memcpy(M.pic[b].rows, f->rows, sizeof f->rows);
        M.pic[b].half = f->half;
    }
    sceGxmDepthStencilSurfaceSetForceLoadMode(&M.pic[b].depth, f->begin ? SCE_GXM_DEPTH_STENCIL_FORCE_LOAD_DISABLED
                                                                        : SCE_GXM_DEPTH_STENCIL_FORCE_LOAD_ENABLED);
    if (sceGxmBeginScene(g_gfx.ctx, 0, M.rt, NULL, NULL, NULL, &M.none, &M.pic[b].depth) < 0) { M.drawing = 0; return; }
    const f32 h = (f32)SM_SIZE * 0.5f;
    sceGxmSetViewport(g_gfx.ctx, h, h, h, -h, 0.0f, 1.0f);
    gfx_state_reset();
    draw_list(f);
    sceGxmEndScene(g_gfx.ctx, NULL, NULL);
    M.shares++;
    if (f->end) {
        M.drawing = 0;
        M.done_frame = g_gfx.frame;
        if (!M.valid) GFX_LOGI("sun map: drawn, %u draws in %u shares", M.draws, M.shares);
    }
}

/* At the start of a submit: the rows OSK_F_SUNMAP of the frame block, and the picture. */
void gfx_sunmap_frame(f32 rows[4][4], const OskFrameView *v) {
    memset(rows, 0, 16 * sizeof(f32));
    const SceGxmTexture *t = &M.lit;
    if (!M.lit_mem.ptr) {
        if (gfx_mem_alloc(8 * 8 * 2, 256, GFX_POOL_MAIN, &M.lit_mem)) return;
        memset(M.lit_mem.ptr, 0xff, 8 * 8 * 2);
        tex_init(&M.lit, M.lit_mem.ptr, 8, 8);
    }
    rows[3][3] = 1.0f; /* lit */
    if (M.valid && v->sun_map && v->proj[0] > 1e-6f && v->proj[5] > 1e-6f) {
        const f32 (*k)[4] = M.pic[M.front].rows;
        const f32 range = sqrtf(k[2][0] * k[2][0] + k[2][1] * k[2][1] + k[2][2] * k[2][2]); /* depth per world unit */
        const f32 *R = v->view, *U = v->view + 4, *Z = v->view + 8, *c = v->cam_pos;
        for (int r = 0; r < 3; r++) {
            const f32 *q = k[r];
            rows[r][0] = (q[0] * R[0] + q[1] * R[1] + q[2] * R[2]) / v->proj[0];
            rows[r][1] = (q[0] * U[0] + q[1] * U[1] + q[2] * U[2]) / v->proj[5];
            rows[r][2] = -(q[0] * Z[0] + q[1] * Z[1] + q[2] * Z[2]);
            rows[r][3] = q[3] + q[0] * c[0] + q[1] * c[1] + q[2] * c[2];
        }
        for (int i = 0; i < 4; i++) rows[0][i] *= 0.5f, rows[1][i] *= -0.5f;
        rows[0][3] += 0.5f;
        rows[1][3] += 0.5f;
        rows[2][3] -= (SM_BIAS + SM_SOFT) * range;
        rows[3][1] = 1.0f / (SM_SOFT * range);
        rows[3][2] = 1.0f / ((SM_FADE1 - SM_FADE0) * M.pic[M.front].half);
        rows[3][3] = -SM_FADE0 / (SM_FADE1 - SM_FADE0);
        for (int i = 0; i < 4; i++) rows[2][i] *= rows[3][1];
        /* for float4(clip x, y, z, w): the 1 is (z + a w) / b (proj: z = a view.z + b, w = -view.z) */
        for (int r = 0; r < 3; r++) {
            const f32 one = rows[r][3] / v->proj[11], w = rows[r][2];
            rows[r][2] = one;
            rows[r][3] = w + one * v->proj[10];
        }
        t = &M.pic[M.front].tex;
    }
    sceGxmSetVertexTexture(g_gfx.ctx, 0, t);
}

