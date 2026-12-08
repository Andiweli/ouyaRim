/* Debug text overlay: embedded 5x7 bitmap font (adapted from the user's vita-pbr-demo), one RGBA8
 * atlas in CDRAM, glyph quads written into the per-frame ring and drawn in a single call at end_frame. */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "gfx_internal.h"

#define ATLAS_W 128
#define ATLAS_H 64
#define CELL_W 6
#define CELL_H 8
#define GLYPH_W 5
#define GLYPH_H 7
#define TEXT_SCALE 2
#define MAX_TEXT_QUADS 1536

typedef struct TextVertex {
    float x, y, u, v;
    u32 color;
} TextVertex;

typedef struct Glyph {
    char c;
    const char *rows[GLYPH_H];
} Glyph;

static const Glyph k_glyphs[] = {
    { '0', { ".###.", "#...#", "#..##", "#.#.#", "##..#", "#...#", ".###." } },
    { '1', { "..#..", ".##..", "..#..", "..#..", "..#..", "..#..", ".###." } },
    { '2', { ".###.", "#...#", "....#", "...#.", "..#..", ".#...", "#####" } },
    { '3', { "####.", "....#", "....#", ".###.", "....#", "....#", "####." } },
    { '4', { "...#.", "..##.", ".#.#.", "#..#.", "#####", "...#.", "...#." } },
    { '5', { "#####", "#....", "####.", "....#", "....#", "#...#", ".###." } },
    { '6', { "..##.", ".#...", "#....", "####.", "#...#", "#...#", ".###." } },
    { '7', { "#####", "....#", "...#.", "..#..", ".#...", ".#...", ".#..." } },
    { '8', { ".###.", "#...#", "#...#", ".###.", "#...#", "#...#", ".###." } },
    { '9', { ".###.", "#...#", "#...#", ".####", "....#", "...#.", ".##.." } },
    { 'A', { ".###.", "#...#", "#...#", "#####", "#...#", "#...#", "#...#" } },
    { 'B', { "####.", "#...#", "#...#", "####.", "#...#", "#...#", "####." } },
    { 'C', { ".###.", "#...#", "#....", "#....", "#....", "#...#", ".###." } },
    { 'D', { "###..", "#..#.", "#...#", "#...#", "#...#", "#..#.", "###.." } },
    { 'E', { "#####", "#....", "#....", "####.", "#....", "#....", "#####" } },
    { 'F', { "#####", "#....", "#....", "####.", "#....", "#....", "#...." } },
    { 'G', { ".###.", "#...#", "#....", "#.###", "#...#", "#...#", ".####" } },
    { 'H', { "#...#", "#...#", "#...#", "#####", "#...#", "#...#", "#...#" } },
    { 'I', { ".###.", "..#..", "..#..", "..#..", "..#..", "..#..", ".###." } },
    { 'J', { "..###", "...#.", "...#.", "...#.", "...#.", "#..#.", ".##.." } },
    { 'K', { "#...#", "#..#.", "#.#..", "##...", "#.#..", "#..#.", "#...#" } },
    { 'L', { "#....", "#....", "#....", "#....", "#....", "#....", "#####" } },
    { 'M', { "#...#", "##.##", "#.#.#", "#.#.#", "#...#", "#...#", "#...#" } },
    { 'N', { "#...#", "#...#", "##..#", "#.#.#", "#..##", "#...#", "#...#" } },
    { 'O', { ".###.", "#...#", "#...#", "#...#", "#...#", "#...#", ".###." } },
    { 'P', { "####.", "#...#", "#...#", "####.", "#....", "#....", "#...." } },
    { 'Q', { ".###.", "#...#", "#...#", "#...#", "#.#.#", "#..#.", ".##.#" } },
    { 'R', { "####.", "#...#", "#...#", "####.", "#.#..", "#..#.", "#...#" } },
    { 'S', { ".####", "#....", "#....", ".###.", "....#", "....#", "####." } },
    { 'T', { "#####", "..#..", "..#..", "..#..", "..#..", "..#..", "..#.." } },
    { 'U', { "#...#", "#...#", "#...#", "#...#", "#...#", "#...#", ".###." } },
    { 'V', { "#...#", "#...#", "#...#", "#...#", "#...#", ".#.#.", "..#.." } },
    { 'W', { "#...#", "#...#", "#...#", "#.#.#", "#.#.#", "#.#.#", ".#.#." } },
    { 'X', { "#...#", "#...#", ".#.#.", "..#..", ".#.#.", "#...#", "#...#" } },
    { 'Y', { "#...#", "#...#", ".#.#.", "..#..", "..#..", "..#..", "..#.." } },
    { 'Z', { "#####", "....#", "...#.", "..#..", ".#...", "#....", "#####" } },
    { '.', { ".....", ".....", ".....", ".....", ".....", ".##..", ".##.." } },
    { ',', { ".....", ".....", ".....", ".....", ".##..", "..#..", ".#..." } },
    { ':', { ".....", ".##..", ".##..", ".....", ".##..", ".##..", "....." } },
    { '/', { "....#", "....#", "...#.", "..#..", ".#...", "#....", "#...." } },
    { '-', { ".....", ".....", ".....", ".###.", ".....", ".....", "....." } },
    { '+', { ".....", "..#..", "..#..", "#####", "..#..", "..#..", "....." } },
    { '%', { "##..#", "##..#", "...#.", "..#..", ".#...", "#..##", "#..##" } },
    { '(', { "...#.", "..#..", ".#...", ".#...", ".#...", "..#..", "...#." } },
    { ')', { ".#...", "..#..", "...#.", "...#.", "...#.", "..#..", ".#..." } },
    { '[', { ".###.", ".#...", ".#...", ".#...", ".#...", ".#...", ".###." } },
    { ']', { ".###.", "...#.", "...#.", "...#.", "...#.", "...#.", ".###." } },
    { '<', { "...#.", "..#..", ".#...", "#....", ".#...", "..#..", "...#." } },
    { '>', { ".#...", "..#..", "...#.", "....#", "...#.", "..#..", ".#..." } },
    { '=', { ".....", ".....", "#####", ".....", "#####", ".....", "....." } },
    { '!', { "..#..", "..#..", "..#..", "..#..", "..#..", ".....", "..#.." } },
    { '?', { ".###.", "#...#", "....#", "...#.", "..#..", ".....", "..#.." } },
    { '\'', { "..#..", "..#..", ".#...", ".....", ".....", ".....", "....." } },
    { '"', { ".#.#.", ".#.#.", ".....", ".....", ".....", ".....", "....." } },
    { '_', { ".....", ".....", ".....", ".....", ".....", ".....", "#####" } },
    { '|', { "..#..", "..#..", "..#..", "..#..", "..#..", "..#..", "..#.." } },
    { '*', { ".....", "..#..", "#.#.#", ".###.", "#.#.#", "..#..", "....." } },
    { '#', { ".#.#.", ".#.#.", "#####", ".#.#.", "#####", ".#.#.", ".#.#." } },
    { '^', { "..#..", ".#.#.", "#...#", ".....", ".....", ".....", "....." } },
    { '`', { ".....", "..#..", ".#.#.", ".#.#.", "#...#", "#####", "....." } },   /* triangle */
    { '{', { ".....", "#####", "#...#", "#...#", "#...#", "#####", "....." } },   /* square   */
    { '}', { ".....", ".###.", "#...#", "#...#", "#...#", ".###.", "....." } },   /* circle   */
    { '~', { ".....", "#...#", ".#.#.", "..#..", ".#.#.", "#...#", "....." } },   /* cross    */
    { '@', { "..#..", ".###.", "#.#.#", "..#..", "..#..", "..#..", "....." } },   /* d-pad up   */
    { '&', { ".....", "..#..", "..#..", "..#..", "#.#.#", ".###.", "..#.." } },   /* d-pad down */
    { '$', { ".....", "..#..", ".#...", "#####", ".#...", "..#..", "....." } },   /* d-pad left */
    { ';', { ".....", "..#..", "...#.", "#####", "...#.", "..#..", "....." } },   /* d-pad right */
};

static OskGpuTexture s_font;
static GfxMem s_atlas_mem, s_idx_mem;
static TextVertex *s_verts;
static u32 s_quads;

static int glyph_index(char c) {
    if (c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A');
    if ((unsigned char)c < 32 || (unsigned char)c > 127) return 0;
    return c - 32;
}

int gfx_text_init(void) {
    static u8 bits[96][GLYPH_H];
    memset(bits, 0, sizeof bits);
    for (unsigned g = 0; g < OSK_ARRAY_COUNT(k_glyphs); g++) {
        int idx = glyph_index(k_glyphs[g].c);
        for (int y = 0; y < GLYPH_H; y++)
            for (int x = 0; x < GLYPH_W; x++)
                if (k_glyphs[g].rows[y][x] == '#') bits[idx][y] |= (u8)(1u << x);
    }
    if (gfx_mem_alloc(ATLAS_W * ATLAS_H * 4, 256, GFX_POOL_CDRAM, &s_atlas_mem) < 0) return -1;
    u32 *atlas = (u32 *)s_atlas_mem.ptr;
    for (int i = 0; i < 96; i++) {
        int cx = (i % 16) * CELL_W, cy = (i / 16) * CELL_H;
        for (int y = 0; y < CELL_H; y++)
            for (int x = 0; x < CELL_W; x++) {
                int lit = (i == 95) ? 1 : ((y < GLYPH_H && x < GLYPH_W) && (bits[i][y] & (1u << x)));
                atlas[(cy + y) * ATLAS_W + cx + x] = lit ? 0xFFFFFFFFu : 0x00FFFFFFu;
            }
    }
    for (int y = 6 * CELL_H; y < ATLAS_H; y++)
        for (int x = 0; x < ATLAS_W; x++) atlas[y * ATLAS_W + x] = 0;
    s_font = gfx_texture_create_raw(atlas, SCE_GXM_TEXTURE_FORMAT_U8U8U8U8_ABGR, ATLAS_W, ATLAS_H, 1, 0);
    if (!s_font) return -1;
    {
        /* point sampling for crisp glyphs: patch the descriptor through the handle */
        SceGxmTexture *t = (SceGxmTexture *)gfx_texture_get(s_font);
        sceGxmTextureSetMinFilter(t, SCE_GXM_TEXTURE_FILTER_POINT);
        sceGxmTextureSetMagFilter(t, SCE_GXM_TEXTURE_FILTER_POINT);
        sceGxmTextureSetUAddrMode(t, SCE_GXM_TEXTURE_ADDR_CLAMP);
        sceGxmTextureSetVAddrMode(t, SCE_GXM_TEXTURE_ADDR_CLAMP);
    }
    if (gfx_mem_alloc(MAX_TEXT_QUADS * 6 * 2, 16, GFX_POOL_CDRAM, &s_idx_mem) < 0) return -1;
    u16 *ib = (u16 *)s_idx_mem.ptr;
    for (u32 q = 0; q < MAX_TEXT_QUADS; q++) {
        u16 b = (u16)(q * 4);
        u16 *o = ib + q * 6;
        o[0] = b; o[1] = (u16)(b + 1); o[2] = (u16)(b + 2);
        o[3] = (u16)(b + 2); o[4] = (u16)(b + 1); o[5] = (u16)(b + 3);
    }
    /* clear triangle: 3 x f32[2] covering the screen + u16 indices at byte 24; T-D1: 3 zero indices at byte 32 */
    GfxMem cm;
    if (gfx_mem_alloc(48, 16, GFX_POOL_CDRAM, &cm) < 0) return -1;
    float *cv = (float *)cm.ptr;
    cv[0] = -1.0f; cv[1] = -1.0f; cv[2] = 3.0f; cv[3] = -1.0f; cv[4] = -1.0f; cv[5] = 3.0f;
    u16 *ci = (u16 *)cm.ptr + 12;
    ci[0] = 0; ci[1] = 1; ci[2] = 2;
    u16 *zi = (u16 *)cm.ptr + 16;
    zi[0] = zi[1] = zi[2] = 0;
    g_gfx.clear_tri = cm.ptr;
    g_gfx.zero_idx = zi;
    return 0;
}

void gfx_text_begin_frame(void) {
    s_verts = NULL;
    s_quads = 0;
}

static void emit_quad(float x, float y, float w, float h, float u0, float v0, float u1, float v1, u32 color) {
    if (!s_verts) {
        s_verts = (TextVertex *)gfx_frame_alloc(MAX_TEXT_QUADS * 4 * sizeof(TextVertex), 16);
        if (!s_verts) return;
    }
    if (s_quads >= MAX_TEXT_QUADS) return;
    TextVertex *v = s_verts + s_quads * 4;
    v[0] = (TextVertex){x, y, u0, v0, color};
    v[1] = (TextVertex){x + w, y, u1, v0, color};
    v[2] = (TextVertex){x, y + h, u0, v1, color};
    v[3] = (TextVertex){x + w, y + h, u1, v1, color};
    s_quads++;
}

void osk_gfx_debug_text(int x, int y, u32 rgba, const char *fmt, ...) {
    if (!g_gfx.in_scene) return;
    char buf[256];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    const float adv = CELL_W * TEXT_SCALE, gw = CELL_W * TEXT_SCALE, gh = CELL_H * TEXT_SCALE;
    float px = (float)x, py = (float)y;
    /* translucent backing box per line for legibility */
    int len = (int)strlen(buf);
    if (len) {
        const float u = (15 * CELL_W + 1.0f) / ATLAS_W, v = (5 * CELL_H + 1.0f) / ATLAS_H; /* solid cell 95 */
        emit_quad(px - 2, py - 2, len * adv + 4, gh + 2, u, v, u, v, 0x80000000u);
    }
    for (const char *s = buf; *s; s++) {
        if (*s == '\n') { px = (float)x; py += gh + 2; continue; }
        int g = glyph_index(*s);
        if (g) {
            float u0 = (float)((g % 16) * CELL_W) / ATLAS_W, v0 = (float)((g / 16) * CELL_H) / ATLAS_H;
            emit_quad(px, py, gw, gh, u0, v0, u0 + (float)CELL_W / ATLAS_W, v0 + (float)CELL_H / ATLAS_H, rgba);
        }
        px += adv;
    }
}

void osk_gfx_rect(int x, int y, int w, int h, u32 rgba) {
    if (!g_gfx.in_scene || w <= 0 || h <= 0) return;
    const float u = (15 * CELL_W + 1.0f) / ATLAS_W, v = (5 * CELL_H + 1.0f) / ATLAS_H; /* solid cell 95 */
    emit_quad((float)x, (float)y, (float)w, (float)h, u, v, u, v, rgba);
}

void gfx_text_flush(void) {
    if (!s_quads || !s_verts) return;
    GfxProgram *p = gfx_program(g_gfx.prog_text);
    gfx_set_program(g_gfx.prog_text);
    g_gfx.cur_state = -1;
    sceGxmSetCullMode(g_gfx.ctx, SCE_GXM_CULL_NONE);
    sceGxmSetFrontDepthFunc(g_gfx.ctx, SCE_GXM_DEPTH_FUNC_ALWAYS);
    sceGxmSetFrontDepthWriteEnable(g_gfx.ctx, SCE_GXM_DEPTH_WRITE_DISABLED);
    if (p->sampler_font >= 0) sceGxmSetFragmentTexture(g_gfx.ctx, (unsigned)p->sampler_font, gfx_texture_get(s_font));
    g_gfx.cur_tex[p->sampler_font >= 0 ? p->sampler_font : 0] = NULL;
    void *vb;
    sceGxmReserveVertexDefaultUniformBuffer(g_gfx.ctx, &vb);
    float screen[4] = {2.0f / GFX_W, -2.0f / GFX_H, -1.0f, 1.0f};
    gfx_uniform_write(vb, &p->vu[GFX_UV_SCREEN], screen, 4);
    sceGxmSetVertexStream(g_gfx.ctx, 0, s_verts);
    sceGxmDraw(g_gfx.ctx, GFX_TRIS, SCE_GXM_INDEX_FORMAT_U16, s_idx_mem.ptr, s_quads * 6);
    s_quads = 0;
}
