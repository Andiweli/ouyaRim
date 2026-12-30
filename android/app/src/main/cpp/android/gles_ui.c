/* Text, HUD and menu quads (port of vita/gfx_text.c), overlays and the blurred menu backdrop. Coordinates: 960 x 544. */
#include "core/profile.h"
#include "gfx/gfx_texlayout.h"
#include "gles.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>

#define ATLAS_W 128
#define ATLAS_H 64
#define CELL_W 6
#define CELL_H 8
#define GLYPH_W 5
#define GLYPH_H 7
#define MAX_Q 3072 /* (the journal with a long entry and a full list takes some 2100) */
#define MAX_IMG 96

typedef struct TV { f32 x, y, u, v; u32 color, add; } TV;
typedef struct Glyph { char c; const char *rows[GLYPH_H]; } Glyph;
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

static OskGpuTexture s_img[MAX_IMG]; /* 0 = the font */
static u32 s_nimg = 1;
static TV s_v[MAX_Q * 4];
static u8 s_qi[MAX_Q];
static u32 s_q;
static GLuint s_vb, s_ib;
static const f32 k_su = (15 * CELL_W + 1.f) / ATLAS_W, k_sv = (5 * CELL_H + 1.f) / ATLAS_H; /* a solid texel */

static int glyph_index(char c) {
    if (c >= 'a' && c <= 'z') c = (char)(c - 32);
    return (u8)c < 32 || (u8)c > 127 ? 0 : c - 32;
}

int gl_ui_init(void) {
    static u32 a[ATLAS_W * ATLAS_H];
    for (u32 g = 0; g < OSK_ARRAY_COUNT(k_glyphs); g++) {
        const int i = glyph_index(k_glyphs[g].c), cx = i % 16 * CELL_W, cy = i / 16 * CELL_H;
        for (int y = 0; y < GLYPH_H; y++)
            for (int x = 0; x < GLYPH_W; x++)
                if (k_glyphs[g].rows[y][x] == '#') a[(cy + y) * ATLAS_W + cx + x] = ~0u;
    }
    for (int y = 0; y < CELL_H; y++)
        for (int x = 0; x < CELL_W; x++) a[(5 * CELL_H + y) * ATLAS_W + 15 * CELL_W + x] = ~0u;
    s_img[0] = gl_tex_make(a, ATLAS_W, ATLAS_H, GL_RGBA, GL_UNSIGNED_BYTE, 0);
    static u16 ix[MAX_Q * 6];
    for (u32 q = 0; q < MAX_Q; q++) {
        static const u8 k[6] = {0, 1, 2, 2, 1, 3};
        for (u32 i = 0; i < 6; i++) ix[q * 6 + i] = (u16)(q * 4 + k[i]);
    }
    glGenBuffers(1, &s_vb);
    glGenBuffers(1, &s_ib);
    gl_ibo(s_ib);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof ix, ix, GL_STATIC_DRAW);
    return s_img[0] ? 0 : -1;
}
void gl_ui_begin(void) { s_q = 0; }

static void ui_state(void) {
    gl_use(gl_prog(K_UI));
    gl_attribs(g_gl.prog->attribs);
    gl_vbo(s_vb);
    gl_ibo(s_ib);
    gl_blend(BL_ALPHA);
    gl_depth(0, 0);
    gl_cull(0);
    gl_poly_offset(0);
}
static void ui_send(const TV *v, u32 quads) {
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(quads * 4 * sizeof *v), v, GL_STREAM_DRAW);
    glVertexAttribPointer(A_POS, 2, GL_FLOAT, GL_FALSE, sizeof *v, (void *)0);
    glVertexAttribPointer(A_UV, 2, GL_FLOAT, GL_FALSE, sizeof *v, (void *)8);
    glVertexAttribPointer(A_COL, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof *v, (void *)16);
    glVertexAttribPointer(A_NRM, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof *v, (void *)20);
}
static void ui_draw(u32 first, u32 quads, OskGpuTexture t) {
    gl_bind_tex(0, t, g_gl.white_h, 3);
    glDrawElements(GL_TRIANGLES, (GLsizei)quads * 6, GL_UNSIGNED_SHORT, (void *)(uintptr_t)(first * 12));
    gl_count_draw(quads * 2);
}

void gl_ui_flush(void) {
    if (!s_q) return;
    ui_state();
    ui_send(s_v, s_q);
    for (u32 a = 0; a < s_q;) {
        u32 b = a + 1;
        while (b < s_q && s_qi[b] == s_qi[a]) b++;
        ui_draw(a, b - a, s_img[s_qi[a]]);
        a = b;
    }
    s_q = 0;
}

static u32 rgba8(const f32 c[4]) {
    u32 o = 0;
    for (int i = 0; i < 4; i++) {
        const f32 x = c[i] < 0.f ? 0.f : c[i] > 1.f ? 1.f : c[i];
        o |= (u32)(x * 255.f + .5f) << (8 * i);
    }
    return o;
}
static void full_quad(OskGpuTexture t, u32 c, int solid) {
    TV v[4];
    for (u32 i = 0; i < 4; i++) {
        const f32 x = i & 1, y = i >> 1;
        v[i] = (TV){x * UI_W, y * UI_H, solid ? k_su : x, solid ? k_sv : y, c, 0};
    }
    ui_state();
    ui_send(v, 1);
    ui_draw(0, 1, t);
}
void gl_fill(const f32 c[4]) { full_quad(s_img[0], rgba8(c), 1); }

static TV *emit(int img, f32 x, f32 y, f32 w, f32 h, f32 u0, f32 v0, f32 u1, f32 v1, u32 c) {
    if (!g_gl.in_frame || s_q >= MAX_Q) return NULL;
    TV *v = s_v + s_q * 4;
    v[0] = (TV){x, y, u0, v0, c, 0};
    v[1] = (TV){x + w, y, u1, v0, c, 0};
    v[2] = (TV){x, y + h, u0, v1, c, 0};
    v[3] = (TV){x + w, y + h, u1, v1, c, 0};
    s_qi[s_q++] = (u8)img;
    return v;
}

void osk_gfx_debug_text(int x, int y, u32 rgba, const char *fmt, ...) {
    char b[256];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(b, sizeof b, fmt, ap);
    va_end(ap);
    const f32 gw = CELL_W * 2, gh = CELL_H * 2;
    f32 px = (f32)x, py = (f32)y;
    if (b[0]) emit(0, px - 2, py - 2, (f32)strlen(b) * gw + 4, gh + 2, k_su, k_sv, k_su, k_sv, 0x80000000u);
    for (const char *s = b; *s; s++) {
        if (*s == '\n') { px = (f32)x; py += gh + 2; continue; }
        const int g = glyph_index(*s);
        if (g) {
            const f32 u = (f32)(g % 16 * CELL_W) / ATLAS_W, v = (f32)(g / 16 * CELL_H) / ATLAS_H;
            emit(0, px, py, gw, gh, u, v, u + (f32)CELL_W / ATLAS_W, v + (f32)CELL_H / ATLAS_H, rgba);
        }
        px += gw;
    }
}
void osk_gfx_rect(int x, int y, int w, int h, u32 c) {
    if (w > 0 && h > 0) emit(0, (f32)x, (f32)y, (f32)w, (f32)h, k_su, k_sv, k_su, k_sv, c);
}

static int slot(void) {
    for (u32 i = 1; i < s_nimg; i++)
        if (!s_img[i]) return (int)i;
    return s_nimg < MAX_IMG ? (int)s_nimg : -1;
}
static int take(int i, OskGpuTexture t) {
    if (!t) return -1;
    s_img[i] = t;
    if ((u32)i == s_nimg) s_nimg++;
    return i;
}
static int ui_image(const void *px, u32 w, u32 h, int a8, int bilinear) {
    const int i = slot();
    if (!px || !w || !h || i < 0) return -1;
    if (!a8) return take(i, gl_tex_make(px, w, h, GL_RGBA, GL_UNSIGNED_BYTE, bilinear));
    u8 *t = (u8 *)malloc(w * h * 2); /* white * coverage */
    if (!t) return -1;
    for (u32 k = 0; k < w * h; k++) t[k * 2] = 255, t[k * 2 + 1] = ((const u8 *)px)[k];
    const OskGpuTexture x = gl_tex_make(t, w, h, GL_LUMINANCE_ALPHA, GL_UNSIGNED_BYTE, bilinear);
    free(t);
    return take(i, x);
}
static int ui_image_bc3(const void *blocks, u32 w, u32 h) {
    const int i = slot();
    if (!blocks || w < 4 || h < 4 || (w & (w - 1)) || (h & (h - 1)) || i < 0) return -1;
    const u32 n = w / 4 * (h / 4) * 16, total = (u32)sizeof(OskTextureHeader) + n + 64;
    void *ck;
    u8 *p = (u8 *)osk_gfx_gpu_api()->texture_alloc(NULL, total, &ck); /* the same path as a pak's swizzled texture */
    if (!p) return -1;
    OskTextureHeader *t = (OskTextureHeader *)p;
    memset(t, 0, sizeof *t);
    t->magic = OSK_TEXTURE_MAGIC;
    t->format = OSK_TEX_UBC3, t->layout = OSK_TEX_LAYOUT_SWIZZLED, t->mip_count = 1;
    t->width = (u16)w, t->height = (u16)h;
    t->data_offset = sizeof *t;
    memcpy(p + t->data_offset, blocks, n);
    const OskGpuTexture x = osk_gfx_gpu_api()->texture_create(NULL, ck, 0);
    if (!x) osk_gfx_gpu_api()->texture_alloc_cancel(NULL, ck);
    return take(i, x);
}
/* the letters of Chinese and Japanese: this GPU has no BC4, so coverage as ui_image has it */
static int ui_image_bc4(const void *blocks, u32 w, u32 h) {
    if (!blocks || w < 4 || h < 4 || (w & (w - 1)) || (h & (h - 1))) return -1;
    u8 *px = (u8 *)malloc(w * h);
    if (!px) return -1;
    for (u32 by = 0; by < h / 4; by++)
        for (u32 bx = 0; bx < w / 4; bx++) {
            const u8 *s = (const u8 *)blocks + gfx_tl_swizzle_index(bx, by, w / 4, h / 4) * 8;
            u32 a[8] = {s[0], s[1]};
            if (a[0] > a[1])
                for (u32 k = 1; k < 7; k++) a[k + 1] = ((7 - k) * a[0] + k * a[1]) / 7;
            else {
                for (u32 k = 1; k < 5; k++) a[k + 1] = ((5 - k) * a[0] + k * a[1]) / 5;
                a[6] = 0, a[7] = 255;
            }
            u64 bits = 0;
            for (u32 k = 0; k < 6; k++) bits |= (u64)s[2 + k] << (8 * k);
            for (u32 i = 0; i < 16; i++) px[(by * 4 + i / 4) * w + bx * 4 + i % 4] = (u8)a[bits >> (3 * i) & 7];
        }
    const int r = ui_image(px, w, h, 1, 1);
    free(px);
    return r;
}
typedef struct ImgCall { const void *px; u32 w, h; int a8, bil, kind, r; } ImgCall;
static void ui_image_free(int i);
static int backdrop_grab(void);
static void backdrop_draw(u32 rgba);
static void img_run(void *a) {
    ImgCall *c = (ImgCall *)a;
    switch (c->kind) {
    case 0: c->r = ui_image(c->px, c->w, c->h, c->a8, c->bil); break;
    case 1: c->r = ui_image_bc3(c->px, c->w, c->h); break;
    case 2: ui_image_free(c->a8); break;
    case 5: c->r = ui_image_bc4(c->px, c->w, c->h); break;
    case 3: c->r = backdrop_grab(); break;
    default: backdrop_draw(c->w);
    }
}
int osk_gfx_ui_image(const void *px, u32 w, u32 h, int a8, int bilinear) {
    ImgCall c = {px, w, h, a8, bilinear, 0, -1};
    gl_call(img_run, &c);
    return c.r;
}
int osk_gfx_ui_image_bc3(const void *px, u32 w, u32 h) {
    ImgCall c = {px, w, h, 0, 0, 1, -1};
    gl_call(img_run, &c);
    return c.r;
}
int osk_gfx_ui_image_bc4(const void *px, u32 w, u32 h) {
    ImgCall c = {px, w, h, 0, 0, 5, -1};
    gl_call(img_run, &c);
    return c.r;
}
void osk_gfx_ui_image_free(int i) {
    ImgCall c = {.a8 = i, .kind = 2};
    gl_call(img_run, &c);
}
void osk_gfx_backdrop_arm(int on) { (void)on; }
int osk_gfx_backdrop_grab(f32 z_near, f32 z_far) {
    (void)z_near, (void)z_far;
    ImgCall c = {.kind = 3, .r = -1};
    gl_call(img_run, &c);
    return c.r;
}
void osk_gfx_backdrop_draw(int soft) {
    ImgCall c = {.w = soft != 0, .kind = 4};
    gl_call(img_run, &c);
}
static void ui_image_free(int i) {
    if (i <= 0 || i >= (int)s_nimg || !s_img[i]) return;
    gl_tex_free(s_img[i]);
    s_img[i] = 0;
}
void osk_gfx_ui_poly(int img, const float x[4], const float y[4], float u0, float v0, float u1, float v1, u32 rgba, u32 add) {
    static const u8 at[4] = {0, 1, 3, 2};
    if (img < 0 || img >= (int)s_nimg || (img && !s_img[img])) return;
    if (!img) u0 = u1 = k_su, v0 = v1 = k_sv;
    TV *v = emit(img, 0, 0, 1, 1, u0, v0, u1, v1, rgba);
    for (int i = 0; v && i < 4; i++) v[at[i]].x = x[i], v[at[i]].y = y[i], v[at[i]].add = add & 0xFFFFFFu;
}
void osk_gfx_ui_quad(int img, float x, float y, float w, float h, float u0, float v0, float u1, float v1, u32 rgba) {
    if (img > 0 && img < (int)s_nimg && s_img[img] && w > 0.f && h > 0.f && rgba >> 24) emit(img, x, y, w, h, u0, v0, u1, v1, rgba);
}

/* ---- menu backdrop ---- */
#define BD_W 240
#define BD_H 136
static OskGpuTexture s_bd, s_bd_full; /* softened, and as it was */
static void blur(u32 *d, const u32 *s, int hz) {
    static const u32 k[5] = {1, 4, 6, 4, 1};
    for (int y = 0; y < BD_H; y++)
        for (int x = 0; x < BD_W; x++) {
            u32 rb = 0, g = 0;
            for (int i = -2; i <= 2; i++) {
                int xx = hz ? x + i : x, yy = hz ? y : y + i;
                xx = xx < 0 ? 0 : xx >= BD_W ? BD_W - 1 : xx, yy = yy < 0 ? 0 : yy >= BD_H ? BD_H - 1 : yy;
                const u32 c = s[yy * BD_W + xx];
                rb += (c & 0xFF00FFu) * k[i + 2], g += (c >> 8 & 0xFFu) * k[i + 2];
            }
            d[y * BD_W + x] = 0xFF000000u | (rb >> 4 & 0xFF00FFu) | (g >> 4 & 0xFFu) << 8;
        }
}
/* ---- the picture of a save ----
 * Read from the screen it costs 0.13 s: the driver waits for all that is still to be drawn. So the chip makes it small in two
 * halvings (each the mean of 2 x 2), and it is read when the next frame begins: 0.03 and 0.015 s. (A pixel buffer of
 * GL_NV_pixel_buffer_object waits just the same.) */
static u16 s_pic[OSK_SAVE_PICTURE_W * OSK_SAVE_PICTURE_H];
static u32 s_pic_frame;
static int s_pic_want; /* 1 asked for, 2 on the chip */
static OskGpuTexture s_pic_tex[2];
static GLuint s_pic_fbo;
/* `p`: w x h, bottom row first; each pixel of the picture is the mean of those it covers */
static void picture_from(const u32 *p, u32 w, u32 h) {
    for (u32 y = 0; y < OSK_SAVE_PICTURE_H; y++) {
        const u32 y0 = y * h / OSK_SAVE_PICTURE_H, y1 = (y + 1) * h / OSK_SAVE_PICTURE_H;
        for (u32 x = 0; x < OSK_SAVE_PICTURE_W; x++) {
            const u32 x0 = x * w / OSK_SAVE_PICTURE_W, x1 = (x + 1) * w / OSK_SAVE_PICTURE_W, n = (y1 - y0) * (x1 - x0);
            u32 rb = 0, g = 0;
            for (u32 yy = y0; yy < y1; yy++)
                for (const u32 *s = p + (h - 1 - yy) * w + x0, *e = s + (x1 - x0); s < e; s++) rb += *s & 0xFF00FFu, g += *s >> 8 & 0xFFu;
            if (n) s_pic[y * OSK_SAVE_PICTURE_W + x] = (u16)(((rb & 0xFFFFu) / n >> 3) << 11 | (g / n >> 2) << 5 | (rb >> 16) / n >> 3);
        }
    }
    s_pic_frame = g_gl.frame;
}
static int picture_target(OskGpuTexture t) {
    const GlTex *x = gl_tex_get(t);
    if (!x) return 0;
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, x->id, 0);
    glViewport(0, 0, x->w, x->h);
    return glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
}
static void picture_done(void) {
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, g_gl.w, g_gl.h);
}
static void picture_drop(void) {
    for (u32 i = 0; i < 2; i++)
        if (s_pic_tex[i]) gl_tex_free(s_pic_tex[i]), s_pic_tex[i] = 0;
    if (s_pic_fbo) glDeleteFramebuffers(1, &s_pic_fbo), s_pic_fbo = 0;
}
static int picture_shrink(void) {
    const u32 w = (u32)g_gl.w, h = (u32)g_gl.h;
    const OskGpuTexture whole = gl_tex_make(NULL, w, h, GL_RGB, GL_UNSIGNED_BYTE, 1);
    s_pic_tex[0] = gl_tex_make(NULL, w / 2, h / 2, GL_RGBA, GL_UNSIGNED_BYTE, 1);
    s_pic_tex[1] = gl_tex_make(NULL, OSK_SAVE_PICTURE_W, OSK_SAVE_PICTURE_H, GL_RGBA, GL_UNSIGNED_BYTE, 1);
    int ok = whole && s_pic_tex[0] && s_pic_tex[1];
    if (ok) {
        gl_bind_tex(0, whole, g_gl.white_h, 3);
        glActiveTexture(GL_TEXTURE0), g_gl.unit = 0;
        glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, (GLsizei)w, (GLsizei)h);
        glGenFramebuffers(1, &s_pic_fbo);
        glBindFramebuffer(GL_FRAMEBUFFER, s_pic_fbo);
        ok = picture_target(s_pic_tex[0]);
        if (ok) full_quad(whole, 0xFFFFFFFFu, 0), ok = picture_target(s_pic_tex[1]); /* each turns it upside down: twice */
        if (ok) full_quad(s_pic_tex[0], 0xFFFFFFFFu, 0);
        picture_done();
    }
    if (whole) gl_tex_free(whole);
    return ok;
}
void gl_save_picture(int begins) { /* the end of a frame, before anything lies over the world, and the beginning of the next */
    if (!s_pic_want || (s_pic_want == 1) == begins) return;
    const u64 t0 = osk_time_us();
    const int step = s_pic_want;
    if (step == 1 && picture_shrink()) s_pic_want = 2;
    else {
        const u32 w = step == 2 ? OSK_SAVE_PICTURE_W : (u32)g_gl.w, h = step == 2 ? OSK_SAVE_PICTURE_H : (u32)g_gl.h;
        u32 *p = (u32 *)malloc(w * h * 4);
        if (step == 2) glBindFramebuffer(GL_FRAMEBUFFER, s_pic_fbo);
        if (p) glReadPixels(0, 0, (GLsizei)w, (GLsizei)h, GL_RGBA, GL_UNSIGNED_BYTE, p), picture_from(p, w, h);
        if (step == 2) picture_done();
        free(p);
        picture_drop();
        s_pic_want = 0;
    }
    OSK_LOGI("save picture: step %d in %u us", step, (unsigned)(osk_time_us() - t0));
}
void osk_gfx_save_picture_want(void) {
    osk_gfx_rt_sync();
    if (!s_pic_want) s_pic_want = 1;
}
const u16 *osk_gfx_save_picture(u32 *age) {
    if (!s_pic_frame || s_pic_want) return NULL;
    *age = g_gl.frame - s_pic_frame;
    return s_pic;
}
static int backdrop_grab(void) {
    static u32 t[2][BD_W * BD_H];
    if (g_gl.in_frame || g_gl.frame < 3) return -1;
    u32 *p = (u32 *)malloc((u32)g_gl.w * (u32)g_gl.h * 4);
    if (!p) return -1;
    glReadPixels(0, 0, g_gl.w, g_gl.h, GL_RGBA, GL_UNSIGNED_BYTE, p); /* after a swap: an earlier frame, which will do */
    for (u32 y = 0; y < BD_H; y++)
        for (u32 x = 0; x < BD_W; x++) {
            const u32 *r = p + (u32)(g_gl.h - 1 - (int)((y * 4 + 1) * (u32)g_gl.h / UI_H)) * (u32)g_gl.w + (x * 4 + 1) * (u32)g_gl.w / UI_W;
            const u32 a = r[0], b = r[2], c = r[-2 * g_gl.w], e = r[2 - 2 * g_gl.w];
            const u32 rb = (a & 0xFF00FFu) + (b & 0xFF00FFu) + (c & 0xFF00FFu) + (e & 0xFF00FFu);
            const u32 g = (a >> 8 & 255) + (b >> 8 & 255) + (c >> 8 & 255) + (e >> 8 & 255);
            t[0][y * BD_W + x] = 0xFF000000u | (rb >> 2 & 0xFF00FFu) | g >> 2 << 8;
        }
    { /* the right way up, without what the alpha held */
        u32 *f = (u32 *)malloc((u32)g_gl.w * (u32)g_gl.h * 4);
        if (s_bd_full) gl_tex_free(s_bd_full), s_bd_full = 0;
        for (int y = 0; f && y < g_gl.h; y++)
            for (int x = 0; x < g_gl.w; x++) f[y * g_gl.w + x] = p[(g_gl.h - 1 - y) * g_gl.w + x] | 0xFF000000u;
        if (f) s_bd_full = gl_tex_make(f, (u32)g_gl.w, (u32)g_gl.h, GL_RGBA, GL_UNSIGNED_BYTE, 1);
        free(f);
    }
    free(p);
    blur(t[1], t[0], 1);
    blur(t[0], t[1], 0);
    if (s_bd) gl_tex_free(s_bd);
    s_bd = gl_tex_make(t[0], BD_W, BD_H, GL_RGBA, GL_UNSIGNED_BYTE, 1);
    return s_bd ? 0 : -1;
}
static void backdrop_draw(u32 soft) { /* 'ISMTween': softened, 15 % darker */
    if (!g_gl.in_frame || !s_bd) return;
    if (soft || !s_bd_full) full_quad(s_bd, soft ? 0xFFD9D9D9u : 0xFFFFFFFFu, 0);
    else full_quad(s_bd_full, 0xFFFFFFFFu, 0);
}

