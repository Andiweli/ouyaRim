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

int main(void) {
    water_rules();
    build_colors(1);
    build_colors(0);
    printf("world_grass ok\n");
    return 0;
}
