// osk-nifdump: prints what the NIF reader sees in one or more NIFs (shapes, materials, scene-graph context,
// converter render classification). Debug tool; reads the Skyrim install read-only.
//   osk-nifdump [--data DIR] [--skinned] [--blocks] meshes/foo/bar.nif ...
#include "bsa.h"
#include "mesh.h"
#include "nif.h"
#include "texture_driver.h"
#include "util.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>

using namespace oska;

int main(int argc, char **argv) {
    std::string data = default_skyrim_data_dir();
    std::vector<std::string> paths;
    bool skinned = false, blocks = false;
    f32 low = -1e30f;
    f32 zp[3] = {0, 0, -1}; // T-INTROVIS: --zprof X Y R: height histogram of the vertices within R of (X, Y)
    for (int i = 1; i < argc; i++) {
        std::string a = argv[i];
        if (a == "--data" && i + 1 < argc) data = argv[++i];
        else if (a == "--skinned") skinned = true;
        else if (a == "--blocks") blocks = true;
        else if (a == "--low" && i + 1 < argc) low = (f32)atof(argv[++i]); // T-INTROVIS: xy (20-unit bins) of vertices below Z
        else if (a == "--zprof" && i + 3 < argc) { zp[0] = (f32)atof(argv[++i]); zp[1] = (f32)atof(argv[++i]); zp[2] = (f32)atof(argv[++i]); }
        else if (a[0] != '-') paths.push_back(a);
        else {
            std::fprintf(stderr, "usage: osk-nifdump [--data DIR] [--skinned] [--blocks] mesh.nif ...\n");
            return 2;
        }
    }
    BsaSet set;
    std::string err;
    if (!set.open_data_dir(data, {"Meshes"}, &err)) { std::fprintf(stderr, "error: %s\n", err.c_str()); return 1; }
    for (std::string p : paths) {
        p = norm_path(p);
        if (!starts_with(p, "meshes/")) p = "meshes/" + p;
        std::vector<u8> d;
        if (!set.extract(p, d, &err)) { std::printf("%s: missing (%s)\n", p.c_str(), err.c_str()); continue; }
        NifFile nif;
        NifParseOptions po;
        po.skinned = skinned;
        if (!nif_parse(d.data(), d.size(), po, nif, err)) { std::printf("%s: parse error %s\n", p.c_str(), err.c_str()); continue; }
        std::printf("%s: %zu shapes, %zu blocks\n", p.c_str(), nif.geoms.size(), nif.blocks.type_of.size());
        if (low > -1e29f) {
            std::map<std::pair<int, int>, int> h;
            for (const NifGeom &g : nif.geoms)
                for (size_t v = 0; v + 2 < g.pos.size(); v += 3)
                    if (g.pos[v + 2] < low) h[{(int)std::floor(g.pos[v] / 20) * 20, (int)std::floor(g.pos[v + 1] / 20) * 20}]++;
            for (auto &kv : h) std::printf("  x %5d y %5d  %d\n", kv.first.first, kv.first.second, kv.second);
            continue;
        }
        if (zp[2] > 0) {
            std::map<int, int> h;
            for (const NifGeom &g : nif.geoms)
                for (size_t v = 0; v + 2 < g.pos.size(); v += 3)
                    if (std::fabs(g.pos[v] - zp[0]) < zp[2] && std::fabs(g.pos[v + 1] - zp[1]) < zp[2]) h[(int)std::floor(g.pos[v + 2] / 5) * 5]++;
            for (auto &kv : h) std::printf("  z %5d..%-5d %d\n", kv.first, kv.first + 5, kv.second);
            continue;
        }
        if (getenv("OSK_NIFDUMP_BOUNDS")) // T-INTROVIS: per-shape bounds + pairwise vertex identity
            for (size_t gi = 0; gi < nif.geoms.size(); gi++) {
                const NifGeom &g = nif.geoms[gi];
                f32 mn[3] = {1e30f, 1e30f, 1e30f}, mx[3] = {-1e30f, -1e30f, -1e30f};
                for (size_t v = 0; v + 2 < g.pos.size(); v += 3)
                    for (int k = 0; k < 3; k++) { mn[k] = std::fmin(mn[k], g.pos[v + k]); mx[k] = std::fmax(mx[k], g.pos[v + k]); }
                std::printf("  bounds [%u] x %.1f..%.1f y %.1f..%.1f z %.1f..%.1f\n", g.block_index, mn[0], mx[0], mn[1], mx[1], mn[2], mx[2]);
                for (size_t gj = 0; gj < gi; gj++) {
                    const NifGeom &h = nif.geoms[gj];
                    if (h.pos.size() != g.pos.size()) continue;
                    f32 md = 0, sd = 0;
                    for (size_t v = 0; v < g.pos.size(); v++) { f32 d = g.pos[v] - h.pos[v]; md = std::fmax(md, std::fabs(d)); if (v % 3 == 2) sd += d; }
                    std::printf("    vs [%u]: max |dpos| %.3f  mean dz %.3f\n", h.block_index, md, sd / (f32)(g.pos.size() / 3));
                }
            }
        if (blocks)
            for (size_t b = 0; b < nif.blocks.type_of.size(); b++)
                std::printf("  [%zu] %s (%u B)\n", b, nif.blocks.type((s32)b).c_str(), nif.blocks.sizes[b]);
        for (const NifGeom &g : nif.geoms) {
            const NifMaterial &m = g.mat;
            std::printf("  shape [%u] %s '%s' parent '%s' v %zu t %zu%s%s%s%s%s%s%s\n", g.block_index, g.block_type.c_str(),
                        g.name.c_str(), g.parent_name.c_str(), g.pos.size() / 3, g.tris.size() / 3,
                        g.has_controller ? " CTLR" : "", g.parent_animated ? " PARENT_ANIM" : "",
                        g.editor_marker ? " EDITOR_MARKER" : "", g.emitter_mesh ? " EMITTER_MESH" : "",
                        g.under_particle_node ? " PARTICLE_NODE" : "", g.billboard ? " BILLBOARD" : "",
                        g.col.empty() ? "" : " vcol");
            if (!g.col.empty()) { /* vertex colour range: effects take their palette row / density from it */
                f32 lo[4] = {1e9f, 1e9f, 1e9f, 1e9f}, hi[4] = {-1e9f, -1e9f, -1e9f, -1e9f}, sum[4] = {0, 0, 0, 0};
                size_t nv = g.col.size() / 4;
                for (size_t v = 0; v < nv; v++)
                    for (int k = 0; k < 4; k++) {
                        f32 c = g.col[v * 4 + k];
                        lo[k] = c < lo[k] ? c : lo[k], hi[k] = c > hi[k] ? c : hi[k], sum[k] += c;
                    }
                std::printf("    vcol min %.2f %.2f %.2f %.2f max %.2f %.2f %.2f %.2f mean %.2f %.2f %.2f %.2f\n", lo[0],
                            lo[1], lo[2], lo[3], hi[0], hi[1], hi[2], hi[3], sum[0] / nv, sum[1] / nv, sum[2] / nv,
                            sum[3] / nv);
            }
            if (g.skinned && getenv("OSK_NIFDUMP_PARTS")) /* dismember partitions: body part, flags, size, height, bones */
                for (const NifSkinPartition &sp : g.skin.parts) {
                    f32 zlo = 1e30f, zhi = -1e30f;
                    std::map<std::string, f32> bw;
                    for (size_t v = 0; v < sp.vmap.size(); v++) {
                        const f32 z = g.pos[sp.vmap[v] * 3 + 2];
                        zlo = std::fmin(zlo, z), zhi = std::fmax(zhi, z);
                        for (u32 k = 0; k < sp.weights_per_vertex; k++) {
                            const size_t i = v * sp.weights_per_vertex + k;
                            if (i < sp.weights.size() && sp.bone_idx[i] < sp.bones.size())
                                bw[g.skin.bone_names[sp.bones[sp.bone_idx[i]]]] += sp.weights[i];
                        }
                    }
                    std::printf("    part %u flags %04x v %zu t %zu z %.1f..%.1f:", sp.body_part, sp.part_flags, sp.vmap.size(),
                                sp.tris.size() / 3, zlo, zhi);
                    for (auto &kv : bw) std::printf(" %s %.0f", kv.first.c_str(), kv.second);
                    std::printf("\n");
                }
            std::printf("    shader %s type %u f1 %08x f2 %08x ctlr %d clamp %u alpha %.3f\n",
                        m.shader_block.empty() ? "<none>" : m.shader_block.c_str(), m.shader_type, m.flags1, m.flags2,
                        m.has_controller, m.clamp_mode, m.alpha);
            if (m.kind == NifMaterial::LIGHTING) {
                for (int i = 0; i < 9; i++)
                    if (!m.textures[i].empty()) std::printf("    tex%d %s\n", i, m.textures[i].c_str());
                std::printf("    emit %.3f %.3f %.3f x%.3f refr %.3f gloss %.1f spec x%.3f lfx %.3f %.3f\n", m.emissive[0],
                            m.emissive[1], m.emissive[2], m.emissive_mult, m.refraction_strength, m.glossiness,
                            m.specular_strength, m.lighting_effect[0], m.lighting_effect[1]);
                if (m.has_tint)
                    std::printf("    tint %.3f %.3f %.3f\n", m.tint_color[0], m.tint_color[1], m.tint_color[2]);
                if (m.shader_type == 1 || m.shader_type == 11 || m.shader_type == 16) std::printf("    env scale %.3f\n", m.env_scale);
                if (m.shader_type == 11)
                    std::printf("    multi-layer parallax: inner thickness %.3f refraction %.3f inner uv scale %.3f %.3f\n",
                                m.parallax[0], m.parallax[1], m.parallax[2], m.parallax[3]);
            } else if (m.kind == NifMaterial::EFFECT) {
                std::printf("    source '%s' greyscale '%s' emit %.3f %.3f %.3f %.3f x%.3f\n", m.effect_source.c_str(),
                            m.effect_greyscale.c_str(), m.effect_emissive[0], m.effect_emissive[1], m.effect_emissive[2],
                            m.effect_emissive[3], m.emissive_mult);
                std::printf("    lighting influence %u env min lod %u falloff %.3f %.3f %.3f %.3f soft depth %.2f\n",
                            m.effect_lighting_influence, m.effect_env_min_lod, m.effect_falloff[0], m.effect_falloff[1],
                            m.effect_falloff[2], m.effect_falloff[3], m.effect_soft_depth);
            } else if (!m.sky_source.empty() || m.shader_block == "BSSkyShaderProperty") {
                std::printf("    sky source '%s' object type %u\n", m.sky_source.c_str(), m.sky_object_type);
            }
            if (m.has_alpha_prop) std::printf("    alpha flags %04x threshold %u\n", m.alpha_flags, m.alpha_threshold);
            for (const NifShaderAnim &a : m.anims) {  // T-FXANIM
                std::printf("    anim %s var %u flags %04x (cycle %u%s) freq %.3f phase %.3f start %.3f stop %.3f interp %s "
                            "value %.3f keys %u type %u%s%s\n",
                            a.ctlr_type.c_str(), a.variable, a.flags, a.cycle(), a.active() ? " active" : " INACTIVE",
                            a.frequency, a.phase, a.start, a.stop, a.interp_type.empty() ? "<none>" : a.interp_type.c_str(),
                            a.value[0], a.key_count, a.key_type, a.sequence.empty() ? "" : " sequence ",
                            a.sequence.c_str());
                const u32 kf = a.key_floats();
                for (u32 k = 0; k < a.key_count && k < 12; k++) {
                    std::printf("      key t %.3f v", a.keys[k * kf]);
                    for (u32 j = 1; j < kf; j++) std::printf(" %.4f", a.keys[k * kf + j]);
                    std::printf("\n");
                }
            }
            if (m.anim_unparsed) std::printf("    anim: %u other controllers\n", m.anim_unparsed);
            ShapeClass sc = classify_shape(g, is_lod_mesh_path(p));
            std::printf("    -> converter: %s\n", shape_class_name(sc));
        }
    }
    return 0;
}
