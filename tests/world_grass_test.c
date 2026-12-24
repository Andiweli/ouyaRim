/* Grass rules that read the world (engine/grass/grass.c, included here to reach its static helpers; the test therefore
 * does not link osk_grass): the GRAS units-from-water rule for every water mode, the colour range baked into the vertex
 * colours at chunk build, and the per-group wind-weight z range (hoisted out of the per-instance loop). */
#include "../engine/grass/grass.c"

#include "core_check.h"

static void water_rules(void) {
    const f32 W = 100.f, U = 50.f;
    /* ground z: well above (+80), just above (+20), just below (-20), well below (-80) the water at 100 */
    const f32 z[4] = {W + 80.f, W + 20.f, W - 20.f, W - 80.f};
    static const int want[8][4] = {
        {1, 0, 0, 0}, /* 0 above, at least 50 */
        {0, 1, 0, 0}, /* 1 above, at most 50 */
        {0, 0, 0, 1}, /* 2 below, at least 50 */
        {0, 0, 1, 0}, /* 3 below, at most 50 */
        {1, 0, 0, 1}, /* 4 either, at least 50 */
        {0, 1, 1, 0}, /* 5 either, at most 50 */
        {0, 1, 1, 1}, /* 6 either, at most 50 above */
        {1, 1, 1, 0}, /* 7 either, at most 50 below */
    };
    for (u32 m = 0; m < 8; m++)
        for (int k = 0; k < 4; k++) CHECK(water_ok(m, U, 1, W, z[k]) == want[m][k]);
    /* a cell without water: only the "above at least" style rules hold */
    CHECK(water_ok(0, U, 0, 0.f, 0.f) && water_ok(4, U, 0, 0.f, 0.f) && water_ok(7, U, 0, 0.f, 0.f));
    CHECK(!water_ok(1, U, 0, 0.f, 0.f) && !water_ok(2, U, 0, 0.f, 0.f) && !water_ok(3, U, 0, 0.f, 0.f));
    CHECK(!water_ok(5, U, 0, 0.f, 0.f) && !water_ok(6, U, 0, 0.f, 0.f));
    /* no world open: the cell's header is unknown, the chunk waits */
    f32 wz = 0.f;
    CHECK(cell_water(0, 0, &wz) == -1);
}

/* One source blade (3 vertices, z 10..40) into one chunk group, instance shade 128 (colour range): vertex rgb scaled,
 * wind weight from the group's z range. */
static void build_colors(int vertex_colors) {
    static u8 src[1024] __attribute__((aligned(16)));
    memset(src, 0, sizeof src);
    OskMeshHeader *mh = (OskMeshHeader *)src;
    mh->magic = OSK_MESH_MAGIC;
    mh->vertex_format = OSK_VF_STATIC;
    mh->vertex_stride = 20;
    mh->vertex_count = 3;
    mh->index_count = 3;
    mh->submesh_count = 1;
    mh->material_count = 1;
    mh->submesh_offset = 256;
    mh->material_offset = 320;
    mh->vertex_offset = 640;
    mh->index_offset = 720;
    for (int a = 0; a < 3; a++) mh->pos_scale[a] = 1.f;
    OskSubmesh *sm = (OskSubmesh *)(src + 256);
    sm->vertex_count = 3;
    sm->index_count = 3;
    OskMaterial *mat = (OskMaterial *)(src + 320);
    mat->flags = vertex_colors ? OSK_MAT_VERTEX_COLOR : 0;
    OskSynthVert *sv = (OskSynthVert *)(src + 640);
    const s16 zz[3] = {10, 40, 25};
    for (int v = 0; v < 3; v++) {
        sv[v].pos[0] = (s16)(v * 5);
        sv[v].pos[2] = zz[v];
        sv[v].col[0] = 200, sv[v].col[1] = 100, sv[v].col[2] = 50, sv[v].col[3] = 77;
    }
    u16 *ix = (u16 *)(src + 720);
    ix[0] = 0, ix[1] = 1, ix[2] = 2;

    memset(&G, 0, sizeof G);
    memset(&BS, 0, sizeof BS);
    G.ntypes = 1;
    G.gt[0].mh = mh;
    G.R = 1280.f;
    static Inst inst[1];
    memset(inst, 0, sizeof inst);
    inst[0].shade = 128;
    inst[0].m[0] = inst[0].m[5] = inst[0].m[10] = 1.f;
    static u8 out[4096] __attribute__((aligned(16)));
    memset(out, 0, sizeof out);
    BS.lay = osk_synth_layout(2, 1, 3, 3);
    BS.mem = out;
    osk_synth_header((OskMeshHeader *)out, &BS.lay, OSK_SYNTH_GRASS, 2, 1, 3, 3);
    BS.dst = inst;
    BS.ngrp = 1;
    for (int a = 0; a < 3; a++) BS.bias[a] = 0.f, BS.inv[a] = 1.f;
    Grp g = {0, 0, 0, 1, 1, 0, 3, 0, 3};
    s_grp[0] = g;
    chunk_build_group(0);
    CHECK(BS.vc == vertex_colors);
    if (!vertex_colors) CHECK(BS.z0 == 10.f && fabsf(BS.zs - 1.f / 30.f) < 1e-6f);
    chunk_build_instance(0, 0);
    const OskSynthVert *ov = (const OskSynthVert *)(out + BS.lay.vertex_offset);
    for (int v = 0; v < 3; v++) {
        CHECK(ov[v].col[0] == (u8)((200u * 128u + 127u) / 255u));
        CHECK(ov[v].col[1] == (u8)((100u * 128u + 127u) / 255u));
        CHECK(ov[v].col[2] == (u8)((50u * 128u + 127u) / 255u));
        if (vertex_colors) CHECK(ov[v].col[3] == 77); /* authored wind weight */
    }
    if (!vertex_colors) CHECK(ov[0].col[3] == 0 && ov[1].col[3] == 255 && ov[2].col[3] == 128);
    const u16 *oi = (const u16 *)(out + BS.lay.index_offset);
    CHECK(oi[0] == 0 && oi[1] == 1 && oi[2] == 2);
}

/* A blade on a normal pointing straight down (or any degenerate tilt axis) keeps a finite, upright matrix. */
static void tilt_degenerate(void) {
    f32 m[12];
    const f32 down[3] = {0.f, 0.f, -1.f};
    inst_matrix(m, 0.3f, 1.f, 1, down, 1, 10.f, 20.f, 30.f);
    for (int k = 0; k < 12; k++) CHECK(isfinite(m[k]));
    CHECK(fabsf(m[10] - 2.f) < 1e-5f && m[3] == 10.f && m[7] == 20.f && m[11] == 30.f);
    const f32 slope[3] = {0.6f, 0.f, 0.8f};
    inst_matrix(m, 1.f, 0.f, 1, slope, 1, 0.f, 0.f, 0.f);
    CHECK(fabsf(m[2] - 0.6f) < 1e-5f && fabsf(m[10] - 0.8f) < 1e-5f); /* +Z goes to n */
}

/* Skyrim's planting rule on flat land: the counts per kind, the texture edge, three kinds a texture, sliced = whole. */
static void planting(void) {
    static struct { OskTerrainHeader h; u8 v[17 * 17 * 16], w[17 * 17 * 4]; } T;
    static OskGrassType types[4];
    static OskGrassSet sets[2];
    static const u16 list[5] = {0, 1, 2, 3, 0};
    static OskGrassHeader gh;
    static Inst inst[8192], part[8192];
    memset(&T, 0, sizeof T), memset(types, 0, sizeof types), memset(&G, 0, sizeof G), memset(&BS, 0, sizeof BS);
    for (int q = 0; q < 4; q++) {
        T.h.quad[q].vertex_offset = (u32)((u8 *)T.v - (u8 *)&T), T.h.quad[q].weight_offset = (u32)((u8 *)T.w - (u8 *)&T);
        T.h.quad[q].layer_count = 2;
    }
    for (int i = 0; i < 17 * 17; i++) T.v[i * 16 + 10] = 127, memset(&T.v[i * 16 + 12], 128, 4);
    const f32 range[4] = {30.f, 68.f, 10.f, 30.f}; /* 8, 3, 12 (the floor of 20 units) points a side; the 4th kind never */
    for (int t = 0; t < 4; t++) {
        types[t].density = 100, types[t].max_slope = 45, types[t].position_range = range[t];
        types[t].color_range = 0.2f, types[t].flags = OSK_GRASSF_UNIFORM_SCALE;
        G.gt[t].ok = 1;
    }
    sets[0].first = 0, sets[0].count = 4, sets[1].first = 4, sets[1].count = 1;
    gh.set_count = 2, gh.list_count = 5;
    G.h = &gh, G.types = types, G.sets = sets, G.list = list, G.ntypes = 4, G.k = 1.f, G.inst = inst;
    G.cfg.far_density = 1.f;
    OskGrassCell gc;
    memset(&gc, 0xFF, sizeof gc);
    gc.grid_x = gc.grid_y = 0, gc.seed = 5;
    gc.set[0][0] = 0; /* the base: three kinds */
    u32 row = 0, ni = 0, n[4] = {0, 0, 0, 0};
    CHECK(expand(&gc, 0, &T.h, 8192, &row, &ni, 0, 0) == 1);
    for (u32 i = 0; i < ni; i++) {
        n[inst[i].type]++;
        CHECK(inst[i].m[3] >= 0.f && inst[i].m[3] <= 1024.f && inst[i].m[7] >= 0.f && inst[i].m[7] <= 1024.f);
        CHECK(inst[i].shade >= 95 && inst[i].shade <= 109); /* 128 x (0.8 +- 0.05) */
    }
    CHECK(n[0] == 16 * 64 && n[1] == 16 * 9 && n[2] == 16 * 144 && n[3] == 0);
    /* cut into slices: the same plants */
    G.inst = part;
    u32 r2 = 0, n2 = 0;
    while (!expand(&gc, 0, &T.h, 8192, &r2, &n2, 1, 1)) {} /* t0 long ago: one block a call */
    CHECK(n2 == ni && !memcmp(part, inst, sizeof(Inst) * ni));
    G.inst = inst;
    /* a layer with a little weight at one vertex: full density there, none at the vertices round it; under a tenth: none */
    gc.set[0][0] = OSK_GRASS_NONE, gc.set[0][1] = 1;
    T.w[(1 * 17 + 1) * 4] = 26;
    row = ni = 0;
    CHECK(expand(&gc, 0, &T.h, 8192, &row, &ni, 0, 0) == 1 && ni > 8 && ni < 32); /* a tent over 256 x 256: a quarter of 64 */
    T.w[(1 * 17 + 1) * 4] = 25;
    row = ni = 0;
    CHECK(expand(&gc, 0, &T.h, 8192, &row, &ni, 0, 0) == 1 && ni == 0);
    /* density is a chance; steep land grows nothing */
    T.w[(1 * 17 + 1) * 4] = 0;
    gc.set[0][0] = 1, gc.set[0][1] = OSK_GRASS_NONE, types[0].density = 25;
    row = ni = 0;
    CHECK(expand(&gc, 0, &T.h, 8192, &row, &ni, 0, 0) == 1 && ni > 200 && ni < 312);
    for (int i = 0; i < 17 * 17; i++) T.v[i * 16 + 8] = 110, T.v[i * 16 + 10] = 60;
    row = ni = 0;
    CHECK(expand(&gc, 0, &T.h, 8192, &row, &ni, 0, 0) == 1 && ni == 0);
    memset(&G, 0, sizeof G);
}

static u32 s_destroyed, s_rebinds;
static OskGpuTexture s_bound;
static void m_destroy(void *u, OskGpuMesh mesh) { (void)u; (void)mesh; s_destroyed++; }
static void m_set(void *u, OskGpuMesh mesh, const OskMaterialTextures *t) { (void)u; (void)mesh; s_rebinds++; s_bound = t[0].diffuse; }
static void m_sync(void) {}

/* T-RT: chunks freed on the game thread park their meshes until osk_grass_idle; texture handle changes rebind chunks. */
static void deferred_destroy_and_rebind(void) {
    static OskGpuApi api;
    memset(&api, 0, sizeof api);
    api.mesh_destroy = m_destroy;
    api.mesh_set_textures = m_set;
    memset(&G, 0, sizeof G);
    memset(&BS, 0, sizeof BS);
    G.cfg.gpu = &api;
    s_destroyed = 0;
    g_osk_render_sync = m_sync;
    G.ch[0].used = 1, G.ch[0].mesh = 7;
    G.ch[1].used = 1, G.ch[1].mesh = 8;
    grass_park();
    CHECK(s_destroyed == 0 && G.ndead == 2 && !G.ch[0].used);
    osk_grass_idle(); /* not due: still flushes the parked meshes */
    CHECK(s_destroyed == 2 && G.ndead == 0);
    G.ch[0].used = 1, G.ch[0].mesh = 9;
    g_osk_render_sync = NULL; /* no render thread: destroyed at once */
    chunk_free(&G.ch[0]);
    CHECK(s_destroyed == 3 && G.ndead == 0);

    /* a built chunk bound at tex_gen 0 gets the type's current handle once it changes */
    G.ntypes = 1;
    G.ch[2].used = 1, G.ch[2].mesh = 10, G.ch[2].nsub = 2, G.ch[2].tex_gen = 0;
    G.ch[2].grp_type[0] = 0, G.ch[2].grp_mat[0] = 0;
    s_rebinds = 0;
    chunks_rebind();
    CHECK(s_rebinds == 0);
    G.gt[0].gpu[0] = 1234;
    G.tex_gen++;
    chunks_rebind();
    CHECK(s_rebinds == 1 && s_bound == 1234 && G.ch[2].tex_gen == G.tex_gen);
    chunks_rebind();
    CHECK(s_rebinds == 1);
    memset(&G, 0, sizeof G);
}

int main(void) {
    water_rules();
    build_colors(1);
    build_colors(0);
    tilt_degenerate();
    planting();
    deferred_destroy_and_rebind();
    printf("world_grass ok\n");
    return 0;
}
