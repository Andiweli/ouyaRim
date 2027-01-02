/* PRIVATE: OpenGL ES 2 renderer (Tegra 3). gles_core.c: context, programs, frame; gles_res.c: meshes / textures / terrain;
 * gles_draw.c: osk_gfx_submit; gles_sky.c: sky; gles_ui.c: text, UI images, overlays; gles_stub.c: features left out. */
#ifndef OSK_GLES_H
#define OSK_GLES_H

#include <GLES2/gl2.h>
#include <GLES2/gl2ext.h>
#include <math.h>
#include <string.h>

#include "core/log.h"
#include "gfx/gfx.h"
#include "gfx/gfx_matanim.h"
#include "shaders/shader_abi.h"
#include "world/synth_mesh.h"
#include <osk/mesh_cells.h>
#include <osk/skin.h>
#include <osk/world.h>

#define OSK_MIN(a, b) ((a) < (b) ? (a) : (b))
#define OSK_MAX(a, b) ((a) > (b) ? (a) : (b))
#define UI_W 960
#define UI_H 544
#define MAX_TEX 8192u
#define MAX_MESH 8192u

/* ---- programs: kind | flags, compiled on first use ---- */
enum { K_LIT, K_TERRAIN, K_LODLAND, K_TREELOD, K_GRASS, K_WATER, K_EFFECT, K_PARTICLE, K_SKY, K_PRECIP, K_SKYLAYER, K_UI, K_MAPCLOUD, K_SHADOW, K_MEMBRANE, K_BLOOD,
       K_COUNT };
#define PF_AT (1u << 4)
#define PF_SKIN (1u << 5)
#define PF_PL2 (1u << 6)
#define PF_PL4 (1u << 7)
#define PF_TREE (1u << 8)
#define PF_HAIR (1u << 9)
#define PF_TINT (1u << 10)
#define PF_FACE (1u << 11)
#define PF_DETAIL (1u << 12)
#define PF_GLOW (1u << 13)
#define PF_SNOW (1u << 14)
#define PF_LODSNOW (1u << 15)
#define PF_NOVA (1u << 16)  /* vertex alpha is not opacity */
#define PF_CUT (1u << 17)
#define PF_PALC (1u << 18)
#define PF_PALA (1u << 19)
#define PF_ADD (1u << 20)
#define PF_FAR (1u << 21)   /* weather sky model: on the far plane, no fog */
#define PF_FALLOFF (1u << 22)
#define PF_SNOWPX PF_FALLOFF /* K_LIT, with PF_LODSNOW: the normal map says where the snow lies (lodsnowpx_f.cg) */
#define PF_FOLD (1u << 26)   /* fog is one value for the whole draw and already in the light constants; clip rows take aPos directly */
#define PF_LINFOG (1u << 27) /* with PF_FOLD: fog linear in the distance over the draw instead of flat */
#define PF_BONE8 (1u << 28)  /* with PF_SKIN: room for 8 / 24 bones instead of 64 */
#define PF_BONE24 (1u << 29)
#define PF_BATCH (1u << 30)  /* gles_batch.c: vertices in the world, share of the sun in aNrm.w */
#define PF_HOLES (1u << 31)  /* a second texture eats holes into it (OskBodyLook.holes) */
#define PF_SHADE PF_ADD      /* K_TERRAIN, K_LIT: the shadows of things lie on it (gles_shade.c) */
#define PF_EDGE PF_PALC      /* K_LIT, bodies: soft, rim and back light (shaders/inc_common.cg osk_edge_light) */
#define PF_LICHEN PF_GLOW    /* K_EFFECT: lichen_v.cg / lichen_f.cg */
#define PF_VEIL PF_LODSNOW   /* K_EFFECT: the clouds around the mountains, with a formula for their palette */
#define PF_FLOW PF_NOVA      /* K_WATER: its pattern runs along the mesh's texture coordinates (OSK_MAT_WATER_FLOW) */
#define PF_LAYERS(n) ((u32)(n) << 23) /* terrain, 1..5 */

typedef struct GlProg {
    u32 key;
    GLuint id;
    GLint uD, uMt, uF, uL, uB, uW, uEye, uV, uTint, uCut, uSn, uUp, uRows, uRef, uSun, uDisc, uX, uOff, uEd, uQ, uQp;
    u32 frame; /* frame block uploaded (g_gl.block_gen) */
    u8 attribs;
    f32 fv[5][4]; u8 fv_set[5];   /* last fragment constants (gl_frag4) */
} GlProg;

/* vertex attributes */
enum { A_POS, A_NRM, A_UV, A_COL, A_WT, A_BONE };

typedef struct GlTex {
    GLuint id;
    u16 w, h, gen;
    u8 used, wrap; /* OSK_CLAMP_* now set on the object */
    u8 npot, ready, wrap_set;
    u32 bytes;
} GlTex;

typedef struct GlSub {
    u32 index_first, index_count, vertex_off; /* index_first: in u16 units; vertex_off: bytes in the VBO */
    u32 lod_first[OSK_MESH_MAX_LODS], lod_count[OSK_MESH_MAX_LODS];
    f32 sphere[4];
    f32 mat[OSK_M_COUNT][4];
    u32 mflags;
    OskGpuTexture tex, glow, env, normal;
    u32 weight_off;               /* terrain */
    OskGpuTexture layer[5];
    u16 material, palette, smflags;
    u8 kind, cls, layers;
    u8 blend, bsrc, bdst;         /* blend: 0 opaque */
    u8 two_sided, no_z, decal, clamp, at, solid, soft, no_test, sheer; /* sheer: an alpha of 0 leaves nothing of it */
    u32 pflags;                   /* PF_* known from the material */
    const OskMatAnimTrack *tracks;
    u16 track_count;
} GlSub;

typedef struct GlMesh {
    u8 used, layout, synth, terrain, levels;
    u16 gen;
    u16 sub_count;
    GLuint vbo, ibo;
    GlSub *subs;
    f32 pos_scale[3], pos_bias[3], sphere[4], bmin[3], bmax[3], lod_err[OSK_MESH_MAX_LODS];
    OskMaterial *mats;
    struct OskMeshRuns *runs;     /* asset/mesh_runs.h, malloc'd */
    OskMeshCellRange *cells;      /* [1 + levels][sub_count] */
    void *anim;                   /* tracks + keys */
    const OskMatAnimKey *keys;
    f32 anim_time;
    u32 anim_state;               /* osk/castart.h, 0 = nobody said */
    u32 bytes;
    u8 *cpu;                      /* vertices and (at cpu_ib) indices of what can go into a batch */
    u32 cpu_ib;
    struct GlLand *land;          /* terrain: header and weights (gles_res.c) */
} GlMesh;

typedef struct GlFrame { /* the "uF" block, one vec4 per row */
    f32 v[18][4];
} GlFrame;
enum { F_SUN, F_FOGN, F_FOGF, F_FOGP, F_GRADE1, F_WIND, F_GWIND, F_EFF, F_LOD, F_CAM, F_SKY0, F_SKY1, F_SKY2, F_WATER, F_SUNDIR, F_DISC,
       F_LAND, F_GRASS, F_ROWS };

typedef struct GlState {
    int ready, in_frame;
    u32 frame, block_gen;
    int w, h;                     /* the surface */
    GlFrame fb;
    f32 V[4];                     /* luminance part of the grade */
    f32 vp[4][4];                 /* camera-relative world -> D3D clip */
    f32 clear[3];
    OskRenderStats st, last;
    OskGfxExtraStats ex;
    OskGfxConfig cfg;
    u32 dbg;
    f32 actor_lod_px;
    /* GL state cache */
    const GlProg *prog;
    GLuint tex[8];
    int unit;
    GLuint vbo, ibo;
    int blend, depth_write, cull, offset, depth_test;
    u32 attribs;
    u32 tex_bytes, mesh_bytes;
    GLuint white, flat;
    OskGpuTexture black_h; /* 0 0 0 1 */
    OskGpuTexture white_h, flat_h;
    int has_s3tc, has_hf;
} GlState;
extern GlState g_gl;

GlProg *gl_prog(u32 key);
void gl_use(GlProg *p);
void gl_frag4(GlProg *p, int slot, GLint loc, const f32 v[4]);
void gl_state_forget(void);
void gl_bind_tex(int unit, OskGpuTexture t, OskGpuTexture fallback, u8 clamp);
void gl_blend(int mode); /* -1 none, else src << 4 | dst (NiAlphaProperty codes) */
void gl_depth(int test, int write);
void gl_cull(int on);
void gl_poly_offset(int on);
void gl_vbo(GLuint b);
void gl_ibo(GLuint b);
void gl_attribs(u32 mask);

GlTex *gl_tex_get(OskGpuTexture h);
GlMesh *gl_mesh_get(OskGpuMesh h);
OskGpuTexture gl_tex_make(const void *px, u32 w, u32 h, GLenum fmt, GLenum type, int bilinear);
void gl_tex_free(OskGpuTexture h);
int gl_res_init(void);

void gl_batch_begin(void); /* gles_batch.c */
int gl_batch_add(const OskDrawItem *it, const GlSub *d, const GlMesh *g, u32 key, const OskMeshLodRange *runs, u32 nr, const f32 c[3], f32 r, f32 now);
void gl_batch_flush(void);
/* The cloud banks around the mountains: over a hundred see-through draws of one look. As they have one colour, their order among
 * themselves makes no difference, so a batch can take them (those behind everything else that is see-through). */
static inline int gl_veil_kind(const GlSub *d, u32 key) {
    return key == (K_EFFECT | PF_FALLOFF | PF_VEIL) && d->blend && d->bsrc == 6 && d->bdst == 7 && !d->no_test && !d->decal && !d->soft;
}
/* And all else that is see-through and stands still: the spray, foam and fast water of a river are hundreds of small pieces with a
 * dozen looks. They go into batches where they are too far away for their order to show (FX_NEAR, gles_draw.c). */
static inline int gl_fx_kind(const GlSub *d) { return d->kind == K_EFFECT && d->blend && !d->no_test && !d->decal && !d->soft; }
void gl_batch_draw_veil(const GlSub *d, u32 key, const f32 (*mb)[4], const f32 org[3], GLuint vbo, u32 first, u32 count);
void gl_batch_draw(const GlSub *d, u32 key, const u8 *tint, const f32 org[3], GLuint vbo, u32 first, u32 count, f32 d0, f32 d1, int shade);
f32 gl_clip_dist(const f32 c[3]); /* gles_draw.c */
f32 gl_px_scale(void); /* pixels = size / distance x this */
void gl_batch_info(u32 *batches, u32 *parts, u32 *kb);
void gl_fx_weather(const OskGfxWeather *w); /* gles_fx.c */
void gl_fx_precip(const OskFrameView *v);
void gl_fx_decals(const OskFrameView *v);
void gl_fx_blood(void);
void gl_frame_block(const OskFrameView *v);
void gl_draw_sky(const OskFrameView *v);
void gl_draw_sky_clouds(const OskFrameView *v);
int gl_sky_init(void);
u32 gl_sky_statics(const OskSkyStaticDraw **out);

int gl_ui_init(void);
void gl_ui_begin(void);
void gl_ui_flush(void);
void gl_fill(const f32 rgba[4]);

/* gles_rt.c: runs fn(arg) on the thread that owns the context and waits */
void gl_call(void (*fn)(void *), void *arg);
void gl_land_hand_over(void);     /* game thread, the render thread idle */
void gl_land_upload(void);        /* render thread */
void gl_save_picture(int begins); /* gles_ui.c: the end of a frame, before anything lies over the world, and the beginning of the next */
int gl_later_destroy(u32 handle, int tex);
int gl_rt_recorded(void);

void gl_count_draw(u32 tris);
void gl_submit_time(u32 us);

#define BL(s, d) ((s) << 4 | (d))
#define BL_ALPHA BL(6, 7)
#define BL_ADD_A BL(6, 0)
#define BL_CONST BL(11, 12) /* by glBlendColor's alpha */
#define BL_MUL BL(4, 1)
const f32 *gl_land(int gx, int gy); /* a cell's 33 x 33 heights, or NULL */
void gl_shade_frame(const OskFrameView *v, const OskDrawList *list); /* gles_shade.c */
int gl_shade_on(void);
void gl_shade_hold(int on);
void gl_shade_bind(GlProg *p, const f32 M[12]);
#define SHADE_FAR 3400.f /* how far away they end; what begins farther off does without */
/* what has a program for it: not leaves (they would only get darker), bodies (osk_gfx_sun_at) or distant mountains */
static inline int gl_shade_on_it(u32 key) {
    const u32 k = key & 15u;
    return k == K_TERRAIN || (k == K_LIT && (key & PF_FOLD) && !(key & (PF_SKIN | PF_TREE | PF_HAIR | PF_TINT | PF_FACE | PF_DETAIL | PF_GLOW | PF_LODSNOW | PF_CUT | PF_EDGE | PF_FAR | PF_FALLOFF | PF_HOLES)));
}
#endif
