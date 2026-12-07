// Host generator for the GXM bring-up/benchmark test pak (bench/gxm). Produces OSKM / OSKT / OSKL
// payloads exactly per the v1 contracts, using the shared swizzle rule from engine/gfx/gfx_texlayout.h.
//   gen_test_pak <out.osk>
// Contents (keys = osk_path_key of the names below):
//   bench/cube.nif          STATIC cube (24 v, 12 t), material: lit, diffuse bench/grad_ubc1.dds
//   bench/sphere.nif        STATIC UV sphere 128x64 (8385 v, 16384 t), diffuse bench/grad_ubc1.dds
//   bench/sphere_f32.raw    RAW: same sphere as f32 pos3 nrm3 uv2 + u8 col4 (36 B) vertices, then u16 indices
//   bench/quad_*.nif        STATIC full-screen quads (NDC plane), diffuse per variant, *_alpha = alpha tested
//   bench/grad_ubc1.dds     256x256 UBC1, 9 mips, gradient + checker, per-mip tint
//   bench/grad_rgba8.dds    256x256 RGBA8, same pattern
//   bench/wide_ubc1.dds     256x64 UBC1 (non-square), bench/tall_rgba8.dds 64x256 RGBA8
//   bench/big_ubc1.dds / bench/big_rgba8.dds  512x512 for sampling cost
//   bench/leaves_ubc1.dds   128x128 UBC1 with 1-bit alpha holes
//   terrain (synth key OSK_ASSET_TERRAIN, world 0x3C, cell 0,0)  OSKL sine hills, base layer grad_ubc1
#include <osk/hash.h>
#include <osk/mesh.h>
#include <osk/pak.h>
#include <osk/texture.h>
#include <osk/world.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "common/pak_writer.h"
#include "gfx/gfx_texlayout.h"

namespace {

using Bytes = std::vector<u8>;

void put(Bytes &b, size_t off, const void *src, size_t n) {
    if (b.size() < off + n) b.resize(off + n);
    std::memcpy(b.data() + off, src, n);
}
size_t align_up(size_t v, size_t a) { return (v + a - 1) & ~(a - 1); }

u16 f32_to_f16(float f) {
    u32 x;
    std::memcpy(&x, &f, 4);
    u32 sign = (x >> 16) & 0x8000, mant = x & 0x7fffff;
    int exp = (int)((x >> 23) & 0xff) - 127 + 15;
    if (exp <= 0) return (u16)sign;
    if (exp >= 31) return (u16)(sign | 0x7c00);
    return (u16)(sign | (exp << 10) | (mant >> 13));
}

struct Vtx {
    float p[3], n[3], uv[2];
    u8 c[4];
};

struct MeshDesc {
    std::vector<Vtx> v;
    std::vector<u16> idx;
};

// Builds an OSKM payload (format STATIC) with one submesh and one material.
Bytes build_oskm(const MeshDesc &m, const char *diffuse, u32 mat_flags, u8 alpha_ref, u8 shader_class) {
    OskMeshHeader h{};
    h.magic = OSK_MESH_MAGIC;
    h.version = OSK_MESH_VERSION;
    h.vertex_format = OSK_VF_STATIC;
    h.vertex_stride = 20;
    h.vertex_count = (u32)m.v.size();
    h.index_count = (u32)m.idx.size();
    h.submesh_count = 1;
    h.material_count = 1;
    float mn[3] = {1e30f, 1e30f, 1e30f}, mx[3] = {-1e30f, -1e30f, -1e30f};
    for (auto &v : m.v)
        for (int i = 0; i < 3; i++) { mn[i] = std::fmin(mn[i], v.p[i]); mx[i] = std::fmax(mx[i], v.p[i]); }
    float r2 = 0, c[3];
    for (int i = 0; i < 3; i++) {
        h.bounds_min[i] = mn[i];
        h.bounds_max[i] = mx[i];
        c[i] = 0.5f * (mn[i] + mx[i]);
        h.pos_bias[i] = c[i];
        float half = 0.5f * (mx[i] - mn[i]);
        h.pos_scale[i] = half > 0 ? half / 32767.0f : 1.0f;
    }
    for (auto &v : m.v) {
        float d = 0;
        for (int i = 0; i < 3; i++) d += (v.p[i] - c[i]) * (v.p[i] - c[i]);
        r2 = std::fmax(r2, d);
    }
    for (int i = 0; i < 3; i++) h.sphere[i] = c[i];
    h.sphere[3] = std::sqrt(r2);
    size_t off = align_up(sizeof h, 16);
    h.submesh_offset = (u32)off;
    off = align_up(off + sizeof(OskSubmesh), 16);
    h.material_offset = (u32)off;
    off = align_up(off + sizeof(OskMaterial), 16);
    h.vertex_offset = (u32)off;
    off = align_up(off + m.v.size() * 20, 16);
    h.index_offset = (u32)off;
    off = align_up(off + m.idx.size() * 2, 16);

    Bytes b(off, 0);
    put(b, 0, &h, sizeof h);
    OskSubmesh sm{};
    sm.vertex_first = 0;
    sm.vertex_count = h.vertex_count;
    sm.index_first = 0;
    sm.index_count = h.index_count;
    sm.material = 0;
    std::memcpy(sm.sphere, h.sphere, sizeof sm.sphere);
    put(b, h.submesh_offset, &sm, sizeof sm);
    OskMaterial mat{};
    mat.diffuse_key = diffuse ? osk_path_key(diffuse) : 0;
    mat.flags = mat_flags;
    mat.shader_class = shader_class;
    mat.alpha_ref = alpha_ref;
    mat.uv_scale[0] = mat.uv_scale[1] = 1.0f;
    mat.alpha = 1.0f;
    put(b, h.material_offset, &mat, sizeof mat);
    for (size_t i = 0; i < m.v.size(); i++) {
        const Vtx &v = m.v[i];
        u8 rec[20];
        s16 q[4];
        for (int k = 0; k < 3; k++) {
            float t = std::round((v.p[k] - h.pos_bias[k]) / h.pos_scale[k]);
            q[k] = (s16)std::fmax(-32767.0f, std::fmin(32767.0f, t));
        }
        q[3] = 0;
        s8 n[4] = {(s8)std::lround(v.n[0] * 127), (s8)std::lround(v.n[1] * 127), (s8)std::lround(v.n[2] * 127), 0};
        u16 uv[2] = {f32_to_f16(v.uv[0]), f32_to_f16(v.uv[1])};
        std::memcpy(rec + 0, q, 8);
        std::memcpy(rec + 8, n, 4);
        std::memcpy(rec + 12, uv, 4);
        std::memcpy(rec + 16, v.c, 4);
        put(b, h.vertex_offset + i * 20, rec, 20);
    }
    put(b, h.index_offset, m.idx.data(), m.idx.size() * 2);
    return b;
}

MeshDesc make_cube(float s) {
    MeshDesc m;
    const float N[6][3] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
    for (int f = 0; f < 6; f++) {
        const float *n = N[f];
        // tangent frame (u, v) with u x v = n so the quad is CCW seen from outside
        float u[3], v[3];
        if (std::fabs(n[2]) > 0.5f) { u[0] = n[2]; u[1] = 0; u[2] = 0; }
        else { u[0] = -n[1]; u[1] = n[0]; u[2] = 0; }
        v[0] = n[1] * u[2] - n[2] * u[1];
        v[1] = n[2] * u[0] - n[0] * u[2];
        v[2] = n[0] * u[1] - n[1] * u[0];
        u16 base = (u16)m.v.size();
        const float cs[4][2] = {{-1, -1}, {1, -1}, {1, 1}, {-1, 1}};
        for (auto &c : cs) {
            Vtx x{};
            for (int k = 0; k < 3; k++) { x.p[k] = s * (n[k] + c[0] * u[k] + c[1] * v[k]); x.n[k] = n[k]; }
            x.uv[0] = 0.5f + 0.5f * c[0];
            x.uv[1] = 0.5f - 0.5f * c[1];
            x.c[0] = x.c[1] = x.c[2] = x.c[3] = 255;
            m.v.push_back(x);
        }
        u16 q[6] = {base, (u16)(base + 1), (u16)(base + 2), base, (u16)(base + 2), (u16)(base + 3)};
        m.idx.insert(m.idx.end(), q, q + 6);
    }
    return m;
}

MeshDesc make_sphere(float r, int seg, int rings) {
    MeshDesc m;
    for (int j = 0; j <= rings; j++) {
        float th = (float)M_PI * j / rings;
        for (int i = 0; i <= seg; i++) {
            float ph = 2.0f * (float)M_PI * i / seg;
            Vtx v{};
            v.n[0] = std::sin(th) * std::cos(ph);
            v.n[1] = std::sin(th) * std::sin(ph);
            v.n[2] = std::cos(th);
            for (int k = 0; k < 3; k++) v.p[k] = r * v.n[k];
            v.uv[0] = 4.0f * i / seg;
            v.uv[1] = 2.0f * j / rings;
            v.c[0] = v.c[1] = v.c[2] = v.c[3] = 255;
            m.v.push_back(v);
        }
    }
    for (int j = 0; j < rings; j++)
        for (int i = 0; i < seg; i++) {
            u16 a = (u16)(j * (seg + 1) + i), b = (u16)(a + 1), c = (u16)(a + seg + 1), d = (u16)(c + 1);
            // outward CCW: north pole at +Z, rings go south
            u16 q[6] = {a, c, b, b, c, d};
            m.idx.insert(m.idx.end(), q, q + 6);
        }
    return m;
}

MeshDesc make_quad() {  // NDC plane z = 0 covering [-1,1]^2, CCW seen from +Z (towards the viewer)
    MeshDesc m;
    const float cs[4][2] = {{-1, -1}, {1, -1}, {1, 1}, {-1, 1}};
    for (auto &c : cs) {
        Vtx v{};
        v.p[0] = c[0];
        v.p[1] = c[1];
        v.p[2] = 0;
        v.n[2] = 1;
        v.uv[0] = 0.5f + 0.5f * c[0];
        v.uv[1] = 0.5f - 0.5f * c[1];
        v.c[0] = v.c[1] = v.c[2] = v.c[3] = 255;
        m.v.push_back(v);
    }
    m.idx = {0, 1, 2, 0, 2, 3};
    return m;
}

// ---- textures --------------------------------------------------------------------------------

const u8 kTint[8][3] = {{255, 255, 255}, {255, 60, 60}, {60, 255, 60}, {60, 60, 255},
                        {255, 255, 60}, {255, 60, 255}, {60, 255, 255}, {128, 128, 128}};

void pattern(u32 x, u32 y, u32 w, u32 h, u32 level, u8 out[4]) {
    // gradient (R = x, G = y) + 8x8 checker + per-level tint; a solid marker in the top-left eighth
    float r = (x + 0.5f) / w, g = (y + 0.5f) / h, b = 0.25f;
    bool chk = (((x * 8) / w) + ((y * 8) / h)) & 1;
    float k = chk ? 0.55f : 1.0f;
    if (x < w / 8 && y < h / 8) { r = 1; g = 0.5f; b = 0; k = 1; }
    const u8 *t = kTint[level & 7];
    out[0] = (u8)std::lround(255 * r * k * t[0] / 255.0f);
    out[1] = (u8)std::lround(255 * g * k * t[1] / 255.0f);
    out[2] = (u8)std::lround(255 * b * k * t[2] / 255.0f + (level ? 0 : 0));
    out[3] = 255;
}

void leaves(u32 x, u32 y, u32 w, u32 h, u32 level, u8 out[4]) {
    u32 cx = (x * 8) / w, cy = (y * 8) / h;
    bool hole = ((cx + 2 * cy) % 3) == 0;
    out[0] = 40;
    out[1] = (u8)(120 + (x * 100) / w);
    out[2] = 30;
    out[3] = hole ? 0 : 255;
}

using PatFn = void (*)(u32, u32, u32, u32, u32, u8 *);

u16 rgb565(const u8 c[4]) { return (u16)(((c[0] >> 3) << 11) | ((c[1] >> 2) << 5) | (c[2] >> 3)); }

// One UBC1 block with a single colour (or fully transparent in 3-colour mode).
void ubc1_block(const u8 c[4], u8 out[8]) {
    u16 col = rgb565(c);
    if (c[3] < 128) {  // c0 <= c1 -> 3-colour mode, index 3 = transparent
        std::memset(out, 0, 4);
        std::memset(out + 4, 0xFF, 4);
        return;
    }
    // c0 == c1 also selects 3-colour mode; index 0 = c0 (opaque) so that is fine.
    out[0] = (u8)col;
    out[1] = (u8)(col >> 8);
    out[2] = (u8)col;
    out[3] = (u8)(col >> 8);
    std::memset(out + 4, 0, 4);
}

Bytes build_oskt(u32 fmt, u32 w, u32 h, u32 mips, PatFn pat, u16 extra_flags = 0) {
    u32 maxm = gfx_tl_max_mips(w, h);
    if (mips > maxm) mips = maxm;
    OskTextureHeader th{};
    th.magic = OSK_TEXTURE_MAGIC;
    th.version = OSK_TEXTURE_VERSION;
    th.flags = extra_flags;
    th.width = (u16)w;
    th.height = (u16)h;
    th.mip_count = (u8)mips;
    th.format = (u8)fmt;
    th.layout = OSK_TEX_LAYOUT_SWIZZLED;
    th.src_width = (u16)w;
    th.src_height = (u16)h;
    th.data_offset = 128;
    th.data_size = gfx_tl_chain_size(fmt, w, h, mips);
    for (u32 i = 0; i < mips; i++) th.mip_offset[i] = gfx_tl_level_offset(fmt, w, h, i);
    th.face_size = th.data_size;
    Bytes b(th.data_offset + th.data_size, 0);
    std::memcpy(b.data(), &th, sizeof th);
    for (u32 l = 0; l < mips; l++) {
        u32 lw = std::max(1u, w >> l), lh = std::max(1u, h >> l);
        u8 *dst = b.data() + th.data_offset + th.mip_offset[l];
        if (fmt == OSK_TEX_RGBA8) {
            std::vector<u8> lin((size_t)lw * lh * 4);
            for (u32 y = 0; y < lh; y++)
                for (u32 x = 0; x < lw; x++) pat(x, y, lw, lh, l, &lin[((size_t)y * lw + x) * 4]);
            gfx_tl_swizzle_level(dst, lin.data(), lw, lh, 4);
        } else {  // UBC1: one solid block per 4x4 (pattern sampled at block centre)
            u32 bw = (lw + 3) / 4, bh = (lh + 3) / 4;
            std::vector<u8> lin((size_t)bw * bh * 8);
            for (u32 by = 0; by < bh; by++)
                for (u32 bx = 0; bx < bw; bx++) {
                    u8 c[4];
                    u32 sx = std::min(lw - 1, bx * 4 + 1), sy = std::min(lh - 1, by * 4 + 1);
                    pat(sx, sy, lw, lh, l, c);
                    ubc1_block(c, &lin[((size_t)by * bw + bx) * 8]);
                }
            gfx_tl_swizzle_level(dst, lin.data(), bw, bh, 8);
        }
    }
    return b;
}

// ---- terrain ---------------------------------------------------------------------------------

float height(float x, float y) { return 220.0f * std::sin(x / 600.0f) * std::cos(y / 800.0f); }

Bytes build_oskl(const char *base_tex) {
    const u32 N = OSK_TERRAIN_QUAD_VERTS, NV = N * N;
    OskTerrainHeader th{};
    th.magic = OSK_TERRAIN_MAGIC;
    th.version = OSK_WORLD_VERSION;
    th.vertex_format = OSK_VF_TERRAIN;
    th.world_form_id = 0x3C;
    th.grid_x = th.grid_y = 0;
    th.z_min = -220;
    th.z_max = 220;
    th.pos_bias[0] = th.pos_bias[1] = 2048.0f;
    th.pos_bias[2] = 0;
    th.pos_scale[0] = th.pos_scale[1] = 2048.0f / 32000.0f;
    th.pos_scale[2] = 240.0f / 32000.0f;
    size_t off = align_up(sizeof th, 16);
    Bytes b;
    for (int q = 0; q < 4; q++) {
        th.quad[q].layer_keys[0] = osk_path_key(base_tex);
        th.quad[q].layer_count = 1;
        th.quad[q].vertex_offset = (u32)off;
        float x0 = (q & 1) * 2048.0f, y0 = (q >> 1) * 2048.0f;
        for (u32 j = 0; j < N; j++)
            for (u32 i = 0; i < N; i++) {
                float x = x0 + i * 128.0f, y = y0 + j * 128.0f, z = height(x, y);
                float dx = height(x + 1, y) - height(x - 1, y), dy = height(x, y + 1) - height(x, y - 1);
                float nx = -dx * 0.5f, ny = -dy * 0.5f, nz = 1.0f, l = std::sqrt(nx * nx + ny * ny + nz * nz);
                s16 p[4] = {(s16)std::lround((x - 2048.0f) / th.pos_scale[0]), (s16)std::lround((y - 2048.0f) / th.pos_scale[1]),
                            (s16)std::lround(z / th.pos_scale[2]), 0};
                s8 n[4] = {(s8)std::lround(nx / l * 127), (s8)std::lround(ny / l * 127), (s8)std::lround(nz / l * 127), 0};
                u8 c[4] = {230, 230, 210, 255};
                u8 rec[16];
                std::memcpy(rec, p, 8);
                std::memcpy(rec + 8, n, 4);
                std::memcpy(rec + 12, c, 4);
                put(b, off + (j * N + i) * 16, rec, 16);
            }
        off = align_up(off + NV * 16, 16);
        th.quad[q].weight_offset = (u32)off;
        std::vector<u8> wts(NV * 4, 0);
        put(b, off, wts.data(), wts.size());
        off = align_up(off + NV * 4, 16);
    }
    std::vector<u16> idx;
    for (u32 y = 0; y + 1 < N; y++)
        for (u32 x = 0; x + 1 < N; x++) {
            u16 a = (u16)(y * N + x), bb = (u16)(a + 1), c = (u16)(a + N), d = (u16)(c + 1);
            u16 t[6] = {a, bb, d, a, d, c};
            idx.insert(idx.end(), t, t + 6);
        }
    th.index_offset = (u32)off;
    th.index_count = (u32)idx.size();
    put(b, off, idx.data(), idx.size() * 2);
    put(b, 0, &th, sizeof th);
    b.resize(align_up(b.size(), 16));
    return b;
}

}  // namespace

int main(int argc, char **argv) {
    if (argc < 2) {
        std::fprintf(stderr, "usage: %s out.osk\n", argv[0]);
        return 2;
    }
    osk::PakWriter w;
    if (!w.open(argv[1], 0xB0B0001)) {
        std::fprintf(stderr, "cannot open %s\n", argv[1]);
        return 1;
    }
    auto add = [&](const char *name, u16 type, const Bytes &b) {
        if (!w.add(osk_path_key(name), type, b.data(), b.size(), name)) std::fprintf(stderr, "add failed: %s\n", name);
    };
    add("bench/cube.nif", OSK_ASSET_MESH, build_oskm(make_cube(50.0f), "bench/grad_ubc1.dds", 0, 0, OSK_SHADER_LIT));
    MeshDesc sph = make_sphere(60.0f, 128, 64);
    add("bench/sphere.nif", OSK_ASSET_MESH, build_oskm(sph, "bench/grad_ubc1.dds", 0, 0, OSK_SHADER_LIT));
    {
        Bytes raw;
        u32 nv = (u32)sph.v.size(), ni = (u32)sph.idx.size();
        put(raw, 0, &nv, 4);
        put(raw, 4, &ni, 4);
        size_t off = 16;
        for (auto &v : sph.v) {
            u8 rec[36];
            std::memcpy(rec, v.p, 12);
            std::memcpy(rec + 12, v.n, 12);
            std::memcpy(rec + 24, v.uv, 8);
            std::memcpy(rec + 32, v.c, 4);
            put(raw, off, rec, 36);
            off += 36;
        }
        off = align_up(off, 16);
        put(raw, off, sph.idx.data(), ni * 2);
        add("bench/sphere_f32.raw", OSK_ASSET_RAW, raw);
    }
    MeshDesc quad = make_quad();
    add("bench/quad_ubc1.nif", OSK_ASSET_MESH, build_oskm(quad, "bench/big_ubc1.dds", 0, 0, OSK_SHADER_LIT));
    add("bench/quad_rgba8.nif", OSK_ASSET_MESH, build_oskm(quad, "bench/big_rgba8.dds", 0, 0, OSK_SHADER_LIT));
    add("bench/quad_leaves.nif", OSK_ASSET_MESH, build_oskm(quad, "bench/leaves_ubc1.dds", 0, 0, OSK_SHADER_LIT));
    add("bench/quad_leaves_alpha.nif", OSK_ASSET_MESH,
        build_oskm(quad, "bench/leaves_ubc1.dds", OSK_MAT_ALPHA_TEST | OSK_MAT_TWO_SIDED, 128, OSK_SHADER_FOLIAGE));
    add("bench/quad_grad_rgba8.nif", OSK_ASSET_MESH, build_oskm(quad, "bench/grad_rgba8.dds", 0, 0, OSK_SHADER_LIT));
    add("bench/quad_grad_ubc1.nif", OSK_ASSET_MESH, build_oskm(quad, "bench/grad_ubc1.dds", 0, 0, OSK_SHADER_LIT));
    add("bench/quad_wide_ubc1.nif", OSK_ASSET_MESH, build_oskm(quad, "bench/wide_ubc1.dds", 0, 0, OSK_SHADER_LIT));
    add("bench/quad_tall_rgba8.nif", OSK_ASSET_MESH, build_oskm(quad, "bench/tall_rgba8.dds", 0, 0, OSK_SHADER_LIT));

    add("bench/grad_ubc1.dds", OSK_ASSET_TEXTURE, build_oskt(OSK_TEX_UBC1, 256, 256, 16, pattern));
    add("bench/grad_rgba8.dds", OSK_ASSET_TEXTURE, build_oskt(OSK_TEX_RGBA8, 256, 256, 16, pattern));
    add("bench/wide_ubc1.dds", OSK_ASSET_TEXTURE, build_oskt(OSK_TEX_UBC1, 256, 64, 16, pattern));
    add("bench/tall_rgba8.dds", OSK_ASSET_TEXTURE, build_oskt(OSK_TEX_RGBA8, 64, 256, 16, pattern));
    add("bench/big_ubc1.dds", OSK_ASSET_TEXTURE, build_oskt(OSK_TEX_UBC1, 512, 512, 16, pattern));
    add("bench/big_rgba8.dds", OSK_ASSET_TEXTURE, build_oskt(OSK_TEX_RGBA8, 512, 512, 16, pattern));
    add("bench/leaves_ubc1.dds", OSK_ASSET_TEXTURE, build_oskt(OSK_TEX_UBC1, 128, 128, 16, leaves, OSK_TEXF_HAS_ALPHA));

    Bytes terr = build_oskl("bench/grad_ubc1.dds");
    if (!w.add(osk_synth_key(OSK_ASSET_TERRAIN, 0x3C, 0, 0), OSK_ASSET_TERRAIN, terr.data(), terr.size(), "terrain 0x3C 0,0"))
        std::fprintf(stderr, "add failed: terrain\n");
    if (!w.finish()) {
        std::fprintf(stderr, "write failed\n");
        return 1;
    }
    std::printf("wrote %s (%zu entries)\n", argv[1], w.entry_count());
    return 0;
}
