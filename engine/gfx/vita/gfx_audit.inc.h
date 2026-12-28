/* The check of every model against the programs it draws with (script word `models`, scripts/vita_models.py): the renderer
 * does not fail when a program and a material do not fit, it draws something wrong. Part of gfx_resource.c. */

static int audit_add(char *buf, u32 cap, u32 *n, u32 sub, const GfxProgram *p, const char *what) {
    if (*n < cap) {
        const int w = snprintf(buf + *n, cap - *n, "%s%u: %s (%s + %s)", *n ? "; " : "", sub, what, p ? p->vname : "-", p ? p->fname : "-");
        *n = w > 0 && *n + (u32)w < cap ? *n + (u32)w : cap;
    }
    return 1;
}

/* What is wrong with a mesh's parts, in words; the number of faults. */
int osk_gfx_mesh_check(OskGpuMesh mesh, char *buf, u32 cap) {
    const int i = gfx_handles_index(&s_mesh_h, mesh);
    u32 n = 0;
    int bad = 0;
    if (cap) buf[0] = 0;
    if (i < 0 || s_mesh[i].is_terrain || !s_mesh[i].mem.ptr) return 0;
    const GfxMeshObj *m = &s_mesh[i];
    const OskMeshHeader *h = (const OskMeshHeader *)m->mem.ptr;
    if (!h->material_count) return 0;
    const OskMaterial *mats = (const OskMaterial *)((const u8 *)h + h->material_offset);
    for (u32 k = 0; k < m->sub_count; k++) {
        const GfxSubDraw *d = &m->subs[k];
        const OskMaterial mt = mats[d->material];
        if (material_skipped(&mt)) continue;
        if (d->program < 0) { bad += audit_add(buf, cap, &n, k, NULL, "no program, not drawn"); continue; }
        const int progs[6] = {d->program, d->program_pl, d->program_pal, d->program_sum > 0 ? d->program_sum : -1,
                              d->program_solid - 1, d->program_solid_pl - 1};
        int reads_glow = 0;
        for (int q = 0; q < 6; q++) {
            const GfxProgram *p = progs[q] >= 0 ? gfx_program(progs[q]) : NULL;
            if (!p) continue;
            if (!strncmp(p->vname, "bringup", 7)) bad += audit_add(buf, cap, &n, k, p, "a stand-in program");
            if (m->layout == OSK_VF_SKINNED && !p->bones.param) bad += audit_add(buf, cap, &n, k, p, "does not follow the bones");
            if (p->sampler_glow >= 0) {
                reads_glow = 1;
                if (d->xtex != GFX_XTEX_GLOW) bad += audit_add(buf, cap, &n, k, p, "reads a glow map that is not bound");
            }
            if (p->sampler_facetint >= 0 && d->xtex != GFX_XTEX_FACEGEN) bad += audit_add(buf, cap, &n, k, p, "reads a face tint that is not bound");
            if (p->sampler_subspec >= 0 && d->xtex != GFX_XTEX_FACEGEN && d->xtex != GFX_XTEX_SKIN) bad += audit_add(buf, cap, &n, k, p, "reads a skin map that is not bound");
            if (p->sampler_env >= 0 && d->xtex != GFX_XTEX_EYE && !d->shine) bad += audit_add(buf, cap, &n, k, p, "reads a cube map that is not bound");
            if (p->sampler_normal >= 0 && !mt.normal_key && d->xtex != GFX_XTEX_WATER) bad += audit_add(buf, cap, &n, k, p, "reads a normal map it does not have");
        }
        const f32 *e = mt.emissive;
        const f32 glow = (e[0] > e[1] ? (e[0] > e[2] ? e[0] : e[2]) : (e[1] > e[2] ? e[1] : e[2])) * e[3];
        if ((mt.flags & OSK_MAT_GLOW) && mt.glow_key && glow > 0.01f && !reads_glow && !(mt.flags & (OSK_MAT_EFFECT | OSK_MAT_WATER | OSK_MAT_SKY)) &&
            (mt.shader_class == OSK_SHADER_LIT || mt.shader_class == OSK_SHADER_LIT_NM || mt.shader_class == OSK_SHADER_FOLIAGE))
            bad += audit_add(buf, cap, &n, k, gfx_program(d->program), "glows all over: no program reads its glow map");
    }
    return bad;
}

/* The programs that stand in for others while drawing (far, lamps, fading, night ...): what one of them has lost of what its
 * original reads. */
void osk_gfx_program_check(void) {
    static const struct { const char *name; const s16 *tab; } k[] = {
        {"far", g_gfx_twin_nm_far}, {"cut", g_gfx_twin_cut}, {"fading", g_gfx_twin_dither}, {"fast", g_gfx_twin_fast_frag},
        {"one lamp", g_gfx_twin_pl1}, {"lamps per vertex", g_gfx_twin_plv}, {"no soft light", g_gfx_twin_fol_nosoft},
        {"no highlight", g_gfx_twin_no_spec}, {"no shadow", g_gfx_twin_nosh}, {"inside the shadow", g_gfx_twin_shi},
        {"no sun map", g_gfx_twin_nosm}, {"skin, no shadow", g_gfx_twin_skin_nosh}, {"snow", g_gfx_twin_snow},
        {"tilt", g_gfx_twin_nmtilt}, {"no sun", g_gfx_twin_nosun}, {"lamps, all round 1", g_gfx_twin_pl_omni[0]},
        {"lamps, all round 2", g_gfx_twin_pl_omni[1]}, {"lamps, all round 4", g_gfx_twin_pl_omni[2]}};
    u32 pairs = 0, bad = 0;
    for (int i = 0; i < GFX_MAX_PROGRAMS; i++) {
        const GfxProgram *p = gfx_program(i);
        if (!p->used) continue;
        for (u32 t = 0; t < sizeof k / sizeof k[0]; t++) {
            const GfxProgram *q = k[t].tab[i] > 0 ? gfx_program(k[t].tab[i] - 1) : NULL;
            if (!q || q == p) continue;
            pairs++;
            const char *lost = p->bones.param && !q->bones.param ? "the bones" : p->sampler_glow >= 0 && q->sampler_glow < 0 ? "the glow map"
                             : p->sampler_facetint >= 0 && q->sampler_facetint < 0 ? "the face tint" : p->tint.param && !q->tint.param ? "the actor's tint"
                             : p->sampler_diffuse >= 0 && q->sampler_diffuse < 0 ? "the texture" : p->discard && !q->discard ? "the alpha test"
                             : p->blend != q->blend ? "the blending" : NULL;
            if (lost) bad++, GFX_LOGI("models: PROGRAM %s + %s, %s (%s + %s): lost %s", p->vname, p->fname, k[t].name, q->vname, q->fname, lost);
        }
    }
    GFX_LOGI("models: %u stand-in programs looked at, %u with something lost", (unsigned)pairs, (unsigned)bad);
}
