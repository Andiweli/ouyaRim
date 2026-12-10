// T-SKY: meshes/sky/clouds.nif -> OSKY payload (see shared/include/osk/sky.h for the format and the layer mapping).
#include "sky_convert.h"

#include "util.h"

#include <osk/hash.h>
#include <osk/mesh.h>

#include <algorithm>
#include <cmath>
#include <cstring>

namespace oska {

namespace {

struct V3 { f32 x, y, z; };
static V3 sub(V3 a, V3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
static f32 dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static V3 cross(V3 a, V3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
static V3 norm(V3 a) {
    f32 l = std::sqrt(dot(a, a));
    return l > 0 ? V3{a.x / l, a.y / l, a.z / l} : a;
}
static V3 lerp3(V3 a, V3 b, V3 c, f32 u, f32 v) {  // a + u (b - a) + v (c - a)
    return {a.x + u * (b.x - a.x) + v * (c.x - a.x), a.y + u * (b.y - a.y) + v * (c.y - a.y),
            a.z + u * (b.z - a.z) + v * (c.z - a.z)};
}

// Solid angle of the spherical triangle spanned by directions a, b, c (Van Oosterom & Strackee).
static f32 solid_angle(V3 a, V3 b, V3 c) {
    a = norm(a); b = norm(b); c = norm(c);
    f32 num = std::fabs(dot(a, cross(b, c)));
    f32 den = 1.0f + dot(a, b) + dot(b, c) + dot(c, a);
    return 2.0f * std::atan2(num, den);
}

template <class T> static void put(std::vector<u8> &out, size_t off, const T &v) { std::memcpy(out.data() + off, &v, sizeof v); }
static size_t align16(size_t v) { return (v + 15) & ~size_t(15); }

}  // namespace

static bool build(const NifFile &nif, u64 source_key, u32 object_type, SkyBuildResult &out, std::string &err) {
    const bool stars = object_type == 5;
    const u32 max_layers = stars ? OSK_SKY_MAX_STAR_LAYERS : OSK_SKY_MAX_LAYERS;
    struct L { const NifGeom *g; std::vector<u32> tris; SkyLayerStats st; };
    std::vector<L> layers;
    f32 max_abs = 0;
    for (const NifGeom &g : nif.geoms) {
        if (g.mat.shader_block != "BSSkyShaderProperty" || g.mat.sky_object_type != object_type || g.tris.empty()) {
            out.skipped_non_cloud++;
            continue;
        }
        L l{&g, {}, {}};
        const size_t nv = g.pos.size() / 3;
        if (nv > 65535) { err = "sky shape " + g.name + " has more than 65535 vertices"; return false; }
        l.st.name = g.name;
        l.st.src_verts = (u32)nv;
        l.st.src_tris = (u32)(g.tris.size() / 3);
        l.st.el_min = 90; l.st.el_max = -90;
        l.st.u_min = l.st.v_min = 1e30f; l.st.u_max = l.st.v_max = -1e30f;
        for (size_t i = 0; i < nv; i++) {
            V3 p{g.pos[i * 3], g.pos[i * 3 + 1], g.pos[i * 3 + 2]};
            max_abs = std::max({max_abs, std::fabs(p.x), std::fabs(p.y), std::fabs(p.z)});
            f32 el = std::asin(std::clamp(norm(p).z, -1.0f, 1.0f)) * 57.29578f;
            l.st.el_min = std::min(l.st.el_min, el);
            l.st.el_max = std::max(l.st.el_max, el);
            if (g.uv.size() >= (i + 1) * 2) {
                l.st.u_min = std::min(l.st.u_min, g.uv[i * 2]); l.st.u_max = std::max(l.st.u_max, g.uv[i * 2]);
                l.st.v_min = std::min(l.st.v_min, g.uv[i * 2 + 1]); l.st.v_max = std::max(l.st.v_max, g.uv[i * 2 + 1]);
            }
        }
        if (stars) {
            if (g.mat.sky_source.empty()) { err = "star shape " + g.name + " has no texture"; return false; }
            std::string tex = norm_path(g.mat.sky_source);
            if (!starts_with(tex, "textures/")) tex = "textures/" + tex;
            out.textures.push_back(tex);
        }
        auto alpha = [&](u32 i) { return g.col.size() >= (i + 1) * 4 ? g.col[i * 4 + 3] : 1.0f; };
        for (size_t t = 0; t + 2 < g.tris.size(); t += 3) {
            u32 a = g.tris[t], b = g.tris[t + 1], c = g.tris[t + 2];
            if (a >= nv || b >= nv || c >= nv) continue;
            if (alpha(a) <= 0.0f && alpha(b) <= 0.0f && alpha(c) <= 0.0f) { l.st.dropped_zero_alpha++; continue; }
            l.tris.insert(l.tris.end(), {a, b, c});
            // solid angle above the horizon, plain and alpha-weighted (8x8 barycentric subdivision)
            V3 pa{g.pos[a * 3], g.pos[a * 3 + 1], g.pos[a * 3 + 2]}, pb{g.pos[b * 3], g.pos[b * 3 + 1], g.pos[b * 3 + 2]},
                pc{g.pos[c * 3], g.pos[c * 3 + 1], g.pos[c * 3 + 2]};
            const int N = 8;
            for (int i = 0; i < N; i++)
                for (int j = 0; j < N - i; j++)
                    for (int up = 0; up < 2; up++) {
                        if (up && j == N - i - 1) continue;
                        f32 u0 = (f32)i / N, v0 = (f32)j / N, s = 1.0f / N;
                        f32 uu[3], vv[3];
                        if (!up) { uu[0] = u0; vv[0] = v0; uu[1] = u0 + s; vv[1] = v0; uu[2] = u0; vv[2] = v0 + s; }
                        else { uu[0] = u0 + s; vv[0] = v0; uu[1] = u0 + s; vv[1] = v0 + s; uu[2] = u0; vv[2] = v0 + s; }
                        V3 q[3];
                        for (int k = 0; k < 3; k++) q[k] = lerp3(pa, pb, pc, uu[k], vv[k]);
                        f32 cu = (uu[0] + uu[1] + uu[2]) / 3, cv = (vv[0] + vv[1] + vv[2]) / 3;
                        V3 cen = lerp3(pa, pb, pc, cu, cv);
                        if (cen.z <= 0) continue;
                        f32 om = solid_angle(q[0], q[1], q[2]);
                        f32 al = alpha(a) + cu * (alpha(b) - alpha(a)) + cv * (alpha(c) - alpha(a));
                        l.st.solid_angle += om;
                        l.st.alpha_solid_angle += om * std::clamp(al, 0.0f, 1.0f);
                    }
        }
        l.st.tris = (u32)(l.tris.size() / 3);
        layers.push_back(std::move(l));
    }
    if (layers.empty()) {
        err = "no shapes with BSSkyShaderProperty sky object type " + std::to_string(object_type);
        return false;
    }
    if (layers.size() > max_layers) { err = "more than " + std::to_string(max_layers) + " sky shapes"; return false; }

    u32 nv = 0, ni = 0;
    for (const L &l : layers) { nv += l.st.src_verts; ni += (u32)l.tris.size(); }
    const size_t layer_off = align16(sizeof(OskSkyHeader));
    const size_t vert_off = align16(layer_off + layers.size() * sizeof(OskSkyLayer));
    const size_t idx_off = align16(vert_off + (size_t)nv * OSK_SKY_VERTEX_STRIDE);
    const size_t tex_off = align16(idx_off + (size_t)ni * 2);
    const size_t total = stars ? align16(tex_off + layers.size() * 8) : tex_off;
    out.payload.assign(total, 0);
    const f32 scale = max_abs > 0 ? max_abs / 32767.0f : 1.0f;

    OskSkyHeader h{};
    h.magic = OSK_SKY_MAGIC;
    h.version = OSK_SKY_VERSION;
    h.header_size = sizeof h;
    h.total_size = (u32)total;
    h.layer_count = (u32)layers.size();
    h.layer_offset = (u32)layer_off;
    h.vertex_count = nv;
    h.vertex_offset = (u32)vert_off;
    h.index_count = ni;
    h.index_offset = (u32)idx_off;
    h.pos_scale = scale;
    h.source_key = source_key;
    h.texture_offset = stars ? (u32)tex_off : 0;
    put(out.payload, 0, h);

    u32 vbase = 0, ibase = 0;
    for (size_t li = 0; li < layers.size(); li++) {
        const L &l = layers[li];
        const NifGeom &g = *l.g;
        OskSkyLayer ol{};
        std::strncpy(ol.name, g.name.c_str(), sizeof ol.name - 1);
        ol.vertex_first = vbase;
        ol.vertex_count = l.st.src_verts;
        ol.index_first = ibase;
        ol.index_count = (u32)l.tris.size();
        ol.uv_offset[0] = g.mat.uv_offset[0]; ol.uv_offset[1] = g.mat.uv_offset[1];
        ol.uv_scale[0] = g.mat.uv_scale[0]; ol.uv_scale[1] = g.mat.uv_scale[1];
        ol.solid_angle = l.st.solid_angle;
        ol.alpha_solid_angle = l.st.alpha_solid_angle;
        for (u32 i = 0; i < l.st.src_verts; i++) {
            u8 *v = out.payload.data() + vert_off + (size_t)(vbase + i) * OSK_SKY_VERTEX_STRIDE;
            s16 p[4] = {0, 0, 0, 0};
            for (int k = 0; k < 3; k++)
                p[k] = (s16)std::clamp<long>(std::lround(g.pos[i * 3 + k] / scale), -32767, 32767);
            std::memcpy(v, p, 8);  // +8 s8 normal: 0
            u16 uv[2] = {0, 0};
            if (g.uv.size() >= (i + 1) * 2) { uv[0] = f32_to_f16(g.uv[i * 2]); uv[1] = f32_to_f16(g.uv[i * 2 + 1]); }
            std::memcpy(v + 12, uv, 4);
            f32 a = g.col.size() >= (i + 1) * 4 ? g.col[i * 4 + 3] : 1.0f;
            u8 a8 = (u8)std::clamp<long>(std::lround(a * 255.0f), 0, 255);
            if (a8 != 255) ol.flags |= OSK_SKY_LAYER_VERTEX_ALPHA;
            u8 col[4] = {255, 255, 255, a8};
            std::memcpy(v + 16, col, 4);
        }
        for (size_t k = 0; k < l.tris.size(); k++) {
            u16 ix = (u16)l.tris[k];
            std::memcpy(out.payload.data() + idx_off + (size_t)(ibase + k) * 2, &ix, 2);
        }
        put(out.payload, layer_off + li * sizeof(OskSkyLayer), ol);
        if (stars) put(out.payload, tex_off + li * 8, osk_path_key(out.textures[li].c_str()));
        out.layers.push_back(l.st);
        vbase += l.st.src_verts;
        ibase += (u32)l.tris.size();
    }
    if (osk_sky_validate(out.payload.data(), (u32)out.payload.size()) != 0) { err = "internal: payload invalid"; return false; }
    return true;
}

bool sky_build(const NifFile &nif, u64 source_key, SkyBuildResult &out, std::string &err) {
    return build(nif, source_key, 3, out, err);
}

bool sky_build_stars(const NifFile &nif, u64 source_key, SkyBuildResult &out, std::string &err) {
    return build(nif, source_key, 5, out, err);
}

SkyCoverage sky_coverage(const std::vector<u8> &payload, f32 yaw, f32 pitch, f32 fov_4_3, u32 w, u32 h, f32 horizon_z) {
    SkyCoverage cov;
    cov.width = w;
    cov.height = h;
    if (osk_sky_validate(payload.data(), (u32)payload.size()) != 0) return cov;
    const u8 *base = payload.data();
    OskSkyHeader hd;
    std::memcpy(&hd, base, sizeof hd);
    cov.covered.assign(hd.layer_count, 0);
    cov.alpha_sum.assign(hd.layer_count, 0.0);
    struct Tri { V3 a, e1, e2; f32 al[3]; };
    std::vector<std::vector<Tri>> tris(hd.layer_count);
    for (u32 li = 0; li < hd.layer_count; li++) {
        OskSkyLayer l;
        std::memcpy(&l, base + hd.layer_offset + li * sizeof l, sizeof l);
        auto vert = [&](u32 i, f32 *al) {
            const u8 *v = base + hd.vertex_offset + (size_t)(l.vertex_first + i) * OSK_SKY_VERTEX_STRIDE;
            s16 p[3];
            std::memcpy(p, v, 6);
            *al = v[19] / 255.0f;
            return V3{(f32)p[0], (f32)p[1], (f32)p[2]};
        };
        for (u32 k = 0; k + 2 < l.index_count; k += 3) {
            u16 ix[3];
            std::memcpy(ix, base + hd.index_offset + (size_t)(l.index_first + k) * 2, 6);
            Tri t;
            V3 b, c;
            t.a = vert(ix[0], &t.al[0]);
            b = vert(ix[1], &t.al[1]);
            c = vert(ix[2], &t.al[2]);
            t.e1 = sub(b, t.a);
            t.e2 = sub(c, t.a);
            tris[li].push_back(t);
        }
    }
    const f32 sy = std::sin(yaw), cy = std::cos(yaw), sp = std::sin(pitch), cp = std::cos(pitch);
    const V3 f{sy * cp, cy * cp, sp}, r{cy, -sy, 0};
    const V3 u = cross(r, f);
    const f32 tan_y = std::tan(fov_4_3 * 0.5f) * 0.75f, tan_x = tan_y * (960.0f / 544.0f);
    for (u32 py = 0; py < h; py++)
        for (u32 px = 0; px < w; px++) {
            f32 sx = ((px + 0.5f) / w * 2 - 1) * tan_x, syy = (1 - (py + 0.5f) / h * 2) * tan_y;
            V3 d{f.x + r.x * sx + u.x * syy, f.y + r.y * sx + u.y * syy, f.z + r.z * sx + u.z * syy};
            d = norm(d);
            if (d.z <= horizon_z) continue;
            cov.sky_pixels++;
            for (u32 li = 0; li < hd.layer_count; li++)
                for (const Tri &t : tris[li]) {  // Moller-Trumbore, ray from the origin, both faces
                    V3 pv = cross(d, t.e2);
                    f32 det = dot(t.e1, pv);
                    if (std::fabs(det) < 1e-9f) continue;
                    f32 inv = 1.0f / det;
                    V3 tv{-t.a.x, -t.a.y, -t.a.z};
                    f32 bu = dot(tv, pv) * inv;
                    if (bu < 0 || bu > 1) continue;
                    V3 qv = cross(tv, t.e1);
                    f32 bv = dot(d, qv) * inv;
                    if (bv < 0 || bu + bv > 1) continue;
                    if (dot(t.e2, qv) * inv <= 0) continue;
                    cov.covered[li]++;
                    cov.alpha_sum[li] += t.al[0] + bu * (t.al[1] - t.al[0]) + bv * (t.al[2] - t.al[0]);
                }
        }
    return cov;
}

}  // namespace oska
