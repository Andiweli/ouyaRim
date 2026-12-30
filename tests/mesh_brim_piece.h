// A made-up piece of a wall with uneven open edges and two detail levels that go straight across them, as the converter's
// simplification does (asset/mesh_brim.h). No game data.
#pragma once

#include <cmath>
#include <cstring>
#include <vector>

#include <osk/mesh.h>

static const u32 kPieceSquares = 32; // per side of a submesh

// `subs` submeshes side by side with an edge in common (each has its own vertices there); level l leaves out all but every
// 2^(l + 1)th corner. closed = the submesh is the wall and its back, sewn together all around. flags: of the last material.
// Its open edges are uneven but lie in a plane each, where the next piece begins; ragged = they do not, as the hem of a rock.
static std::vector<u8> make_piece(u32 subs, bool closed = false, u32 flags = 0, bool ragged = false) {
    const u32 n = kPieceSquares, row = n + 1, sheet = row * row, sides = closed ? 2 : 1, nv = sheet * sides, stride = 20;
    std::vector<u16> lists[3];
    for (u32 l = 0; l < 3; l++) {
        const u32 k = 1u << l;
        for (u32 side = 0; side < sides; side++)
            for (u32 y = 0; y < n; y += k)
                for (u32 x = 0; x < n; x += k) {
                    const u32 o = side * sheet;
                    const u16 a = (u16)(o + y * row + x), b = (u16)(a + k), c = (u16)(a + k * row), d = (u16)(c + k);
                    if (side) for (u16 i : {a, c, b, b, c, d}) lists[l].push_back(i);
                    else for (u16 i : {a, b, c, b, d, c}) lists[l].push_back(i);
                }
    }
    OskMeshHeader h{};
    h.magic = OSK_MESH_MAGIC, h.version = OSK_MESH_VERSION, h.vertex_format = OSK_VF_STATIC, h.vertex_stride = (u16)stride;
    h.vertex_count = nv * subs, h.submesh_count = h.material_count = (u16)subs, h.flags = OSK_MESH_F_LODS;
    h.index_count = (u32)lists[0].size() * subs;
    for (int a = 0; a < 3; a++) h.pos_scale[a] = 0.04f, h.bounds_min[a] = -20.f, h.bounds_max[a] = a ? 340.f : 330.f * (f32)subs;
    h.sphere[0] = 160.f * (f32)subs, h.sphere[2] = 160.f, h.sphere[3] = 240.f * (f32)subs;
    h.submesh_offset = sizeof h;
    h.material_offset = (h.submesh_offset + subs * (u32)sizeof(OskSubmesh) + 15) & ~15u;
    h.vertex_offset = h.material_offset + subs * (u32)sizeof(OskMaterial);
    h.index_offset = h.vertex_offset + h.vertex_count * stride;
    const u32 total = h.index_count + (u32)(lists[1].size() + lists[2].size()) * subs;
    h.reserved[0] = (h.index_offset + total * 2 + 15) & ~15u;
    std::vector<u8> m(h.reserved[0] + sizeof(OskMeshLodTable) + 2 * subs * sizeof(OskMeshLodRange));
    std::memcpy(m.data(), &h, sizeof h);
    OskMeshLodTable t{};
    t.magic = OSK_MESH_LOD_MAGIC, t.level_count = 2, t.submesh_count = (u16)subs, t.error[0] = 2.f, t.error[1] = 4.f;
    std::memcpy(m.data() + h.reserved[0], &t, sizeof t);
    OskMeshLodRange *r = (OskMeshLodRange *)(m.data() + h.reserved[0] + sizeof t);
    u32 at = 0;
    for (u32 l = 0; l < 3; l++)
        for (u32 s = 0; s < subs; s++) {
            const u32 c = (u32)lists[l].size();
            std::memcpy(m.data() + h.index_offset + at * 2, lists[l].data(), c * 2);
            if (l) r[(l - 1) * subs + s].index_first = at, r[(l - 1) * subs + s].index_count = c;
            else {
                OskSubmesh sm{};
                sm.vertex_first = s * nv, sm.vertex_count = nv, sm.index_first = at, sm.index_count = c, sm.material = (u16)s;
                std::memcpy(sm.sphere, h.sphere, sizeof sm.sphere);
                std::memcpy(m.data() + h.submesh_offset + s * sizeof sm, &sm, sizeof sm);
                OskMaterial mt{};
                mt.shader_class = OSK_SHADER_LIT, mt.alpha = 1.f, mt.alpha_ref = 128, mt.uv_scale[0] = mt.uv_scale[1] = 1.f;
                if (s + 1 == subs) mt.flags = flags;
                std::memcpy(m.data() + h.material_offset + s * sizeof mt, &mt, sizeof mt);
            }
            at += c;
        }
    for (u32 s = 0; s < subs; s++)
        for (u32 v = 0; v < nv; v++) {
            const u32 x = v % sheet % row, y = v % sheet / row;
            const bool rim = !x || !y || x == n || y == n;
            const f32 u = (f32)(s * n + x), w = (f32)y; // the same on both sides of an edge that two submeshes share
            const f32 far = ragged ? 12.f : 3.f, du = !ragged && (!x || x == n) ? 0.f : far, dw = !ragged && (!y || y == n) ? 0.f : far;
            const f32 p[3] = {u * 10.f + du * std::sin(w * 1.7f), (v >= sheet && !rim ? 30.f : 0.f) + (ragged ? 15.f * std::sin(u * 2.1f + w * 2.6f) : 4.f * std::sin(u * 0.9f + w)),
                              w * 10.f + dw * std::sin(u * 1.3f)};
            u8 *o = m.data() + h.vertex_offset + (s * nv + v) * stride;
            for (int a = 0; a < 3; a++) {
                const s16 q = (s16)std::lround(p[a] / h.pos_scale[a]);
                std::memcpy(o + a * 2, &q, 2);
            }
            const s8 nrm[4] = {0, -127, 0, 0};
            std::memcpy(o + 8, nrm, 4), std::memset(o + 16, 255, 4);
        }
    return m;
}
