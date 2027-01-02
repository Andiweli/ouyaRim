/* Resources: the asset layer reads a payload into plain memory; create() uploads it and keeps only what drawing needs. */
#include "gles.h"
#include "asset/mesh_runs.h"
#include "asset/resource.h"
#include "gfx/gfx_actorshade.h"
#include "asset/mesh_brim.h"
#include "gfx/gfx_meshlod.h"
#include "gfx/gfx_texlayout.h"
#include <malloc.h>
#include <osk/effpal.h>
#include <stdlib.h>

static GlTex s_tex[MAX_TEX];
static GlMesh s_mesh[MAX_MESH];
static u32 s_tex_next, s_mesh_next;

/* handle = generation (12 bits) | index + 1 (20 bits) */
GlTex *gl_tex_get(OskGpuTexture h) {
    const u32 i = (h & 0xFFFFFu) - 1u;
    return h && i < MAX_TEX && s_tex[i].used && s_tex[i].gen == h >> 20 ? &s_tex[i] : NULL;
}
GlMesh *gl_mesh_get(OskGpuMesh h) {
    const u32 i = (h & 0xFFFFFu) - 1u;
    return h && i < MAX_MESH && s_mesh[i].used && s_mesh[i].gen == h >> 20 ? &s_mesh[i] : NULL;
}
static OskGpuTexture tex_new(GlTex **out) {
    for (u32 n = 0; n < MAX_TEX; n++) {
        const u32 i = (s_tex_next + n) % MAX_TEX;
        if (s_tex[i].used) continue;
        const u16 g = (u16)((s_tex[i].gen + 1u) & 0xFFFu);
        memset(&s_tex[i], 0, sizeof s_tex[i]);
        s_tex[i].used = 1, s_tex[i].gen = g;
        s_tex_next = i + 1;
        *out = &s_tex[i];
        return (u32)g << 20 | (i + 1u);
    }
    return 0;
}

/* ---- payload memory: size + pointer travel in the cookie ---- */
typedef struct Pend { u32 size; void *p; } Pend;
static void *pend_alloc(void *user, u32 size, void **cookie) {
    (void)user;
    Pend *c = (Pend *)malloc(sizeof *c);
    if (!c) return NULL;
    c->size = size;
    c->p = memalign(128, size + 16u);
    if (!c->p) { free(c); return NULL; }
    *cookie = c;
    return c->p;
}
static void pend_free(void *user, void *cookie) {
    (void)user;
    Pend *c = (Pend *)cookie;
    if (!c) return;
    free(c->p);
    free(c);
}

/* ---- textures ---- */
static void bc4_block(const u8 *b, u8 *out, u32 step, u32 pitch) {
    u32 v[8] = {b[0], b[1]};
    if (v[0] > v[1]) for (u32 i = 1; i < 7; i++) v[i + 1] = ((7 - i) * v[0] + i * v[1]) / 7;
    else {
        for (u32 i = 1; i < 5; i++) v[i + 1] = ((5 - i) * v[0] + i * v[1]) / 5;
        v[6] = 0, v[7] = 255;
    }
    u64 bits = 0;
    for (int i = 0; i < 6; i++) bits |= (u64)b[2 + i] << (8 * i);
    for (u32 y = 0; y < 4; y++)
        for (u32 x = 0; x < 4; x++, bits >>= 3) out[y * pitch + x * step] = (u8)v[bits & 7];
}

/* One level in GL's order (rows of elements); NULL = no memory */
static u8 *level_linear(const u8 *src, u32 fmt, int layout, u32 w, u32 h) {
    u32 bw, bh;
    const u32 eb = gfx_tl_element(fmt, &bw, &bh);
    const u32 ew = (w + bw - 1) / bw, eh = (h + bh - 1) / bh;
    u8 *d = (u8 *)malloc(ew * eh * eb);
    if (!d) return NULL;
    if (layout != OSK_TEX_LAYOUT_SWIZZLED) {
        const u32 stride = bw == 1 ? (ew + 7u) & ~7u : ew;
        for (u32 y = 0; y < eh; y++) memcpy(d + y * ew * eb, src + y * stride * eb, ew * eb);
        return d;
    }
    for (u32 y = 0; y < eh; y++)
        for (u32 x = 0; x < ew; x++) {
            const u8 *s = src + gfx_tl_swizzle_index(x, y, ew, eh) * eb;
            u8 *o = d + (y * ew + x) * eb;
            switch (eb) {
            case 16: memcpy(o, s, 16); break;
            case 8: memcpy(o, s, 8); break;
            case 4: memcpy(o, s, 4); break;
            case 2: memcpy(o, s, 2); break;
            default: *o = *s;
            }
        }
    return d;
}

static u32 level_upload(u32 fmt, int level, u32 w, u32 h, const u8 *px) {
    const u32 bw = (w + 3) / 4, bh = (h + 3) / 4;
    static const GLenum k_dxt[4] = {0, GL_COMPRESSED_RGBA_S3TC_DXT1_EXT, 0x83F2, 0x83F3};
    switch (fmt) {
    case OSK_TEX_UBC1: case OSK_TEX_UBC2: case OSK_TEX_UBC3: {
        const u32 n = bw * bh * (fmt == OSK_TEX_UBC1 ? 8u : 16u);
        glCompressedTexImage2D(GL_TEXTURE_2D, level, k_dxt[fmt], (GLsizei)w, (GLsizei)h, 0, (GLsizei)n, px);
        return n;
    }
    case OSK_TEX_UBC4: case OSK_TEX_UBC5: { /* no such format here: L8, or RGB with z rebuilt */
        const u32 ch = fmt == OSK_TEX_UBC4 ? 1 : 3, pitch = bw * 4 * ch;
        u8 *t = (u8 *)calloc(bh * 4, pitch), *o;
        if (!t) return 0;
        for (u32 y = 0; y < bh; y++)
            for (u32 x = 0; x < bw; x++) {
                const u8 *b = px + (y * bw + x) * (ch == 1 ? 8u : 16u);
                o = t + y * 4 * pitch + x * 4 * ch;
                bc4_block(b, o, ch, pitch);
                if (ch == 3) bc4_block(b + 8, o + 1, ch, pitch);
            }
        for (u32 y = 0; y < h; y++) {
            u8 *row = t + y * w * ch;
            memmove(row, t + y * pitch, w * ch);
            for (u32 x = 0; ch == 3 && x < w; x++) {
                const f32 a = row[x * 3] / 127.5f - 1.f, b = row[x * 3 + 1] / 127.5f - 1.f, z = 1.f - a * a - b * b;
                row[x * 3 + 2] = (u8)(127.5f + 127.5f * sqrtf(z > 0.f ? z : 0.f));
            }
        }
        const GLenum f = ch == 1 ? GL_LUMINANCE : GL_RGB;
        glTexImage2D(GL_TEXTURE_2D, level, (GLint)f, (GLsizei)w, (GLsizei)h, 0, f, GL_UNSIGNED_BYTE, t);
        free(t);
        return w * h * (ch == 1 ? 1u : 4u);
    }
    case OSK_TEX_RGBA8: glTexImage2D(GL_TEXTURE_2D, level, GL_RGBA, (GLsizei)w, (GLsizei)h, 0, GL_RGBA, GL_UNSIGNED_BYTE, px); return w * h * 4;
    case OSK_TEX_RGB565: glTexImage2D(GL_TEXTURE_2D, level, GL_RGB, (GLsizei)w, (GLsizei)h, 0, GL_RGB, GL_UNSIGNED_SHORT_5_6_5, px); return w * h * 2;
    default: glTexImage2D(GL_TEXTURE_2D, level, GL_LUMINANCE, (GLsizei)w, (GLsizei)h, 0, GL_LUMINANCE, GL_UNSIGNED_BYTE, px); return w * h;
    }
}

static void tex_begin(GlTex *t) {
    glGenTextures(1, &t->id);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, t->id);
    g_gl.unit = 0;
    g_gl.tex[0] = t->id;
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
}
static void tex_params(GlTex *t, int mips, int bilinear) {
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, mips ? GL_LINEAR_MIPMAP_NEAREST : bilinear ? GL_LINEAR : GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, bilinear ? GL_LINEAR : GL_NEAREST);
    if (t->npot) {
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        t->wrap = 3;
    }
}

OskGpuTexture gl_tex_make(const void *px, u32 w, u32 h, GLenum fmt, GLenum type, int bilinear) {
    GlTex *t;
    const OskGpuTexture hd = tex_new(&t);
    if (!hd) return 0;
    t->w = (u16)w, t->h = (u16)h, t->npot = !gfx_tl_is_pot(w) || !gfx_tl_is_pot(h);
    tex_begin(t);
    glTexImage2D(GL_TEXTURE_2D, 0, (GLint)fmt, (GLsizei)w, (GLsizei)h, 0, fmt, type, px);
    tex_params(t, 0, bilinear);
    t->bytes = w * h * (fmt == GL_RGBA ? 4u : 2u);
    g_gl.tex_bytes += t->bytes;
    return hd;
}

static OskGpuTexture tex_create(void *user, void *cookie, u32 first_mip) {
    Pend *c = (Pend *)cookie;
    const OskTextureHeader *h = (const OskTextureHeader *)c->p;
    if (c->size < sizeof *h || h->magic != OSK_TEXTURE_MAGIC || first_mip >= h->mip_count || h->mip_count > OSK_TEXTURE_MAX_MIPS ||
        h->format < OSK_TEX_UBC1 || h->format > OSK_TEX_L8) {
        OSK_LOGE("texture_create: invalid header");
        return 0; /* the caller cancels */
    }
    GlTex *t;
    const OskGpuTexture hd = tex_new(&t);
    if (!hd) return 0;
    const u32 w0 = OSK_MAX(1, h->width >> first_mip), h0 = OSK_MAX(1, h->height >> first_mip);
    t->w = (u16)w0, t->h = (u16)h0, t->npot = !gfx_tl_is_pot(w0) || !gfx_tl_is_pot(h0);
    tex_begin(t);
    const u32 stored = h->mip_count - first_mip;
    const int mips = stored > 1 && !t->npot;
    const u8 *base = (const u8 *)c->p + h->data_offset;
    u8 *px = NULL;
    u32 l = 0;
    for (; l < (mips ? stored : 1u); l++) {
        const u32 lw = OSK_MAX(1, w0 >> l), lh = OSK_MAX(1, h0 >> l);
        const u32 off = h->mip_offset[first_mip + l] - h->mip_offset[first_mip];
        if ((u64)h->data_offset + off + gfx_tl_level_size(h->format, lw, lh, 0) > c->size) { OSK_LOGE("texture_create: level %u short", l); break; }
        u8 *n = level_linear(base + off, h->format, h->layout, lw, lh);
        if (!n) break;
        free(px);
        px = n;
        t->bytes += level_upload(h->format, (int)l, lw, lh, px);
    }
    /* the pak's chain ends when the short side is 1; GL wants it down to 1x1: the last level's first texels do */
    for (; mips && px && (w0 >> (l - 1) > 1 || h0 >> (l - 1) > 1); l++)
        t->bytes += level_upload(h->format, (int)l, OSK_MAX(1, w0 >> l), OSK_MAX(1, h0 >> l), px);
    free(px);
    tex_params(t, mips, 1);
    g_gl.tex_bytes += t->bytes;
    const GLenum e = glGetError();
    if (e) {
        static u32 said;
        if (said++ < 20) OSK_LOGE("texture_create: GL error 0x%x (%ux%u format %u mips %u)", e, w0, h0, h->format, stored);
    }
    pend_free(user, cookie);
    return hd;
}

void gl_tex_free(OskGpuTexture h) {
    GlTex *t = gl_tex_get(h);
    if (!t) return;
    for (int i = 0; i < 8; i++)
        if (g_gl.tex[i] == t->id) g_gl.tex[i] = 0;
    glDeleteTextures(1, &t->id);
    g_gl.tex_bytes -= t->bytes;
    t->used = 0;
}
static void tex_destroy(void *user, OskGpuTexture h) { (void)user; gl_tex_free(h); }

/* ---- materials ---- */
static const OskEffPal *s_fits;
static u32 s_nfits;
void osk_gfx_set_effect_palettes(const OskEffPal *fits, u32 count) {
    OskEffPal *c = (OskEffPal *)malloc((count ? count : 1u) * sizeof *c);
    if (!c) return;
    memcpy(c, fits, count * sizeof *c);
    free((void *)s_fits);
    s_fits = c, s_nfits = count;
}
static const OskEffPal *fit_find(u64 key) {
    u32 lo = 0, hi = s_nfits;
    while (lo < hi) {
        const u32 mid = (lo + hi) / 2;
        if (s_fits[mid].palette_key < key) lo = mid + 1;
        else hi = mid;
    }
    return lo < s_nfits && s_fits[lo].palette_key == key ? &s_fits[lo] : NULL;
}

static f32 half_f(u16 h) {
    const int e = h >> 10 & 31, m = h & 1023;
    const f32 v = e ? ldexpf(1.f + m / 1024.f, e - 15) : m / 16777216.f;
    return h & 0x8000 ? -v : v;
}

/* water types (OSKQ), copied */
static OskWaterType s_wt[64];
static u32 s_wt_n, s_wt_def, s_wt_lod, s_wt_gen;
static const void *s_wt_src;
void osk_gfx_set_water_types(const OskWaterHeader *t) {
    /* the next world's table often lands at the address of the one just freed: the same pointer may be other types */
    if (t == s_wt_src && (!t || (t->default_water_form_id == s_wt_def && t->lod_water_form_id == s_wt_lod && OSK_MIN(t->type_count, 64u) == s_wt_n &&
                                 !memcmp(s_wt, (const u8 *)t + t->type_offset, s_wt_n * sizeof *s_wt)))) return;
    s_wt_src = t;
    s_wt_n = s_wt_def = s_wt_lod = 0;
    s_wt_gen++;
    if (t && t->magic == OSK_WATER_MAGIC) {
        s_wt_n = t->type_count < 64 ? t->type_count : 64;
        memcpy(s_wt, (const u8 *)t + t->type_offset, s_wt_n * sizeof *s_wt);
        s_wt_def = t->default_water_form_id, s_wt_lod = t->lod_water_form_id;
    }
    void gl_water_refresh(void);
    gl_water_refresh();
}
static f32 s_wt_night;
void osk_gfx_set_water_night(f32 night) {
    const f32 n = floorf(OSK_MIN(OSK_MAX(night, 0.f), 1.f) * 16.f + .5f) / 16.f; /* (each step makes the blocks anew) */
    if (n == s_wt_night) return;
    s_wt_night = n;
    void gl_water_refresh(void);
    gl_water_refresh();
}
static const OskWaterType *wt_find(u32 form) {
    for (u32 i = 0; i < s_wt_n; i++)
        if (s_wt[i].form_id == form) return &s_wt[i];
    return NULL;
}

static int is_water(const OskMaterial *m) { return m->shader_class == OSK_SHADER_WATER || (m->flags & OSK_MAT_WATER); }

static void water_block(f32 (*b)[4], const OskMaterial *m) { /* as vita/gfx_resource.c water_block */
    const OskWaterType *t = m->env_mask_key >> 32 ? NULL : wt_find((u32)m->env_mask_key);
    if (!t) t = wt_find(s_wt_lod);
    if (!t) t = wt_find(s_wt_def);
    if (!t) {
        static const f32 d[6][4] = {{.10f, .22f, .22f, .02f}, {.02f, .06f, .08f, .9f}, {.45f, .55f, .65f, .5f},
                                    {1 / 1024.f, 1 / 1024.f, 1 / 8192.f, 1.f}, {.010f, .006f, -.007f, .004f}, {64.f, 1.f, 1.f, 60.f}};
        memcpy(b[OSK_M_EMIT], d, sizeof d);
        return;
    }
    for (int i = 0; i < 3; i++) {
        b[OSK_M_EMIT][i] = t->shallow_color[i] / 255.f;
        b[OSK_M_SPEC][i] = t->deep_color[i] / 255.f;
        b[OSK_M_PARAMS][i] = t->reflection_color[i] / 255.f;
    }
    b[OSK_M_EMIT][3] = t->fresnel > 0.f && t->fresnel < 1.f ? t->fresnel : .02f;
    b[OSK_M_SPEC][3] = t->depth[0];
    b[OSK_M_PARAMS][3] = t->reflectivity > 0.f ? OSK_MIN(t->reflectivity, 1.f) : .5f;
    for (int l = 0; l < 2; l++) {
        const int k = l * 2;
        const f32 a = t->noise_wind_dir[k] * (3.14159265f / 180.f), sp = t->noise_wind_speed[k];
        b[OSK_M_UV][l] = 1.f / (t->noise_uv_scale[k] > 1.f ? t->noise_uv_scale[k] : 1024.f);
        b[OSK_M_EXTRA0][l * 2] = sinf(a) * sp;
        b[OSK_M_EXTRA0][l * 2 + 1] = cosf(a) * sp;
    }
    b[OSK_M_UV][2] = 1.f / (8192.f - OSK_MIN(t->noise_falloff, 8000.f));
    b[OSK_M_UV][3] = t->fog_above_amount;
    b[OSK_M_EXTRA1][0] = t->sun_specular_power > 1.f ? t->sun_specular_power : 64.f;
    b[OSK_M_EXTRA1][1] = t->noise_amplitude[0] + t->noise_amplitude[1] + t->noise_amplitude[2];
    b[OSK_M_EXTRA1][2] = t->sun_sparkle_magnitude;
    b[OSK_M_EXTRA1][3] = sqrtf((t->sun_sparkle_power > 1.f ? t->sun_sparkle_power : 64.f) * .7213f);
    /* By night no sun glitters and the sky it mirrors is nearly black: what was left was the bed, as bright as beside the water, and
     * a shallow river looked dry. More of the water itself then, in the colour it mirrors, and less of the bed. */
    const f32 n = s_wt_night;
    for (int i = 0; i < 3 && n > 0.f; i++) {
        b[OSK_M_EMIT][i] += (b[OSK_M_PARAMS][i] - b[OSK_M_EMIT][i]) * .75f * n;
        b[OSK_M_SPEC][i] += (b[OSK_M_PARAMS][i] - b[OSK_M_SPEC][i]) * .75f * n;
    }
    if (b[OSK_M_EMIT][3] < .25f) b[OSK_M_EMIT][3] += (.25f - b[OSK_M_EMIT][3]) * n;
    b[OSK_M_SPEC][3] *= 1.f - n;
    b[OSK_M_UV][3] *= 1.f - .5f * n;
}

static void mat_block(f32 (*b)[4], const OskMaterial *m, const GlMesh *g, int synth) { /* as build_material_block there */
    memset(b, 0, OSK_M_COUNT * 16);
    for (int i = 0; i < 3; i++) b[OSK_M_POS_SCALE][i] = g->pos_scale[i], b[OSK_M_POS_BIAS][i] = g->pos_bias[i];
    b[OSK_M_POS_BIAS][3] = 1.f;
    if (is_water(m)) {
        water_block(b, m);
        if (m->flags & OSK_MAT_WATER_FLOW) b[OSK_M_UV][0] *= 1000.f, b[OSK_M_UV][1] *= 1000.f; /* once round the coordinates counts as 1000 units */
        return;
    }
    const f32 em = m->emissive[3];
    const int effect = (m->flags & OSK_MAT_EFFECT) || m->shader_class == OSK_SHADER_EFFECT || synth == OSK_SYNTH_PARTICLE;
    for (int i = 0; i < 3; i++) {
        b[OSK_M_EMIT][i] = effect ? m->emissive[i] * (em > 0.f ? em : 1.f) : (m->flags & OSK_MAT_GLOW) ? m->emissive[i] * em : 0.f;
        b[OSK_M_SPEC][i] = m->flags & OSK_MAT_LOD_SNOW ? m->specular[i] : 0.f;
    }
    b[OSK_M_EMIT][3] = m->alpha > 0.f ? m->alpha : 0.f; /* 0 is meant: until a clip fades it in */
    b[OSK_M_PARAMS][0] = m->flags & OSK_MAT_ALPHA_TEST ? m->alpha_ref / 255.f : 0.f;
    b[OSK_M_PARAMS][1] = m->flags & OSK_MAT_TREE_ANIM ? 1.f : 0.f;
    b[OSK_M_PARAMS][3] = !(m->flags & OSK_MAT_TREE_ANIM) && (m->flags & OSK_MAT_VERTEX_ALPHA) ? 0.f : 1.f;
    if (effect) {
        b[OSK_M_PARAMS][1] = m->flags & OSK_MAT_PALETTE_ALPHA ? 1.f : 0.f;
        b[OSK_M_PARAMS][2] = m->flags & OSK_MAT_EFFECT_LIT ? m->effect_lighting / 255.f : 0.f;
        b[OSK_M_PARAMS][3] = m->flags & OSK_MAT_PALETTE_COLOR ? (em > 0.f ? em : 1.f) : 0.f;
    }
    b[OSK_M_UV][0] = m->uv_scale[0] != 0.f ? m->uv_scale[0] : 1.f;
    b[OSK_M_UV][1] = m->uv_scale[1] != 0.f ? m->uv_scale[1] : 1.f;
    b[OSK_M_UV][2] = m->uv_offset[0];
    b[OSK_M_UV][3] = m->uv_offset[1];
    b[OSK_M_EXTRA0][1] = b[OSK_M_EXTRA0][2] = b[OSK_M_EXTRA0][3] = 1.f;
    if (effect && (m->flags & OSK_MAT_EFFECT_FALLOFF)) {
        const f32 d = m->specular[0] - m->specular[1];
        const int ok = d > 1e-4f || d < -1e-4f;
        b[OSK_M_EXTRA0][0] = ok ? 1.f / d : 1e4f;
        b[OSK_M_EXTRA0][1] = ok ? -m->specular[1] / d : -m->specular[0] * 1e4f;
        b[OSK_M_EXTRA0][2] = m->specular[2];
        b[OSK_M_EXTRA0][3] = m->specular[3];
    }
    if (!effect && (m->flags & OSK_MAT_SOFT_LIGHT)) {
        b[OSK_M_PARAMS][2] = half_f(m->param_h[0]);
        const OskEffPal *e = fit_find(m->diffuse_key); /* the mean colour of a plant's own texture */
        for (int i = 0; i < 3; i++) b[OSK_M_SPEC][i] = e ? e->corner[0][i] / 255.f : 1.f;
    }
    if (!effect) osk_actorshade_block(b[OSK_M_EXTRA0], m);
    if (!effect && !synth && g->layout == OSK_VF_SKINNED && (m->shader_class == OSK_SHADER_LIT || m->shader_class == OSK_SHADER_LIT_NM) && !(m->flags & OSK_MAT_TREE_ANIM)) {
        const OskEffPal *e = fit_find(osk_edge_key(m->diffuse_key));
        if (!e) e = fit_find(osk_edge_key(m->normal_key));
        b[OSK_M_PARAMS][2] = 0.f;
        if (e) {
            const u8 *s = e->corner[0], *k = e->corner[1];
            const int on = (m->flags & (OSK_MAT_SOFT_LIGHT | OSK_MAT_RIM_LIGHT)) != 0;
            b[OSK_M_PARAMS][1] = m->flags & OSK_MAT_RIM_LIGHT ? 1.f + half_f(m->param_h[1]) : 1.f;
            b[OSK_M_PARAMS][2] = m->flags & OSK_MAT_SOFT_LIGHT ? half_f(m->param_h[0]) : 0.f;
            b[OSK_M_EXTRA1][2] = on ? (f32)((u32)s[0] << 16 | (u32)s[1] << 8 | s[2]) : 0.f;
            b[OSK_M_EXTRA1][3] = (f32)((u32)k[0] << 16 | (u32)k[1] << 8 | k[2]);
            if (b[OSK_M_EXTRA1][2] + b[OSK_M_EXTRA1][3] <= 0.f) b[OSK_M_PARAMS][1] = 0.f;
        }
    }
    if (synth == OSK_SYNTH_TREELOD) b[OSK_M_EXTRA0][0] = m->env_scale;
    if (synth == OSK_SYNTH_GRASS) {
        const f32 band = m->specular[3] > 1.f ? m->specular[3] : 1.f;
        b[OSK_M_EXTRA0][0] = m->env_scale / band;
        b[OSK_M_EXTRA0][1] = 1.f / band;
    }
}

static void sub_program(GlSub *d, const OskMaterial *m, const GlMesh *g) {
    const int skin = g->layout == OSK_VF_SKINNED, effect = (m->flags & OSK_MAT_EFFECT) || m->shader_class == OSK_SHADER_EFFECT;
    d->mflags = m->flags;
    d->cls = m->shader_class;
    d->clamp = m->clamp_mode & 3;
    d->at = (m->flags & OSK_MAT_ALPHA_TEST) != 0;
    d->solid = d->at && (m->flags & OSK_MAT_AT_SOLID);
    d->blend = (m->flags & OSK_MAT_ALPHA_BLEND) != 0;
    d->bsrc = m->blend_src, d->bdst = m->blend_dst;
    if (d->blend && (d->bsrc > 10 || d->bdst > 10)) d->bsrc = 6, d->bdst = 7;
    if (is_water(m) && !d->blend) d->blend = 1, d->bsrc = 6, d->bdst = 7;
    d->two_sided = (m->flags & OSK_MAT_TWO_SIDED) != 0;
    d->no_z = d->blend || (m->flags & OSK_MAT_NO_ZWRITE);
    d->decal = (m->flags & OSK_MAT_DECAL) != 0;
    d->no_test = (m->flags & OSK_MAT_NO_ZTEST) != 0;
    d->sheer = d->blend && !g->synth && !(m->flags & (OSK_MAT_PALETTE_ALPHA | OSK_MAT_WATER)) && !is_water(m) && d->bsrc == 6 && (d->bdst == 7 || d->bdst == 0);
    d->kind = K_LIT;
    d->pflags = skin ? PF_SKIN : 0;
    if (g->synth == OSK_SYNTH_PARTICLE) d->kind = K_PARTICLE;
    else if (m->shader_class == OSK_SHADER_MAP_CLOUD) { d->kind = K_MAPCLOUD; return; }
    else if (effect) d->kind = K_EFFECT;
    else if (is_water(m)) d->kind = K_WATER;
    else if (g->synth == OSK_SYNTH_TREELOD) d->kind = K_TREELOD;
    else if (g->synth == OSK_SYNTH_GRASS) d->kind = K_GRASS;
    if (d->kind == K_EFFECT || d->kind == K_PARTICLE) {
        if (d->blend && d->bdst == 0) d->pflags |= PF_ADD;
        if (d->at) d->pflags |= PF_AT;
        if ((m->flags & OSK_MAT_EFFECT_FALLOFF) && d->kind == K_EFFECT) d->pflags |= PF_FALLOFF;
        static u64 lut;
        if (!lut) lut = osk_path_key("textures/sky/skyrimcloudlut.dds");
        if (d->pflags == PF_FALLOFF && d->blend && m->env_mask_key == lut && (m->flags & (OSK_MAT_PALETTE_ALPHA | OSK_MAT_PALETTE_COLOR)) == OSK_MAT_PALETTE_ALPHA) d->pflags |= PF_VEIL;
        return;
    }
    if (d->kind == K_WATER) {
        if (m->flags & OSK_MAT_WATER_FLOW) d->pflags |= PF_FLOW;
        return;
    }
    if (d->at) d->pflags |= PF_AT;
    if (d->kind != K_LIT) return;
    if (m->shader_class == OSK_SHADER_LOD) {
        d->pflags |= PF_NOVA;
        if (m->flags & OSK_MAT_MODEL_SPACE_NORMALS) d->kind = K_LODLAND;
        else if ((m->flags & OSK_MAT_LOD_SNOW) && g->layout == OSK_VF_STATIC) d->pflags |= PF_LODSNOW;
    } else if (m->shader_class == OSK_SHADER_FOLIAGE || (m->flags & OSK_MAT_TREE_ANIM)) {
        if (!skin && !osk_material_shines(m)) d->pflags |= PF_TREE; /* (two-sided metal is no plant) */
        if ((m->flags & OSK_MAT_GLOW) && m->glow_key && !(m->flags & OSK_MAT_LAYER_PARALLAX)) d->pflags |= PF_GLOW; /* Blackreach's mushrooms */
    } else if (skin && osk_actorshade_hair_tinted(m)) d->pflags |= PF_HAIR;
    else if (skin && m->shader_class == OSK_SHADER_SKIN) d->pflags |= PF_TINT;
    else if (skin && m->shader_class == OSK_SHADER_FACEGEN) d->pflags |= PF_FACE | (m->env_key ? PF_DETAIL : 0);
    else if ((m->flags & OSK_MAT_GLOW) && m->glow_key &&
             !(m->flags & OSK_MAT_LAYER_PARALLAX) &&
             (m->shader_class == OSK_SHADER_LIT || m->shader_class == OSK_SHADER_LIT_NM))
        d->pflags |= PF_GLOW;
}

static int skipped(const OskMaterial *m) {
    return (m->flags & (OSK_MAT_SKY | OSK_MAT_REFRACTION)) || m->shader_class == OSK_SHADER_SKY ||
           (!(m->flags & OSK_MAT_EFFECT) && m->diffuse_key && m->diffuse_key == m->normal_key);
}

/* ---- meshes ---- */
static OskGpuMesh mesh_new(GlMesh **out) {
    for (u32 n = 0; n < MAX_MESH; n++) {
        const u32 i = (s_mesh_next + n) % MAX_MESH;
        if (s_mesh[i].used) continue;
        const u16 g = (u16)((s_mesh[i].gen + 1u) & 0xFFFu);
        memset(&s_mesh[i], 0, sizeof s_mesh[i]);
        s_mesh[i].used = 1, s_mesh[i].gen = g, s_mesh[i].anim_time = -1.f, s_mesh[i].anim_state = 0;
        s_mesh_next = i + 1;
        *out = &s_mesh[i];
        return (u32)g << 20 | (i + 1u);
    }
    return 0;
}

static void mesh_buffers(GlMesh *g, const void *vb, u32 vbytes, const void *ib, u32 ibytes) {
    glGenBuffers(1, &g->vbo);
    gl_vbo(g->vbo);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)vbytes, vb, GL_STATIC_DRAW);
    glGenBuffers(1, &g->ibo);
    gl_ibo(g->ibo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)ibytes, ib, GL_STATIC_DRAW);
    g->bytes = vbytes + ibytes;
    g_gl.mesh_bytes += g->bytes;
}

static void mesh_tex(GlMesh *g, const OskMaterialTextures *t) {
    for (u32 i = 0; t && i < g->sub_count; i++) {
        GlSub *d = &g->subs[i];
        const OskMaterialTextures *x = &t[d->material];
        d->tex = x->diffuse, d->normal = x->normal, d->glow = x->glow, d->env = x->env;
    }
}

static void mesh_kill(GlMesh *g) {
    if (g->vbo) {
        if (g_gl.vbo == g->vbo) g_gl.vbo = 0;
        glDeleteBuffers(1, &g->vbo);
    }
    if (g->ibo) {
        if (g_gl.ibo == g->ibo) g_gl.ibo = 0;
        glDeleteBuffers(1, &g->ibo);
    }
    g_gl.mesh_bytes -= g->bytes;
    gl_shade_hold(1);
    free(g->subs); free(g->mats); free(g->cells); free(g->anim); free(g->runs); free(g->cpu); free(g->land);
    g->land = NULL;
    g->cpu = NULL;
    g->runs = NULL;
    g->subs = NULL, g->mats = NULL, g->cells = NULL, g->anim = NULL;
    g->used = 0;
    gl_shade_hold(0);
}

/* Simpler index lists for figures: they come without detail levels, and a crowd of 20 is 150000 triangles. Vertices closer
 * together than `cell` units become one (the first of them), triangles that collapse go. The vertices stay as they are, so
 * bones and texture need nothing new. Fills lod_first / lod_count of the parts; the result is the old and the new indices. */
#define FIG_LEVELS 2u
static const f32 k_fig_cell[FIG_LEVELS] = {3.f, 7.f};
static u16 *figure_levels(GlMesh *g, const u8 *vb, u32 vcount, const u16 *ib, u32 *icount) {
    const u32 n0 = *icount, stride = osk_vertex_stride(OSK_VF_SKINNED);
    u16 *out = (u16 *)malloc((size_t)n0 * (1u + FIG_LEVELS) * 2u), *rep = (u16 *)malloc(vcount * 2u + 2u);
    u32 *key = (u32 *)malloc(4096 * 4), n = n0;
    u16 *val = (u16 *)malloc(4096 * 2);
    if (!out || !rep || !key || !val) { free(out); free(rep); free(key); free(val); return NULL; }
    memcpy(out, ib, n0 * 2u);
    for (u32 l = 0; l < FIG_LEVELS; l++) {
        g->lod_err[l] = k_fig_cell[l] * 0.5f;
        for (u32 s = 0; s < g->sub_count; s++) {
            GlSub *d = &g->subs[s];
            const u32 v0 = d->vertex_off / stride;
            u32 top = 0, used = 0;
            d->lod_first[l] = n, d->lod_count[l] = 0;
            if (!d->index_count || d->index_first + d->index_count > n0) continue;
            for (u32 i = 0; i < d->index_count; i++) if (ib[d->index_first + i] > top) top = ib[d->index_first + i];
            memset(key, 0xFF, 4096 * 4);
            for (u32 v = 0; v <= top; v++) {
                rep[v] = (u16)v;
                if (v0 + v >= vcount || used > 3000u) continue;
                const s16 *q = (const s16 *)(vb + (v0 + v) * stride);
                u32 k = 0;
                for (int a = 0; a < 3; a++) k = k << 10 | ((u32)(s32)floorf(q[a] * g->pos_scale[a] / k_fig_cell[l] + 512.f) & 1023u);
                u32 h = (k * 2654435761u) >> 20;
                while (key[h] != ~0u && key[h] != k) h = (h + 1u) & 4095u;
                if (key[h] == ~0u) key[h] = k, val[h] = (u16)v, used++;
                rep[v] = val[h];
            }
            for (u32 i = 0; i + 2 < d->index_count; i += 3) {
                const u16 a = rep[ib[d->index_first + i]], b = rep[ib[d->index_first + i + 1]], c = rep[ib[d->index_first + i + 2]];
                if (a == b || b == c || a == c) continue;
                out[n] = a, out[n + 1] = b, out[n + 2] = c, n += 3;
            }
            d->lod_count[l] = n - d->lod_first[l];
        }
    }
    free(rep); free(key); free(val);
    g->levels = FIG_LEVELS;
    *icount = n;
    return out;
}

/* The full mesh's indices and behind them the detail levels' lists that reach to its open edges (asset/mesh_brim.h). */
static u16 *brim_levels(GlMesh *g, const OskMeshLevels *l, const u16 *ib, u32 *icount) {
    u32 base = 0;
    for (u32 i = 0; i < g->sub_count; i++) if (g->subs[i].index_first + g->subs[i].index_count > base) base = g->subs[i].index_first + g->subs[i].index_count;
    u16 *out = l->submeshes == g->sub_count && l->levels == g->levels && base <= *icount ? (u16 *)malloc(((size_t)base + l->index_count) * 2u) : NULL;
    if (!out) return NULL;
    memcpy(out, ib, (size_t)base * 2u);
    memcpy(out + base, osk_mesh_levels_indices(l), (size_t)l->index_count * 2u);
    const OskMeshLodRange *r = osk_mesh_levels_ranges(l);
    for (u32 k = 0; k < g->levels; k++)
        for (u32 i = 0; i < g->sub_count; i++, r++) g->subs[i].lod_first[k] = base + r->index_first, g->subs[i].lod_count[k] = r->index_count;
    *icount = base + l->index_count;
    return out;
}

static OskGpuMesh mesh_create(void *user, void *cookie, const OskMaterialTextures *textures) {
    Pend *c = (Pend *)cookie;
    const u8 *p = (const u8 *)c->p;
    const OskMeshHeader *h = (const OskMeshHeader *)p;
    const u32 stride = c->size >= sizeof *h ? osk_vertex_stride(h->vertex_format) : 0;
    if (!stride || h->magic != OSK_MESH_MAGIC || stride != h->vertex_stride ||
        (u64)h->submesh_offset + (u64)h->submesh_count * sizeof(OskSubmesh) > c->size ||
        (u64)h->material_offset + (u64)h->material_count * sizeof(OskMaterial) > c->size ||
        (u64)h->vertex_offset + (u64)h->vertex_count * stride > c->size || (u64)h->index_offset + (u64)h->index_count * 2 > c->size) {
        OSK_LOGE("mesh_create: invalid header");
        return 0;
    }
    const OskSubmesh *sm = (const OskSubmesh *)(p + h->submesh_offset);
    const OskMaterial *mt = (const OskMaterial *)(p + h->material_offset);
    GlMesh *g;
    const OskGpuMesh hd = mesh_new(&g);
    if (!hd) return 0;
    g->layout = (u8)h->vertex_format;
    g->synth = (u8)osk_synth_kind(h);
    g->sub_count = h->submesh_count;
    memcpy(g->pos_scale, h->pos_scale, 12);
    memcpy(g->pos_bias, h->pos_bias, 12);
    memcpy(g->sphere, h->sphere, 16);
    memcpy(g->bmin, h->bounds_min, 12);
    memcpy(g->bmax, h->bounds_max, 12);
    g->subs = (GlSub *)calloc(g->sub_count ? g->sub_count : 1, sizeof *g->subs);
    g->mats = (OskMaterial *)malloc((h->material_count ? h->material_count : 1) * sizeof *g->mats);
    if (!g->subs || !g->mats) { mesh_kill(g); return 0; }
    memcpy(g->mats, mt, h->material_count * sizeof *mt);
    const OskMeshLodTable *lt = osk_meshlod_table(h, c->size);
    const OskMeshLodRange *lr = lt ? osk_meshlod_ranges(lt) : NULL;
    u32 icount = h->index_count;
    if (lt) {
        g->levels = (u8)lt->level_count;
        for (u32 l = 0; l < g->levels; l++) {
            g->lod_err[l] = lt->error[l];
            for (u32 i = 0; i < g->sub_count; i++) {
                const OskMeshLodRange *r = &lr[l * g->sub_count + i];
                if ((u64)h->index_offset + ((u64)r->index_first + r->index_count) * 2 > c->size) { g->levels = (u8)l; break; }
                if (r->index_first + r->index_count > icount) icount = r->index_first + r->index_count;
            }
        }
    }
    const OskMeshCellRange *ct = osk_mesh_cell_table(h, c->size);
    if (ct) {
        const u32 n = (1u + g->levels) * g->sub_count * (u32)sizeof *ct;
        g->cells = (OskMeshCellRange *)malloc(n);
        if (g->cells) memcpy(g->cells, ct, n);
    }
    const OskResMeshIoHint *io = osk_res_mesh_io_hint();
    if (io && !g->cells && io->btr_cells && io->btr_cell_count == (1u + g->levels) * g->sub_count) { /* distant land: sorted by cell while it was read */
        g->cells = (OskMeshCellRange *)malloc(io->btr_cell_count * sizeof *g->cells);
        if (g->cells) memcpy(g->cells, io->btr_cells, io->btr_cell_count * sizeof *g->cells);
    }
    if (io && io->runs_ptr) g->runs = *io->runs_ptr, *io->runs_ptr = NULL;
    const OskMatAnimTable *at = osk_matanim_table(h, c->size);
    const OskMatAnimTrack *tr = NULL;
    if (at) {
        const u32 n = osk_matanim_data_bytes(at);
        g->anim = malloc(n);
        if (g->anim) {
            memcpy(g->anim, osk_matanim_tracks(at), n);
            tr = (const OskMatAnimTrack *)g->anim;
            g->keys = (const OskMatAnimKey *)(tr + at->track_count);
        }
    }
    const OskSkinSubmesh *ss = NULL;
    if (g->layout == OSK_VF_SKINNED && h->reserved[0] && h->reserved[0] + sizeof(OskSkinHeader) <= c->size) {
        const OskSkinHeader *sh = (const OskSkinHeader *)(p + h->reserved[0]);
        if (sh->magic == OSK_SKIN_MAGIC && sh->submesh_count == g->sub_count) ss = (const OskSkinSubmesh *)(p + sh->palette_offset);
    }
    for (u32 i = 0; i < g->sub_count; i++) {
        GlSub *d = &g->subs[i];
        d->material = sm[i].material;
        if (d->material >= h->material_count) { d->index_count = 0; continue; }
        const OskMaterial *m = &g->mats[d->material];
        d->smflags = sm[i].flags;
        d->index_first = sm[i].index_first;
        d->index_count = skipped(m) ? 0 : sm[i].index_count;
        d->vertex_off = sm[i].vertex_first * stride;
        if (g->synth == OSK_SYNTH_TREELOD && h->index_count / 6u * 4u == h->vertex_count) /* quads all: a group is a piece of the whole block's list, the pointers stay */
            d->index_first = sm[i].vertex_first / 4u * 6u, d->vertex_off = 0;
        memcpy(d->sphere, sm[i].sphere, 16);
        for (u32 l = 0; l < g->levels; l++) d->lod_first[l] = lr[l * g->sub_count + i].index_first, d->lod_count[l] = lr[l * g->sub_count + i].index_count;
        d->palette = ss ? ss[i].palette_count : 0;
        sub_program(d, m, g);
        mat_block(d->mat, m, g, g->synth);
        if (d->kind == K_LIT && g->layout == OSK_VF_SKINNED && !(d->pflags & (PF_HAIR | PF_TREE)) && d->mat[OSK_M_PARAMS][1] > 0.f) d->pflags |= PF_EDGE;
        const OskMatAnimMaterial *am = tr ? osk_matanim_find(at, d->material) : NULL;
        if (am) d->tracks = tr + am->track_first, d->track_count = am->track_count;
        if (skipped(m)) g_gl.ex.skipped_submeshes++;
    }
    mesh_tex(g, textures);
    u16 *fig = g->layout == OSK_VF_SKINNED && !g->levels && h->index_count >= 300u ? figure_levels(g, p + h->vertex_offset, h->vertex_count, (const u16 *)(p + h->index_offset), &icount) : NULL;
    if (io && io->levels) {
        if (!fig && g->levels && !g->cells) fig = brim_levels(g, io->levels, (const u16 *)(p + h->index_offset), &icount);
        if (!fig) free(g->runs), g->runs = NULL; /* their boxes are for those lists */
    }
    const void *ib = fig ? (const void *)fig : p + h->index_offset;
    mesh_buffers(g, p + h->vertex_offset, h->vertex_count * stride, ib, icount * 2);
    int lit = 0;
    for (u32 i = 0; i < g->sub_count; i++) lit |= (g->subs[i].kind == K_LIT || gl_fx_kind(&g->subs[i])) && g->subs[i].index_count;
    if (lit && !g->synth && g->layout != OSK_VF_SKINNED) {
        g->cpu_ib = h->vertex_count * stride;
        g->cpu = (u8 *)malloc(g->cpu_ib + icount * 2);
        if (g->cpu) memcpy(g->cpu, p + h->vertex_offset, g->cpu_ib), memcpy(g->cpu + g->cpu_ib, ib, icount * 2);
    }
    free(fig);
    pend_free(user, cookie);
    return hd;
}

void gl_water_refresh(void) {
    for (u32 i = 0; i < MAX_MESH; i++) {
        GlMesh *g = &s_mesh[i];
        for (u32 s = 0; g->used && !g->terrain && s < g->sub_count; s++)
            if (g->subs[s].kind == K_WATER && g->subs[s].index_count) mat_block(g->subs[s].mat, &g->mats[g->subs[s].material], g, g->synth);
    }
}

static void mesh_destroy(void *user, OskGpuMesh h) {
    (void)user;
    GlMesh *g = gl_mesh_get(h);
    if (g) mesh_kill(g);
}
static void mesh_set_textures(void *user, OskGpuMesh h, const OskMaterialTextures *t) {
    (void)user;
    GlMesh *g = gl_mesh_get(h);
    if (g && !g->terrain) mesh_tex(g, t);
}
void osk_gfx_mesh_anim_time(OskGpuMesh h, f32 seconds) {
    GlMesh *g = gl_mesh_get(h);
    if (g) g->anim_time = seconds, g->anim_state = 0;
}
void osk_gfx_mesh_anim_state(OskGpuMesh h, u32 state, f32 seconds) {
    GlMesh *g = gl_mesh_get(h);
    if (g) g->anim_time = seconds > 0.f ? seconds : 0.f, g->anim_state = state;
}

/* ---- terrain ---- */
static void terrain_tex(GlMesh *g, const OskGpuTexture t[4][5]) {
    for (int q = 0; t && q < 4; q++) {
        GlSub *d = &g->subs[q];
        d->layers = 1;
        for (int l = 0; l < 5; l++) {
            d->layer[l] = t[q][l];
            if (t[q][l]) d->layers = (u8)(l + 1);
        }
    }
}

/* What world/land_seams.c mixes anew once the cells around are there. The game thread changes w, gl_land_hand_over puts what is
 * new into `up` while the render thread is idle, and that one brings it to the card before its next frame. */
typedef struct GlLand {
    OskTerrainHeader h;           /* its weight_offsets lead to w */
    u8 w[4][OSK_TERRAIN_QUAD_VERTS * OSK_TERRAIN_QUAD_VERTS][4], up[4][OSK_TERRAIN_QUAD_VERTS * OSK_TERRAIN_QUAD_VERTS][4];
    u8 fresh;                     /* a bit for each quadrant that waits in up */
    u8 told;
} GlLand;
static OskGpuMesh s_land[128], s_land_up[128]; /* told of a change (game thread); for the card (render thread, from the hand-over on) */
static u32 s_nland, s_nland_up;

OskTerrainHeader *osk_gfx_land(OskGpuMesh h) {
    const GlMesh *g = gl_mesh_get(h);
    return g && g->land ? &g->land->h : NULL;
}
void osk_gfx_land_changed(const OskTerrainHeader *land) {
    GlLand *l = (GlLand *)(void *)land;
    if (l->told || s_nland == OSK_ARRAY_COUNT(s_land)) return;
    l->told = 1;
    s_land[s_nland++] = l->h.reserved[0];
    if (!osk_gfx_rt_on()) gl_land_hand_over(), gl_land_upload();
}
void gl_land_hand_over(void) {
    for (u32 i = 0; i < s_nland; i++) {
        GlMesh *g = gl_mesh_get(s_land[i]);
        GlLand *l = g ? g->land : NULL;
        if (!l) continue;
        for (u32 q = 0; q < 4; q++)
            if (memcmp(l->w[q], l->up[q], sizeof l->w[q])) memcpy(l->up[q], l->w[q], sizeof l->w[q]), l->fresh |= (u8)(1u << q);
        l->told = 0;
        if (l->fresh) s_land_up[s_nland_up++] = s_land[i];
    }
    s_nland = 0;
}
void gl_land_upload(void) {
    for (u32 i = 0; i < s_nland_up; i++) {
        GlMesh *g = gl_mesh_get(s_land_up[i]);
        GlLand *l = g ? g->land : NULL;
        if (!l) continue;
        for (u32 q = 0; q < 4; q++)
            if (l->fresh >> q & 1u) gl_vbo(g->vbo), glBufferSubData(GL_ARRAY_BUFFER, (GLintptr)g->subs[q].weight_off, (GLsizeiptr)sizeof l->up[q], l->up[q]);
        l->fresh = 0;
    }
    s_nland_up = 0;
}

static OskGpuMesh terrain_create(void *user, void *cookie, const OskGpuTexture layer_tex[4][5]) {
    Pend *c = (Pend *)cookie;
    const u8 *p = (const u8 *)c->p;
    const OskTerrainHeader *h = (const OskTerrainHeader *)p;
    const u32 nv = OSK_TERRAIN_QUAD_VERTS * OSK_TERRAIN_QUAD_VERTS;
    int bad = c->size < sizeof *h || h->magic != OSK_TERRAIN_MAGIC || h->vertex_format != OSK_VF_TERRAIN ||
              (u64)h->index_offset + (u64)h->index_count * 2 > c->size;
    for (int q = 0; !bad && q < 4; q++)
        bad = (u64)h->quad[q].vertex_offset + nv * 16 > c->size || (u64)h->quad[q].weight_offset + nv * 4 > c->size;
    if (bad) { OSK_LOGE("terrain_create: invalid header"); return 0; }
    GlMesh *g;
    const OskGpuMesh hd = mesh_new(&g);
    if (!hd) return 0;
    g->terrain = 1;
    g->layout = OSK_VF_TERRAIN;
    g->sub_count = 4;
    memcpy(g->pos_scale, h->pos_scale, 12);
    memcpy(g->pos_bias, h->pos_bias, 12);
    g->subs = (GlSub *)calloc(4, sizeof *g->subs);
    if (!g->subs) { mesh_kill(g); return 0; }
    const f32 uvs = 24.f / (f32)OSK_CELL_SIZE, x0 = (f32)h->grid_x * OSK_CELL_SIZE, y0 = (f32)h->grid_y * OSK_CELL_SIZE;
    const f32 half = OSK_CELL_SIZE * .5f;
    for (int q = 0; q < 4; q++) {
        GlSub *d = &g->subs[q];
        d->kind = K_TERRAIN;
        d->index_count = h->index_count;
        d->vertex_off = h->quad[q].vertex_offset;
        d->weight_off = h->quad[q].weight_offset;
        const f32 cx = x0 + half * ((q & 1) + .5f), cy = y0 + half * ((q >> 1) + .5f);
        const f32 r[4] = {cx, cy, .5f * (h->z_min + h->z_max), 0.f};
        memcpy(d->sphere, r, 16);
        d->sphere[3] = sqrtf(half * half * .5f + .25f * (h->z_max - h->z_min) * (h->z_max - h->z_min));
        for (int i = 0; i < 3; i++) d->mat[OSK_M_POS_SCALE][i] = h->pos_scale[i], d->mat[OSK_M_POS_BIAS][i] = h->pos_bias[i];
        /* whole repeats taken off so the coordinates stay small (the fragment unit has 20-bit floats) */
        d->mat[OSK_M_EXTRA0][0] = h->pos_scale[0] * uvs;
        d->mat[OSK_M_EXTRA0][1] = (h->pos_bias[0] - x0) * uvs - ((q & 1) ? 18.f : 6.f);
        d->mat[OSK_M_EXTRA0][2] = -h->pos_scale[1] * uvs;
        d->mat[OSK_M_EXTRA0][3] = -(h->pos_bias[1] - y0) * uvs + ((q >> 1) ? 18.f : 6.f);
    }
    /* its heights, for gl_land */
    f32 *land = (f32 *)malloc(33u * 33u * 4u);
    for (int q = 0; land && q < 4; q++)
        for (u32 i = 0; i < nv; i++) {
            const s16 *v = (const s16 *)(const void *)(p + h->quad[q].vertex_offset + i * 16u);
            const int x = (int)((v[0] * g->pos_scale[0] + g->pos_bias[0] - x0) / 128.f + .5f), y = (int)((v[1] * g->pos_scale[1] + g->pos_bias[1] - y0) / 128.f + .5f);
            if (x >= 0 && y >= 0 && x < 33 && y < 33) land[y * 33 + x] = v[2] * g->pos_scale[2] + g->pos_bias[2];
        }
    gl_shade_hold(1);
    g->cpu = (u8 *)land, g->bmin[0] = x0, g->bmin[1] = y0;
    gl_shade_hold(0);
    g->land = (GlLand *)malloc(sizeof *g->land);
    if (g->land) {
        GlLand *l = g->land;
        l->h = *h, l->h.reserved[0] = hd, l->fresh = l->told = 0;
        for (u32 q = 0; q < 4; q++) {
            memcpy(l->w[q], p + h->quad[q].weight_offset, sizeof l->w[q]);
            memcpy(l->up[q], l->w[q], sizeof l->w[q]);
            l->h.quad[q].weight_offset = (u32)((const u8 *)l->w[q] - (const u8 *)&l->h);
        }
    }
    terrain_tex(g, layer_tex);
    mesh_buffers(g, p, c->size, p + h->index_offset, h->index_count * 2);
    pend_free(user, cookie);
    return hd;
}
const f32 *gl_land(int gx, int gy) {
    const f32 x = (f32)gx * OSK_CELL_SIZE, y = (f32)gy * OSK_CELL_SIZE;
    for (u32 i = 0; i < MAX_MESH; i++)
        if (s_mesh[i].used && s_mesh[i].terrain && s_mesh[i].cpu && s_mesh[i].bmin[0] == x && s_mesh[i].bmin[1] == y) return (const f32 *)(const void *)s_mesh[i].cpu;
    return NULL;
}
static void terrain_set_textures(void *user, OskGpuMesh h, const OskGpuTexture t[4][5]) {
    (void)user;
    GlMesh *g = gl_mesh_get(h);
    if (g && g->terrain) terrain_tex(g, t);
}

/* the same on the thread that owns the context (gles_rt.c) */
typedef struct ResCall { void *user, *cookie; const void *t; u32 mip, r; int kind; } ResCall;
static void res_run(void *a) {
    ResCall *c = (ResCall *)a;
    c->r = c->kind == 0 ? mesh_create(c->user, c->cookie, (const OskMaterialTextures *)c->t) :
           c->kind == 1 ? tex_create(c->user, c->cookie, c->mip) : terrain_create(c->user, c->cookie, (const OskGpuTexture (*)[5])c->t);
}
static u32 res_call(int kind, void *user, void *cookie, const void *t, u32 mip) {
    ResCall c = {user, cookie, t, mip, 0, kind};
    gl_call(res_run, &c);
    return c.r;
}
static OskGpuMesh rc_mesh(void *u, void *c, const OskMaterialTextures *t) { return res_call(0, u, c, t, 0); }
static OskGpuTexture rc_tex(void *u, void *c, u32 mip) { return res_call(1, u, c, NULL, mip); }
static OskGpuMesh rc_terrain(void *u, void *c, const OskGpuTexture t[4][5]) { return res_call(2, u, c, t, 0); }
void gl_api_destroy_now(u32 h, int tex) { if (tex) tex_destroy(NULL, h); else mesh_destroy(NULL, h); }
static void rc_mesh_del(void *u, OskGpuMesh h) { if (!gl_later_destroy(h, 0)) mesh_destroy(u, h); }
static void rc_tex_del(void *u, OskGpuTexture h) { if (!gl_later_destroy(h, 1)) tex_destroy(u, h); }
static void rc_mesh_tex(void *u, OskGpuMesh h, const OskMaterialTextures *t) { osk_gfx_rt_sync(); mesh_set_textures(u, h, t); }
static void rc_terrain_tex(void *u, OskGpuMesh h, const OskGpuTexture t[4][5]) { osk_gfx_rt_sync(); terrain_set_textures(u, h, t); }

static const OskGpuApi s_api = {NULL, pend_alloc, pend_free, rc_mesh, rc_mesh_del, pend_alloc, pend_free, rc_tex, rc_tex_del,
                                pend_alloc, pend_free, rc_terrain, rc_mesh_del, rc_mesh_tex, rc_terrain_tex};
const OskGpuApi *osk_gfx_gpu_api(void) { return &s_api; }

int gl_res_init(void) {
    static const u8 w[4] = {255, 255, 255, 255}, n[4] = {128, 128, 255, 255};
    g_gl.white_h = gl_tex_make(w, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, 1);
    g_gl.flat_h = gl_tex_make(n, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, 1);
    static const u32 k_black = 0xFF000000u;
    g_gl.black_h = gl_tex_make(&k_black, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, 1);
    return g_gl.white_h && g_gl.flat_h ? 0 : -1;
}

void osk_gfx_suggest_budgets(u32 *mesh_mb, u32 *texture_mb, u32 *terrain_mb) { *mesh_mb = 40, *texture_mb = 80, *terrain_mb = 4; }
