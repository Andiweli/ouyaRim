#include "skin.h"

#include "util.h"
#include "subspec.h"

#include <osk/skin.h>
#include <osk/anim.h>

#include <osk/hash.h>
#include <osk/mesh.h>

#include <meshoptimizer.h>

#include <algorithm>
#include <cctype>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <set>

namespace oska {

u64 bone_name_hash(const std::string &name) { return osk_fnv1a64(name.data(), name.size(), OSK_FNV64_OFFSET); }

namespace {

using M = std::array<f32, 12>;  // row-major 3x4, column vectors

M ident() { return {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0}; }
M from(const f32 *p) {
    M m;
    std::memcpy(m.data(), p, 48);
    return m;
}
M mul(const M &a, const M &b) {
    M r;
    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 3; j++)
            r[i * 4 + j] = a[i * 4] * b[j] + a[i * 4 + 1] * b[4 + j] + a[i * 4 + 2] * b[8 + j];
        r[i * 4 + 3] = a[i * 4] * b[3] + a[i * 4 + 1] * b[7] + a[i * 4 + 2] * b[11] + a[i * 4 + 3];
    }
    return r;
}
bool inverse(const M &m, M &o) {
    double a = m[0], b = m[1], c = m[2], d = m[4], e = m[5], f = m[6], g = m[8], h = m[9], i = m[10];
    double A = e * i - f * h, B = -(d * i - f * g), C = d * h - e * g;
    double det = a * A + b * B + c * C;
    if (std::fabs(det) < 1e-20) return false;
    double inv[9] = {A / det, -(b * i - c * h) / det, (b * f - c * e) / det,
                     B / det, (a * i - c * g) / det, -(a * f - c * d) / det,
                     C / det, -(a * h - b * g) / det, (a * e - b * d) / det};
    for (int r = 0; r < 3; r++) {
        for (int k = 0; k < 3; k++) o[r * 4 + k] = (f32)inv[r * 3 + k];
        o[r * 4 + 3] = (f32)-(inv[r * 3] * m[3] + inv[r * 3 + 1] * m[7] + inv[r * 3 + 2] * m[11]);
    }
    return true;
}
void xpoint(const M &m, const f32 *p, f32 *o) {
    for (int i = 0; i < 3; i++) o[i] = m[i * 4] * p[0] + m[i * 4 + 1] * p[1] + m[i * 4 + 2] * p[2] + m[i * 4 + 3];
}
f32 max_diff(const M &a, const M &b) {
    f32 d = 0;
    for (int i = 0; i < 12; i++) d = std::max(d, std::fabs(a[i] - b[i]) / (i % 4 == 3 ? 100.f : 1.f));
    return d;  // translation scaled down: compares rotation to ~1e-3 and translation to ~0.1 units
}
bool is_identity(const f32 *m) {
    M i = ident();
    for (int k = 0; k < 12; k++)
        if (std::fabs(m[k] - i[k]) > 1e-5f) return false;
    return true;
}

f32 dot3(const f32 *a, const f32 *b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
void cross3(const f32 *a, const f32 *b, f32 *o) {
    o[0] = a[1] * b[2] - a[2] * b[1];
    o[1] = a[2] * b[0] - a[0] * b[2];
    o[2] = a[0] * b[1] - a[1] * b[0];
}
bool norm3(f32 *v) {
    f32 l = std::sqrt(dot3(v, v));
    if (!(l > 1e-12f)) return false;
    v[0] /= l; v[1] /= l; v[2] /= l;
    return true;
}
void any_perp(const f32 *n, f32 *t) {
    f32 a[3] = {std::fabs(n[0]) < 0.9f ? 1.f : 0.f, std::fabs(n[0]) < 0.9f ? 0.f : 1.f, 0};
    cross3(n, a, t);
    norm3(t);
}
s8 snorm8(f32 v) { return (s8)std::max(-127.f, std::min(127.f, std::round(v * 127.f))); }
u8 unorm8(f32 v) { return (u8)std::max(0.f, std::min(255.f, std::round(v * 255.f))); }

struct SV {
    f32 p[3], n[3], uv[2], c[4], t[4];
    u16 bone[4];  // mesh bone index
    u8 w[4];
};

struct Sub {
    u16 mat = 0;
    std::vector<SV> verts;
    std::vector<u32> idx;
    std::vector<u16> palette;  // mesh bones
    u16 body_part = 0xFFFF, part_flags = 0;
};

struct MeshBone {
    std::string name;
    M ib;
    std::string tail;  // bytes stored after the name's NUL (issue 4: the jaw's "OSKJAW" record)
};

/* Issue 4 lip sync: the jaw of a FaceGen head from its expression .tri. BigAah opens the mouth; fitted as a rotation
 * about the mesh x axis (heads face +y, z up): dy = -a (z - z0), dz = a (y - y0), solved by least squares over the
 * vertices that move most. Each vertex then takes the share of its BigAah delta the rotation explains. */
struct JawFit {
    bool ok = false;
    f32 a = 0, y0 = 0, z0 = 0;
};
const TriMorph *big_aah(const TriFile *t, size_t nv) {
    if (!t || t->vertex_count != nv) return nullptr;
    for (const TriMorph &m : t->morphs)
        if (m.name == "BigAah" && m.delta.size() == nv * 3) return &m;
    return nullptr;
}
// BigAah deltas, nv * 3, in the shape's vertex space (the .tri's: FaceGen shapes are the .tri base plus face morphs)
std::vector<f32> jaw_deltas(const TriMorph &m, size_t nv) {
    std::vector<f32> d(nv * 3);
    for (size_t i = 0; i < nv * 3; i++) d[i] = m.delta[i] * m.scale;
    return d;
}
JawFit fit_jaw(const std::vector<f32> &pos, const std::vector<f32> &d) {
    JawFit f;
    size_t nv = pos.size() / 3;
    f32 mx = 0;
    for (size_t i = 0; i < nv; i++) mx = std::max(mx, std::sqrt(d[i * 3] * d[i * 3] + d[i * 3 + 1] * d[i * 3 + 1] + d[i * 3 + 2] * d[i * 3 + 2]));
    if (mx < 0.1f) return f;
    double A[3][3] = {{0}}, B[3] = {0};  // unknowns (a, a z0, a y0): dy = -a z + b, dz = a y - c
    u32 n = 0;
    for (size_t i = 0; i < nv; i++) {
        const f32 *q = &d[i * 3], y = pos[i * 3 + 1], z = pos[i * 3 + 2];
        if (std::sqrt(q[1] * q[1] + q[2] * q[2]) < 0.4f * mx) continue;
        const double r0[3] = {-z, 1, 0}, r1[3] = {y, 0, -1};
        for (int r = 0; r < 3; r++) {
            for (int c = 0; c < 3; c++) A[r][c] += r0[r] * r0[c] + r1[r] * r1[c];
            B[r] += r0[r] * q[1] + r1[r] * q[2];
        }
        n++;
    }
    if (n < 6) return f;
    // 3x3 solve (Cramer)
    auto det3 = [](const double m[3][3]) {
        return m[0][0] * (m[1][1] * m[2][2] - m[1][2] * m[2][1]) - m[0][1] * (m[1][0] * m[2][2] - m[1][2] * m[2][0]) +
               m[0][2] * (m[1][0] * m[2][1] - m[1][1] * m[2][0]);
    };
    double dt = det3(A), x[3];
    if (std::fabs(dt) < 1e-9) return f;
    for (int k = 0; k < 3; k++) {
        double m[3][3];
        for (int r = 0; r < 3; r++)
            for (int c = 0; c < 3; c++) m[r][c] = c == k ? B[r] : A[r][c];
        x[k] = det3(m) / dt;
    }
    if (std::fabs(x[0]) < 0.02 || std::fabs(x[0]) > 1.2) return f;
    f.a = (f32)x[0];
    f.z0 = (f32)(x[1] / x[0]);
    f.y0 = (f32)(x[2] / x[0]);
    f.ok = true;
    return f;
}
// share of delta d the fitted rotation explains at p, 0..1
f32 jaw_share(const JawFit &f, const f32 *p, const f32 *d) {
    const f32 ry = -f.a * (p[2] - f.z0), rz = f.a * (p[1] - f.y0), rr = ry * ry + rz * rz;
    if (rr < 1e-6f || d[0] * d[0] + d[1] * d[1] + d[2] * d[2] < 0.0004f) return 0.f;
    return std::max(0.f, std::min(1.f, (d[1] * ry + d[2] * rz) / rr));
}

// Influences of one vertex -> 4 (mesh bone, u8 weight) pairs summing to 255.
void quantise_weights(std::vector<std::pair<u16, f32>> inf, SV &v, SkinStats &st) {
    inf.erase(std::remove_if(inf.begin(), inf.end(), [](const std::pair<u16, f32> &a) { return !(a.second > 0); }),
              inf.end());
    // merge duplicates of the same mesh bone
    std::sort(inf.begin(), inf.end());
    std::vector<std::pair<u16, f32>> m;
    for (auto &i : inf) {
        if (!m.empty() && m.back().first == i.first) m.back().second += i.second;
        else m.push_back(i);
    }
    std::stable_sort(m.begin(), m.end(), [](const std::pair<u16, f32> &a, const std::pair<u16, f32> &b) {
        return a.second > b.second;
    });
    if (m.size() > 4) { st.weights_truncated++; m.resize(4); }
    for (int k = 0; k < 4; k++) { v.bone[k] = 0; v.w[k] = 0; }
    if (m.empty()) {
        st.unweighted_vertices++;
        v.w[0] = 255;
        v.bone[0] = 0xFFFF;  // resolved to palette[0] later
        return;
    }
    f32 sum = 0;
    for (auto &i : m) sum += i.second;
    int q[4] = {0, 0, 0, 0}, total = 0;
    f32 rem[4] = {0, 0, 0, 0};
    for (size_t k = 0; k < m.size(); k++) {
        f32 x = m[k].second / sum * 255.f;
        q[k] = (int)std::floor(x);
        rem[k] = x - q[k];
        total += q[k];
    }
    while (total < 255) {  // largest remainder
        size_t best = 0;
        for (size_t k = 1; k < m.size(); k++)
            if (rem[k] > rem[best]) best = k;
        q[best]++;
        rem[best] = -1;
        total++;
    }
    for (size_t k = 0; k < m.size(); k++) {
        v.bone[k] = m[k].first;
        v.w[k] = (u8)q[k];
        st.weight_quant_max_err = std::max(st.weight_quant_max_err, std::fabs(q[k] / 255.f - m[k].second / sum));
    }
}

void sphere_of(const std::vector<f32> &pts, f32 *out) {
    f32 mn[3] = {1e30f, 1e30f, 1e30f}, mx[3] = {-1e30f, -1e30f, -1e30f};
    for (size_t i = 0; i < pts.size(); i += 3)
        for (int k = 0; k < 3; k++) { mn[k] = std::min(mn[k], pts[i + k]); mx[k] = std::max(mx[k], pts[i + k]); }
    f32 c[3] = {(mn[0] + mx[0]) * .5f, (mn[1] + mx[1]) * .5f, (mn[2] + mx[2]) * .5f}, r2 = 0;
    for (size_t i = 0; i < pts.size(); i += 3) {
        f32 d[3] = {pts[i] - c[0], pts[i + 1] - c[1], pts[i + 2] - c[2]};
        r2 = std::max(r2, dot3(d, d));
    }
    out[0] = c[0]; out[1] = c[1]; out[2] = c[2]; out[3] = std::sqrt(r2);
}

}  // namespace

std::vector<f32> smooth_normals(const std::vector<f32> &pos, const std::vector<u32> &tris) {
    const size_t nv = pos.size() / 3;
    // weld by exact position: vertices split only for UVs / partitions share their face normals
    std::map<std::array<f32, 3>, u32> weld;
    std::vector<u32> rep(nv);
    for (size_t i = 0; i < nv; i++) {
        std::array<f32, 3> k = {pos[i * 3], pos[i * 3 + 1], pos[i * 3 + 2]};
        rep[i] = weld.emplace(k, (u32)i).first->second;
    }
    std::vector<f32> acc(nv * 3, 0.0f);
    for (size_t t = 0; t + 2 < tris.size(); t += 3) {
        u32 a = tris[t], b = tris[t + 1], c = tris[t + 2];
        if (a >= nv || b >= nv || c >= nv) continue;
        f32 e0[3], e1[3], fn[3];
        for (int k = 0; k < 3; k++) {
            e0[k] = pos[b * 3 + k] - pos[a * 3 + k];
            e1[k] = pos[c * 3 + k] - pos[a * 3 + k];
        }
        cross3(e0, e1, fn);  // length = 2 * area: area weighting
        for (u32 v : {a, b, c})
            for (int k = 0; k < 3; k++) acc[rep[v] * 3 + k] += fn[k];
    }
    std::vector<f32> out(nv * 3);
    for (size_t i = 0; i < nv; i++) {
        f32 n[3] = {acc[rep[i] * 3], acc[rep[i] * 3 + 1], acc[rep[i] * 3 + 2]};
        if (!norm3(n)) { n[0] = 0; n[1] = 0; n[2] = 1; }
        std::memcpy(&out[i * 3], n, 12);
    }
    return out;
}

/* A cut-out whose vertices have an alpha of their own while its threshold moves (the werewolf's fur coming through: the back
 * first, the arms last). The skinned shaders have no vertex alpha, so its triangles go into eight parts by it, each a material
 * whose threshold is divided by it. `share`: the alpha of each geometry returned; empty = there is no such cut-out. */
static std::vector<NifGeom> alpha_bands(const std::vector<NifGeom> &src, std::vector<f32> &share) {
    std::vector<NifGeom> out;
    bool any = false;
    for (const NifGeom &g : src) {
        const size_t nv = g.pos.size() / 3;
        OskMaterial m;
        MeshStats mst;
        MatAnimStats ast;
        std::vector<std::string> tex;
        u32 flags = 0;
        bool moves = false;
        if (g.skinned && g.col.size() >= nv * 4) {
            m = build_material(g.mat, true, false, MeshOptions(), tex, mst);
            if ((m.flags & OSK_MAT_ALPHA_TEST) && (m.flags & OSK_MAT_VERTEX_ALPHA))
                for (const MatAnimTrack &t : build_matanim_tracks(g.mat, m, flags, ast)) moves |= t.t.target == OSK_MATANIM_ALPHA_TEST_REF;
        }
        if (!moves) { out.push_back(g), share.push_back(1.f); continue; }
        any = true;
        const u32 n = 8;
        auto alpha = [&](u32 a, u32 b, u32 c) { return (g.col[a * 4 + 3] + g.col[b * 4 + 3] + g.col[c * 4 + 3]) / 3.f; };
        auto in = [&](f32 a, u32 k) { return std::min(n - 1, (u32)(std::max(0.f, a) * (f32)n)) == k; };
        for (u32 k = 0; k < n; k++) {
            NifGeom part = g;
            double sum = 0;
            part.tris.clear();
            for (size_t t = 0; t + 2 < g.tris.size(); t += 3) {
                const f32 a = alpha(g.tris[t], g.tris[t + 1], g.tris[t + 2]);
                if (in(a, k)) part.tris.insert(part.tris.end(), &g.tris[t], &g.tris[t] + 3), sum += a;
            }
            for (size_t q = 0; q < g.skin.parts.size(); q++) {
                const NifSkinPartition &p = g.skin.parts[q];
                std::vector<u32> keep;
                for (size_t t = 0; t + 2 < p.tris.size(); t += 3)
                    if (in(alpha(p.vmap[p.tris[t]], p.vmap[p.tris[t + 1]], p.vmap[p.tris[t + 2]]), k)) keep.insert(keep.end(), &p.tris[t], &p.tris[t] + 3);
                part.skin.parts[q].tris.assign(keep.begin(), keep.end());
            }
            if (part.tris.empty()) continue;
            share.push_back(std::max(0.02f, (f32)(sum / (double)(part.tris.size() / 3))));
            out.push_back(std::move(part));
        }
    }
    if (!any) share.clear();
    return out;
}

bool build_skinned_mesh(const NifFile &nif, const std::string &path, const SkinOptions &opt, SkinResult &out,
                        std::string &err) {
    out = SkinResult();
    SkinStats &st = out.stats;
    u32 max_pal = std::min<u32>(std::max<u32>(opt.max_palette, 4), OSK_SKIN_MAX_PALETTE);
    std::vector<MeshBone> bones;
    std::vector<OskMaterial> mats;
    std::vector<std::vector<MatAnimTrack>> mat_anim;  // by material
    std::vector<Sub> subs;
    MeshStats mst;
    MeshOptions mo;
    mo.skin_subsurface = opt.subsurface;
    double bind_err_sum = 0, skel_err_sum = 0;
    u64 bind_err_n = 0, skel_err_n = 0;

    // issue 4: the jaw, fitted on the shape whose BigAah moves the most vertices (the head). Shapes bound to the head
    // with different binds (FaceGen: the head skin sits ~120 units up, the mouth at its origin) each get their own jaw
    // bone, with the hinge carried over through the head bone's space.
    static const char *kHead = "NPC Head [Head]";
    auto head_ib = [](const NifGeom &g, M &ib) {
        auto it = std::find(g.skin.bone_names.begin(), g.skin.bone_names.end(), kHead);
        size_t hb = (size_t)(it - g.skin.bone_names.begin());
        M Winv;
        if (it == g.skin.bone_names.end() || hb >= g.skin.skin_to_bone.size() || !inverse(from(g.skin.shape_world), Winv)) return false;
        ib = mul(from(g.skin.skin_to_bone[hb].data()), Winv);
        return true;
    };
    JawFit jaw;
    M jaw_ib{};  // the fitted shape's head inverse bind
    std::vector<std::pair<M, u16>> jaw_bones;  // head inverse bind -> its jaw mesh bone
    if (opt.expression_tri) {
        size_t best = 0;
        for (const NifGeom &g : nif.geoms) {
            if (!g.skinned || g.tris.empty()) continue;
            size_t nv = g.pos.size() / 3;
            const TriFile *t = opt.expression_tri(g.name);
            const TriMorph *m = big_aah(t, nv);
            M ib;
            if (!m || !head_ib(g, ib)) continue;
            // vertex order check: the FaceGen shape is the .tri base plus small face morphs, maybe moved as a whole
            double off[3] = {0, 0, 0}, e = 0;
            for (size_t i = 0; i < nv; i++)
                for (int k = 0; k < 3; k++) off[k] += (g.pos[i * 3 + k] - t->pos[i * 3 + k]) / (double)nv;
            for (size_t i = 0; i < nv; i++)
                for (int k = 0; k < 3; k++) e += std::fabs(g.pos[i * 3 + k] - t->pos[i * 3 + k] - off[k]) / 3.0;
            e /= (double)nv;
            if (e > 1.5) continue;
            std::vector<f32> d = jaw_deltas(*m, nv);
            size_t moving = 0;
            for (size_t i = 0; i < nv; i++) moving += d[i * 3] * d[i * 3] + d[i * 3 + 1] * d[i * 3 + 1] + d[i * 3 + 2] * d[i * 3 + 2] > 0.04f;
            std::string ln = g.name;
            for (char &c : ln) c = (char)std::tolower((unsigned char)c);
            if (ln.find("head") != std::string::npos) moving += 1u << 24;  // the face itself (not a beard) when there is one
            if (moving <= best) continue;
            JawFit f = fit_jaw(g.pos, d);
            if (!f.ok) continue;
            best = moving;
            jaw = f;
            jaw_ib = ib;
            st.jaw_tri_err = (f32)e;
        }
        if (jaw.ok) st.jaw_angle = jaw.a, st.jaw_hinge[0] = jaw.y0, st.jaw_hinge[1] = jaw.z0;
    }

    std::vector<f32> band;
    const std::vector<NifGeom> bands = opt.matanim ? alpha_bands(nif.geoms, band) : std::vector<NifGeom>();
    const std::vector<NifGeom> &geoms = band.empty() ? nif.geoms : bands;
    for (const NifGeom &g : geoms) {
        const f32 share = band.empty() ? 1.f : band[(size_t)(&g - geoms.data())];
        if (!g.skinned) { st.static_geoms_ignored++; continue; }
        if (g.tris.empty()) continue;
        const NifSkin &sk = g.skin;
        st.skinned_geoms++;
        size_t nv = g.pos.size() / 3;
        st.src_vertices += (u32)nv;
        st.src_triangles += (u32)(g.tris.size() / 3);
        // material
        std::vector<std::string> tex;
        OskMaterial m = build_material(g.mat, !g.col.empty(), false, mo, tex, mst);
        if (const std::string outer = norm_texture_path(g.mat.textures[0]), inner = norm_texture_path(g.mat.textures[6]);
            g.mat.shader_type == 11 && !outer.empty() && !inner.empty()) {  // both layers in one texture (subspec.h)
            const NifMaterial &n = g.mat;
            tex.push_back(layered_path({outer, inner, norm_texture_path(n.textures[4]), n.parallax[2], n.parallax[3], n.env_scale}));
            m.diffuse_key = osk_path_key(tex.back().c_str());
        }
        for (auto &t : tex) out.textures.insert(t);
        u32 anim_flags = 0;
        MatAnimStats anim_st;
        std::vector<MatAnimTrack> anim;
        if (opt.matanim) anim = build_matanim_tracks(g.mat, m, anim_flags, anim_st);
        m.flags |= anim_flags;
        if (share < 1.f) { // tex * share > ref is tex > ref / share
            auto over = [&](f32 ref) { return std::min(255.f, ref / share); };
            m.alpha_ref = (decltype(m.alpha_ref))(over((f32)m.alpha_ref) + 0.5f);
            for (MatAnimTrack &t : anim)
                if (t.t.target == OSK_MATANIM_ALPHA_TEST_REF)
                    for (OskMatAnimKey &k : t.keys) k.value[0] = std::min(1e4f, k.value[0] / share);
        }
        u16 mi = 0xFFFF;
        for (size_t i = 0; i < mats.size(); i++)
            if (!std::memcmp(&mats[i], &m, sizeof m) && mat_anim[i] == anim) mi = (u16)i;
        if (mi == 0xFFFF) { mi = (u16)mats.size(); mats.push_back(m); mat_anim.push_back(anim); }
        // inverse bind per NIF bone: mesh space (baked = W * local) -> bone space
        if (!is_identity(sk.overall)) st.overall_not_identity++;
        M W = from(sk.shape_world), Winv;
        if (!inverse(W, Winv)) { err = "singular shape transform"; return false; }
        std::vector<u16> mesh_bone(sk.bone_names.size());
        std::vector<M> ibs(sk.bone_names.size());
        for (size_t i = 0; i < sk.bone_names.size(); i++) {
            // NiSkinData bone transform maps the geometry's LOCAL space to bone space; the overall skin transform
            // is NOT part of the chain (in vanilla data it equals inverse(shape world)). Verified: bind-pose
            // reconstruction error 0.0000 with this formula vs ~120 units with the overall transform applied.
            M ib = mul(from(sk.skin_to_bone[i].data()), Winv);
            ibs[i] = ib;
            if (i < sk.bone_world_valid.size() && sk.bone_world_valid[i]) {
                M bwinv;
                if (inverse(from(sk.bone_world[i].data()), bwinv))
                    st.invbind_vs_node_max_err = std::max(st.invbind_vs_node_max_err, max_diff(ib, bwinv));
            } else {
                st.bones_without_node++;
            }
            u16 found = 0xFFFF;
            bool same_name = false;
            for (size_t b = 0; b < bones.size(); b++) {
                if (bones[b].name != sk.bone_names[i] || !bones[b].tail.empty()) continue;  // (not the jaw)
                same_name = true;
                if (max_diff(bones[b].ib, ib) < 1e-3f) { found = (u16)b; break; }
            }
            if (found == 0xFFFF) {
                if (same_name) st.duplicate_bone_binds++;
                if (bones.size() >= 0xFFFE) { err = "too many bones"; return false; }
                found = (u16)bones.size();
                bones.push_back({sk.bone_names[i], ib, std::string()});
            }
            mesh_bone[i] = found;
        }
        // per-vertex attributes (tangent frame as in mesh.cpp: NIF "Bitangents" array = dP/du)
        std::vector<SV> gv(nv);
        bool want_t = (m.flags & OSK_MAT_NORMAL_MAP) != 0;
        bool src_t = !g.tan.empty() && !g.bitan.empty();
        /* T-CHARS: model-space-normal shapes (FaceGen heads, bodies, hands) carry no vertex normals. (0,0,1) made the
         * vertex-lit path light every vertex as facing up and skews the MSN path's ambient; use smooth normals. */
        std::vector<f32> gen_nrm;
        if (g.nrm.size() < nv * 3) {
            gen_nrm = smooth_normals(g.pos, g.tris);
            st.generated_normal_geoms++;
        }
        const std::vector<f32> &src_nrm = gen_nrm.empty() ? g.nrm : gen_nrm;
        for (size_t i = 0; i < nv; i++) {
            SV &v = gv[i];
            std::memset(&v, 0, sizeof v);
            std::memcpy(v.p, &g.pos[i * 3], 12);
            if (src_nrm.size() >= nv * 3) std::memcpy(v.n, &src_nrm[i * 3], 12);
            if (!norm3(v.n)) { v.n[0] = 0; v.n[1] = 0; v.n[2] = 1; }
            if (!g.uv.empty()) std::memcpy(v.uv, &g.uv[i * 2], 8);
            for (int k = 0; k < 2; k++)
                if (!std::isfinite(v.uv[k])) v.uv[k] = 0;
                else v.uv[k] = std::max(-65000.f, std::min(65000.f, v.uv[k]));
            if (!g.col.empty()) std::memcpy(v.c, &g.col[i * 4], 16);
            else v.c[0] = v.c[1] = v.c[2] = v.c[3] = 1.f;
            f32 tt[3] = {0, 0, 0}, bb[3] = {0, 0, 0};
            if (src_t) {
                std::memcpy(tt, &g.bitan[i * 3], 12);
                std::memcpy(bb, &g.tan[i * 3], 12);
            }
            f32 d = dot3(tt, v.n);
            for (int k = 0; k < 3; k++) tt[k] -= v.n[k] * d;
            if (!norm3(tt)) any_perp(v.n, tt);
            f32 nxt[3];
            cross3(v.n, tt, nxt);
            std::memcpy(v.t, tt, 12);
            v.t[3] = dot3(nxt, bb) < 0 ? -1.f : 1.f;
        }
        (void)want_t;
        // work units: partitions (or the whole geometry from NiSkinData weights)
        struct Unit {
            std::vector<u32> gvert;                       // unit vertex -> geometry vertex
            std::vector<std::vector<std::pair<u16, f32>>> inf;  // per unit vertex (mesh bone, weight)
            std::vector<u32> tris;                        // unit vertex numbering
            u16 body_part = 0xFFFF, part_flags = 0;
            u32 src_bones = 0;
        };
        std::vector<Unit> units;
        if (!sk.parts.empty()) {
            for (const NifSkinPartition &p : sk.parts) {
                st.partitions++;
                Unit u;
                u.body_part = p.body_part;
                u.part_flags = p.part_flags;
                u.src_bones = (u32)p.bones.size();
                st.src_max_partition_bones = std::max(st.src_max_partition_bones, u.src_bones);
                st.max_weights_per_vertex = std::max(st.max_weights_per_vertex, p.weights_per_vertex);
                u32 nw = p.weights_per_vertex;
                for (size_t pv = 0; pv < p.vmap.size(); pv++) {
                    u.gvert.push_back(p.vmap[pv]);
                    std::vector<std::pair<u16, f32>> inf;
                    for (u32 k = 0; k < nw; k++) {
                        if (p.weights.empty() || p.bone_idx.empty()) break;
                        f32 w = p.weights[pv * nw + k];
                        u8 bi = p.bone_idx[pv * nw + k];
                        if (bi >= p.bones.size()) continue;
                        if (w > 0) inf.push_back({mesh_bone[p.bones[bi]], w});
                    }
                    if (inf.empty() && !sk.vertex_weights.empty()) {  // fall back to NiSkinData
                        for (auto &bw : sk.vertex_weights[p.vmap[pv]]) inf.push_back({mesh_bone[bw.first], bw.second});
                    }
                    u.inf.push_back(inf);
                }
                u.tris = p.tris;
                units.push_back(std::move(u));
            }
        } else {
            st.no_partition_geoms++;
            Unit u;
            for (size_t i = 0; i < nv; i++) {
                u.gvert.push_back((u32)i);
                std::vector<std::pair<u16, f32>> inf;
                if (!sk.vertex_weights.empty())
                    for (auto &bw : sk.vertex_weights[i]) inf.push_back({mesh_bone[bw.first], bw.second});
                u.inf.push_back(inf);
            }
            u.tris = g.tris;
            units.push_back(std::move(u));
        }
        // issue 4: vertices the jaw moves share their weight with a jaw bone (bound like this shape's head)
        M gib, gibinv;
        const TriMorph *bm = jaw.ok ? big_aah(opt.expression_tri(g.name), nv) : nullptr;
        if (bm && head_ib(g, gib) && inverse(gib, gibinv)) {
            const M T = mul(gibinv, jaw_ib);  // the fitted shape's space -> this one's (the same head bone)
            bool same_axes = true;
            for (int r = 0; r < 3; r++)
                for (int c = 0; c < 3; c++) same_axes = same_axes && std::fabs(T[r * 4 + c] - (r == c ? 1.f : 0.f)) < 1e-3f;
            if (same_axes) {
                JawFit fg = jaw;
                const f32 h[3] = {0.f, jaw.y0, jaw.z0};
                f32 hg[3];
                xpoint(T, h, hg);
                fg.y0 = hg[1], fg.z0 = hg[2];
                u16 jb = 0xFFFF;
                for (auto &e : jaw_bones)
                    if (max_diff(e.first, gib) < 1e-3f) jb = e.second;
                if (jb == 0xFFFF) {
                    MeshBone b{kHead, gib, std::string("OSKJAW", 6)};
                    const f32 rec[3] = {fg.a, fg.y0, fg.z0};
                    b.tail.append((const char *)rec, sizeof rec);
                    jb = (u16)bones.size();
                    bones.push_back(b);
                    jaw_bones.push_back({gib, jb});
                }
                std::vector<f32> d = jaw_deltas(*bm, nv);
                for (Unit &u : units)
                    for (size_t i = 0; i < u.gvert.size(); i++) {
                        const f32 j = jaw_share(fg, &g.pos[u.gvert[i] * 3], &d[u.gvert[i] * 3]);
                        if (j <= 0.02f) continue;
                        f32 sum = 0;
                        for (auto &bw : u.inf[i]) sum += bw.second, bw.second *= 1.f - j;
                        u.inf[i].push_back({jb, j * (sum > 0 ? sum : 1.f)});
                        st.jaw_vertices++;
                    }
            }
        }
        // bind-pose check: sum_i w_i * BoneWorld_i * InvBind_i * p == p (NiSkinData weights when present)
        {
            std::vector<s32> nif_of_mesh(bones.size(), -1);
            for (size_t i = 0; i < mesh_bone.size(); i++) nif_of_mesh[mesh_bone[i]] = (s32)i;
            for (size_t i = 0; i < nv; i++) {
                std::vector<std::pair<u16, f32>> inf;  // (nif bone, w)
                if (!sk.vertex_weights.empty()) {
                    for (auto &bw : sk.vertex_weights[i]) inf.push_back(bw);
                } else {
                    continue;
                }
                f32 acc[3] = {0, 0, 0}, wsum = 0;
                bool ok = true;
                for (auto &bw : inf) {
                    if (bw.first >= sk.bone_world_valid.size() || !sk.bone_world_valid[bw.first]) { ok = false; break; }
                    M sm = mul(from(sk.bone_world[bw.first].data()), ibs[bw.first]);
                    f32 o[3];
                    xpoint(sm, &g.pos[i * 3], o);
                    for (int k = 0; k < 3; k++) acc[k] += bw.second * o[k];
                    wsum += bw.second;
                }
                if (!ok || wsum <= 0) continue;
                f32 e = 0;
                for (int k = 0; k < 3; k++) e = std::max(e, std::fabs(acc[k] / wsum - g.pos[i * 3 + k]));
                st.bind_check_max_err = std::max(st.bind_check_max_err, e);
                bind_err_sum += e;
                bind_err_n++;
            }
        }
        // same check against the reference skeleton (authoritative bind pose; the bone nodes inside many armour /
        // hair NIFs are not in bind pose)
        if (opt.skeleton && !sk.vertex_weights.empty()) {
            std::vector<M> sw(sk.bone_names.size());
            std::vector<u8> have(sk.bone_names.size(), 0);
            for (size_t i = 0; i < sk.bone_names.size(); i++) {
                auto it = opt.skeleton->find(sk.bone_names[i]);
                if (it == opt.skeleton->end()) { st.skel_missing_bones++; continue; }
                sw[i] = mul(from(it->second.data()), ibs[i]);
                have[i] = 1;
            }
            if (st.skel_check_max_err < 0) st.skel_check_max_err = 0;
            for (size_t i = 0; i < nv; i++) {
                f32 acc[3] = {0, 0, 0}, ws = 0;
                bool ok = true;
                for (auto &bw : sk.vertex_weights[i]) {
                    if (!have[bw.first]) { ok = false; break; }
                    f32 o[3];
                    xpoint(sw[bw.first], &g.pos[i * 3], o);
                    for (int k = 0; k < 3; k++) acc[k] += bw.second * o[k];
                    ws += bw.second;
                }
                if (!ok || ws <= 0) continue;
                f32 e = 0;
                for (int k = 0; k < 3; k++) e = std::max(e, std::fabs(acc[k] / ws - g.pos[i * 3 + k]));
                st.skel_check_max_err = std::max(st.skel_check_max_err, e);
                skel_err_sum += e;
                skel_err_n++;
            }
        }
        // units -> submeshes (split by palette size)
        for (Unit &u : units) {
            std::vector<SV> uv(u.gvert.size());
            for (size_t i = 0; i < u.gvert.size(); i++) {
                uv[i] = gv[u.gvert[i]];
                quantise_weights(u.inf[i], uv[i], st);
            }
            bool split = false;
            Sub cur;
            std::vector<u32> remap(uv.size(), 0xFFFFFFFFu);
            std::vector<u32> touched;
            std::set<u16> pal;
            auto flush = [&]() {
                if (cur.idx.empty()) return;
                cur.mat = mi;
                cur.body_part = u.body_part;
                cur.part_flags = u.part_flags;
                cur.palette.assign(pal.begin(), pal.end());
                if (cur.palette.empty()) cur.palette.push_back(0);
                subs.push_back(std::move(cur));
                cur = Sub();
                for (u32 t : touched) remap[t] = 0xFFFFFFFFu;
                touched.clear();
                pal.clear();
            };
            for (size_t t = 0; t + 2 < u.tris.size(); t += 3) {
                std::set<u16> need;
                u32 nv_need = 0;
                for (int k = 0; k < 3; k++) {
                    const SV &v = uv[u.tris[t + k]];
                    for (int j = 0; j < 4; j++)
                        if (v.w[j] && v.bone[j] != 0xFFFF && !pal.count(v.bone[j])) need.insert(v.bone[j]);
                    nv_need += remap[u.tris[t + k]] == 0xFFFFFFFFu;
                }
                if (pal.size() + need.size() > max_pal || cur.verts.size() + nv_need > 65535) {
                    flush();
                    split = true;
                    need.clear();
                    for (int k = 0; k < 3; k++) {
                        const SV &v = uv[u.tris[t + k]];
                        for (int j = 0; j < 4; j++)
                            if (v.w[j] && v.bone[j] != 0xFFFF) need.insert(v.bone[j]);
                    }
                }
                pal.insert(need.begin(), need.end());
                for (int k = 0; k < 3; k++) {
                    u32 o = u.tris[t + k];
                    if (remap[o] == 0xFFFFFFFFu) {
                        remap[o] = (u32)cur.verts.size();
                        cur.verts.push_back(uv[o]);
                        touched.push_back(o);
                    }
                    cur.idx.push_back(remap[o]);
                }
            }
            flush();
            if (split) st.partitions_split++;
        }
    }
    if (subs.empty()) { err = "no skinned geometry"; return false; }
    if (subs.size() > 0xFFFF) { err = "too many submeshes"; return false; }
    st.bind_check_mean_err = bind_err_n ? (f32)(bind_err_sum / bind_err_n) : 0.f;
    st.skel_check_mean_err = skel_err_n ? (f32)(skel_err_sum / skel_err_n) : 0.f;

    // palette-local bone indices + optimisation
    for (Sub &s : subs) {
        for (SV &v : s.verts)
            for (int j = 0; j < 4; j++) {
                if (!v.w[j]) { v.bone[j] = 0; continue; }
                if (v.bone[j] == 0xFFFF) { v.bone[j] = 0; continue; }
                auto it = std::lower_bound(s.palette.begin(), s.palette.end(), v.bone[j]);
                v.bone[j] = (u16)(it - s.palette.begin());
            }
        if (opt.optimize) {
            std::vector<u32> tmp(s.idx.size());
            meshopt_optimizeVertexCache(tmp.data(), s.idx.data(), s.idx.size(), s.verts.size());
            s.idx.swap(tmp);
            std::vector<SV> nvv(s.verts.size());
            size_t n = meshopt_optimizeVertexFetch(nvv.data(), s.idx.data(), s.idx.size(), s.verts.data(), s.verts.size(),
                                                   sizeof(SV));
            nvv.resize(n);
            s.verts.swap(nvv);
        }
        st.max_palette = std::max(st.max_palette, (u32)s.palette.size());
        st.body_parts[s.body_part]++;
    }

    // ---- layout
    f32 mn[3] = {1e30f, 1e30f, 1e30f}, mx[3] = {-1e30f, -1e30f, -1e30f};
    size_t total_v = 0, total_i = 0, total_pal = 0;
    for (Sub &s : subs) {
        total_v += s.verts.size();
        total_i += s.idx.size();
        total_pal += s.palette.size();
        for (SV &v : s.verts)
            for (int k = 0; k < 3; k++) { mn[k] = std::min(mn[k], v.p[k]); mx[k] = std::max(mx[k], v.p[k]); }
    }
    f32 scale[3], bias[3];
    for (int k = 0; k < 3; k++) {
        bias[k] = (mn[k] + mx[k]) * 0.5f;
        f32 half = (mx[k] - mn[k]) * 0.5f;
        scale[k] = half > 0 ? half / 32767.f : 1.f / 32767.f;
    }
    const u32 stride = osk_vertex_stride(OSK_VF_SKINNED);
    OskMeshHeader h{};
    h.magic = OSK_MESH_MAGIC;
    h.version = OSK_MESH_VERSION;
    h.vertex_format = OSK_VF_SKINNED;
    h.vertex_count = (u32)total_v;
    h.index_count = (u32)total_i;
    h.submesh_count = (u16)subs.size();
    h.material_count = (u16)mats.size();
    h.vertex_stride = (u16)stride;
    h.flags = OSK_MESH_F_SKINNED;
    h.submesh_offset = OSK_ALIGN_UP((u32)sizeof(OskMeshHeader), 16u);
    h.material_offset = OSK_ALIGN_UP(h.submesh_offset + (u32)(sizeof(OskSubmesh) * subs.size()), 16u);
    h.vertex_offset = OSK_ALIGN_UP(h.material_offset + (u32)(sizeof(OskMaterial) * mats.size()), 16u);
    h.index_offset = OSK_ALIGN_UP(h.vertex_offset + (u32)(stride * total_v), 16u);
    u32 skin_off = OSK_ALIGN_UP(h.index_offset + (u32)(2 * total_i), 16u);
    OskSkinHeader sh{};
    sh.magic = OSK_SKIN_MAGIC;
    sh.version = OSK_SKIN_VERSION;
    sh.bone_count = (u16)bones.size();
    sh.submesh_count = (u16)subs.size();
    sh.max_palette = (u16)st.max_palette;
    sh.bone_hash_offset = OSK_ALIGN_UP(skin_off + (u32)sizeof(OskSkinHeader), 16u);
    sh.inv_bind_offset = OSK_ALIGN_UP(sh.bone_hash_offset + 8u * (u32)bones.size(), 16u);
    sh.bone_name_offset = OSK_ALIGN_UP(sh.inv_bind_offset + 48u * (u32)bones.size(), 16u);
    u32 names_off = OSK_ALIGN_UP(sh.bone_name_offset + 4u * (u32)bones.size(), 16u);
    u32 names_size = 0;
    for (auto &b : bones) names_size += (u32)(b.name.size() + 1 + b.tail.size());
    sh.palette_offset = OSK_ALIGN_UP(names_off + names_size, 16u);
    sh.palette_index_offset = OSK_ALIGN_UP(sh.palette_offset + (u32)(sizeof(OskSkinSubmesh) * subs.size()), 16u);
    sh.palette_index_count = (u32)total_pal;
    u32 total = OSK_ALIGN_UP(sh.palette_index_offset + 2u * (u32)total_pal, 16u);
    std::vector<u16> skel_bone;
    if (opt.skel_binding) {
        for (auto &b : bones) {
            u16 sbi = resolve_skel_bone(*opt.skel_binding, b.name);
            skel_bone.push_back(sbi);
            if (sbi == OSK_ANIM_NO_BONE) { st.osks_unresolved++; st.osks_unresolved_names.push_back(b.name); }
            else st.osks_resolved++;
        }
        sh.skel_bone_offset = total;
        sh.skeleton_key_lo = (u32)opt.skel_binding->skeleton_key;
        sh.skeleton_key_hi = (u32)(opt.skel_binding->skeleton_key >> 32);
        total = OSK_ALIGN_UP(total + 2u * (u32)bones.size(), 16u);
    }
    h.reserved[0] = skin_off;
    const std::vector<u8> anim_table = write_matanim_table(mat_anim);
    if (!anim_table.empty()) {
        h.flags |= OSK_MESH_F_MATANIM;
        h.reserved[1] = total;
        total = OSK_ALIGN_UP(total + (u32)anim_table.size(), 16u);
    }
    for (int k = 0; k < 3; k++) { h.pos_scale[k] = scale[k]; h.pos_bias[k] = bias[k]; }
    out.payload.assign(total, 0);
    u8 *P = out.payload.data();

    f32 omn[3] = {1e30f, 1e30f, 1e30f}, omx[3] = {-1e30f, -1e30f, -1e30f};
    std::vector<f32> all_pts;
    u32 vfirst = 0, ifirst = 0, pfirst = 0;
    for (size_t si = 0; si < subs.size(); si++) {
        Sub &s = subs[si];
        OskSubmesh sm{};
        sm.vertex_first = vfirst;
        sm.vertex_count = (u32)s.verts.size();
        sm.index_first = ifirst;
        sm.index_count = (u32)s.idx.size();
        sm.material = s.mat;
        std::vector<f32> pts;
        for (size_t i = 0; i < s.verts.size(); i++) {
            const SV &v = s.verts[i];
            u8 *dst = P + h.vertex_offset + (size_t)(vfirst + i) * stride;
            s16 q[4] = {0, 0, 0, 0};
            for (int k = 0; k < 3; k++) {
                q[k] = (s16)std::max(-32767.f, std::min(32767.f, std::round((v.p[k] - bias[k]) / scale[k])));
                f32 dp = q[k] * scale[k] + bias[k];
                st.quant_max_err = std::max(st.quant_max_err, std::fabs(dp - v.p[k]));
                pts.push_back(dp);
                omn[k] = std::min(omn[k], dp);
                omx[k] = std::max(omx[k], dp);
            }
            std::memcpy(dst, q, 8);
            s8 n8[4] = {snorm8(v.n[0]), snorm8(v.n[1]), snorm8(v.n[2]), 0};
            std::memcpy(dst + 8, n8, 4);
            u16 uv16[2] = {f32_to_f16(v.uv[0]), f32_to_f16(v.uv[1])};
            std::memcpy(dst + 12, uv16, 4);
            u8 c8[4] = {unorm8(v.c[0]), unorm8(v.c[1]), unorm8(v.c[2]), unorm8(v.c[3])};
            std::memcpy(dst + 16, c8, 4);
            s8 t8[4] = {snorm8(v.t[0]), snorm8(v.t[1]), snorm8(v.t[2]), (s8)(v.t[3] < 0 ? -127 : 127)};
            std::memcpy(dst + 20, t8, 4);
            u8 bi[4] = {(u8)v.bone[0], (u8)v.bone[1], (u8)v.bone[2], (u8)v.bone[3]};
            std::memcpy(dst + 24, bi, 4);
            std::memcpy(dst + 28, v.w, 4);
        }
        sphere_of(pts, sm.sphere);
        all_pts.insert(all_pts.end(), pts.begin(), pts.end());
        for (size_t i = 0; i < s.idx.size(); i++) {
            u16 v16 = (u16)s.idx[i];
            std::memcpy(P + h.index_offset + (size_t)(ifirst + i) * 2, &v16, 2);
        }
        std::memcpy(P + h.submesh_offset + si * sizeof(OskSubmesh), &sm, sizeof sm);
        OskSkinSubmesh ss{};
        ss.palette_first = pfirst;
        ss.palette_count = (u16)s.palette.size();
        ss.body_part = s.body_part;
        ss.part_flags = s.part_flags;
        std::memcpy(P + sh.palette_offset + si * sizeof(OskSkinSubmesh), &ss, sizeof ss);
        std::memcpy(P + sh.palette_index_offset + pfirst * 2, s.palette.data(), s.palette.size() * 2);
        vfirst += sm.vertex_count;
        ifirst += sm.index_count;
        pfirst += (u32)s.palette.size();
    }
    for (int k = 0; k < 3; k++) {
        h.bounds_min[k] = std::min(omn[k], mn[k]);
        h.bounds_max[k] = std::max(omx[k], mx[k]);
    }
    sphere_of(all_pts, h.sphere);
    std::memcpy(P, &h, sizeof h);
    std::memcpy(P + h.material_offset, mats.data(), sizeof(OskMaterial) * mats.size());
    std::memcpy(P + skin_off, &sh, sizeof sh);
    u32 np = names_off;
    for (size_t b = 0; b < bones.size(); b++) {
        u64 hh = bone_name_hash(bones[b].name);
        std::memcpy(P + sh.bone_hash_offset + b * 8, &hh, 8);
        std::memcpy(P + sh.inv_bind_offset + b * 48, bones[b].ib.data(), 48);
        std::memcpy(P + sh.bone_name_offset + b * 4, &np, 4);
        std::memcpy(P + np, bones[b].name.c_str(), bones[b].name.size() + 1);
        np += (u32)bones[b].name.size() + 1;
        if (!bones[b].tail.empty()) std::memcpy(P + np, bones[b].tail.data(), bones[b].tail.size());
        np += (u32)bones[b].tail.size();
        st.bone_names.push_back(bones[b].name);
    }
    if (!anim_table.empty()) std::memcpy(P + h.reserved[1], anim_table.data(), anim_table.size());
    if (!skel_bone.empty()) std::memcpy(P + sh.skel_bone_offset, skel_bone.data(), skel_bone.size() * 2);
    out.materials = mats;
    st.submeshes = (u32)subs.size();
    st.vertices = (u32)total_v;
    st.indices = (u32)total_i;
    st.bones = (u32)bones.size();
    (void)path;
    return true;
}

std::string hung_on(const NifFile &nif, const u8 *data, size_t size) {
    const NifBlockTable &b = nif.blocks;
    for (size_t i = 0; i < b.type_of.size(); i++) {
        if (b.type((s32)i) != "NiStringExtraData" || b.offs[i] + 8 > size) continue;
        u32 name = 0, value = 0;
        std::memcpy(&name, data + b.offs[i], 4);
        std::memcpy(&value, data + b.offs[i] + 4, 4);
        if (name < b.strings.size() && value < b.strings.size() && b.strings[name] == "Prn") return b.strings[value];
    }
    return std::string();
}

/* Something worn that has no skin but hangs on a bone ("Prn"; the vampire lord's cape): all of it follows that one. Shields are
 * held, not worn, and drawn as weapons are. */
static void hang(NifFile &nif, const std::string &bone) {
    if (bone.empty() || bone == "SHIELD" || std::any_of(nif.geoms.begin(), nif.geoms.end(), [](const NifGeom &g) { return g.skinned; })) return;
    for (NifGeom &g : nif.geoms) {
        g.skinned = true;
        g.skin = NifSkin();
        g.skin.bone_names = {bone};
        g.skin.skin_to_bone = {{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0}};
        g.skin.vertex_weights.assign(g.pos.size() / 3, {{(u16)0, 1.f}});
    }
}

bool convert_skinned_nif(const u8 *data, size_t size, const std::string &path, const SkinOptions &opt, SkinResult &out,
                         std::string &err) {
    NifFile nif;
    NifParseOptions po;
    po.ref_root = false; // skeleton / body part space
    po.skinned = true;
    if (!nif_parse(data, size, po, nif, err)) return false;
    if (nif.stats.size_mismatch) {
        err = "NIF block size mismatch: " + (nif.stats.size_mismatch_types.empty() ? std::string() : nif.stats.size_mismatch_types[0]);
        return false;
    }
    hang(nif, hung_on(nif, data, size));
    for (NifGeom &g : nif.geoms) { // what comes in by itself once it is put on (AutoPlay: Dragon Aspect's armour) is there, and not as it starts: unseen
        if (opt.matanim || g.mat.kind != NifMaterial::EFFECT || g.mat.effect_emissive[3] != 0.f) continue;
        for (const NifShaderAnim &a : g.mat.anims) {
            std::vector<OskMatAnimKey> k;
            if (a.sequence == "AutoPlay" && matanim_target(a) == OSK_MATANIM_ALPHA && sample_shader_anim(a, false, 0.01f, 64, k) && !k.empty())
                g.mat.effect_emissive[3] = k.back().value[0];
        }
    }
    if (opt.variant) apply_variant(nif, *opt.variant);
    return build_skinned_mesh(nif, path, opt, out, err);
}

std::string validate_skinned_oskm(const u8 *p, size_t n) {
    std::string v = validate_oskm(p, n);
    if (!v.empty()) return v;
    OskMeshHeader h;
    std::memcpy(&h, p, sizeof h);
    if (h.vertex_format != OSK_VF_SKINNED || !(h.flags & OSK_MESH_F_SKINNED)) return "not a skinned mesh";
    u32 so = h.reserved[0];
    if (!so || (so & 15) || so + sizeof(OskSkinHeader) > n) return "skin header out of range";
    OskSkinHeader sh;
    std::memcpy(&sh, p + so, sizeof sh);
    if (sh.magic != OSK_SKIN_MAGIC || sh.version != OSK_SKIN_VERSION) return "bad skin magic/version";
    if (sh.submesh_count != h.submesh_count) return "skin submesh count mismatch";
    if (sh.max_palette > OSK_SKIN_MAX_PALETTE) return "palette too large";
    if ((sh.bone_hash_offset | sh.inv_bind_offset | sh.bone_name_offset | sh.palette_offset | sh.palette_index_offset) & 15)
        return "unaligned skin section";
    if (sh.bone_hash_offset + 8ull * sh.bone_count > n || sh.inv_bind_offset + 48ull * sh.bone_count > n ||
        sh.bone_name_offset + 4ull * sh.bone_count > n || sh.palette_offset + 12ull * sh.submesh_count > n ||
        sh.palette_index_offset + 2ull * sh.palette_index_count > n)
        return "skin section out of range";
    for (u32 b = 0; b < sh.bone_count; b++) {
        u32 no;
        std::memcpy(&no, p + sh.bone_name_offset + b * 4, 4);
        if (no >= n) return "bone name out of range";
        const char *s = (const char *)p + no;
        size_t len = strnlen(s, n - no);
        if (len == n - no) return "bone name not terminated";
        u64 hh;
        std::memcpy(&hh, p + sh.bone_hash_offset + b * 8, 8);
        if (hh != osk_fnv1a64(s, len, OSK_FNV64_OFFSET)) return "bone hash mismatch";
    }
    for (u32 s = 0; s < sh.submesh_count; s++) {
        OskSkinSubmesh ss;
        std::memcpy(&ss, p + sh.palette_offset + s * sizeof ss, sizeof ss);
        if (!ss.palette_count || ss.palette_count > sh.max_palette) return "bad palette count";
        if ((u64)ss.palette_first + ss.palette_count > sh.palette_index_count) return "palette range";
        for (u32 j = 0; j < ss.palette_count; j++) {
            u16 mb;
            std::memcpy(&mb, p + sh.palette_index_offset + (ss.palette_first + j) * 2, 2);
            if (mb >= sh.bone_count) return "palette bone out of range";
        }
        OskSubmesh sm;
        std::memcpy(&sm, p + h.submesh_offset + s * sizeof sm, sizeof sm);
        for (u32 v = 0; v < sm.vertex_count; v++) {
            const u8 *vx = p + h.vertex_offset + (size_t)(sm.vertex_first + v) * h.vertex_stride;
            u32 sum = vx[28] + vx[29] + vx[30] + vx[31];
            if (sum != 255) return "weights do not sum to 255";
            for (int k = 0; k < 4; k++)
                if (vx[28 + k] && vx[24 + k] >= ss.palette_count) return "bone index outside palette";
        }
    }
    if (sh.skel_bone_offset) {
        if ((sh.skel_bone_offset & 15) || sh.skel_bone_offset + 2ull * sh.bone_count > n) return "skel_bone out of range";
        for (u32 b = 0; b < sh.bone_count; b++) {
            u16 sb;
            std::memcpy(&sb, p + sh.skel_bone_offset + b * 2, 2);
            if (sb != OSK_ANIM_NO_BONE && sb >= OSK_ANIM_MAX_BONES) return "skel_bone index out of range";
        }
        if (!sh.skeleton_key_lo && !sh.skeleton_key_hi) return "skel_bone without skeleton key";
    }
    return std::string();
}

bool parse_osks(const u8 *p, size_t n, u64 key, SkelBinding &out, std::string &err) {
    out = SkelBinding();
    out.skeleton_key = key;
    if (n < sizeof(OskSkelHeader)) { err = "short OSKS"; return false; }
    OskSkelHeader h;
    std::memcpy(&h, p, sizeof h);
    if (h.magic != OSK_SKEL_MAGIC || h.version != OSK_SKEL_VERSION) { err = "bad OSKS magic/version"; return false; }
    u32 nb = h.bone_count;
    if (!nb || nb > OSK_ANIM_MAX_BONES || h.lookup_offset + (u64)nb * sizeof(OskSkelNameLookup) > n ||
        h.name_hash_offset + 4ull * nb > n) {
        err = "OSKS tables out of range";
        return false;
    }
    for (u32 i = 0; i < nb; i++) {
        OskSkelNameLookup lk;
        std::memcpy(&lk, p + h.lookup_offset + i * sizeof lk, sizeof lk);
        if (lk.bone >= nb) { err = "OSKS lookup bone out of range"; return false; }
        out.by_hash[lk.hash].push_back(lk.bone);
    }
    out.names.assign(nb, std::string());
    if ((h.flags & OSK_SKEL_F_HAS_NAMES) && h.names_offset && h.names_offset + 4ull * nb <= n) {
        for (u32 i = 0; i < nb; i++) {
            u32 no;
            std::memcpy(&no, p + h.names_offset + i * 4, 4);
            size_t o = (size_t)h.names_offset + no;
            if (o >= n) continue;
            size_t e = o;
            while (e < n && p[e]) e++;
            out.names[i].assign((const char *)p + o, e - o);
        }
    }
    return true;
}

u16 resolve_skel_bone(const SkelBinding &b, const std::string &name) {
    auto it = b.by_hash.find(osk_anim_name_hash(name.c_str()));
    if (it == b.by_hash.end()) return OSK_ANIM_NO_BONE;
    auto lower = [](std::string s) {
        for (auto &c : s) c = (char)std::tolower((unsigned char)c);
        return s;
    };
    std::string ln = lower(name);
    for (u16 bi : it->second) {
        const std::string &sn = bi < b.names.size() ? b.names[bi] : std::string();
        if (sn.empty() || lower(sn) == ln) return bi;  // no names stored: trust the hash
    }
    return OSK_ANIM_NO_BONE;
}

}  // namespace oska
