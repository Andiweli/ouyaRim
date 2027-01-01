// osk-editions: does Skyrim Special Edition give the converters what the 2011 game gives them? Reads the same paths from both
// editions through the same readers and lists every difference, in groups. Development tool; reads both installs read-only.
//   osk-editions <2011 Data> <Special Edition Data> meshes|textures|clips|files [--prefix p]... [--list file]... [--out report.txt] [--threads n]
// Set OSKC_PLUGINS (as convert_all.py does) to look at the DLCs' archives of the 2011 game too.
#include "bc_codec.h"
#include "bsa.h"
#include "collision.h"
#include "dds.h"
#include "hkx.h"
#include "nif.h"
#include "texture.h"
#include "util.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <mutex>
#include <set>

using namespace oska;

namespace {

typedef std::vector<std::pair<std::string, std::string>> Diffs;  // group, what exactly

std::string num(double v) { return fmt("%.5g", v); }
bool near_(double a, double b, double abs_, double rel) { return std::fabs(a - b) <= std::max(abs_, rel * std::max(std::fabs(a), std::fabs(b))); }

struct Box { f32 lo[3] = {1e30f, 1e30f, 1e30f}, hi[3] = {-1e30f, -1e30f, -1e30f}; };
Box box(const std::vector<f32> &p, u32 n) {
    Box b;
    for (size_t i = 0; i + n <= p.size(); i += n)
        for (u32 k = 0; k < n; k++) b.lo[k] = std::min(b.lo[k], p[i + k]), b.hi[k] = std::max(b.hi[k], p[i + k]);
    return b;
}
double area(const NifGeom &g) {
    double a = 0;
    for (size_t t = 0; t + 2 < g.tris.size(); t += 3) {
        const f32 *p[3] = {&g.pos[g.tris[t] * 3], &g.pos[g.tris[t + 1] * 3], &g.pos[g.tris[t + 2] * 3]};
        double u[3], v[3];
        for (int k = 0; k < 3; k++) u[k] = p[1][k] - p[0][k], v[k] = p[2][k] - p[0][k];
        const double x = u[1] * v[2] - u[2] * v[1], y = u[2] * v[0] - u[0] * v[2], z = u[0] * v[1] - u[1] * v[0];
        a += std::sqrt(x * x + y * y + z * z) / 2;
    }
    return a;
}
// How much every bone holds, and where: the sum of its weights and their centre.
std::map<std::string, std::array<double, 4>> holds(const NifGeom &g) {
    std::map<std::string, std::array<double, 4>> r;
    std::vector<char> had(g.pos.size() / 3, 0);
    for (const NifSkinPartition &p : g.skin.parts) {
        const u32 nw = p.weights_per_vertex;
        if (p.weights.empty() || p.bone_idx.empty()) continue;
        for (size_t v = 0; v < p.vmap.size(); v++) {
            if (had[p.vmap[v]]) continue;
            had[p.vmap[v]] = 1;
            for (u32 k = 0; k < nw; k++) {
                const f32 w = p.weights[v * nw + k];
                const u8 b = p.bone_idx[v * nw + k];
                if (w <= 0 || b >= p.bones.size()) continue;
                auto &h = r[g.skin.bone_names[p.bones[b]]];
                h[0] += w;
                for (int c = 0; c < 3; c++) h[1 + c] += w * g.pos[p.vmap[v] * 3 + c];
            }
        }
    }
    return r;
}

void shape(const NifGeom &a, const NifGeom &b, Diffs &d) {
    auto say = [&](const char *group, const std::string &what) { d.push_back({group, a.name + ": " + what}); };
    if (a.pos.size() != b.pos.size()) say("vertices", fmt("%zu -> %zu", a.pos.size() / 3, b.pos.size() / 3));
    if (a.tris.size() != b.tris.size()) say("triangles", fmt("%zu -> %zu (left out as degenerate: %u -> %u)", a.tris.size() / 3, b.tris.size() / 3, a.degenerate_dropped, b.degenerate_dropped));
    const auto plain = [](const NifGeom &g) { return g.block_type == "BSLODTriShape" || g.block_type == "NiTriStrips" ? std::string("NiTriShape") : g.block_type; };
    if (plain(a) != plain(b)) say("kind of shape", a.block_type + " -> " + b.block_type);
    const Box p = box(a.pos, 3), q = box(b.pos, 3);
    f32 size = 1;
    for (int k = 0; k < 3; k++) size = std::max(size, p.hi[k] - p.lo[k]);
    bool off = false;
    for (int k = 0; k < 3; k++) off |= !near_(p.lo[k], q.lo[k], size * 1e-3, 0) || !near_(p.hi[k], q.hi[k], size * 1e-3, 0);
    if (off) say("bounds", fmt("x %.2f..%.2f y %.2f..%.2f z %.2f..%.2f -> x %.2f..%.2f y %.2f..%.2f z %.2f..%.2f", p.lo[0], p.hi[0], p.lo[1], p.hi[1], p.lo[2], p.hi[2], q.lo[0], q.hi[0], q.lo[1], q.hi[1], q.lo[2], q.hi[2]));
    if (const double x = area(a), y = area(b); !near_(x, y, 1e-2, 2e-3)) say("surface", num(x) + " -> " + num(y));
    const struct { const char *name; const std::vector<f32> &a, &b; u32 n; double far; } has[] = {
        {"normals", a.nrm, b.nrm, 3, 0.02}, {"tangents", a.tan, b.tan, 3, 0.03}, {"bitangents", a.bitan, b.bitan, 3, 0.03}, {"texture coordinates", a.uv, b.uv, 2, 0.01}, {"vertex colours", a.col, b.col, 4, 0.01}};
    for (const auto &h : has) {
        if (h.a.empty() != h.b.empty()) { say(h.name, h.a.empty() ? "only in the Special Edition" : "only in the 2011 game"); continue; }
        if (h.a.empty() || a.pos.size() != b.pos.size() || h.a.size() != h.b.size()) continue;
        // the same vertex order? then value by value; how many are off
        size_t moved = 0, wrong = 0;
        for (size_t v = 0; v < a.pos.size() / 3; v++) {
            bool same = true, ok = true;
            for (int k = 0; k < 3; k++) same = same && std::fabs(a.pos[v * 3 + k] - b.pos[v * 3 + k]) <= size * 1e-4;
            if (!same) { moved++; continue; }
            for (u32 k = 0; k < h.n; k++) ok = ok && near_(h.a[v * h.n + k], h.b[v * h.n + k], h.far, h.n == 2 ? 2e-3 : 0);
            wrong += !ok;
        }
        if (moved && h.n == 3 && &h == has) say("vertex order", fmt("%zu of %zu elsewhere", moved, a.pos.size() / 3));
        if (wrong * 50 > a.pos.size() / 3) say(h.name, fmt("%zu of %zu vertices differ", wrong, a.pos.size() / 3));
    }
    NifMaterial m = a.mat, n = b.mat;
    for (NifMaterial *x : {&m, &n}) {  // what makes no difference in the picture
        if (x->has_alpha_prop && (x->alpha_flags & 1)) x->flags2 &= ~(u32)SLSF2_ZBUFFER_WRITE;  // what blends never writes depth here
        if (x->kind != NifMaterial::LIGHTING) continue;
        if (!x->specular[0] && !x->specular[1] && !x->specular[2]) x->flags1 &= ~(u32)SLSF1_SPECULAR;
        if (!(x->flags1 & SLSF1_SPECULAR)) x->specular[0] = x->specular[1] = x->specular[2] = x->glossiness = x->specular_strength = 0;
    }
    if (m.kind != n.kind || m.shader_type != n.shader_type) say("shader", fmt("%s %u -> %s %u", m.shader_block.c_str(), m.shader_type, n.shader_block.c_str(), n.shader_type));
    if (m.flags1 != n.flags1) say("shader flags 1", fmt("%08x -> %08x (%08x)", m.flags1, n.flags1, m.flags1 ^ n.flags1));
    if (m.flags2 != n.flags2) say("shader flags 2", fmt("%08x -> %08x (%08x)", m.flags2, n.flags2, m.flags2 ^ n.flags2));
    for (int k = 0; k < 9; k++)
        if (norm_texture_path(m.textures[k]) != norm_texture_path(n.textures[k])) say("texture names", fmt("slot %d: ", k) + m.textures[k] + " -> " + n.textures[k]);
    if (norm_texture_path(m.effect_source) != norm_texture_path(n.effect_source) || norm_texture_path(m.effect_greyscale) != norm_texture_path(n.effect_greyscale)) say("texture names", m.effect_source + " -> " + n.effect_source);
    if (m.has_alpha_prop != n.has_alpha_prop || m.alpha_flags != n.alpha_flags || m.alpha_threshold != n.alpha_threshold)
        say("alpha", fmt("%d %04x %u -> %d %04x %u", m.has_alpha_prop, m.alpha_flags, m.alpha_threshold, n.has_alpha_prop, n.alpha_flags, n.alpha_threshold));
    const struct { const char *name; const f32 *a, *b; int n; } val[] = {
        {"emissive", m.emissive, n.emissive, 3}, {"emissive mult", &m.emissive_mult, &n.emissive_mult, 1}, {"alpha value", &m.alpha, &n.alpha, 1}, {"glossiness", &m.glossiness, &n.glossiness, 1},
        {"specular", m.specular, n.specular, 3}, {"specular strength", &m.specular_strength, &n.specular_strength, 1}, {"environment scale", &m.env_scale, &n.env_scale, 1},
        {"refraction", &m.refraction_strength, &n.refraction_strength, 1}, {"soft and rim light", m.lighting_effect, n.lighting_effect, 2}, {"tint", m.tint_color, n.tint_color, 3},
        {"parallax", m.parallax, n.parallax, 4}, {"sparkle", m.sparkle, n.sparkle, 4}, {"eye", m.eye_center, n.eye_center, 6}, {"uv offset", m.uv_offset, n.uv_offset, 2}, {"uv scale", m.uv_scale, n.uv_scale, 2},
        {"effect colour", m.effect_emissive, n.effect_emissive, 4}, {"effect falloff", m.effect_falloff, n.effect_falloff, 4}, {"effect soft depth", &m.effect_soft_depth, &n.effect_soft_depth, 1}};
    for (const auto &v : val)
        for (int k = 0; k < v.n; k++)
            if (!near_(v.a[k], v.b[k], 1e-4, 1e-4) && !(std::isnan(v.a[k]) && std::isnan(v.b[k]))) { say("material values", std::string(v.name) + " " + num(v.a[k]) + " -> " + num(v.b[k])); break; }
    if (m.clamp_mode != n.clamp_mode) say("material values", fmt("clamp %u -> %u", m.clamp_mode, n.clamp_mode));
    if (m.anims.size() != n.anims.size()) say("material animation", fmt("%zu -> %zu", m.anims.size(), n.anims.size()));
    else for (size_t k = 0; k < m.anims.size(); k++) if (m.anims[k].keys != n.anims[k].keys || m.anims[k].stop != n.anims[k].stop || m.anims[k].variable != n.anims[k].variable) { say("material animation", "other keys"); break; }
    if (a.skinned != b.skinned) { say("skin", a.skinned ? "none any more" : "new"); return; }
    if (!a.skinned) return;
    std::set<std::string> x(a.skin.bone_names.begin(), a.skin.bone_names.end()), y(b.skin.bone_names.begin(), b.skin.bone_names.end());
    if (x != y) say("bones", fmt("%zu -> %zu", x.size(), y.size()));
    std::multiset<u16> body[2];
    for (const auto &q2 : a.skin.parts) body[0].insert(q2.body_part);
    for (const auto &q2 : b.skin.parts) body[1].insert(q2.body_part);
    if (std::set<u16>(body[0].begin(), body[0].end()) != std::set<u16>(body[1].begin(), body[1].end())) say("body parts", fmt("%zu -> %zu", body[0].size(), body[1].size()));
    else if (body[0].size() != body[1].size()) say("count of skin partitions", fmt("%zu -> %zu", body[0].size(), body[1].size()));
    const auto g = holds(a), h = holds(b);
    const double all = std::max<double>(1, (double)a.pos.size() / 3);
    for (const auto &k : g) {
        const auto it = h.find(k.first);
        const std::array<double, 4> o = it == h.end() ? std::array<double, 4>{} : it->second;
        bool bad = !near_(k.second[0], o[0], all * 3e-3, 0.01);
        for (int c = 1; c < 4; c++) bad |= !near_(k.second[c], o[c], all * size * 3e-3, 0.01);
        if (bad) { say("bone weights", k.first + " " + num(k.second[0]) + " -> " + num(o[0])); break; }
    }
    for (size_t i = 0; i < a.skin.bone_names.size() && x == y; i++)
        for (size_t j = 0; j < b.skin.bone_names.size(); j++)
            if (a.skin.bone_names[i] == b.skin.bone_names[j] && i < a.skin.skin_to_bone.size() && j < b.skin.skin_to_bone.size()) {
                bool bad = false;
                for (int k = 0; k < 12; k++) bad |= !near_(a.skin.skin_to_bone[i][(size_t)k], b.skin.skin_to_bone[j][(size_t)k], k % 4 == 3 ? 0.02 : 1e-3, 1e-3);
                if (bad) { say("bind pose", a.skin.bone_names[i]); return; }
                break;
            }
}

void model(const std::vector<u8> &x, const std::vector<u8> &y, bool far, Diffs &d) {
    NifParseOptions po;
    po.skinned = po.collision = po.particles = po.node_worlds = true;
    NifFile a, b;
    std::string e;
    if (!nif_parse(x.data(), x.size(), po, a, e)) { d.push_back({"unreadable (2011)", e}); if (nif_parse(y.data(), y.size(), po, b, e)) return; }
    else if (!nif_parse(y.data(), y.size(), po, b, e)) { d.push_back({"UNREADABLE", e}); return; }
    for (const auto &m : b.stats.size_mismatch_types)
        if (std::find(a.stats.size_mismatch_types.begin(), a.stats.size_mismatch_types.end(), m) == a.stats.size_mismatch_types.end()) d.push_back({"SIZE OF A BLOCK", m});
    if (a.geoms.size() != b.geoms.size() && !far) {
        std::string s = fmt("%zu -> %zu:", a.geoms.size(), b.geoms.size());
        for (const auto &g : a.geoms) s += " " + g.name + fmt("(%zu)", g.tris.size() / 3);
        s += " ->";
        for (const auto &g : b.geoms) s += " " + g.name + fmt("(%zu)", g.tris.size() / 3);
        d.push_back({"count of shapes", s});
    }
    if (far) { // distant objects: the later edition divides them among other shapes, the whole is what counts
        double t[2] = {}, s[2] = {};
        Box w[2];
        for (int k = 0; k < 2; k++)
            for (const NifGeom &g : (k ? b : a).geoms) {
                t[k] += (double)g.tris.size() / 3, s[k] += area(g);
                const Box x2 = box(g.pos, 3);
                for (int c = 0; c < 3; c++) w[k].lo[c] = std::min(w[k].lo[c], x2.lo[c]), w[k].hi[c] = std::max(w[k].hi[c], x2.hi[c]);
            }
        if (t[0] != t[1]) d.push_back({"distant objects: triangles", fmt("%.0f -> %.0f (%+.1f %%)", t[0], t[1], 100 * (t[1] / std::max(1.0, t[0]) - 1))});
        if (!near_(s[0], s[1], 1, 5e-3)) d.push_back({"distant objects: surface", num(s[0]) + " -> " + num(s[1])});
        for (int c = 0; c < 3; c++) if (!near_(w[0].lo[c], w[1].lo[c], 20, 0) || !near_(w[0].hi[c], w[1].hi[c], 20, 0)) { d.push_back({"distant objects: bounds", ""}); break; }
        return;
    }
    std::vector<char> used(b.geoms.size(), 0);
    for (size_t i = 0; i < a.geoms.size(); i++) {
        size_t j = b.geoms.size();
        if (i < b.geoms.size() && !used[i] && b.geoms[i].name == a.geoms[i].name) j = i;
        for (size_t k = 0; k < b.geoms.size() && j == b.geoms.size(); k++) if (!used[k] && b.geoms[k].name == a.geoms[i].name) j = k;
        if (j == b.geoms.size() && a.geoms.size() == b.geoms.size() && !used[i]) { j = i; d.push_back({"name of a shape", a.geoms[i].name + " -> " + b.geoms[i].name}); }
        if (j == b.geoms.size()) continue;
        used[j] = 1;
        shape(a.geoms[i], b.geoms[j], d);
    }
    std::string miss;
    std::string moved;
    for (const auto &n : a.node_world_by_name) {
        const auto it = b.node_world_by_name.find(n.first);
        if (it == b.node_world_by_name.end()) { miss += " " + n.first; continue; }
        for (size_t k = 0; k < 12; k++) if (!std::isnan(n.second[k]) && !near_(n.second[k], it->second[k], 1e-2, 1e-3)) { moved += " " + n.first + fmt(" %.3f -> %.3f", n.second[k], it->second[k]); break; }
    }
    if (!miss.empty()) d.push_back({"nodes gone", miss});
    if (!moved.empty()) d.push_back({"nodes elsewhere", moved});
    if (a.collisions.size() != b.collisions.size()) d.push_back({"count of collision objects", fmt("%zu -> %zu", a.collisions.size(), b.collisions.size())});
    ColSoup s, t;
    ColStats cs, ct;
    std::string e1, e2;
    const bool c1 = extract_collision(a, x.data(), x.size(), ColOptions(), s, cs, e1), c2 = extract_collision(b, y.data(), y.size(), ColOptions(), t, ct, e2);
    if (c1 != c2) d.push_back({"collision", fmt("%d -> %d ", c1, c2) + e1 + e2});
    else if (c1 && s.verts.size() != t.verts.size()) d.push_back({"collision", fmt("%zu -> %zu triangles", s.verts.size() / 9, t.verts.size() / 9)});
    if (a.psys.size() != b.psys.size()) d.push_back({"count of particle systems", fmt("%zu -> %zu", a.psys.size(), b.psys.size())});
    else for (size_t i = 0; i < a.psys.size(); i++) {
        const NifParticleSystem &p = a.psys[i], &q = b.psys[i];
        if (p.max_particles != q.max_particles || p.subtex != q.subtex || p.modifiers != q.modifiers || p.speed != q.speed || p.life != q.life || p.radius != q.radius || p.birth.keys != q.birth.keys ||
            p.birth.value[0] != q.birth.value[0] || p.world_space != q.world_space || p.scales != q.scales || p.clips.size() != q.clips.size() || std::memcmp(p.world, q.world, sizeof p.world) ||
            std::memcmp(p.colors, q.colors, sizeof p.colors) || norm_texture_path(p.mat.effect_source) != norm_texture_path(q.mat.effect_source) || p.mat.alpha_flags != q.mat.alpha_flags ||
            p.mesh_points.size() != q.mesh_points.size() || p.warnings.size() < q.warnings.size())
            d.push_back({"particle system", p.name + fmt(": most %u -> %u, mesh points %zu -> %zu, modifiers %zu -> %zu", p.max_particles, q.max_particles, p.mesh_points.size() / 3, q.mesh_points.size() / 3, p.modifiers.size(), q.modifiers.size())});
    }
    if (a.value_nodes.size() != b.value_nodes.size()) d.push_back({"add-on nodes", fmt("%zu -> %zu", a.value_nodes.size(), b.value_nodes.size())});
}

// The picture at 32 pixels or less, as numbers from 0 to 1.
bool small(const DdsImage &im, std::vector<f32> &out, u32 &w, u32 &h) {
    const auto &f = im.faces[0];
    size_t l = 0;
    while (l + 1 < f.size() && (f[l].width > 32 || f[l].height > 32)) l++;
    w = f[l].width, h = f[l].height;
    std::vector<u8> px((size_t)w * h * 4);
    const int code = im.format == DdsFormat::BC1 ? 1 : im.format == DdsFormat::BC2 ? 2 : im.format == DdsFormat::BC3 ? 3 : 0;
    if (code) bc_decode_image(code, f[l].data.data(), w, h, px.data());
    else if (im.format == DdsFormat::RGBA8) px = f[l].data;
    else return false;
    out.clear();
    for (u8 v : px) out.push_back((f32)v / 255.f);
    return true;
}

std::atomic<u64> paks[2];  // bytes, 2011 and Special Edition

void picture(const std::string &path, const std::vector<u8> &x, const std::vector<u8> &y, Diffs &d) {
    DdsImage a, b;
    std::string e;
    if (!dds_parse(x.data(), x.size(), a, e)) { d.push_back({"unreadable (2011)", e}); return; }
    if (!dds_parse(y.data(), y.size(), b, e)) { d.push_back({"UNREADABLE", e}); return; }
    // as the converter writes them: the kind, the size and the levels in the pak
    TexResult ta, tb;
    if (!convert_dds(x.data(), x.size(), path, TexOptions(), ta, e)) d.push_back({"not converted (2011)", e});
    else if (!convert_dds(y.data(), y.size(), path, TexOptions(), tb, e)) d.push_back({"NOT CONVERTED", e});
    else {
        paks[0] += ta.payload.size(), paks[1] += tb.payload.size();
        const std::string src = fmt("   (%s %u x %u -> %s %u x %u)", a.src_format.c_str(), a.width, a.height, b.src_format.c_str(), b.width, b.height);
        if (ta.hdr.width != tb.hdr.width || ta.hdr.height != tb.hdr.height)
            d.push_back({fmt("pak: size x %g, ", (double)tb.hdr.width / ta.hdr.width) + tex_class_name(tex_class_for_path(path)), fmt("%u x %u -> %u x %u", ta.hdr.width, ta.hdr.height, tb.hdr.width, tb.hdr.height) + src});
        else if (ta.hdr.mip_count > tb.hdr.mip_count + 1u) d.push_back({"pak: levels", fmt("%u -> %u", ta.hdr.mip_count, tb.hdr.mip_count) + src});
        if (ta.hdr.format != tb.hdr.format) d.push_back({"pak: format " + a.src_format.substr(0, 5) + " -> " + b.src_format.substr(0, 5), src});
    }
    if (a.cube != b.cube) d.push_back({"cube map", ""});
    std::vector<f32> p, q;
    u32 w, h, w2, h2;
    if (!small(a, p, w, h) || !small(b, q, w2, h2)) return;
    if (w != w2 || h != h2) { if (w * h2 != h * w2) d.push_back({"other shape", fmt("%u x %u -> %u x %u", w, h, w2, h2)}); return; }
    double err[2] = {}, mean[4] = {}, mean2[4] = {};
    for (size_t i = 0; i < p.size(); i++) {
        err[(i & 3) == 3] += (p[i] - q[i]) * (p[i] - q[i]);
        mean[i & 3] += p[i], mean2[i & 3] += q[i];
    }
    const double n = (double)w * h, rgb = std::sqrt(err[0] / (n * 3)), al = std::sqrt(err[1] / n);
    const std::string means = fmt(" mean %.3f %.3f %.3f %.3f -> %.3f %.3f %.3f %.3f", mean[0] / n, mean[1] / n, mean[2] / n, mean[3] / n, mean2[0] / n, mean2[1] / n, mean2[2] / n, mean2[3] / n);
    if (rgb > 0.04) d.push_back({rgb > 0.1 ? "another picture" : "colours a little off", fmt("%.3f", rgb) + means});
    if (al > 0.04) d.push_back({"other alpha", fmt("%.3f", al) + means});
}

void clip(const std::vector<u8> &x, const std::vector<u8> &y, Diffs &d) {
    using namespace oskanim;
    HkxPack a, b;
    std::string e;
    if (!a.parse(x, &e)) { d.push_back({"unreadable (2011)", e}); return; }
    if (!b.parse(y, &e)) { d.push_back({"UNREADABLE", e}); return; }
    std::map<std::string, int> ca, cb;
    for (const auto &o : a.objects()) ca[o.second]++;
    for (const auto &o : b.objects()) cb[o.second]++;
    if (ca != cb) d.push_back({"objects", fmt("%zu -> %zu", a.objects().size(), b.objects().size())});
    std::multiset<std::string> sa, sb;
    for (const auto &s : a.strings_in(0, (u32)x.size())) if (!s.second.empty()) sa.insert(s.second);
    for (const auto &s : b.strings_in(0, (u32)y.size())) if (!s.second.empty()) sb.insert(s.second);
    std::vector<HkxSkeleton> k1, k2;
    if (hkx_read_skeletons(a, k1, &e) != hkx_read_skeletons(b, k2, &e) || k1.size() != k2.size()) d.push_back({"SKELETONS", fmt("%zu -> %zu ", k1.size(), k2.size()) + e});
    else for (size_t i = 0; i < k1.size(); i++) {
        if (k1[i].bones != k2[i].bones || k1[i].parents != k2[i].parents || k1[i].float_slots != k2[i].float_slots) d.push_back({"BONES", k1[i].name});
        else for (size_t j = 0; j < k1[i].ref_pose.size(); j++) {
            bool bad = false;
            for (int c = 0; c < 3; c++) bad |= !near_(k1[i].ref_pose[j].t[c], k2[i].ref_pose[j].t[c], 1e-3, 1e-4) || !near_(k1[i].ref_pose[j].s[c], k2[i].ref_pose[j].s[c], 1e-4, 1e-4);
            for (int c = 0; c < 4; c++) bad |= !near_(k1[i].ref_pose[j].q[c], k2[i].ref_pose[j].q[c], 1e-4, 0);
            if (bad) { d.push_back({"POSE AT REST", k1[i].name + " " + k1[i].bones[j]}); break; }
        }
    }
    if (a.of_class("hkaSplineCompressedAnimation").empty() && b.of_class("hkaSplineCompressedAnimation").empty()) {
        if (sa != sb) d.push_back({"graph: other names", fmt("%zu -> %zu", sa.size(), sb.size())});
        return;
    }
    HkxSplineAnim p, q;
    HkxBinding bp, bq;
    if (!hkx_read_animation(a, p, bp, &e)) { d.push_back({"unreadable (2011)", e}); return; }
    if (!hkx_read_animation(b, q, bq, &e)) { d.push_back({"UNREADABLE", e}); return; }
    if (p.num_tracks != q.num_tracks || p.num_float_tracks != q.num_float_tracks) { d.push_back({"tracks", fmt("%u + %u -> %u + %u", p.num_tracks, p.num_float_tracks, q.num_tracks, q.num_float_tracks)}); return; }
    if (!near_(p.duration, q.duration, 1e-4, 0) || p.num_frames != q.num_frames) d.push_back({"length", fmt("%.3f s %u -> %.3f s %u", p.duration, p.num_frames, q.duration, q.num_frames)});
    if (bp.track_to_bone != bq.track_to_bone || bp.blend_hint != bq.blend_hint || bp.float_to_slot != bq.float_to_slot) d.push_back({"BINDING", ""});
    bool notes = p.annotation_tracks.size() == q.annotation_tracks.size();
    for (size_t i = 0; notes && i < p.annotation_tracks.size(); i++) {
        notes = p.annotation_tracks[i].size() == q.annotation_tracks[i].size();
        for (size_t j = 0; notes && j < p.annotation_tracks[i].size(); j++) notes = p.annotation_tracks[i][j].text == q.annotation_tracks[i][j].text && near_(p.annotation_tracks[i][j].time, q.annotation_tracks[i][j].time, 1e-3, 0);
    }
    if (!notes) d.push_back({"events", ""});
    double worst = 0, turn = 0;
    for (u32 t = 0; t < p.num_tracks; t++)
        for (int s = 0; s <= 8; s++) {
            double t1[3], q1[4], s1[3], t2[3], q2[4], s2[3], dot = 0;
            p.eval(t, p.duration * s / 8, t1, q1, s1), q.eval(t, q.duration * s / 8, t2, q2, s2);
            for (int c = 0; c < 3; c++) worst = std::max({worst, std::fabs(t1[c] - t2[c]), std::fabs(s1[c] - s2[c])});
            for (int c = 0; c < 4; c++) dot += q1[c] * q2[c];
            turn = std::max(turn, 2 * std::acos(std::min(1.0, std::fabs(dot))) * 57.29578);
        }
    if (worst > 0.05 || turn > 1) d.push_back({"poses", fmt("up to %.3f units, %.2f degrees", worst, turn)});
}

}  // namespace

int main(int argc, char **argv) {
    std::vector<std::string> pos, prefix, lists;
    std::string out;
    unsigned threads = 0;
    for (int i = 1; i < argc; i++) {
        const std::string a = argv[i];
        if (a == "--prefix" && i + 1 < argc) prefix.push_back(norm_path(argv[++i]));
        else if (a == "--list" && i + 1 < argc) lists.push_back(argv[++i]);
        else if (a == "--out" && i + 1 < argc) out = argv[++i];
        else if (a == "--threads" && i + 1 < argc) threads = (unsigned)std::atoi(argv[++i]);
        else pos.push_back(a);
    }
    if (pos.size() != 3) {
        std::fprintf(stderr, "usage: osk-editions <2011 Data> <Special Edition Data> meshes|textures|clips|files [--prefix p]... [--list file]... [--out report.txt] [--threads n]\n");
        return 2;
    }
    const std::string kind = pos[2];
    std::vector<std::string> names, more;
    if (kind == "meshes") names = {"Meshes"};
    else if (kind == "textures") names = {"Textures"};
    else if (kind == "clips") names = {"Animations"};
    else names = {"Meshes", "Misc", "Sounds", "Animations", "Voices"}, more = {"VoicesExtra"};
    BsaSet a, b;
    std::string err;
    if (!a.open_data_dir(pos[0], names, &err, more) || !b.open_data_dir(pos[1], names, &err, more)) { std::fprintf(stderr, "error: %s\n", err.c_str()); return 1; }
    std::set<std::string> want;
    for (const std::string &l : lists) for (const std::string &p : read_lines(l)) want.insert(norm_path(p));
    std::vector<std::string> paths;
    for (const std::string &p : a.list()) {
        const std::string ext = p.size() > 4 ? p.substr(p.size() - 4) : "";
        const bool is_model = ext == ".nif" || ext == ".btr" || ext == ".bto", is_pic = ext == ".dds", is_clip = ext == ".hkx";
        if (kind == "meshes" ? !is_model : kind == "textures" ? !is_pic : kind == "clips" ? !is_clip : is_model || is_pic || is_clip) continue;
        if (!want.empty() && !want.count(p)) continue;
        if (prefix.empty() || std::any_of(prefix.begin(), prefix.end(), [&](const std::string &x) { return starts_with(p, x); })) paths.push_back(p);
    }
    std::vector<Diffs> found(paths.size());
    parallel_for(paths.size(), threads, [&](size_t i) {
        std::vector<u8> x, y;
        std::string e;
        if (!b.find(paths[i])) { found[i].push_back({"NOT IN THE SPECIAL EDITION", ""}); return; }
        if (!a.extract(paths[i], x, &e)) { found[i].push_back({"unreadable (2011)", e}); return; }
        if (!b.extract(paths[i], y, &e)) { found[i].push_back({"UNREADABLE", e}); return; }
        try {
            if (kind == "meshes") model(x, y, ends_with(paths[i], ".bto"), found[i]);
            else if (kind == "textures") picture(paths[i], x, y, found[i]);
            else if (kind == "clips") clip(x, y, found[i]);
            else if (x != y) found[i].push_back({"other bytes " + paths[i].substr(paths[i].rfind('.')), fmt("%zu -> %zu", x.size(), y.size())});
        } catch (const std::exception &ex) { found[i].push_back({"UNREADABLE", ex.what()}); }
    });
    std::map<std::string, std::vector<std::string>> groups;
    std::map<std::string, std::set<size_t>> files;
    size_t same = 0;
    for (size_t i = 0; i < paths.size(); i++) {
        same += found[i].empty();
        for (const auto &d : found[i]) groups[d.first].push_back(paths[i] + ": " + d.second), files[d.first].insert(i);
    }
    std::printf("%zu %s, %zu the same\n", paths.size(), kind.c_str(), same);
    if (kind == "textures") std::printf("in the paks: %.1f MB -> %.1f MB\n", (double)paks[0] / 1e6, (double)paks[1] / 1e6);
    std::string text;
    for (const auto &g : groups) {
        std::printf("%6zu  %s   (e.g. %.150s)\n", files[g.first].size(), g.first.c_str(), g.second[0].c_str());
        text += "== " + g.first + fmt(": %zu files\n", files[g.first].size());
        for (const std::string &s : g.second) text += s + "\n";
    }
    if (!out.empty() && !write_text(out, text)) { std::fprintf(stderr, "error: cannot write %s\n", out.c_str()); return 1; }
    return 0;
}
