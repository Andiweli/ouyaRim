/* Draw-list submission: radix sort by sort_key, redundant state filtering, per-draw uniforms written
 * straight into the reserved default uniform buffer at cached offsets. */
#include <math.h>
#include <string.h>

#include "gfx_internal.h"
#include "shaders/shader_abi.h"

#define GFX_MAX_DRAWS 16384

static u64 s_keys[2][GFX_MAX_DRAWS];
static u16 s_idx[2][GFX_MAX_DRAWS];

/* ---- state cache ------------------------------------------------------------------------------ */

static int s_frag_dirty;
static f32 s_cur_alpha_ref;

static SceGxmCullMode cull_back(void) {
    /* Window space has y flipped relative to NDC (negative viewport y scale), which mirrors winding. */
    return (g_gfx.cfg.flags & OSK_GFX_F_FRONT_CW) ? SCE_GXM_CULL_CCW : SCE_GXM_CULL_CW;
}

void gfx_state_reset(void) {
    g_gfx.cur_program = -1;
    g_gfx.cur_state = -1;
    for (int i = 0; i < 5; i++) g_gfx.cur_tex[i] = NULL;
    g_gfx.cur_mat_ub = NULL;
    s_frag_dirty = 1;
    s_cur_alpha_ref = -1.0f;
}

void gfx_set_program(int idx) {
    if (idx == g_gfx.cur_program) return;
    GfxProgram *p = gfx_program(idx);
    sceGxmSetVertexProgram(g_gfx.ctx, p->vp);
    sceGxmSetFragmentProgram(g_gfx.ctx, p->fp);
    g_gfx.cur_program = idx;
    g_gfx.stats_building.program_changes++;
    s_frag_dirty = 1;
}

static void set_state(int st) {
    if (st == g_gfx.cur_state) return;
    int diff = g_gfx.cur_state < 0 ? 0xFFFF : (st ^ g_gfx.cur_state);
    SceGxmContext *c = g_gfx.ctx;
    if (diff & GFX_ST_TWO_SIDED) sceGxmSetCullMode(c, (st & GFX_ST_TWO_SIDED) ? SCE_GXM_CULL_NONE : cull_back());
    if (diff & GFX_ST_NO_ZWRITE)
        sceGxmSetFrontDepthWriteEnable(c, (st & GFX_ST_NO_ZWRITE) ? SCE_GXM_DEPTH_WRITE_DISABLED : SCE_GXM_DEPTH_WRITE_ENABLED);
    if (diff & GFX_ST_NO_ZTEST)
        sceGxmSetFrontDepthFunc(c, (st & GFX_ST_NO_ZTEST) ? SCE_GXM_DEPTH_FUNC_ALWAYS : SCE_GXM_DEPTH_FUNC_LESS_EQUAL);
    if (diff & GFX_ST_DECAL) {
        if (st & GFX_ST_DECAL) sceGxmSetFrontDepthBias(c, -1, -1);
        else sceGxmSetFrontDepthBias(c, 0, 0);
    }
    g_gfx.cur_state = st;
}

static void set_texture(int unit, const SceGxmTexture *t) {
    if (unit < 0 || unit > 4) return;
    if (g_gfx.cur_tex[unit] == t) return;
    sceGxmSetFragmentTexture(g_gfx.ctx, (unsigned)unit, t);
    g_gfx.cur_tex[unit] = t;
    g_gfx.stats_building.texture_changes++;
}

/* ---- clear ------------------------------------------------------------------------------------ */

void gfx_clear_screen(void) {
    GfxProgram *p = gfx_program(g_gfx.prog_clear);
    gfx_set_program(g_gfx.prog_clear);
    set_state(GFX_ST_TWO_SIDED | GFX_ST_NO_ZWRITE | GFX_ST_NO_ZTEST);
    void *fb;
    sceGxmReserveFragmentDefaultUniformBuffer(g_gfx.ctx, &fb);
    u32 c = g_gfx.cfg.clear_rgba;
    float col[4] = {(c & 0xFF) / 255.0f, ((c >> 8) & 0xFF) / 255.0f, ((c >> 16) & 0xFF) / 255.0f, (c >> 24) / 255.0f};
    gfx_uniform_write(fb, &p->fu[GFX_UF_CLEAR_COLOR], col, 4);
    sceGxmSetVertexStream(g_gfx.ctx, 0, g_gfx.clear_tri);
    sceGxmDraw(g_gfx.ctx, GFX_TRIS, SCE_GXM_INDEX_FORMAT_U16, (const u16 *)g_gfx.clear_tri + 12, 3);
    s_frag_dirty = 1;
}

/* ---- sort ------------------------------------------------------------------------------------- */

/* LSD radix sort on 64-bit keys, 8-bit digits, skipping digits where all keys agree. Returns the
 * buffer index (0/1) holding the sorted order. Stable. */
static int radix_sort(u32 n) {
    int src = 0;
    u64 all_or = 0, all_and = ~0ull;
    for (u32 i = 0; i < n; i++) { all_or |= s_keys[0][i]; all_and &= s_keys[0][i]; }
    u64 varying = all_or ^ all_and;
    for (u32 shift = 0; shift < 64; shift += 8) {
        if (!((varying >> shift) & 0xFF)) continue;
        u32 count[256];
        memset(count, 0, sizeof count);
        for (u32 i = 0; i < n; i++) count[(s_keys[src][i] >> shift) & 0xFF]++;
        u32 sum = 0;
        for (u32 b = 0; b < 256; b++) { u32 t = count[b]; count[b] = sum; sum += t; }
        int dst = src ^ 1;
        for (u32 i = 0; i < n; i++) {
            u32 d = count[(s_keys[src][i] >> shift) & 0xFF]++;
            s_keys[dst][d] = s_keys[src][i];
            s_idx[dst][d] = s_idx[src][i];
        }
        src = dst;
    }
    return src;
}

/* ---- matrices --------------------------------------------------------------------------------- */

/* out = A(4x4) * B where B is a 3x4 affine (implicit last row 0 0 0 1). Row-major. */
static inline void mul44_34(float *out, const float *A, const float *B) {
    for (int r = 0; r < 4; r++) {
        const float a0 = A[r * 4 + 0], a1 = A[r * 4 + 1], a2 = A[r * 4 + 2], a3 = A[r * 4 + 3];
        out[r * 4 + 0] = a0 * B[0] + a1 * B[4] + a2 * B[8];
        out[r * 4 + 1] = a0 * B[1] + a1 * B[5] + a2 * B[9];
        out[r * 4 + 2] = a0 * B[2] + a1 * B[6] + a2 * B[10];
        out[r * 4 + 3] = a0 * B[3] + a1 * B[7] + a2 * B[11] + a3;
    }
}

static const float k_identity34[12] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};

/* OskShFrame (shader_abi.h) from the frame view. Values the view does not carry yet use the
 * documented defaults (E's interface requests 1-3: one fog colour, flat ambient, fixed sky). */
static void build_frame_block(OskShFrame *f, const OskFrameView *v) {
    memset(f, 0, sizeof *f);
    const float *vp = v->view_proj, *c = v->cam_pos;
    for (int r = 0; r < 4; r++) { /* view_proj * translate(+cam_pos): camera-relative world -> clip */
        const float *row = &vp[r * 4];
        f->v[OSK_F_VIEWPROJ + r][0] = row[0];
        f->v[OSK_F_VIEWPROJ + r][1] = row[1];
        f->v[OSK_F_VIEWPROJ + r][2] = row[2];
        f->v[OSK_F_VIEWPROJ + r][3] = row[3] + row[0] * c[0] + row[1] * c[1] + row[2] * c[2];
    }
    for (int i = 0; i < 3; i++) {
        f->v[OSK_F_SUN_DIR][i] = v->sun_dir[i];
        f->v[OSK_F_SUN_COLOR][i] = v->sun_color[i];
        f->v[OSK_F_AMBIENT + i][3] = v->ambient_color[i];
        f->v[OSK_F_FOG_NEAR][i] = f->v[OSK_F_FOG_FAR][i] = v->fog_color[i];
        f->v[OSK_F_CAM_POS][i] = c[i];
        f->v[OSK_F_GRADE + i][i] = 1.0f;
    }
    float range = v->fog_far - v->fog_near;
    if (range > 1e-3f) {
        f->v[OSK_F_FOG_PARAMS][0] = v->fog_near / range;
        f->v[OSK_F_FOG_PARAMS][1] = 1.0f / range;
        f->v[OSK_F_FOG_PARAMS][3] = 1.0f;
    }
    f->v[OSK_F_FOG_PARAMS][2] = 1.0f;
    f->v[OSK_F_WIND][0] = f->v[OSK_F_WIND][3] = v->time_seconds;
    static const float sky[3][4] = {{0.30f, 0.45f, 0.70f, 0}, {0.70f, 0.75f, 0.80f, 0}, {0.45f, 0.50f, 0.55f, 0}};
    memcpy(f->v[OSK_F_SKY_COLOR], sky, sizeof sky);
    const float sky_params[4] = {1.0f, 0.9995f, 0.999f, 0.3f}, disc[4] = {1.0f, 0.95f, 0.85f, 8.0f};
    memcpy(f->v[OSK_F_SKY_PARAMS], sky_params, 16);
    memcpy(f->v[OSK_F_SUN_DISC], disc, 16);
    if (v->env_valid) { /* D-009: full environment from engine/env */
        for (int i = 0; i < 3; i++) {
            memcpy(f->v[OSK_F_AMBIENT + i], v->ambient_matrix[i], 16);
            memcpy(f->v[OSK_F_GRADE + i], v->grade[i], 16);
            memcpy(f->v[OSK_F_SKY_COLOR + i], v->sky_color[i], 16);
            f->v[OSK_F_FOG_NEAR][i] = v->fog_near_color[i];
        }
        f->v[OSK_F_FOG_PARAMS][2] = v->fog_power;
        f->v[OSK_F_FOG_PARAMS][3] = v->fog_max;
        f->v[OSK_F_SKY_PARAMS][3] = v->sun_disc[3];
        memcpy(f->v[OSK_F_SUN_DISC], v->sun_disc, 12);
        memcpy(f->v[OSK_F_CLOUD_UV], v->cloud_uv, 16);
        memcpy(f->v[OSK_F_CLOUD0], v->cloud_color[0], 16);
        memcpy(f->v[OSK_F_CLOUD1], v->cloud_color[1], 16);
    }
    f->v[OSK_F_SCREEN][0] = 2.0f / GFX_W;
    f->v[OSK_F_SCREEN][1] = -2.0f / GFX_H;
    f->v[OSK_F_SCREEN][2] = -1.0f;
    f->v[OSK_F_SCREEN][3] = 1.0f;
}

/* ---- submit ----------------------------------------------------------------------------------- */

void osk_gfx_submit(const OskFrameView *view, OskDrawList *list) {
    if (!g_gfx.in_scene || !list || !list->count) return;
    u64 t0 = gfx_time_us();
    OskRenderStats *st = &g_gfx.stats_building;
    u32 n = list->count < GFX_MAX_DRAWS ? list->count : GFX_MAX_DRAWS;
    for (u32 i = 0; i < n; i++) {
        s_keys[0][i] = list->items[i].sort_key;
        s_idx[0][i] = (u16)i;
    }
    int sorted = radix_sort(n);
    const u16 *order = s_idx[sorted];

    /* per-frame constants */
    const float *vp = view->view_proj;
    float fog_range = view->fog_far - view->fog_near;
    float fog_params[4] = {0, 0, 0, 0};
    if (fog_range > 1e-3f) { fog_params[0] = 1.0f / fog_range; fog_params[1] = -view->fog_near / fog_range; }
    float sun_color[4] = {view->sun_color[0], view->sun_color[1], view->sun_color[2], 0};
    float ambient[4] = {view->ambient_color[0], view->ambient_color[1], view->ambient_color[2], 0};
    float fog_color[4] = {view->fog_color[0], view->fog_color[1], view->fog_color[2], 1};
    float sun_dir[4] = {view->sun_dir[0], view->sun_dir[1], view->sun_dir[2], 0};
    float cam_pos[4] = {view->cam_pos[0], view->cam_pos[1], view->cam_pos[2], 1};

    SceGxmContext *ctx = g_gfx.ctx;
    OskShFrame *frame_ub = (OskShFrame *)gfx_frame_alloc(sizeof(OskShFrame), 16);
    if (frame_ub) build_frame_block(frame_ub, view);
    int frame_bound = 0;
    const f32 *last_world = (const f32 *)1; /* sentinel */
    const GfxMeshObj *last_mesh = NULL;
    int last_fold = -1;
    float mvp[16], sun_obj[4];

    for (u32 k = 0; k < n; k++) {
        const OskDrawItem *it = &list->items[order[k]];
        GfxMeshObj *m = gfx_mesh_get(it->mesh);
        if (!m || it->submesh >= m->sub_count) continue;
        const GfxSubDraw *d = &m->subs[it->submesh];
        if (d->program < 0 || !d->index_count) continue;
        GfxProgram *p = gfx_program(d->program);
        if (p->abi) {
            /* E ABI: frame block (buffer 0), material block (buffer 1), uModel = camera-relative world */
            if (!frame_ub || !d->mat_ub) continue;
            if (d->program != g_gfx.cur_program || !frame_bound) {
                gfx_set_program(d->program);
                sceGxmSetVertexUniformBuffer(ctx, OSK_UB_FRAME, frame_ub);
                sceGxmSetFragmentUniformBuffer(ctx, OSK_UB_FRAME, frame_ub);
                g_gfx.cur_mat_ub = NULL;
                frame_bound = 1;
            }
            set_state(d->state);
            if (d->mat_ub != g_gfx.cur_mat_ub) {
                sceGxmSetVertexUniformBuffer(ctx, OSK_UB_MATERIAL, d->mat_ub);
                sceGxmSetFragmentUniformBuffer(ctx, OSK_UB_MATERIAL, d->mat_ub);
                g_gfx.cur_mat_ub = d->mat_ub;
            }
            if (p->tex_units) set_texture(0, gfx_texture_get(d->diffuse));
            if (d->vb2) {
                for (int l = 0; l < 4 && l + 1 < p->tex_units; l++) set_texture(l + 1, gfx_texture_get(d->layer[l]));
            } else if (p->sampler_normal >= 0) {
                set_texture(p->sampler_normal, gfx_normal_texture_get(d->normal));
            }
            const f32 *W = it->world ? it->world : k_identity34;
            void *vb;
            sceGxmReserveVertexDefaultUniformBuffer(ctx, &vb);
            float *u = (float *)vb + p->model.offset;
            const float *cp = view->cam_pos;
            u[0] = W[0]; u[1] = W[1]; u[2] = W[2];  u[3] = W[3] - cp[0];
            u[4] = W[4]; u[5] = W[5]; u[6] = W[6];  u[7] = W[7] - cp[1];
            u[8] = W[8]; u[9] = W[9]; u[10] = W[10]; u[11] = W[11] - cp[2];
            sceGxmSetVertexStream(ctx, 0, d->vb);
            if (d->vb2) sceGxmSetVertexStream(ctx, 1, d->vb2);
            sceGxmDraw(ctx, GFX_TRIS, SCE_GXM_INDEX_FORMAT_U16, d->ib, d->index_count);
            st->draw_calls++;
            st->triangles += d->index_count / 3;
            continue;
        }
        gfx_set_program(d->program);
        set_state(d->state);
        if (p->sampler_diffuse >= 0) set_texture(p->sampler_diffuse, gfx_texture_get(d->diffuse));
        if (p->sampler_normal >= 0) set_texture(p->sampler_normal, gfx_normal_texture_get(d->normal));

        /* MVP (+ dequantisation folded in when the program has no uPosScale), recomputed only when the
         * object or program family changes. */
        const f32 *W = it->world ? it->world : k_identity34;
        if (W != last_world || m != last_mesh || p->fold_dequant != last_fold) {
            float w2[12];
            memcpy(w2, W, sizeof w2);
            if (p->fold_dequant) {
                for (int r = 0; r < 3; r++) {
                    const float *row = &W[r * 4];
                    w2[r * 4 + 0] = row[0] * m->pos_scale[0];
                    w2[r * 4 + 1] = row[1] * m->pos_scale[1];
                    w2[r * 4 + 2] = row[2] * m->pos_scale[2];
                    w2[r * 4 + 3] = row[3] + row[0] * m->pos_bias[0] + row[1] * m->pos_bias[1] + row[2] * m->pos_bias[2];
                }
            }
            mul44_34(mvp, vp, w2);
            /* object-space sun direction: R^T * L (rotation part of W, renormalised) */
            float lx = W[0] * sun_dir[0] + W[4] * sun_dir[1] + W[8] * sun_dir[2];
            float ly = W[1] * sun_dir[0] + W[5] * sun_dir[1] + W[9] * sun_dir[2];
            float lz = W[2] * sun_dir[0] + W[6] * sun_dir[1] + W[10] * sun_dir[2];
            float len2 = lx * lx + ly * ly + lz * lz;
            float inv = len2 > 1e-12f ? 1.0f / sqrtf(len2) : 0.0f;
            sun_obj[0] = lx * inv; sun_obj[1] = ly * inv; sun_obj[2] = lz * inv; sun_obj[3] = 0;
            last_world = W;
            last_mesh = m;
            last_fold = p->fold_dequant;
        }

        if (p->has_vdefault) {
            void *vb;
            sceGxmReserveVertexDefaultUniformBuffer(ctx, &vb);
            gfx_uniform_write(vb, &p->vu[GFX_UV_MVP], mvp, 16);
            if (p->vu[GFX_UV_SUN_DIR_OBJ].param) gfx_uniform_write(vb, &p->vu[GFX_UV_SUN_DIR_OBJ], sun_obj, 4);
            if (p->vu[GFX_UV_SUN_COLOR].param) gfx_uniform_write(vb, &p->vu[GFX_UV_SUN_COLOR], sun_color, 4);
            if (p->vu[GFX_UV_AMBIENT].param) gfx_uniform_write(vb, &p->vu[GFX_UV_AMBIENT], ambient, 4);
            if (p->vu[GFX_UV_FOG_PARAMS].param) gfx_uniform_write(vb, &p->vu[GFX_UV_FOG_PARAMS], fog_params, 4);
            if (p->vu[GFX_UV_WORLD].param) {
                float w16[16];
                memcpy(w16, W, 12 * sizeof(float));
                w16[12] = w16[13] = w16[14] = 0; w16[15] = 1;
                gfx_uniform_write(vb, &p->vu[GFX_UV_WORLD], w16, p->vu[GFX_UV_WORLD].comps >= 16 ? 16 : 12);
            }
            if (p->vu[GFX_UV_POS_SCALE].param) {
                float s4[4] = {m->pos_scale[0], m->pos_scale[1], m->pos_scale[2], 0};
                float b4[4] = {m->pos_bias[0], m->pos_bias[1], m->pos_bias[2], 0};
                gfx_uniform_write(vb, &p->vu[GFX_UV_POS_SCALE], s4, p->vu[GFX_UV_POS_SCALE].comps >= 4 ? 4 : 3);
                gfx_uniform_write(vb, &p->vu[GFX_UV_POS_BIAS], b4, p->vu[GFX_UV_POS_BIAS].comps >= 4 ? 4 : 3);
            }
            if (p->vu[GFX_UV_SUN_DIR].param) gfx_uniform_write(vb, &p->vu[GFX_UV_SUN_DIR], sun_dir, 4);
            if (p->vu[GFX_UV_CAM_POS].param) gfx_uniform_write(vb, &p->vu[GFX_UV_CAM_POS], cam_pos, 4);
            if (p->vu[GFX_UV_UV_XFORM].param) gfx_uniform_write(vb, &p->vu[GFX_UV_UV_XFORM], m->uv_xform, 4);
            if (p->vu[GFX_UV_EXTRA].param) {
                /* bench: per-draw payload of comps floats (tiny values so geometry is unaffected) */
                float extra[64];
                u32 c = p->vu[GFX_UV_EXTRA].comps > 64 ? 64 : p->vu[GFX_UV_EXTRA].comps;
                for (u32 i = 0; i < c; i++) extra[i] = (float)(k & 7) * 1e-7f;
                gfx_uniform_write(vb, &p->vu[GFX_UV_EXTRA], extra, c);
            }
        }
        if (p->has_fdefault && (s_frag_dirty || d->alpha_ref != s_cur_alpha_ref)) {
            void *fb;
            sceGxmReserveFragmentDefaultUniformBuffer(ctx, &fb);
            gfx_uniform_write(fb, &p->fu[GFX_UF_FOG_COLOR], fog_color, 4);
            if (p->fu[GFX_UF_ALPHA_REF].param) gfx_uniform_write(fb, &p->fu[GFX_UF_ALPHA_REF], &d->alpha_ref, 1);
            s_frag_dirty = 0;
            s_cur_alpha_ref = d->alpha_ref;
        }

        sceGxmSetVertexStream(ctx, 0, d->vb);
        sceGxmDraw(ctx, GFX_TRIS, SCE_GXM_INDEX_FORMAT_U16, d->ib, d->index_count);
        st->draw_calls++;
        st->triangles += d->index_count / 3;
    }
    st->visible_objects += n;
    st->cpu_submit_ms += (float)(gfx_time_us() - t0) / 1000.0f;
}
