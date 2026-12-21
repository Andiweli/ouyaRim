/* Bench hooks (see gfx/gfx_bench.h). */
#include <stdlib.h>
#include <string.h>

#include <psp2/io/fcntl.h>

#include "gfx/gfx_bench.h"
#include "gfx_internal.h"

void gfx_bench_set_flags(u32 flags) { g_gfx.cfg.flags = flags; }
u32 gfx_bench_flags(void) { return g_gfx.cfg.flags; }

void *gfx_bench_gpu_alloc(u32 size, u32 align) {
    GfxMem m;
    return gfx_mem_alloc(size, align, GFX_POOL_CDRAM, &m) < 0 ? NULL : m.ptr;
}

OskGpuMesh gfx_bench_mesh(const void *vb, const u16 *ib, u32 index_count, int layout, const char *vs, const char *fs,
                          OskGpuTexture diffuse, const float *dequant) {
    int prog = gfx_program_get(vs, fs, layout, GFX_BLEND_NONE);
    if (prog < 0) return 0;
    OskGpuMesh h = gfx_mesh_create_raw(vb, ib, index_count, layout, prog, diffuse, 0, 0.0f);
    GfxMeshObj *m = gfx_mesh_get(h);
    if (m && dequant) {
        memcpy(m->pos_scale, dequant, 3 * sizeof(float));
        memcpy(m->pos_bias, dequant + 3, 3 * sizeof(float));
    }
    return h;
}

static SceGxmRenderTarget *s_off_rt;
static SceGxmColorSurface s_off_surf;

void gfx_bench_offscreen_scenes(int count) {
    if (g_gfx.in_scene || count <= 0) return;
    if (!s_off_rt) {
        SceGxmRenderTargetParams rp;
        memset(&rp, 0, sizeof rp);
        rp.width = 256;
        rp.height = 256;
        rp.scenesPerFrame = 1;
        rp.multisampleMode = SCE_GXM_MULTISAMPLE_NONE;
        rp.driverMemBlock = -1;
        if (sceGxmCreateRenderTarget(&rp, &s_off_rt) < 0) { s_off_rt = NULL; return; }
        void *mem = gfx_bench_gpu_alloc(256 * 256 * 4, 256);
        sceGxmColorSurfaceInit(&s_off_surf, SCE_GXM_COLOR_FORMAT_A8B8G8R8, SCE_GXM_COLOR_SURFACE_LINEAR,
                               SCE_GXM_COLOR_SURFACE_SCALE_NONE, SCE_GXM_OUTPUT_REGISTER_SIZE_32BIT, 256, 256, 256, mem);
    }
    for (int i = 0; i < count; i++) {
        sceGxmBeginScene(g_gfx.ctx, 0, s_off_rt, NULL, NULL, NULL, &s_off_surf, NULL);
        sceGxmSetViewport(g_gfx.ctx, 128.0f, 128.0f, 128.0f, -128.0f, 0.0f, 1.0f);
        gfx_state_reset();
        gfx_clear_screen();
        sceGxmEndScene(g_gfx.ctx, NULL, NULL);
    }
}

int gfx_bench_screenshot(const char *path) {
    osk_gfx_rt_sync();
    u32 last = g_gfx.frame - 1;
    osk_gfx_wait_frame(last);
    const u8 *src = (const u8 *)g_gfx.disp_mem[g_gfx.front].ptr;
    SceUID fd = sceIoOpen(path, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0666);
    if (fd < 0) return -1;
    const u32 w = g_gfx.disp_w[g_gfx.front], h = g_gfx.disp_h[g_gfx.front], row = w * 4, img = row * h; /* T-M3 size */
    const u32 stride = g_gfx.disp_stride[g_gfx.front];
    u8 hdr[54];
    memset(hdr, 0, sizeof hdr);
    hdr[0] = 'B'; hdr[1] = 'M';
    u32 fsize = 54 + img, off = 54, dib = 40, planes_bpp = 1 | (32u << 16);
    memcpy(hdr + 2, &fsize, 4);
    memcpy(hdr + 10, &off, 4);
    memcpy(hdr + 14, &dib, 4);
    memcpy(hdr + 18, &w, 4);
    memcpy(hdr + 22, &h, 4);
    memcpy(hdr + 26, &planes_bpp, 4);
    memcpy(hdr + 34, &img, 4);
    sceIoWrite(fd, hdr, sizeof hdr);
    /* in blocks of rows, each copied out of the frame buffer at once: a byte at a time out of it and a write a row took
     * about 4 s a picture, and the main-quest run's pictures (one each 90 s) froze the game that long each time */
    enum { ROWS = 32 };
    static u32 line[GFX_W];
    u8 *blk = (u8 *)malloc((size_t)row * ROWS);
    for (u32 y = 0; y < h;) {
        const u32 n = blk ? (h - y < ROWS ? h - y : ROWS) : 1;
        u8 *dst = blk ? blk : (u8 *)line;
        for (u32 k = 0; k < n; k++) {
            u32 *d = (u32 *)(dst + (size_t)k * row);
            memcpy(d, src + (size_t)(h - 1 - (y + k)) * stride * 4, row);
            for (u32 x = 0; x < w; x++) { /* RGBA -> BGRA, opaque */
                const u32 p = d[x];
                d[x] = (p & 0x0000ff00u) | ((p & 0xffu) << 16) | ((p >> 16) & 0xffu) | 0xff000000u;
            }
        }
        sceIoWrite(fd, dst, row * n);
        y += n;
    }
    free(blk);
    sceIoClose(fd);
    return 0;
}
