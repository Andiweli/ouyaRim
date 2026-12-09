/* OSKY sky cloud-layer geometry v1 (T-SKY, 2026-12-09). CONTRACT FILE (additive: no existing payload changes).
 *
 * Purpose: Skyrim draws a weather's cloud layers on meshes/sky/clouds.nif, 29 BSSkyShaderProperty shapes (sky object
 * type 3) named "01_CDUpper_04", "02_CDUpper_04_E", ... "15_CDFog". WTHR cloud layer i (00TX..L0TX texture, PNAM colour,
 * JNAM alpha, QNAM/RNAM speed: osk/env.h OskEnvCloud.layer) is drawn on the i-th cloud shape in scene-graph order.
 * Evidence (Skyrim.esm, every weather): layers that always share one texture are exactly the shape groups
 * {0,1,2} = 01_CDUpper_04 + 02_*_E/W, {3,4,5} = 03_CDUpper_01 + 04_*_E/W, {6,7} = 05/06_CDUpper_02,
 * {8..11} = 07/08_CDDome_Horizon + 09_CDTop, {15,19,20} / {16,21,22} / {17,23,24} / {18,25,26} = 12_CDHorizon_k +
 * 13_CDHorizon_k_E/W, and 12_CDHorizon_k samples v quarter k of skyrimcloudshorizon01 (rows of strips); layer 28 is
 * the 15_CDFog band at the horizon, enabled in most weathers.
 * The shapes are dome pieces: u runs around the horizon (tiles), v runs up from it. Their vertex alpha fades the
 * piece edges (vertex rgb is a constant 1,0,0).
 *
 * File: an ordinary OSKP pak (pak.h), normally `sky.osk` in the data root (optional), holding ONE entry:
 *   key = osk_path_key(OSK_SKY_KEY_PATH), type = OSK_ASSET_RAW
 * Payload (little-endian, offsets from the payload start, every table 16-byte aligned):
 *   OskSkyHeader (64 B)
 *   OskSkyLayer[layer_count] @ layer_offset, index = Skyrim cloud layer (draw order)
 *   vertices @ vertex_offset, vertex_count * 20 B, OSK_VF_STATIC layout (osk/mesh.h):
 *       s16 pos[4]  shape position * pos_scale^-1 (object space of clouds.nif, eye at the origin, w = 0)
 *       s8  nrm[4]  0
 *       f16 uv[2]   the shape's texcoords (may exceed [0,1]: textures wrap in u and v, clamp mode 3)
 *       u8  col[4]  255, 255, 255, vertex alpha
 *   u16 indices @ index_offset, triangle lists, relative to the layer's vertex_first
 *
 * Built offline by `osk-sky --data <Skyrim/Data> [--outdir DIR]` (tools/oskc/main_sky.cpp; Meshes BSA read-only).
 * Triangles whose three vertices all have alpha 0 are dropped (they cannot change a blended pixel).
 *
 * Runtime rule (engine/gfx/vita/gfx_sky.c): the sky is camera-centred and infinitely far: clip = viewProj * (pos, 0),
 * z = w. Every frame each enabled layer of the blended weather state (OskEnvState.clouds, sorted back to layer order)
 * is one alpha-blended draw (SRC_ALPHA, INV_SRC_ALPHA, depth test LESS_EQUAL on the far plane, no depth write) after
 * the sky dome:
 *   rgb = texture.rgb * cloud colour (PNAM, time-of-day blended) * sky brightness, then the colour grade
 *   a   = texture.a * vertex alpha * layer alpha (JNAM, time-of-day blended, * weather transition weight)
 *   uv  = mesh uv * uv_scale + uv_offset + layer scroll (QNAM/RNAM speed integrated over time)
 * Without the pak the renderer keeps its built-in fallback (two layers projected on a plane inside the dome pass).
 */
#ifndef OSK_SKY_H
#define OSK_SKY_H

#include <osk/types.h>

#define OSK_SKY_KEY_PATH "sky/clouds.bin"
#define OSK_SKY_MAGIC OSK_FOURCC('O', 'S', 'K', 'Y')
#define OSK_SKY_VERSION 1u
#define OSK_SKY_MAX_LAYERS 32u
#define OSK_SKY_VERTEX_STRIDE 20u

typedef struct OskSkyHeader {
    u32 magic;            /* OSK_SKY_MAGIC */
    u16 version;          /* OSK_SKY_VERSION */
    u16 header_size;      /* sizeof(OskSkyHeader) */
    u32 total_size;       /* payload bytes */
    u32 layer_count;      /* <= OSK_SKY_MAX_LAYERS */
    u32 layer_offset;
    u32 vertex_count;
    u32 vertex_offset;
    u32 index_count;
    u32 index_offset;
    f32 pos_scale;        /* object-space position = s16 pos * pos_scale */
    u64 source_key;       /* osk_path_key("meshes/sky/clouds.nif") */
    u32 reserved[4];
} OskSkyHeader;

enum { OSK_SKY_LAYER_VERTEX_ALPHA = 1u << 0 }; /* vertex alpha varies (else every vertex 255) */

typedef struct OskSkyLayer {
    char name[32];        /* NIF shape name, e.g. "07_CDDome_Horizon" */
    u32 vertex_first, vertex_count;
    u32 index_first, index_count;   /* index_count == 0: nothing drawable */
    f32 uv_offset[2], uv_scale[2];  /* BSSkyShaderProperty */
    f32 solid_angle;      /* steradians covered above the horizon (z > 0), for cost estimates */
    f32 alpha_solid_angle;/* the same weighted by interpolated vertex alpha */
    u32 flags;            /* OSK_SKY_LAYER_* */
    u32 reserved;
} OskSkyLayer;

OSK_STATIC_ASSERT(sizeof(OskSkyHeader) == 64, "OskSkyHeader size");
OSK_STATIC_ASSERT(sizeof(OskSkyLayer) == 80, "OskSkyLayer size");

/* Validates a payload; returns 0 on success, < 0 on the first failed check. */
static inline int osk_sky_validate(const void *payload, u32 size) {
    const OskSkyHeader *h = (const OskSkyHeader *)payload;
    if (!payload || size < sizeof *h || h->magic != OSK_SKY_MAGIC || h->version != OSK_SKY_VERSION) return -1;
    if (h->header_size != sizeof *h || h->total_size > size || h->layer_count > OSK_SKY_MAX_LAYERS) return -2;
    if ((h->layer_offset | h->vertex_offset | h->index_offset) & 3u) return -3;
    if ((u64)h->layer_offset + (u64)h->layer_count * sizeof(OskSkyLayer) > h->total_size) return -4;
    if ((u64)h->vertex_offset + (u64)h->vertex_count * OSK_SKY_VERTEX_STRIDE > h->total_size) return -5;
    if ((u64)h->index_offset + (u64)h->index_count * 2u > h->total_size) return -6;
    const OskSkyLayer *l = (const OskSkyLayer *)((const u8 *)payload + h->layer_offset);
    const u16 *idx = (const u16 *)((const u8 *)payload + h->index_offset);
    for (u32 i = 0; i < h->layer_count; i++) {
        if ((u64)l[i].vertex_first + l[i].vertex_count > h->vertex_count) return -7;
        if ((u64)l[i].index_first + l[i].index_count > h->index_count || l[i].index_count % 3u) return -8;
        for (u32 k = 0; k < l[i].index_count; k++)
            if (idx[l[i].index_first + k] >= l[i].vertex_count) return -9;
    }
    return 0;
}

#endif
