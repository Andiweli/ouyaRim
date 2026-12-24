/* Sky: dome, stars and moons, weather models, clouds, sun (port of vita/gfx_sky.c). */
#include "gles.h"
#include <osk/sky.h>
#include <stdlib.h>

#define SEGS 32
static const f32 k_rings[] = {-90, -30, -8, 0, 2.1f, 3.6f, 5.6f, 9.7f, 14.5f, 18, 19.4f, 26.8f, 34.9f, 47, 59.1f, 74, 90};
static const f32 k_hor[] = {1, 1, 1, 1, 1, .93f, .79f, .46f, .15f, .02f, .01f, 0, 0, 0, 0, 0, 0};
static const f32 k_up[] = {0, 0, 0, 0, 0, 0, 0, 0, 0, .02f, .02f, .29f, .55f, .82f, .94f, .99f, 1};
#define RINGS 17

typedef struct SV { f32 p[3], uv[2]; u8 c[4]; } SV;
typedef struct Layer { u32 voff, ifirst, icount; f32 us[2], uo[2]; } Layer;
typedef struct Geo { GLuint vb, ib; u32 n; Layer l[32]; } Geo;
static GLuint s_dvb, s_dib, s_qvb;
static u32 s_dn;
static Geo s_cl, s_st;
static OskSkyCloudDraw s_cd[32];
static u32 s_ncd;
static OskSkyNightDraw s_night;
static OskSkyStaticDraw s_sd[OSK_SKY_STATIC_DRAWS];
static u32 s_nsd;
void gl_draw_far(const OskSkyStaticDraw *s);

int gl_sky_init(void) {
    static SV v[RINGS * (SEGS + 1)];
    static u16 ix[(RINGS - 1) * SEGS * 6];
    for (u32 r = 0; r < RINGS; r++)
        for (u32 s = 0; s <= SEGS; s++) {
            const f32 e = k_rings[r] * .017453293f, a = (f32)s / SEGS * 6.2831853f;
            SV *o = &v[r * (SEGS + 1) + s];
            o->p[0] = cosf(e) * cosf(a), o->p[1] = cosf(e) * sinf(a), o->p[2] = sinf(e);
            o->c[0] = (u8)(k_up[r] * 255.f + .5f), o->c[1] = (u8)(k_hor[r] * 255.f + .5f), o->c[2] = (u8)(255 - o->c[0] - o->c[1]), o->c[3] = 255;
        }
    for (u32 r = 0; r < RINGS - 1; r++)
        for (u32 s = 0; s < SEGS; s++) {
            const u16 a = (u16)(r * (SEGS + 1) + s), b = (u16)(a + 1), c = (u16)(a + SEGS + 1), d = (u16)(c + 1), q[6] = {a, d, b, a, c, d};
            memcpy(ix + s_dn, q, sizeof q);
            s_dn += 6;
        }
    SV q[4];
    memset(q, 0, sizeof q);
    for (u32 i = 0; i < 4; i++) {
        q[i].p[0] = i & 1 ? 1.f : -1.f, q[i].p[1] = i & 2 ? -1.f : 1.f, q[i].p[2] = 1.f;
        q[i].uv[0] = i & 1, q[i].uv[1] = i >> 1;
        memset(q[i].c, 255, 4);
    }
    glGenBuffers(1, &s_dvb); gl_vbo(s_dvb); glBufferData(GL_ARRAY_BUFFER, sizeof v, v, GL_STATIC_DRAW);
    glGenBuffers(1, &s_dib); gl_ibo(s_dib); glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof ix, ix, GL_STATIC_DRAW);
    glGenBuffers(1, &s_qvb); gl_vbo(s_qvb); glBufferData(GL_ARRAY_BUFFER, sizeof q, q, GL_STATIC_DRAW);
    return 0;
}

static int layers_set(Geo *g, const void *pl, u32 size, u32 max) {
    if (g->vb) {
        g_gl.vbo = g_gl.ibo = ~0u;
        glDeleteBuffers(1, &g->vb);
        glDeleteBuffers(1, &g->ib);
    }
    memset(g, 0, sizeof *g);
    if (!pl) return 0;
    const OskSkyHeader *h = (const OskSkyHeader *)pl;
    if (osk_sky_validate(pl, size) < 0 || h->layer_count > max || h->layer_count > 32) { OSK_LOGE("sky: invalid payload"); return -1; }
    const u8 *p = (const u8 *)pl;
    glGenBuffers(1, &g->vb);
    gl_vbo(g->vb);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(h->vertex_count * OSK_SKY_VERTEX_STRIDE), p + h->vertex_offset, GL_STATIC_DRAW);
    glGenBuffers(1, &g->ib);
    gl_ibo(g->ib);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)(h->index_count * 2), p + h->index_offset, GL_STATIC_DRAW);
    const OskSkyLayer *l = (const OskSkyLayer *)(p + h->layer_offset);
    for (u32 i = 0; i < h->layer_count; i++) {
        g->l[i] = (Layer){l[i].vertex_first * OSK_SKY_VERTEX_STRIDE, l[i].index_first, l[i].index_count,
                          {l[i].uv_scale[0], l[i].uv_scale[1]}, {l[i].uv_offset[0], l[i].uv_offset[1]}};
    }
    g->n = h->layer_count;
    return 0;
}
typedef struct LayerCall { Geo *g; const void *p; u32 size, max; int r; } LayerCall;
static void layers_run(void *a) { LayerCall *c = (LayerCall *)a; c->r = layers_set(c->g, c->p, c->size, c->max); }
int osk_gfx_set_sky_cloud_mesh(const void *p, u32 size) { LayerCall c = {&s_cl, p, size, OSK_SKY_MAX_LAYERS, 0}; gl_call(layers_run, &c); return c.r; }
int osk_gfx_set_sky_star_mesh(const void *p, u32 size) { LayerCall c = {&s_st, p, size, OSK_SKY_MAX_STAR_LAYERS, 0}; gl_call(layers_run, &c); return c.r; }
void osk_gfx_set_sky_night(const OskSkyNightDraw *n) { if (n) s_night = *n; else memset(&s_night, 0, sizeof s_night); }
void osk_gfx_set_sky_textures(OskGpuTexture a, OskGpuTexture b) { (void)a; (void)b; }
void osk_gfx_set_sky_statics(const OskSkyStaticDraw *d, u32 n) {
    s_nsd = !d ? 0 : n < OSK_SKY_STATIC_DRAWS ? n : OSK_SKY_STATIC_DRAWS;
    if (s_nsd) memcpy(s_sd, d, s_nsd * sizeof *d);
}
void osk_gfx_set_sky_clouds(const OskSkyCloudDraw *l, u32 n) {
    s_ncd = !l ? 0 : n < 32 ? n : 32;
    if (s_ncd) memcpy(s_cd, l, s_ncd * sizeof *l);
}

static void sky_state(int blend) {
    gl_blend(blend);
    gl_depth(1, 0);
    gl_cull(0);
    gl_poly_offset(0);
    g_gl.ex.sky_draws++;
}
static void own_pointers(GLuint vb) {
    gl_attribs(g_gl.prog->attribs);
    gl_vbo(vb);
    glVertexAttribPointer(A_POS, 3, GL_FLOAT, GL_FALSE, sizeof(SV), (void *)0);
    glVertexAttribPointer(A_UV, 2, GL_FLOAT, GL_FALSE, sizeof(SV), (void *)12);
    glVertexAttribPointer(A_COL, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(SV), (void *)20);
}
static const f32 k_id[12] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
static f32 s_D[8][4];

/* One layer: colour = tex * mul.rgb + add, alpha = tex * mul.a * vertex alpha */
static void layer(const Layer *l, const Geo *g, OskGpuTexture t, const f32 *W, const f32 mul[4], const f32 add[3], const f32 *scroll, int blend, u8 clamp) {
    GlProg *p = gl_prog(K_SKYLAYER);
    gl_use(p);
    glUniform4fv(p->uD, 8, s_D[0]);
    glUniform4fv(p->uW, 3, W);
    f32 mt[8][4];
    memset(mt, 0, sizeof mt);
    for (int i = 0; i < 2; i++) mt[5][i] = l ? l->us[i] : 1.f, mt[5][2 + i] = (l ? l->uo[i] : 0.f) + (scroll ? scroll[i] : 0.f);
    glUniform4fv(p->uMt, 8, mt[0]);
    glUniform4fv(p->uX, 1, mul);
    glUniform4f(p->uRef, add[0], add[1], add[2], 0.f);
    gl_bind_tex(0, t, g_gl.white_h, clamp);
    sky_state(blend);
    if (!l) {
        own_pointers(s_qvb);
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
        gl_count_draw(2);
        return;
    }
    gl_attribs(p->attribs);
    gl_vbo(g->vb);
    gl_ibo(g->ib);
    const u8 *b = (const u8 *)(uintptr_t)l->voff; /* OSK_VF_STATIC */
    glVertexAttribPointer(A_POS, 3, GL_SHORT, GL_TRUE, OSK_SKY_VERTEX_STRIDE, b);
    glVertexAttribPointer(A_UV, 2, 0x8D61, GL_FALSE, OSK_SKY_VERTEX_STRIDE, b + 12);
    glVertexAttribPointer(A_COL, 4, GL_UNSIGNED_BYTE, GL_TRUE, OSK_SKY_VERTEX_STRIDE, b + 16);
    glDrawElements(GL_TRIANGLES, (GLsizei)l->icount, GL_UNSIGNED_SHORT, (void *)(uintptr_t)(l->ifirst * 2));
    gl_count_draw(l->icount / 3);
}

static void facing(f32 W[12], const f32 d[3], f32 half) {
    const f32 h = sqrtf(d[0] * d[0] + d[1] * d[1]);
    f32 r[3] = {1, 0, 0}, u[3] = {0, 1, 0};
    if (h > 1e-3f) {
        r[0] = d[1] / h, r[1] = -d[0] / h;
        u[0] = -d[0] * d[2] / h, u[1] = -d[1] * d[2] / h, u[2] = h;
    }
    for (int i = 0; i < 3; i++) W[i * 4] = r[i] * half, W[i * 4 + 1] = u[i] * half, W[i * 4 + 2] = d[i], W[i * 4 + 3] = 0.f;
}
static int seen(const f32 *c) { return c[0] > .03f || c[1] > .03f || c[2] > .03f; }

void gl_draw_sky(const OskFrameView *v) {
    static const f32 id[3][4] = {{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}}, zero[3];
    const f32(*G)[4] = v->env_valid ? (const f32(*)[4])v->grade : id;
    const f32 ss = v->env_valid ? v->sky_color[0][3] : 0.f;
    memset(s_D, 0, sizeof s_D);
    memcpy(s_D, g_gl.vp, 64);
#ifdef OSK_PROF
    { static u32 n; static f32 lx, ly, mx; const f32 x = s_D[0][3] * 480.f, y = s_D[1][3] * 272.f, d = fabsf(x - lx) + fabsf(y - ly);
      lx = x, ly = y; if (d > mx) mx = d; if (++n % 150 == 0) OSK_LOGI("sky jump: up to %.2f pixels from one picture to the next", mx), mx = 0.f; }
#endif
    /* The sky is one unit away: the camera's rounding left in the translation (0.004 at Helgen, new in every picture that
     * the camera moves) is nothing for the land, but shakes the clouds by pixels. */
    for (int r = 0; r < 4; r++) s_D[r][3] = 0.f;
    GlProg *p = gl_prog(K_SKY);
    gl_use(p);
    glUniform4fv(p->uD, 8, s_D[0]);
    sky_state(-1);
    own_pointers(s_dvb);
    gl_ibo(s_dib);
    glDrawElements(GL_TRIANGLES, (GLsizei)s_dn, GL_UNSIGNED_SHORT, (void *)0);
    gl_count_draw(s_dn / 3);

    if (s_st.n) { /* night */
        if (seen(s_night.stars_color)) {
            f32 W[12], m[4], a[3];
            for (int r = 0; r < 3; r++) {
                for (int c = 0; c < 3; c++) W[r * 4 + c] = s_night.stars_rot[r * 3 + c];
                W[r * 4 + 3] = 0.f;
                m[r] = G[r][0] * s_night.stars_color[0] + G[r][1] * s_night.stars_color[1] + G[r][2] * s_night.stars_color[2];
                a[r] = (G[r][0] + G[r][1] + G[r][2]) * ss;
            }
            m[3] = 1.f;
            for (u32 i = 0; i < s_st.n && i < s_night.star_layers; i++)
                if (s_night.stars_tex[i] && s_st.l[i].icount) layer(&s_st.l[i], &s_st, s_night.stars_tex[i], W, m, a, NULL, BL_ADD_A, 0);
        }
        for (u32 i = 0; i < s_night.moon_count && i < 2; i++) {
            const OskSkyMoonDraw *o = &s_night.moons[i];
            if (!o->texture || !seen(o->color) || o->dir[0] * o->dir[0] + o->dir[1] * o->dir[1] < 1e-6f) continue;
            f32 W[12], m[4] = {0, 0, 0, 1.f};
            for (int r = 0; r < 3; r++) m[r] = G[r][0] * o->color[0] + G[r][1] * o->color[1] + G[r][2] * o->color[2];
            facing(W, o->dir, o->half_size);
            layer(NULL, NULL, o->texture, W, m, zero, NULL, BL_ADD_A, 3);
        }
    }
    if (s_nsd) { /* models that far away: without the translation too */
        f32 t[4];
        for (int r = 0; r < 4; r++) t[r] = g_gl.vp[r][3], g_gl.vp[r][3] = 0.f;
        for (u32 i = 0; i < s_nsd; i++) gl_draw_far(&s_sd[i]);
        for (int r = 0; r < 4; r++) g_gl.vp[r][3] = t[r];
    }
    { /* sun: before the clouds, which cover it */
        const f32 *d = v->env_valid ? v->sun_disc_dir : v->sun_dir;
        const f32 *c = g_gl.fb.v[F_DISC], fd = -(d[0] * v->view[8] + d[1] * v->view[9] + d[2] * v->view[10]);
        if ((c[0] > .004f || c[1] > .004f || c[2] > .004f) && d[2] > -.25f && fd > -.1f) {
            f32 W[12];
            facing(W, d, .55f);
            p = gl_prog(K_SUN);
            gl_use(p);
            glUniform4fv(p->uD, 8, s_D[0]);
            glUniform4fv(p->uW, 3, W);
            const f32 k = g_gl.fb.v[F_GRADE1][3];
            glUniform4f(p->uX, c[0] * k, c[1] * k, c[2] * k, v->env_valid ? v->sun_disc[3] : .25f);
            sky_state(BL_ADD_A);
            own_pointers(s_qvb);
            glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
            gl_count_draw(2);
        }
    }
    for (u32 i = 0; i < s_ncd; i++) {
        const OskSkyCloudDraw *c = &s_cd[i];
        if (c->layer >= s_cl.n || !c->texture || !(c->alpha > .02f) || !s_cl.l[c->layer].icount) continue;
        f32 m[4], a[3];
        for (int r = 0; r < 3; r++) {
            m[r] = G[r][0] * c->color[0] + G[r][1] * c->color[1] + G[r][2] * c->color[2];
            a[r] = G[r][3] + (G[r][0] + G[r][1] + G[r][2]) * ss;
        }
#ifdef OSK_PROF
        { static u32 q; if (!i) q++; if (q % 300 < 14) OSK_LOGI("cloud f%u i%u/%u layer %u tex %u a %.4f col %.3f %.3f %.3f add %.3f %.3f %.3f scroll %.5f %.5f uvs %.2f %.2f uo %.2f %.2f", q, i, s_ncd, c->layer, (unsigned)c->texture, c->alpha, c->color[0], c->color[1], c->color[2], a[0], a[1], a[2], c->scroll[0], c->scroll[1], s_cl.l[c->layer].us[0], s_cl.l[c->layer].us[1], s_cl.l[c->layer].uo[0], s_cl.l[c->layer].uo[1]); }
#endif
        m[3] = c->alpha > 1.f ? 1.f : c->alpha;
        layer(&s_cl.l[c->layer], &s_cl, c->texture, k_id, m, a, c->scroll, BL_ALPHA, 0);
    }
}
