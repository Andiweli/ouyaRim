/* OSKA00001 - GXM bring-up + microbenchmarks for the OpenSK-Vita renderer (engine/gfx).
 *
 * 1. Loads app0:bench/test.osk through the OskGpuApi zero-copy path (alloc -> sceIoRead into GPU memory
 *    -> create), exactly like engine/asset will.
 * 2. Renders verification scenes and dumps them to ux0:data/opensk/bench_<scene>.bmp.
 * 3. Runs microbenchmarks; results -> ux0:data/opensk/bench_gxm.csv, log -> ux0:data/opensk/bench_gxm_log.txt.
 * All timings from Vita3K are EMULATOR numbers (correctness only).
 */
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/clib.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/power.h>

#include <osk/hash.h>
#include <osk/pak.h>
#include <osk/world.h>

#include "gfx/gfx.h"
#include "gfx/gfx_bench.h"
#include "real.h"
#include "skin.h"

#define DATA_DIR "ux0:data/opensk"
#define PAK_PATH "app0:bench/test.osk"

/* ------------------------------------------------------------------------------------------------ */
/* log                                                                                               */

static SceUID s_log = -1;

static void log_sink(const char *msg) {
    sceClibPrintf("%s", msg);
    if (s_log >= 0) sceIoWrite(s_log, msg, strlen(msg));
}

static void blog(const char *fmt, ...) {
    char buf[512];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    log_sink(buf);
}

static u64 now_us(void) { return sceKernelGetProcessTimeWide(); }

/* ------------------------------------------------------------------------------------------------ */
/* pak                                                                                               */

static SceUID s_pak = -1;
static OskPakHeader s_hdr;
static OskPakEntry s_toc[64];

static int pak_open(void) {
    s_pak = sceIoOpen(PAK_PATH, SCE_O_RDONLY, 0);
    if (s_pak < 0) { blog("cannot open %s: 0x%08X\n", PAK_PATH, s_pak); return -1; }
    if (sceIoRead(s_pak, &s_hdr, sizeof s_hdr) != sizeof s_hdr || s_hdr.magic != OSK_PAK_MAGIC || s_hdr.entry_count > 64) {
        blog("bad pak header\n");
        return -1;
    }
    sceIoLseek(s_pak, (SceOff)s_hdr.toc_offset, SCE_SEEK_SET);
    sceIoRead(s_pak, s_toc, s_hdr.entry_count * sizeof(OskPakEntry));
    blog("pak: %u entries\n", s_hdr.entry_count);
    return 0;
}

static const OskPakEntry *pak_find(u64 key) {
    for (u32 i = 0; i < s_hdr.entry_count; i++) if (s_toc[i].key == key) return &s_toc[i];
    return NULL;
}

static int pak_read(const OskPakEntry *e, u64 off, void *dst, u32 size) {
    sceIoLseek(s_pak, (SceOff)(e->offset + off), SCE_SEEK_SET);
    return sceIoRead(s_pak, dst, size) == (int)size ? 0 : -1;
}

/* ------------------------------------------------------------------------------------------------ */
/* asset loading through OskGpuApi                                                                   */

static const OskGpuApi *api;

typedef struct TexEntry { u64 key; OskGpuTexture h; } TexEntry;
static TexEntry s_texs[32];
static u32 s_tex_count;

static OskGpuTexture load_texture(const char *name, u32 first_mip, int tail_only) {
    const OskPakEntry *e = pak_find(osk_path_key(name));
    if (!e) { blog("missing texture %s\n", name); return 0; }
    void *cookie;
    u32 size = e->size;
    OskTextureHeader th;
    pak_read(e, 0, &th, sizeof th);
    if (tail_only && first_mip) size = th.data_offset + (th.data_size - th.mip_offset[first_mip]);
    u8 *dst = (u8 *)api->texture_alloc(api->user, size, &cookie);
    if (!dst) { blog("texture_alloc(%u) failed\n", size); return 0; }
    if (tail_only && first_mip) {
        /* header + only the tail: level first_mip lands at data_offset */
        pak_read(e, 0, dst, th.data_offset);
        pak_read(e, th.data_offset + th.mip_offset[first_mip], dst + th.data_offset, size - th.data_offset);
    } else {
        pak_read(e, 0, dst, size);
    }
    OskGpuTexture h = api->texture_create(api->user, cookie, first_mip);
    if (!h) { api->texture_alloc_cancel(api->user, cookie); blog("texture_create %s failed\n", name); return 0; }
    blog("texture %s: %ux%u fmt %u mips %u first_mip %u%s (%u B)\n", name, th.width, th.height, th.format, th.mip_count,
         first_mip, tail_only ? " tail-only" : "", size);
    if (!first_mip && s_tex_count < 32) { s_texs[s_tex_count].key = e->key; s_texs[s_tex_count++].h = h; }
    return h;
}

static OskGpuTexture find_tex(u64 key) {
    for (u32 i = 0; i < s_tex_count; i++) if (s_texs[i].key == key) return s_texs[i].h;
    return 0;
}

static OskGpuMesh load_mesh(const char *name, OskGpuTexture override_diffuse) {
    const OskPakEntry *e = pak_find(osk_path_key(name));
    if (!e) { blog("missing mesh %s\n", name); return 0; }
    void *cookie;
    u8 *dst = (u8 *)api->mesh_alloc(api->user, e->size, &cookie);
    if (!dst) { blog("mesh_alloc(%u) failed\n", e->size); return 0; }
    pak_read(e, 0, dst, e->size);
    const OskMeshHeader *h = (const OskMeshHeader *)dst;
    OskMaterialTextures mt[8];
    memset(mt, 0, sizeof mt);
    const OskMaterial *mat = (const OskMaterial *)(dst + h->material_offset);
    for (u32 i = 0; i < h->material_count && i < 8; i++)
        mt[i].diffuse = override_diffuse ? override_diffuse : find_tex(mat[i].diffuse_key);
    u32 verts = h->vertex_count, tris = h->index_count / 3;
    OskGpuMesh m = api->mesh_create(api->user, cookie, mt);
    if (!m) { api->mesh_alloc_cancel(api->user, cookie); blog("mesh_create %s failed\n", name); return 0; }
    blog("mesh %s: %u verts %u tris (%u B)\n", name, verts, tris, e->size);
    return m;
}

static OskGpuMesh load_terrain(OskGpuTexture base) {
    const OskPakEntry *e = pak_find(osk_synth_key(OSK_ASSET_TERRAIN, 0x3C, 0, 0));
    if (!e) return 0;
    void *cookie;
    u8 *dst = (u8 *)api->terrain_alloc(api->user, e->size, &cookie);
    if (!dst) return 0;
    pak_read(e, 0, dst, e->size);
    OskGpuTexture layers[4][5];
    memset(layers, 0, sizeof layers);
    for (int q = 0; q < 4; q++) layers[q][0] = base;
    OskGpuMesh m = api->terrain_create(api->user, cookie, layers);
    if (!m) api->terrain_alloc_cancel(api->user, cookie);
    blog("terrain: %s (%u B)\n", m ? "ok" : "FAILED", e->size);
    return m;
}

/* f32 sphere for the vertex-format test: bench-owned GPU memory */
static OskGpuMesh load_sphere_f32(OskGpuTexture tex, u32 *tris) {
    const OskPakEntry *e = pak_find(osk_path_key("bench/sphere_f32.raw"));
    if (!e) return 0;
    u8 *dst = (u8 *)gfx_bench_gpu_alloc(e->size, 128);
    if (!dst) return 0;
    pak_read(e, 0, dst, e->size);
    u32 nv = ((u32 *)dst)[0], ni = ((u32 *)dst)[1];
    const u16 *ib = (const u16 *)(dst + OSK_ALIGN_UP(16 + nv * 36, 16));
    *tris = ni / 3;
    return gfx_bench_mesh(dst + 16, ib, ni, 8, "bringup_static_v", "bringup_static_f", tex, NULL);
}

/* ------------------------------------------------------------------------------------------------ */
/* math (row-major, column vectors, D3D clip space: z_clip in [0, w], D-007)                                                   */

static void mat_mul(float *o, const float *a, const float *b) {
    float t[16];
    for (int r = 0; r < 4; r++)
        for (int c = 0; c < 4; c++)
            t[r * 4 + c] = a[r * 4 + 0] * b[0 * 4 + c] + a[r * 4 + 1] * b[1 * 4 + c] + a[r * 4 + 2] * b[2 * 4 + c] + a[r * 4 + 3] * b[3 * 4 + c];
    memcpy(o, t, sizeof t);
}

static void make_view(OskFrameView *v, const float eye[3], const float at[3], float fovy, float zn, float zf) {
    memset(v, 0, sizeof *v);
    float f[3] = {at[0] - eye[0], at[1] - eye[1], at[2] - eye[2]};
    float l = sqrtf(f[0] * f[0] + f[1] * f[1] + f[2] * f[2]);
    for (int i = 0; i < 3; i++) f[i] /= l;
    const float up[3] = {0, 0, 1};
    float s[3] = {f[1] * up[2] - f[2] * up[1], f[2] * up[0] - f[0] * up[2], f[0] * up[1] - f[1] * up[0]};
    l = sqrtf(s[0] * s[0] + s[1] * s[1] + s[2] * s[2]);
    for (int i = 0; i < 3; i++) s[i] /= l;
    float u[3] = {s[1] * f[2] - s[2] * f[1], s[2] * f[0] - s[0] * f[2], s[0] * f[1] - s[1] * f[0]};
    float V[16] = {s[0], s[1], s[2], -(s[0] * eye[0] + s[1] * eye[1] + s[2] * eye[2]),
                   u[0], u[1], u[2], -(u[0] * eye[0] + u[1] * eye[1] + u[2] * eye[2]),
                   -f[0], -f[1], -f[2], (f[0] * eye[0] + f[1] * eye[1] + f[2] * eye[2]),
                   0, 0, 0, 1};
    float a = 960.0f / 544.0f, c = 1.0f / tanf(fovy * 0.5f);
    float P[16] = {c / a, 0, 0, 0, 0, c, 0, 0, 0, 0, zf / (zn - zf), zf * zn / (zn - zf), 0, 0, -1, 0};
    memcpy(v->view, V, sizeof V);
    memcpy(v->proj, P, sizeof P);
    mat_mul(v->view_proj, P, V);
    memcpy(v->cam_pos, eye, 12);
    v->fov_y = fovy;
    v->z_near = zn;
    v->z_far = zf;
    float sd[3] = {0.4f, 0.3f, 0.86f};
    l = sqrtf(sd[0] * sd[0] + sd[1] * sd[1] + sd[2] * sd[2]);
    for (int i = 0; i < 3; i++) v->sun_dir[i] = sd[i] / l;
    v->sun_color[0] = 1.0f; v->sun_color[1] = 0.95f; v->sun_color[2] = 0.85f;
    v->ambient_color[0] = 0.30f; v->ambient_color[1] = 0.32f; v->ambient_color[2] = 0.38f;
    v->fog_color[0] = 0.55f; v->fog_color[1] = 0.62f; v->fog_color[2] = 0.70f;
    v->fog_near = zf * 0.5f;
    v->fog_far = zf;
}

static void ndc_view(OskFrameView *v) {
    memset(v, 0, sizeof *v);
    for (int i = 0; i < 4; i++) v->view[i * 5] = v->proj[i * 5] = v->view_proj[i * 5] = 1.0f;
    v->view_proj[11] = 0.5f; /* NDC-plane geometry (z = 0) lands at depth 0.5, clear of the near plane */
    v->sun_dir[2] = 1.0f;
    v->sun_color[0] = v->sun_color[1] = v->sun_color[2] = 0.8f;
    v->ambient_color[0] = v->ambient_color[1] = v->ambient_color[2] = 0.2f;
}

static void world_trs(float *w, float sx, float sy, float sz, float tx, float ty, float tz) {
    memset(w, 0, 12 * sizeof(float));
    w[0] = sx; w[5] = sy; w[10] = sz;
    w[3] = tx; w[7] = ty; w[11] = tz;
}

/* ------------------------------------------------------------------------------------------------ */
/* scene state                                                                                       */

#define MAX_ITEMS 8192
static OskDrawItem s_items[MAX_ITEMS];
static float s_worlds[MAX_ITEMS][12];
static OskDrawList s_list = {s_items, 0, MAX_ITEMS};

static struct {
    OskGpuMesh cube, cube_b, sphere, sphere_f32, terrain;
    OskGpuMesh quad_ubc1, quad_rgba8, quad_leaves, quad_leaves_alpha, quad_grad_ubc1, quad_grad_rgba8, quad_wide, quad_tall;
    OskGpuMesh quad_tail, quad_tail_only, quad_uniform;
    OskGpuMesh skin, skin_nm;
    OskGpuTexture grad_ubc1, grad_rgba8, tail2, tail_only1;
    u32 sphere_tris;
} A;

static void add_item(OskGpuMesh m, u64 key, int world) {
    if (s_list.count >= MAX_ITEMS) return;
    OskDrawItem *it = &s_items[s_list.count++];
    it->sort_key = key;
    it->mesh = m;
    it->submesh = 0;
    it->pass = 0;
    it->lod = 0;
    it->world = world >= 0 ? s_worlds[world] : NULL;
    it->bones = NULL;
}

/* grid of n objects in the XY plane, camera fitted */
static void build_grid(OskFrameView *v, OskGpuMesh m, OskGpuMesh m2, u32 n, float spacing, int group_by_material) {
    s_list.count = 0;
    u32 side = (u32)ceilf(sqrtf((float)n));
    float half = side * spacing * 0.5f;
    for (u32 i = 0; i < n; i++) {
        float x = (i % side) * spacing - half, y = (i / side) * spacing - half;
        world_trs(s_worlds[i], 1, 1, 1, x, y, 0);
        OskGpuMesh mm = (m2 && (i & 1)) ? m2 : m;
        u64 mat = (m2 && (i & 1)) ? 1 : 0;
        u64 key = group_by_material ? (mat << OSK_SORT_MATERIAL_SHIFT) | i : (u64)i;
        add_item(mm, key, (int)i);
    }
    float eye[3] = {0, -half * 1.2f - 300, half * 1.1f + 300}, at[3] = {0, 0, 0};
    make_view(v, eye, at, 1.0f, 50.0f, half * 4 + 2000);
    v->fog_near = v->fog_far = 0; /* no fog */
}

/* ------------------------------------------------------------------------------------------------ */
/* measurement                                                                                       */

static SceUID s_csv = -1;

typedef struct Result {
    float cpu_ms, frame_ms, gpu_ms;
    u32 draws, tris, prog, tex;
} Result;

static void hud(const char *test, const char *variant) {
    const OskRenderStats *s = osk_gfx_stats();
    osk_gfx_debug_text(8, 8, 0xFFFFFFFF, "OSKA00001 GXM BENCH  %s / %s", test, variant);
    osk_gfx_debug_text(8, 28, 0xFF80FFFF, "DRAWS %u TRIS %u PROG %u TEX %u CPU %.2fMS GPU %.2fMS", s->draw_calls,
                       s->triangles, s->program_changes, s->texture_changes, s->cpu_submit_ms, s->gpu_frame_ms);
}

static void frame(const OskFrameView *v, int pre_scenes, const char *t, const char *var) {
    if (pre_scenes) gfx_bench_offscreen_scenes(pre_scenes);
    osk_gfx_begin_frame();
    osk_gfx_submit(v, &s_list);
    hud(t, var);
    osk_gfx_end_frame();
}

static Result measure(const OskFrameView *v, int pre_scenes, const char *t, const char *var) {
    Result r;
    memset(&r, 0, sizeof r);
    u32 base_flags = gfx_bench_flags() & ~OSK_GFX_F_GPU_SYNC_TIMING;
    gfx_bench_set_flags(base_flags);
    for (int i = 0; i < 10; i++) frame(v, pre_scenes, t, var);
    const int N = 60;
    double cpu = 0;
    u64 t0 = now_us();
    for (int i = 0; i < N; i++) {
        frame(v, pre_scenes, t, var);
        cpu += osk_gfx_stats()->cpu_submit_ms;
    }
    osk_gfx_wait_frame(osk_gfx_frame_index() - 1);
    r.frame_ms = (float)((now_us() - t0) / 1000.0 / N);
    r.cpu_ms = (float)(cpu / N);
    const OskRenderStats *s = osk_gfx_stats();
    r.draws = s->draw_calls;
    r.tris = s->triangles;
    r.prog = s->program_changes;
    r.tex = s->texture_changes;
    gfx_bench_set_flags(base_flags | OSK_GFX_F_GPU_SYNC_TIMING);
    double gpu = 0;
    const int G = 15;
    for (int i = 0; i < G; i++) {
        frame(v, pre_scenes, t, var);
        gpu += osk_gfx_stats()->gpu_frame_ms;
    }
    r.gpu_ms = (float)(gpu / G);
    gfx_bench_set_flags(base_flags);
    return r;
}

static void report(const char *test, const char *variant, u32 param, const Result *r) {
    float us_per_draw = r->draws ? r->cpu_ms * 1000.0f / r->draws : 0;
    char line[256];
    snprintf(line, sizeof line, "%s,%s,%u,60,%.4f,%.4f,%.4f,%u,%u,%u,%u,%.3f\n", test, variant, param, r->cpu_ms, r->frame_ms,
             r->gpu_ms, r->draws, r->tris, r->prog, r->tex, us_per_draw);
    if (s_csv >= 0) sceIoWrite(s_csv, line, strlen(line));
    blog("RESULT %s", line);
}

/* ------------------------------------------------------------------------------------------------ */
/* verification scenes                                                                               */

static void scene_gallery(OskFrameView *v) {
    ndc_view(v);
    s_list.count = 0;
    OskGpuMesh q[8] = {A.quad_grad_ubc1, A.quad_grad_rgba8, A.quad_wide, A.quad_tall,
                       A.quad_leaves_alpha, A.quad_ubc1, A.quad_tail, A.quad_tail_only};
    for (int i = 0; i < 8; i++) {
        float cx = -0.75f + 0.5f * (i % 4), cy = 0.42f - 0.84f * (i / 4);
        float sx = 0.22f, sy = 0.22f * 960.0f / 544.0f;
        if (i == 2) sy *= 0.25f; /* 256x64 */
        if (i == 3) sx *= 0.25f; /* 64x256 */
        world_trs(s_worlds[i], sx, sy, 1, cx, cy, 0);
        add_item(q[i], (u64)i, i);
    }
}

static const char *k_gallery_labels[8] = {"UBC1 256 9MIP", "RGBA8 256", "UBC1 256X64", "RGBA8 64X256",
                                          "UBC1 ALPHATEST", "UBC1 512", "TAIL FROM MIP2", "TAIL-ONLY MIP1"};

static void scene_3d(OskFrameView *v, float t) {
    s_list.count = 0;
    world_trs(s_worlds[0], 1, 1, 1, -2048, -2048, -100);
    for (u16 q = 0; q < 4; q++) { /* one draw per terrain quadrant */
        add_item(A.terrain, 1000 + q, 0);
        s_items[s_list.count - 1].submesh = q;
    }
    int n = 1;
    for (int i = 0; i < 25; i++) {
        float x = -900 + (i % 5) * 450, y = -900 + (i / 5) * 450;
        world_trs(s_worlds[n], 1, 1, 1, x, y, 150);
        add_item((i & 1) ? A.cube_b : A.cube, (u64)(i + 1), n++);
    }
    world_trs(s_worlds[n], 2, 2, 2, 0, 0, 400);
    add_item(A.sphere, 50, n++);
    float eye[3] = {cosf(t) * 2600, sinf(t) * 2600, 1400}, at[3] = {0, 0, 100};
    make_view(v, eye, at, 1.0f, 20.0f, 9000.0f);
}

/* E3 verification: 6 skinned tubes (3 per-vertex lit, 3 normal mapped) bending with per-draw palettes, on
 * the cube field, lit by 2 coloured point lights when `lights` (point-light program variants) + sky dome. */
static float s_palettes[8][BENCH_SKIN_BONES * 12];
static void scene_skin(OskFrameView *v, float t, int lights) {
    s_list.count = 0;
    int n = 0;
    world_trs(s_worlds[n], 1, 1, 1, -2048, -2048, -100);
    for (u16 q = 0; q < 4; q++) {
        add_item(A.terrain, 1000 + q, n);
        s_items[s_list.count - 1].submesh = q;
    }
    n++;
    for (int i = 0; i < 9; i++) {
        world_trs(s_worlds[n], 1, 1, 1, -700 + (i % 3) * 700, 500 + (i / 3) * 400, 50);
        add_item(A.cube, (u64)(10 + i), n++);
    }
    for (int i = 0; i < 6; i++) {
        world_trs(s_worlds[n], 1, 1, 1, -750 + i * 300, 0, -100);
        bench_skin_pose(s_palettes[i], t * 2.0f + i * 0.7f);
        add_item(i < 3 ? A.skin : A.skin_nm, (u64)(100 + i), n++);
        s_items[s_list.count - 1].bones = s_palettes[i];
    }
    float eye[3] = {sinf(t * 0.3f) * 400, -1900, 700}, at[3] = {0, 200, 200};
    make_view(v, eye, at, 1.0f, 20.0f, 9000.0f);
    v->ambient_color[0] = v->ambient_color[1] = v->ambient_color[2] = lights ? 0.08f : 0.30f;
    v->sun_color[0] = v->sun_color[1] = v->sun_color[2] = lights ? 0.15f : 1.0f;
    v->point_light_count = lights ? 2 : 0;
    const float pl[2][8] = {{-450, -150, 250, 700, 1.6f, 0.4f, 0.2f, 0}, {450, -150, 250, 700, 0.2f, 0.5f, 1.6f, 0}};
    memcpy(v->point_lights, pl, sizeof pl);
}

static const char *const k_real_meshes[] = {
    "meshes/architecture/whiterun/wrbuildings/wrbreezehome01.nif",
    "meshes/architecture/farmhouse/farmhouse02.nif",
    "meshes/architecture/whiterun/wrbuildings/wrcastlebridge01.nif",
    "meshes/architecture/farmhouse/farmhouse04.nif",
    "meshes/architecture/whiterun/wrbuildings/wrbridge02.nif",
};
static RealMesh s_real[8];
static int s_real_count;

static void scene_real(OskFrameView *v, float t) {
    s_list.count = 0;
    float x = 0, total = 0;
    for (int i = 0; i < s_real_count; i++) total += (s_real[i].bmax[0] - s_real[i].bmin[0]) + 200;
    x = -total * 0.5f;
    int n = 0;
    for (int i = 0; i < s_real_count; i++) {
        RealMesh *r = &s_real[i];
        float w = r->bmax[0] - r->bmin[0];
        world_trs(s_worlds[n], 1, 1, 1, x - r->bmin[0], -0.5f * (r->bmin[1] + r->bmax[1]), -r->bmin[2]);
        for (u32 sm = 0; sm < r->submeshes; sm++) {
            add_item(r->mesh, ((u64)i << OSK_SORT_MATERIAL_SHIFT) | sm, n);
            s_items[s_list.count - 1].submesh = (u16)sm;
        }
        n++;
        x += w + 200;
    }
    float d = total * 0.55f + 800;
    float eye[3] = {sinf(t) * d * 0.5f, -d, d * 0.35f}, at[3] = {0, 0, 300};
    make_view(v, eye, at, 1.0f, 30.0f, d * 4);
    v->fog_near = v->fog_far = 0;
}

static void shot(const char *name) {
    char p[128];
    snprintf(p, sizeof p, DATA_DIR "/bench_%s.bmp", name);
    int r = gfx_bench_screenshot(p);
    blog("screenshot %s: %s\n", p, r == 0 ? "ok" : "FAILED");
}

/* ------------------------------------------------------------------------------------------------ */

int main(void) {
    sceIoMkdir("ux0:data", 0777);
    sceIoMkdir(DATA_DIR, 0777);
    s_log = sceIoOpen(DATA_DIR "/bench_gxm_log.txt", SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0666);
    scePowerSetArmClockFrequency(444);
    scePowerSetBusClockFrequency(222);
    scePowerSetGpuClockFrequency(222);
    scePowerSetGpuXbarClockFrequency(166);
    blog("OSKA00001 GXM bench start\n");

    OskGfxConfig cfg;
    memset(&cfg, 0, sizeof cfg);
    cfg.vblank_interval = 0; /* uncapped: throughput measurements */
    cfg.log_fn = log_sink;
    cfg.clear_rgba = 0xFF503820u;
    if (osk_gfx_init(&cfg) != OSK_OK) { blog("osk_gfx_init FAILED\n"); goto out; }
    api = osk_gfx_gpu_api();
    if (pak_open() < 0) goto out;

    u64 tl = now_us();
    A.grad_ubc1 = load_texture("bench/grad_ubc1.dds", 0, 0);
    A.grad_rgba8 = load_texture("bench/grad_rgba8.dds", 0, 0);
    load_texture("bench/wide_ubc1.dds", 0, 0);
    load_texture("bench/tall_rgba8.dds", 0, 0);
    load_texture("bench/big_ubc1.dds", 0, 0);
    load_texture("bench/big_rgba8.dds", 0, 0);
    load_texture("bench/leaves_ubc1.dds", 0, 0);
    A.tail2 = load_texture("bench/grad_ubc1.dds", 2, 0);
    A.tail_only1 = load_texture("bench/grad_rgba8.dds", 1, 1);
    A.cube = load_mesh("bench/cube.nif", 0);
    A.cube_b = load_mesh("bench/cube.nif", A.grad_rgba8);
    A.sphere = load_mesh("bench/sphere.nif", 0);
    A.sphere_f32 = load_sphere_f32(A.grad_ubc1, &A.sphere_tris);
    A.quad_ubc1 = load_mesh("bench/quad_ubc1.nif", 0);
    A.quad_rgba8 = load_mesh("bench/quad_rgba8.nif", 0);
    A.quad_leaves = load_mesh("bench/quad_leaves.nif", 0);
    A.quad_leaves_alpha = load_mesh("bench/quad_leaves_alpha.nif", 0);
    A.quad_grad_ubc1 = load_mesh("bench/quad_grad_ubc1.nif", 0);
    A.quad_grad_rgba8 = load_mesh("bench/quad_grad_rgba8.nif", 0);
    A.quad_wide = load_mesh("bench/quad_wide_ubc1.nif", 0);
    A.quad_tall = load_mesh("bench/quad_tall_rgba8.nif", 0);
    A.quad_tail = load_mesh("bench/quad_grad_ubc1.nif", A.tail2);
    A.quad_tail_only = load_mesh("bench/quad_grad_rgba8.nif", A.tail_only1);
    A.terrain = load_terrain(A.grad_ubc1);
    A.skin = bench_skin_mesh(api, A.grad_rgba8, 0);
    A.skin_nm = bench_skin_mesh(api, A.grad_ubc1, 1);
    blog("skinned tubes: %s %s\n", A.skin ? "ok" : "FAILED", A.skin_nm ? "ok" : "FAILED");
    blog("assets loaded in %.1f ms\n", (now_us() - tl) / 1000.0);

    OskFrameView view;

    /* ---- verification scenes ---- */
    for (int f = 0; f < 30; f++) {
        scene_gallery(&view);
        osk_gfx_begin_frame();
        osk_gfx_submit(&view, &s_list);
        for (int i = 0; i < 8; i++)
            osk_gfx_debug_text(30 + (i % 4) * 240, 16 + (i / 4) * 272, 0xFFFFFFFF, "%s", k_gallery_labels[i]);
        osk_gfx_end_frame();
    }
    shot("gallery");
    for (int f = 0; f < 30; f++) {
        scene_3d(&view, 0.6f + f * 0.01f);
        osk_gfx_begin_frame();
        osk_gfx_submit(&view, &s_list);
        hud("SCENE3D", "TERRAIN+CUBES+SPHERE");
        osk_gfx_end_frame();
    }
    shot("scene3d");
    for (int pass = 0; pass < 2; pass++) {
        for (int f = 0; f < 30; f++) {
            scene_skin(&view, 0.6f + f * 0.05f, pass);
            osk_gfx_begin_frame();
            osk_gfx_submit(&view, &s_list);
            hud("SKIN", pass ? "SKINNED + 2 POINT LIGHTS" : "SKINNED TUBES + SKY");
            const OskGfxExtraStats *xs = osk_gfx_extra_stats();
            osk_gfx_debug_text(8, 48, 0xFF80FFFF, "SKIN DRAWS %u PL %u SKY %u", xs->skinned_draws, xs->point_lights, xs->sky_draws);
            osk_gfx_end_frame();
        }
        shot(pass ? "skin_pl" : "skin");
    }

    {
        /* verification-only mode (Vita3K surface dumps): ux0:data/opensk/bench_gxm_quick exists */
        SceIoStat st;
        if (sceIoGetstat(DATA_DIR "/bench_gxm_quick", &st) >= 0) {
            /* hold each verification scene on screen so the host can capture the emulator window */
            s_real_count = bench_real_load(api, DATA_DIR "/bench_gxm", k_real_meshes, OSK_ARRAY_COUNT(k_real_meshes), s_real, blog);
            for (int phase = 0; phase < 5; phase++) {
                if (phase == 2 && !s_real_count) continue;
                blog("SHOW %s\n", phase >= 3 ? (phase == 4 ? "skin_pl" : "skin") : phase == 2 ? "real" : phase ? "scene3d" : "gallery");
                u64 t_end = now_us() + 5000000;
                int f = 0;
                while (now_us() < t_end) {
                    if (phase >= 3) scene_skin(&view, 0.3f + f * 0.02f, phase == 4);
                    else if (phase == 2) scene_real(&view, 0.3f + f * 0.002f);
                    else if (phase) scene_3d(&view, 0.6f + f * 0.002f);
                    else scene_gallery(&view);
                    osk_gfx_begin_frame();
                    osk_gfx_submit(&view, &s_list);
                    if (phase >= 3) hud("SKIN", phase == 4 ? "SKINNED + 2 POINT LIGHTS" : "SKINNED TUBES + SKY");
                    else if (phase == 2) hud("REAL", "CONVERTED SKYRIM MESHES (B1 PAKS)");
                    else if (phase) hud("SCENE3D", "TERRAIN+CUBES+SPHERE");
                    else
                        for (int i = 0; i < 8; i++)
                            osk_gfx_debug_text(30 + (i % 4) * 240, 16 + (i / 4) * 272, 0xFFFFFFFF, "%s", k_gallery_labels[i]);
                    osk_gfx_end_frame();
                    f++;
                }
            }
            blog("quick mode: skipping benchmarks\nbench complete\n");
            goto out_gfx;
        }
    }

    /* deferred-free check: destroy + recreate a mesh while frames are in flight */
    {
        u32 m0, t0, p0;
        osk_gfx_resource_counts(&m0, &t0, &p0);
        api->mesh_destroy(api->user, A.quad_ubc1);
        osk_gfx_resource_counts(NULL, NULL, &p0);
        blog("deferred free: queued %u pending after destroy (frame %u, gpu done %u)\n", p0, osk_gfx_frame_index(),
             osk_gfx_completed_frame());
        for (int f = 0; f < 4; f++) { scene_3d(&view, 1.0f); frame(&view, 0, "DEFER", "CHECK"); }
        u32 p1;
        osk_gfx_resource_counts(NULL, NULL, &p1);
        blog("deferred free: %u pending after 4 frames (gpu done %u)\n", p1, osk_gfx_completed_frame());
        A.quad_ubc1 = load_mesh("bench/quad_ubc1.nif", 0);
    }

    /* ---- benchmarks ---- */
    s_csv = sceIoOpen(DATA_DIR "/bench_gxm.csv", SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0666);
    {
        const char *h = "test,variant,param,frames,cpu_submit_ms,frame_ms,gpu_sync_ms,draw_calls,triangles,program_changes,texture_changes,cpu_us_per_draw\n";
        if (s_csv >= 0) sceIoWrite(s_csv, h, strlen(h));
    }
    Result r;
    static const u32 k_counts[] = {100, 500, 1000, 2000, 4000};
    for (u32 i = 0; i < OSK_ARRAY_COUNT(k_counts); i++) {
        build_grid(&view, A.cube, 0, k_counts[i], 140.0f, 0);
        r = measure(&view, 0, "DRAWCALLS", "CUBE");
        report("draw_calls", "cube_same_state", k_counts[i], &r);
    }
    build_grid(&view, A.cube, A.cube_b, 1000, 140.0f, 0);
    r = measure(&view, 0, "STATE", "INTERLEAVED");
    report("state_changes", "tex_interleaved", 1000, &r);
    build_grid(&view, A.cube, A.cube_b, 1000, 140.0f, 1);
    r = measure(&view, 0, "STATE", "SORTED");
    report("state_changes", "tex_sorted", 1000, &r);

    /* vertex throughput: 20 spheres, 16K tris each, small on screen */
    for (int fmt = 0; fmt < 2; fmt++) {
        OskGpuMesh m = fmt ? A.sphere_f32 : A.sphere;
        build_grid(&view, m, 0, 20, 200.0f, 0);
        for (u32 i = 0; i < 20; i++) world_trs(s_worlds[i], 0.4f, 0.4f, 0.4f, s_worlds[i][3], s_worlds[i][7], 0);
        r = measure(&view, 0, "VERTEX", fmt ? "F32 36B" : "S16 20B");
        report("vertex_format", fmt ? "f32_36B" : "static_20B", 20, &r);
    }

    /* fill: 8 full-screen layers */
    struct { const char *name; OskGpuMesh *m; } fills[] = {
        {"opaque_leaves", &A.quad_leaves}, {"alphatest_leaves", &A.quad_leaves_alpha},
        {"tex_ubc1_512", &A.quad_ubc1}, {"tex_rgba8_512", &A.quad_rgba8},
    };
    for (u32 k = 0; k < OSK_ARRAY_COUNT(fills); k++) {
        ndc_view(&view);
        s_list.count = 0;
        for (int i = 0; i < 8; i++) add_item(*fills[k].m, (u64)i, -1);
        r = measure(&view, 0, "FILL", fills[k].name);
        report("fill_8x", fills[k].name, 8, &r);
    }

    /* uniform upload: 1000 cubes with 24 vs 24+64 floats per draw */
    {
        build_grid(&view, A.cube, 0, 1000, 140.0f, 0);
        r = measure(&view, 0, "UNIFORM", "BASE");
        report("uniform_upload", "base_24f", 1000, &r);
        /* same cube geometry, uniform-heavy program */
        void *cookie;
        const OskPakEntry *ce = pak_find(osk_path_key("bench/cube.nif"));
        u8 *buf = (u8 *)api->mesh_alloc(api->user, ce->size, &cookie);
        pak_read(ce, 0, buf, ce->size);
        const OskMeshHeader *ch = (const OskMeshHeader *)buf;
        OskGpuMesh um = gfx_bench_mesh(buf + ch->vertex_offset, (const u16 *)(buf + ch->index_offset), ch->index_count,
                                       OSK_VF_STATIC, "bringup_uniform_v", "bringup_static_f", A.grad_ubc1, ch->pos_scale);
        if (um) {
            build_grid(&view, um, 0, 1000, 140.0f, 0);
            r = measure(&view, 0, "UNIFORM", "EXTRA64");
            report("uniform_upload", "extra_64f", 1000, &r);
        }
    }

    /* render-target switches: k extra off-screen scenes per frame */
    static const int k_rt[] = {0, 1, 2, 4, 8};
    for (u32 i = 0; i < OSK_ARRAY_COUNT(k_rt); i++) {
        build_grid(&view, A.cube, 0, 100, 140.0f, 0);
        char var[16];
        snprintf(var, sizeof var, "%d SCENES", k_rt[i]);
        r = measure(&view, k_rt[i], "RT SWITCH", var);
        report("rt_switch", "offscreen_256", (u32)k_rt[i], &r);
    }

    if (s_csv >= 0) sceIoClose(s_csv);
    for (int f = 0; f < 20; f++) {
        scene_3d(&view, 2.0f + f * 0.02f);
        osk_gfx_begin_frame();
        osk_gfx_submit(&view, &s_list);
        osk_gfx_debug_text(8, 8, 0xFF00FF00, "BENCH DONE - RESULTS IN UX0:DATA/OPENSK/BENCH_GXM.CSV");
        osk_gfx_end_frame();
    }
    shot("done");
    blog("bench complete\n");
out_gfx:
    osk_gfx_shutdown();
out:
    if (s_log >= 0) sceIoClose(s_log);
    sceKernelExitProcess(0);
    return 0;
}
