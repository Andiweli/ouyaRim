// Synthetic world payloads, a mock GPU and the frame loop for the host tests that run the whole app (app_world_test.cpp,
// app_interact_test.cpp). No Bethesda data.
#pragma once

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

#include <common/pak_writer.h>
#include <osk/cell_ext.h>
#include <osk/collision.h>

#include "asset_test_util.h"

extern "C" {
#include "app/app.h"
#include "game/collision.h"
#include "platform/file.h"
#include "world/world.h"
}

static const u32 WORLD = 0x3C;

// ---- payload builders ----
static inline void push(std::vector<u8> &b, const void *p, size_t n) { b.insert(b.end(), (const u8 *)p, (const u8 *)p + n); }

static inline std::vector<u8> box_shape(const f32 mn[3], const f32 mx[3]) {
    f32 v[24];
    for (int c = 0; c < 8; c++) {
        v[c * 3 + 0] = (c & 1) ? mx[0] : mn[0];
        v[c * 3 + 1] = (c & 2) ? mx[1] : mn[1];
        v[c * 3 + 2] = (c & 4) ? mx[2] : mn[2];
    }
    static const u16 idx[36] = {0, 2, 1, 1, 2, 3, 4, 5, 6, 5, 7, 6, 0, 1, 4, 1, 5, 4,
                                2, 6, 3, 3, 6, 7, 0, 4, 2, 2, 4, 6, 1, 3, 5, 3, 7, 5};
    std::vector<u8> mem(osk_colshape_size(8, 12)), scratch(osk_colshape_scratch_size(12));
    const OskColShape *s = osk_colshape_build(mem.data(), mem.size(), v, 8, idx, 12, scratch.data(), scratch.size());
    CHECK(s != nullptr);
    return mem;
}

// Multi-part OSKH payload: each part = shape blob + OskColShapeExt (chained with next_part_offset).
static inline std::vector<u8> col_payload(const std::vector<std::vector<u8>> &parts) {
    std::vector<u8> b;
    std::vector<size_t> starts;
    for (size_t i = 0; i < parts.size(); i++) {
        while (b.size() & 15) b.push_back(0);
        starts.push_back(b.size());
        size_t ext_off = (parts[i].size() + 3) & ~(size_t)3;
        std::vector<u8> part = parts[i];
        part.resize(ext_off, 0);
        OskColShapeExt x{};
        x.magic = OSK_COLEXT_MAGIC;
        x.version = OSK_COLEXT_VERSION;
        x.part_index = (u16)i;
        x.part_count = (u16)parts.size();
        push(part, &x, sizeof x);
        ((OskColShape *)part.data())->ext_offset = (u32)ext_off;
        push(b, part.data(), part.size());
    }
    for (size_t i = 0; i + 1 < parts.size(); i++) { // patch next_part_offset
        const OskColShape *s = (const OskColShape *)&b[starts[i]];
        OskColShapeExt *x = (OskColShapeExt *)&b[starts[i] + s->ext_offset];
        x->next_part_offset = (u32)(starts[i + 1] - starts[i]);
    }
    return b;
}

static inline std::vector<u8> flat_terrain(s32 gx, s32 gy) {
    OskTerrainHeader h{};
    h.magic = OSK_TERRAIN_MAGIC;
    h.version = OSK_WORLD_VERSION;
    h.vertex_format = OSK_VF_TERRAIN;
    h.world_form_id = WORLD;
    h.grid_x = (s16)gx;
    h.grid_y = (s16)gy;
    h.z_min = -10;
    h.z_max = 10;
    for (int i = 0; i < 3; i++) h.pos_scale[i] = 1.f;
    h.pos_bias[0] = gx * OSK_CELL_SIZE;
    h.pos_bias[1] = gy * OSK_CELL_SIZE;
    const u32 stride = osk_vertex_stride(OSK_VF_TERRAIN);
    std::vector<u8> b(sizeof h);
    pad16(b);
    for (int q = 0; q < 4; q++) {
        h.quad[q].layer_count = 1;
        h.quad[q].vertex_offset = (u32)b.size();
        u32 ox = (q & 1) ? 16 : 0, oy = (q & 2) ? 16 : 0;
        for (u32 j = 0; j < 17; j++)
            for (u32 i = 0; i < 17; i++) {
                std::vector<u8> vtx(stride, 0);
                s16 p[3] = {(s16)((ox + i) * 128), (s16)((oy + j) * 128), 0};
                std::memcpy(vtx.data(), p, sizeof p);
                push(b, vtx.data(), stride);
            }
        pad16(b);
        h.quad[q].weight_offset = (u32)b.size();
        b.resize(b.size() + 289 * 4, 0);
        pad16(b);
    }
    std::memcpy(b.data(), &h, sizeof h);
    return b;
}

// Appends a light table to a make_cell() payload and patches header flags.
static inline void cell_patch(std::vector<u8> &c, const std::vector<OskCellLight> &lights, u16 extra_flags) {
    OskCellHeader h;
    std::memcpy(&h, c.data(), sizeof h);
    h.flags = (u16)(h.flags | extra_flags);
    if (!lights.empty()) {
        pad16(c);
        h.light_offset = (u32)c.size();
        h.light_count = (u32)lights.size();
        push(c, lights.data(), lights.size() * sizeof(OskCellLight));
        pad16(c);
    }
    std::memcpy(c.data(), &h, sizeof h);
}

struct ExtIn {
    u64 cell_key;
    u32 cell_form, world;
    OskCellLighting lighting{};
    std::vector<OskDoorLink> doors;
    std::vector<OskCellLightExt> lights;
    std::vector<OskCellPrim> prims;
};

static inline std::vector<u8> make_ext(const ExtIn &in) {
    OskCellExtHeader h{};
    h.magic = OSK_CELLX_MAGIC;
    h.version = OSK_CELLX_VERSION;
    h.cell_key = in.cell_key;
    h.cell_form_id = in.cell_form;
    h.world_form_id = in.world;
    h.lighting = in.lighting;
    std::vector<u8> b(sizeof h);
    pad16(b);
    h.door_count = (u32)in.doors.size();
    h.door_offset = (u32)b.size();
    push(b, in.doors.data(), in.doors.size() * sizeof(OskDoorLink));
    pad16(b);
    h.light_count = (u32)in.lights.size();
    h.light_offset = (u32)b.size();
    push(b, in.lights.data(), in.lights.size() * sizeof(OskCellLightExt));
    pad16(b);
    h.prim_count = (u32)in.prims.size();
    h.prim_offset = (u32)b.size();
    push(b, in.prims.data(), in.prims.size() * sizeof(OskCellPrim));
    pad16(b);
    std::memcpy(b.data(), &h, sizeof h);
    return b;
}

static inline u64 ext_key(u64 ck) { return osk_synth_key(OSK_ASSET_RECORDS, OSK_CELLX_KIND, (u32)ck, (u32)(ck >> 32)); }
static inline OskCellLight light(f32 x, f32 y, f32 z, f32 r, u8 cr, u8 cg, u8 cb, u32 form) {
    OskCellLight l{};
    l.form_id = form;
    l.pos[0] = x, l.pos[1] = y, l.pos[2] = z;
    l.radius = r;
    l.color[0] = cr, l.color[1] = cg, l.color[2] = cb;
    l.fade = 1.f;
    return l;
}
static inline OskCellPrim prim(u8 kind, u32 form, f32 x, f32 y, f32 z, f32 ex, f32 ey, f32 ez, u32 a = 0, u32 b2 = 0) {
    OskCellPrim p{};
    p.kind = kind;
    p.ref_form_id = form;
    p.prim_type = kind == OSK_PRIM_PORTAL ? 3 : 1;
    p.link_a = a;
    p.link_b = b2;
    p.extents[0] = ex, p.extents[1] = ey, p.extents[2] = ez;
    p.world[0] = p.world[5] = p.world[10] = 1.f;
    p.world[3] = x, p.world[7] = y, p.world[11] = z;
    return p;
}

// ---- trivial mock GPU (heap memory) ----
static inline void *m_alloc(void *, u32 size, void **cookie) { void *p = std::malloc(size ? size : 16); *cookie = p; return p; }
static inline void m_cancel(void *, void *c) { std::free(c); }
static std::vector<void *> g_live(1, nullptr);
static inline u32 m_take(void *c) { g_live.push_back(c); return (u32)g_live.size() - 1; }
static inline void m_destroy(void *, u32 h) { if (h < g_live.size()) { std::free(g_live[h]); g_live[h] = nullptr; } }
static inline OskGpuMesh m_mesh(void *, void *c, const OskMaterialTextures *) { return m_take(c); }
static inline OskGpuTexture m_tex(void *, void *c, u32) { return m_take(c); }
static inline OskGpuMesh m_terr(void *, void *c, const OskGpuTexture[4][5]) { return m_take(c); }
static inline void m_mset(void *, OskGpuMesh, const OskMaterialTextures *) {}
static inline void m_tset(void *, OskGpuMesh, const OskGpuTexture[4][5]) {}

static inline const OskAppFrame *run(const OskInput *in, int n) {
    const OskAppFrame *F = nullptr;
    for (int i = 0; i < n; i++) {
        F = osk_app_frame(in, 1.f / 30.f);
        usleep(300); // let the IO thread work
    }
    return F;
}
static inline const OskAppFrame *until_idle(OskInput *in, u32 done_before) {
    const OskAppFrame *F = nullptr;
    for (int i = 0; i < 3000; i++) {
        F = run(in, 1);
        in->pressed = 0;
        if (F->transitions_done > done_before && F->transition == OSK_APP_TRANSITION_NONE) break;
    }
    return F;
}
static inline OskGpuApi mock_gpu() {
    OskGpuApi api{};
    api.mesh_alloc = m_alloc, api.mesh_alloc_cancel = m_cancel, api.mesh_create = m_mesh, api.mesh_destroy = m_destroy;
    api.texture_alloc = m_alloc, api.texture_alloc_cancel = m_cancel, api.texture_create = m_tex, api.texture_destroy = m_destroy;
    api.terrain_alloc = m_alloc, api.terrain_alloc_cancel = m_cancel, api.terrain_create = m_terr, api.terrain_destroy = m_destroy;
    api.mesh_set_textures = m_mset, api.terrain_set_textures = m_tset;
    return api;
}
