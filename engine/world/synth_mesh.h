/* Runtime-built ("synthetic") OSKM meshes: tree LOD billboards, cell water planes, grass chunks (W2).
 *
 * These meshes are written by engine/world and engine/grass into memory from OskGpuApi.mesh_alloc and created
 * with mesh_create exactly like converted meshes (no OskGpuApi change). They use the OSK_VF_STATIC layout and the
 * normal OSKM header/submesh/material tables. The renderer recognises them by OskMeshHeader.reserved[1] (0 in converted
 * meshes unless OSK_MESH_F_MATANIM is set, when it is their material animation table offset (osk/mesh.h v1.6);
 * reserved[0] is the skin header offset) and picks dedicated programs:
 *
 *   OSK_SYNTH_TREELOD (1)  treelod_v + lit_at_f. Per vertex: aPos = tree base (bottom corners) or base + height
 *                          (top corners); aNormal.x = -1 left / +1 right corner; aColor.a = half width / max half
 *                          width. The vertex shader turns the quad about world Z to face the camera.
 *                          Material: shader_class LOD, ALPHA_TEST, TWO_SIDED, env_scale = max half width (units).
 *   OSK_SYNTH_WATER   (2)  water_v + water_f. Object-space grid over [0,4096]^2 at z = 0 (world matrix = cell origin +
 *                          water height). Material: shader_class WATER, OSK_MAT_WATER | ALPHA_BLEND (6/7),
 *                          env_mask_key = WATR form id (parameters from the OSKQ table given to the renderer).
 *   OSK_SYNTH_GRASS   (3)  grass_v + lit_at_f. World positions relative to the chunk (pos_scale/bias), alpha-tested,
 *                          alpha *= sat((fade_end - dist) / fade_band). Material: env_scale = fade_end,
 *                          specular[3] = fade_band (units).
 *   OSK_SYNTH_PARTICLE (4) T-PARTICLES (engine/fx/particles.h): 4 corner vertices (aPos = (+-1, +-1, 0) as plain integers,
 *                          pos_scale 1) + 6 indices, one submesh per emitter material (an EFFECT material). The renderer
 *                          draws it with particle_v (layout GFX_VL_PARTICLE) + the material's effect fragment program,
 *                          instanced over OskDrawItem.particles; an item without particles draws nothing.
 *   OSK_SYNTH_RIBBON  (5)  engine/fx/particles.c: the trails of a strip emitter. An effect mesh as any other, but its vertices
 *                          (OskSynthVert, pos_scale 1) and indices are the item's OskDrawItem.particles->verts / idx.
 *
 * Converted water meshes (.btr water shapes, OSK_MAT_WATER) also take their parameters from the OSKQ table (the
 * world's LOD water type).
 */
#ifndef OSK_WORLD_SYNTH_MESH_H
#define OSK_WORLD_SYNTH_MESH_H

#include <string.h>

#include <osk/mesh.h>

enum { OSK_SYNTH_NONE = 0, OSK_SYNTH_TREELOD = 1, OSK_SYNTH_WATER = 2, OSK_SYNTH_GRASS = 3, OSK_SYNTH_PARTICLE = 4, OSK_SYNTH_RIBBON = 5 };

typedef struct OskSynthVert { /* OSK_VF_STATIC, 20 B */
    s16 pos[4];
    s8 nrm[4];
    u16 uv[2];
    u8 col[4];
} OskSynthVert;

typedef struct OskSynthLayout {
    u32 submesh_offset, material_offset, vertex_offset, index_offset, size;
} OskSynthLayout;

static inline u32 osk_synth_align16(u32 v) { return (v + 15u) & ~15u; }

static inline OskSynthLayout osk_synth_layout(u32 nsub, u32 nmat, u32 nvert, u32 nidx) {
    OskSynthLayout l;
    l.submesh_offset = osk_synth_align16((u32)sizeof(OskMeshHeader));
    l.material_offset = osk_synth_align16(l.submesh_offset + nsub * (u32)sizeof(OskSubmesh));
    l.vertex_offset = osk_synth_align16(l.material_offset + nmat * (u32)sizeof(OskMaterial));
    l.index_offset = osk_synth_align16(l.vertex_offset + nvert * (u32)sizeof(OskSynthVert));
    l.size = osk_synth_align16(l.index_offset + nidx * 2u);
    return l;
}

/* Fills the header for a payload laid out by osk_synth_layout. Bounds/scale/bias are set by the caller. */
static inline void osk_synth_header(OskMeshHeader *h, const OskSynthLayout *l, u32 kind, u32 nsub, u32 nmat, u32 nvert,
                                    u32 nidx) {
    memset(h, 0, sizeof *h);
    h->magic = OSK_MESH_MAGIC;
    h->version = OSK_MESH_VERSION;
    h->vertex_format = OSK_VF_STATIC;
    h->vertex_count = nvert;
    h->index_count = nidx;
    h->submesh_count = (u16)nsub;
    h->material_count = (u16)nmat;
    h->vertex_stride = 20;
    h->submesh_offset = l->submesh_offset;
    h->material_offset = l->material_offset;
    h->vertex_offset = l->vertex_offset;
    h->index_offset = l->index_offset;
    h->reserved[1] = kind;
}

static inline u32 osk_synth_kind(const OskMeshHeader *h) {
    /* reserved[1] = material animation table (v1.6) or the attached actor LOD table (T-ACTORLOD) */
    return (h->flags & (OSK_MESH_F_MATANIM | OSK_MESH_F_ACTORLOD)) ? 0u : h->reserved[1];
}

static inline u16 osk_f32_to_f16(f32 f) {
    u32 x;
    memcpy(&x, &f, 4);
    u32 sign = (x >> 16) & 0x8000u;
    s32 e = (s32)((x >> 23) & 0xFF) - 127 + 15;
    u32 m = x & 0x7FFFFFu;
    if (e <= 0) {
        if (e < -10) return (u16)sign;
        m |= 0x800000u;
        return (u16)(sign | (m >> (u32)(14 - e)));
    }
    if (e >= 31) return (u16)(sign | 0x7C00u);
    u32 r = sign | ((u32)e << 10) | (m >> 13);
    if (m & 0x1000u) r++; /* round half up */
    return (u16)r;
}

static inline s16 osk_synth_q16(f32 v, f32 bias, f32 inv_scale) {
    f32 q = (v - bias) * inv_scale;
    if (!(q == q)) q = 0.f; /* (a damaged mesh) */
    if (q > 32767.f) q = 32767.f;
    if (q < -32767.f) q = -32767.f;
    return (s16)(q < 0 ? q - 0.5f : q + 0.5f);
}

#endif
