/* E5 GPU attribution: debug variants (program twins, skip categories, sampling/depth state), partial-render probe,
 * static audit. Nothing here runs in normal play except gfx_dbg_begin_frame's flag compare. See gfx.h
 * "GPU attribution variants" and docs/perf/E5_GPU_MATRIX.md. */
#include <string.h>

#include "gfx_internal.h"

/* ---- flags ------------------------------------------------------------------------------------------------- */

void osk_gfx_set_debug(u32 flags) { g_gfx.dbg_next = flags; }
u32 osk_gfx_debug(void) { return g_gfx.dbg_next; }

void gfx_dbg_begin_frame(void) {
    u32 now = g_gfx.dbg_next | g_gfx.dbg_sticky | (g_gfx.bd_store ? OSK_GFX_DBG_DEPTH_FORCE_STORE : 0u);
    if (now == g_gfx.dbg) return;
    /* Descriptor edits (LOD bias) and depth surface mode must not race frames still in flight: drain once. */
    if (g_gfx.frame > 1) osk_gfx_wait_frame(g_gfx.frame - 1);
    u32 old = g_gfx.dbg, diff = old ^ now;
    g_gfx.dbg = now;
    if (diff & OSK_GFX_DBG_TEX_LOD_BIAS) gfx_textures_set_lod_bias((now & OSK_GFX_DBG_TEX_LOD_BIAS) != 0);
    if (diff & OSK_GFX_DBG_DEPTH_FORCE_STORE)
        sceGxmDepthStencilSurfaceSetForceStoreMode(&g_gfx.depth, (now & OSK_GFX_DBG_DEPTH_FORCE_STORE)
                                                                     ? SCE_GXM_DEPTH_STENCIL_FORCE_STORE_ENABLED
                                                                     : SCE_GXM_DEPTH_STENCIL_FORCE_STORE_DISABLED);
    if ((diff & now) & OSK_GFX_DBG_DRAW_SPLIT) { /* T-D1: count shared vertices of this frame's split draws */
        g_gfx.split_measure_frame = g_gfx.frame;
        g_gfx.split_unique_verts = g_gfx.split_extra_verts = 0;
    }
    GFX_LOGI("dbg: flags %08x -> %08x (frame %u)", (unsigned)old, (unsigned)now, (unsigned)g_gfx.frame);
}

/* ---- program twins ----------------------------------------------------------------------------------------- */

static s16 s_remap[GFX_MAX_PROGRAMS];
static u32 s_remap_flags = 0xFFFFFFFFu;

static void swap_name(char *s, const char *from, const char *to) {
    if (!strcmp(s, from)) {
        strncpy(s, to, 47);
        s[47] = 0;
    }
}

#define GFX_DBG_PROGRAM_FLAGS                                                                                         \
    (OSK_GFX_DBG_FLAT_FRAG | OSK_GFX_DBG_NO_DISCARD | OSK_GFX_DBG_UNLIT_FRAG | OSK_GFX_DBG_NO_NORMALMAP |             \
     OSK_GFX_DBG_NO_SPECULAR | OSK_GFX_DBG_TERRAIN_1LAYER | OSK_GFX_DBG_VS_LEGACY)

const char *gfx_dbg_legacy_vs(const char *vs) {
    static const char *const k_tv3[][2] = {
        {"lit_v", "lit_legacy_v"}, {"lod_v", "lod_legacy_v"}, {"foliage_v", "foliage_legacy_v"},
        {"litnm_v", "litnm_legacy_v"}, {"litnm_spec_v", "litnm_spec_legacy_v"}, {"terrain_v", "terrain_legacy_v"},
        {"lodmsn_v", "lodmsn_legacy_v"}};
    for (unsigned i = 0; i < OSK_ARRAY_COUNT(k_tv3); i++)
        if (!strcmp(vs, k_tv3[i][0])) return k_tv3[i][1];
    return NULL;
}

static int build_variant(int idx, u32 f) {
    GfxProgram *p = gfx_program(idx);
    if (!p || !p->used || !p->abi || !(f & GFX_DBG_PROGRAM_FLAGS)) return idx;
    char vs[48], fs[48];
    memcpy(vs, p->vname, sizeof vs);
    memcpy(fs, p->fname, sizeof fs);
    vs[47] = fs[47] = 0;
    if (f & OSK_GFX_DBG_NO_SPECULAR) {
        /* Strip "_spec" from any litnm_spec_* vertex or fragment program name */
        char *sp = strstr(vs, "litnm_spec_");
        if (sp == vs) memmove(vs + 5, vs + 10, strlen(vs + 10) + 1);
        sp = strstr(fs, "litnm_spec_");
        if (sp == fs) memmove(fs + 5, fs + 10, strlen(fs + 10) + 1);
    }
    if (f & OSK_GFX_DBG_NO_NORMALMAP) { /* NM layouts carry everything the per-vertex lit programs read */
        swap_name(vs, "litnm_v", "lit_v");
        swap_name(vs, "litnm_nosh_v", "lit_nosh_v");
        swap_name(vs, "litnm_spec_v", "lit_v");
        swap_name(vs, "litnm_spec_nosh_v", "lit_nosh_v");
        swap_name(vs, "litnm_pl1_v", "lit_pl1_v");
        swap_name(vs, "litnm_pl1_o_v", "lit_pl1_o_v");
        swap_name(vs, "litnm_pl1_nosh_v", "lit_pl1_nosh_v");
        swap_name(vs, "litnm_pl1_o_nosh_v", "lit_pl1_o_nosh_v");
        swap_name(vs, "litnm_spec_pl1_v", "lit_pl1_v");
        swap_name(vs, "litnm_spec_pl1_o_v", "lit_pl1_o_v");
        swap_name(vs, "litnm_spec_pl1_nosh_v", "lit_pl1_nosh_v");
        swap_name(vs, "litnm_spec_pl1_o_nosh_v", "lit_pl1_o_nosh_v");
        swap_name(vs, "litnm_pl1v2_o_nosh_v", "lit_pl2_o_nosh_v");
        swap_name(vs, "litnm_pl1v4_o_nosh_v", "lit_pl4_o_nosh_v");
        swap_name(vs, "litnm_pl1v4_nosh_v", "lit_pl4_nosh_v");
        swap_name(vs, "litnm_spec_pl1v2_o_nosh_v", "lit_pl2_o_nosh_v");
        swap_name(vs, "litnm_spec_pl1v4_o_nosh_v", "lit_pl4_o_nosh_v");
        swap_name(vs, "litnm_spec_pl1v4_nosh_v", "lit_pl4_nosh_v");
        swap_name(vs, "litnm_pl2_v", "lit_pl4_v");
        swap_name(vs, "litnm_pl2_o2_v", "lit_pl2_o_v");
        swap_name(vs, "litnm_pl2_o4_v", "lit_pl4_o_v");
        swap_name(vs, "litnm_pl2_nosh_v", "lit_pl4_nosh_v");
        swap_name(vs, "litnm_pl2_o2_nosh_v", "lit_pl2_o_nosh_v");
        swap_name(vs, "litnm_pl2_o4_nosh_v", "lit_pl4_o_nosh_v");
        swap_name(vs, "litnm_spec_pl2_v", "lit_pl4_v");
        swap_name(vs, "litnm_spec_pl2_o2_v", "lit_pl2_o_v");
        swap_name(vs, "litnm_spec_pl2_o4_v", "lit_pl4_o_v");
        swap_name(vs, "litnm_spec_pl2_nosh_v", "lit_pl4_nosh_v");
        swap_name(vs, "litnm_spec_pl2_o2_nosh_v", "lit_pl2_o_nosh_v");
        swap_name(vs, "litnm_spec_pl2_o4_nosh_v", "lit_pl4_o_nosh_v");
        swap_name(vs, "litnm_plv_v", "lit_pl4_v");
        swap_name(vs, "litnm_plv1_o_v", "lit_pl1_o_v");
        swap_name(vs, "litnm_plv2_o_v", "lit_pl2_o_v");
        swap_name(vs, "litnm_plv_o_v", "lit_pl4_o_v");
        swap_name(vs, "litnm_plv_nosh_v", "lit_pl4_nosh_v");
        swap_name(vs, "litnm_plv1_o_nosh_v", "lit_pl1_o_nosh_v");
        swap_name(vs, "litnm_plv2_o_nosh_v", "lit_pl2_o_nosh_v");
        swap_name(vs, "litnm_plv_o_nosh_v", "lit_pl4_o_nosh_v");
        swap_name(vs, "litnm_spec_plv_v", "lit_pl4_v");
        swap_name(vs, "litnm_spec_plv1_o_v", "lit_pl1_o_v");
        swap_name(vs, "litnm_spec_plv2_o_v", "lit_pl2_o_v");
        swap_name(vs, "litnm_spec_plv_o_v", "lit_pl4_o_v");
        swap_name(vs, "litnm_spec_plv_nosh_v", "lit_pl4_nosh_v");
        swap_name(vs, "litnm_spec_plv1_o_nosh_v", "lit_pl1_o_nosh_v");
        swap_name(vs, "litnm_spec_plv2_o_nosh_v", "lit_pl2_o_nosh_v");
        swap_name(vs, "litnm_spec_plv_o_nosh_v", "lit_pl4_o_nosh_v");
        swap_name(vs, "litnm_skin_v", "lit_skin_v");
        swap_name(vs, "litnm_skin_nosh_v", "lit_skin_nosh_v");
        swap_name(vs, "litnm_skin_pl2_v", "lit_skin_pl4_v");
        swap_name(vs, "litnm_skin_pl1_o_nosh_v", "lit_skin_pl1_o_nosh_v");
        swap_name(vs, "litnm_skin_pl2_o2_nosh_v", "lit_skin_pl2_o_nosh_v");
        swap_name(vs, "litnm_skin_pl2_o4_nosh_v", "lit_skin_pl4_o_nosh_v");
        swap_name(vs, "litnm_skin_plv1_o_nosh_v", "lit_skin_pl1_o_nosh_v");
        swap_name(vs, "litnm_skin_plv2_o_nosh_v", "lit_skin_pl2_o_nosh_v");
        swap_name(vs, "litnm_skin_plv_o_nosh_v", "lit_skin_pl4_o_nosh_v");
        if (!strncmp(fs, "litnm_", 6)) {
            if (strstr(fs, "_nosh_f")) strcpy(fs, "lit_nosh_f");
            else strcpy(fs, "lit_f");
        }
    }
    int discard = p->discard;
    if (f & OSK_GFX_DBG_NO_DISCARD) {
        swap_name(fs, "lit_at_f", "lit_f");
        swap_name(fs, "lit_at_nosh_f", "lit_nosh_f");
        swap_name(fs, "effect_at_f", "effect_f");
        discard = 0;
    }
    if (f & OSK_GFX_DBG_TERRAIN_1LAYER) { /* every layer count, shadowed or not (C6: quadrants with < 5 layers kept theirs) */
        static const char *const k_tf[] = {"terrain_f", "terrain4_f", "terrain3_f", "terrain2_f", "terrain_nosh_f",
                                           "terrain4_nosh_f", "terrain3_nosh_f", "terrain2_nosh_f"};
        for (unsigned i = 0; i < OSK_ARRAY_COUNT(k_tf); i++) swap_name(fs, k_tf[i], "dbg_terrain1_f");
    }
    if (f & OSK_GFX_DBG_UNLIT_FRAG) {
        switch (p->cat) { /* families whose vertex programs output float2 uv in TEXCOORD0 (+ half4 TEXCOORD1) */
        case GFX_CAT_STATIC: case GFX_CAT_ACTOR: case GFX_CAT_LOD: case GFX_CAT_TREELOD: case GFX_CAT_GRASS:
        case GFX_CAT_TERRAIN:
            strcpy(fs, discard ? "dbg_unlit_at_f" : "dbg_unlit_f");
            break;
        default: break;
        }
    }
    if (f & OSK_GFX_DBG_FLAT_FRAG) strcpy(fs, "dbg_flat_f");
    if (f & OSK_GFX_DBG_VS_LEGACY) { /* T-V3 A/B, after the other swaps (e.g. NO_NORMALMAP litnm_v -> lit_v -> legacy) */
        const char *lv = gfx_dbg_legacy_vs(vs);
        if (lv) swap_name(vs, vs, lv);
    }
    if (!strcmp(vs, p->vname) && !strcmp(fs, p->fname)) return idx;
    int layout = p->layout, blend = p->blend; /* p may move? no: static table, but copy before the call anyway */
    int v = gfx_program_get(vs, fs, layout, blend);
    if (v < 0) {
        GFX_LOGE("dbg: no variant %s + %s (layout %d blend %d) for program %d; drawing the original", vs, fs, layout,
                 blend, idx);
        return idx;
    }
    return v;
}

void gfx_dbg_remap_sync(void) {
    if (s_remap_flags != g_gfx.dbg) {
        for (int i = 0; i < GFX_MAX_PROGRAMS; i++) s_remap[i] = -2;
        s_remap_flags = g_gfx.dbg;
    }
}

int gfx_dbg_program(int idx) {
    if (idx < 0 || idx >= GFX_MAX_PROGRAMS) return idx;
    gfx_dbg_remap_sync();
    if (s_remap[idx] == -2) s_remap[idx] = (s16)build_variant(idx, g_gfx.dbg);
    return s_remap[idx];
}

int gfx_dbg_program_q(int idx, int lazy) {
    if (lazy) return gfx_dbg_program(idx);
    if (idx < 0 || idx >= GFX_MAX_PROGRAMS) return idx;
    if (s_remap_flags != g_gfx.dbg) return -2;
    return s_remap[idx];
}

/* ---- partial-render probe ---------------------------------------------------------------------------------- */

#define PROBE_WORD 0x5AA5C33Cu
#define PROBE_STRIDE 16u /* words: 64 B steps, every 32x32 depth tile (4 KB) is sampled 64 times */

static u32 depth_words(void) {
    u32 dw = OSK_ALIGN_UP(GFX_W, SCE_GXM_TILE_SIZEX), dh = OSK_ALIGN_UP(GFX_H, SCE_GXM_TILE_SIZEY);
    return dw * dh;
}

void osk_gfx_depth_probe_arm(void) {
    if (!g_gfx.initialised || g_gfx.in_scene || !g_gfx.depth_mem.ptr) return;
    if (g_gfx.frame > 1) osk_gfx_wait_frame(g_gfx.frame - 1); /* GPU idle: nothing can be writing depth */
    volatile u32 *w = (volatile u32 *)g_gfx.depth_mem.ptr;
    for (u32 i = 0, n = depth_words(); i < n; i += PROBE_STRIDE) w[i] = PROBE_WORD;
    g_gfx.depth_probe_frame = g_gfx.frame; /* the next frame to be built */
}

int osk_gfx_depth_probe_result(void) {
    u32 f = g_gfx.depth_probe_frame;
    if (!f || (s32)(g_gfx.frame - f) <= 0) return -1; /* not armed / probe frame not submitted yet */
    osk_gfx_wait_frame(f);
    const volatile u32 *w = (const volatile u32 *)g_gfx.depth_mem.ptr;
    int changed = 0;
    for (u32 i = 0, n = depth_words(); i < n; i += PROBE_STRIDE) changed += w[i] != PROBE_WORD;
    g_gfx.depth_probe_frame = 0;
    return changed;
}

/* ---- audit ------------------------------------------------------------------------------------------------- */

void osk_gfx_audit(OskGfxAudit *out, int log_details) {
    OskGfxAudit a;
    memset(&a, 0, sizeof a);
    if (!g_gfx.initialised) { if (out) *out = a; return; }
    gfx_resource_audit(&a, log_details);
    for (int i = 0; i < GFX_POOL_COUNT; i++) { /* T-VMEM: CDRAM2 folds into [0] (CDRAM) */
        const GfxPool *p = &g_gfx.pool[i];
        if (!p->base) continue;
        int k = i == GFX_POOL_MAIN ? 1 : 0;
        u32 lf = gfx_range_largest_free(&p->range) >> 10;
        a.pool_kb[k] += p->size >> 10;
        a.pool_used_kb[k] += p->range.used_bytes >> 10;
        a.pool_peak_kb[k] += p->range.peak_bytes >> 10;
        if (lf > a.pool_largest_free_kb[k]) a.pool_largest_free_kb[k] = lf;
    }
    a.cdram2_kb = g_gfx.pool[GFX_POOL_CDRAM2].size >> 10;
    a.cdram2_used_kb = g_gfx.pool[GFX_POOL_CDRAM2].range.used_bytes >> 10;
    a.frame_ring_peak_kb = (g_gfx.ring_peak + 1023) >> 10;
    a.frame_ring_fail = g_gfx.ring_fail;
    a.ui_kb = gfx_ui_image_kb();
    a.os_free_cdram_kb = g_gfx.os_free_cdram_kb[1];
    for (int i = 0; i < GFX_DISPLAY_BUFFERS; i++)
        if (g_gfx.disp_mem[i].node != GFX_NONE)
            a.display_kb += g_gfx.pool[g_gfx.disp_mem[i].pool].nodes[g_gfx.disp_mem[i].node].size >> 10;
    a.depth_kb = g_gfx.pool[g_gfx.depth_mem.pool].nodes[g_gfx.depth_mem.node].size >> 10;
    a.rings_kb = g_gfx.rings_bytes >> 10;
    a.frame_ring_kb = (g_gfx.ring_seg_size * GFX_FRAMES_IN_FLIGHT) >> 10;
    a.patcher_kb = g_gfx.patcher_bytes >> 10;
    for (u32 i = 0; i < g_gfx.defer.count; i++) {
        const GfxDeferEntry *e = &g_gfx.defer.e[(g_gfx.defer.head + i) % g_gfx.defer.cap];
        a.pending_free_kb += g_gfx.pool[e->pool].nodes[e->node].size >> 10;
    }
    u32 used = a.pool_used_kb[0] + a.pool_used_kb[1];
    u32 known = a.tex_kb_cdram + a.tex_kb_main + a.mesh_kb_cdram + a.mesh_kb_main + a.synth_kb + a.terrain_kb_cdram +
                a.terrain_kb_main + a.display_kb + a.rings_kb + a.depth_kb + a.frame_ring_kb + a.patcher_kb +
                a.matblock_kb + a.pending_free_kb + a.ui_kb;
    a.other_kb = used > known ? used - known : 0; /* in-flight stream allocations, font atlas, sky, defaults */
    a.scenes_per_frame = 1;
    a.depth_force_store = (g_gfx.dbg & OSK_GFX_DBG_DEPTH_FORCE_STORE) != 0;
    a.depth_force_load = 0;
    a.color_bpp = 32;
    a.param_buffer_kb = g_gfx.param_buffer_bytes >> 10;
    GFX_LOGI("audit: textures %u (no mips %u, partial chain %u, in main %u: %u KB) | meshes %u (in main %u: %u KB) | "
             "terrain %u (in main %u) | synthetic %u",
             a.textures, a.tex_no_mips, a.tex_partial_mips, a.tex_in_main, a.tex_kb_main, a.meshes, a.mesh_in_main,
             a.mesh_kb_main, a.terrains, a.terrain_in_main, a.synth_meshes);
    GFX_LOGI("audit: GPU KB used %u/%u (CDRAM %u/%u peak %u largest free %u, main %u/%u peak %u largest free %u): "
             "tex %u+%u mesh %u+%u terrain %u+%u synth %u display %u rings %u depth %u frame ring %u patcher %u "
             "matpages %u pending free %u other %u (cdram+main)",
             used, a.pool_kb[0] + a.pool_kb[1], a.pool_used_kb[0], a.pool_kb[0], a.pool_peak_kb[0],
             a.pool_largest_free_kb[0], a.pool_used_kb[1], a.pool_kb[1], a.pool_peak_kb[1], a.pool_largest_free_kb[1],
             a.tex_kb_cdram, a.tex_kb_main, a.mesh_kb_cdram, a.mesh_kb_main, a.terrain_kb_cdram, a.terrain_kb_main,
             a.synth_kb, a.display_kb, a.rings_kb, a.depth_kb, a.frame_ring_kb, a.patcher_kb, a.matblock_kb,
             a.pending_free_kb, a.other_kb);
    GFX_LOGI("audit: T-VMEM CDRAM2 %u/%u KB, UI images %u KB (main), frame ring peak %u/%u KB per frame, frame ring "
             "failures %u, OS free CDRAM after init %u KB",
             a.cdram2_used_kb, a.cdram2_kb, a.ui_kb, a.frame_ring_peak_kb, g_gfx.ring_seg_size >> 10, a.frame_ring_fail,
             a.os_free_cdram_kb);
    GFX_LOGI("audit: %u scene/frame, depth S8D24 tiled force store %u load %u (memory only touched on partial renders), "
             "colour A8B8G8R8 %u bpp, parameter buffer %u KB, vblank %u",
             a.scenes_per_frame, a.depth_force_store, a.depth_force_load, a.color_bpp, a.param_buffer_kb,
             g_gfx.cfg.vblank_interval);
    if (out) *out = a;
}
