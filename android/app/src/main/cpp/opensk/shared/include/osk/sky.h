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
 *
 * Star dome (additive): the same payload built from the star shapes of meshes/sky/stars.nif (BSSkyShaderProperty sky
 * object type 5), in its own optional pak `stars.osk`, one entry: key = osk_path_key(OSK_SKY_STARS_KEY_PATH), type =
 * OSK_ASSET_RAW. There the layers are the shapes in scene-graph order and texture_offset (16-byte aligned) points to
 * u64[layer_count]: osk_path_key of each shape's texture (0 = none). Cloud payloads have texture_offset 0.
 * The star and moon textures are ordinary OSKT entries in any mounted pak, normally the optional `stars_tex.osk`
 * (osk-tex --list stars_textures.txt, which `osk-sky --stars` writes).
 * Runtime rule: after the dome, before the clouds, additive (SRC_ALPHA, ONE), no depth write:
 *   rgb = texture.rgb * star colour (WTHR NAM0 row OSK_WC_STARS) + sky scale, a = texture.a * vertex alpha
 * Payload and both passes are optional: without stars.osk the sky has neither stars nor moons.
 */
#ifndef OSK_SKY_H
#define OSK_SKY_H

#include <osk/types.h>

#define OSK_SKY_KEY_PATH "sky/clouds.bin"
#define OSK_SKY_MAGIC OSK_FOURCC('O', 'S', 'K', 'Y')
#define OSK_SKY_VERSION 1u
#define OSK_SKY_MAX_LAYERS 32u
#define OSK_SKY_STARS_KEY_PATH "sky/stars.bin"
#define OSK_SKY_MAX_STAR_LAYERS 8u /* the renderer draws this many at most (Skyrim: 4) */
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
    u32 texture_offset;   /* star payloads: u64 texture key per layer; 0 = none (cloud payloads) */
    u32 reserved[3];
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
    if (h->texture_offset && ((h->texture_offset & 7u) || h->texture_offset < sizeof *h ||
                              (u64)h->texture_offset + (u64)h->layer_count * 8u > h->total_size)) return -10;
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

/* ---- Weather sky models (C6, 2026-12-22; additive) ----
 * A weather's MODL is a model drawn in the sky: the auroras of the 16 "_A" weathers (meshes/sky/skyrimaurora*.nif),
 * Sovngarde's nebula, stars, eye and swirls (meshes/sky/sovngardesky.nif) and the Bloated Man's Grotto blood moon
 * (da05bloodmoon.nif). They are ordinary BSEffectShaderProperty models (additive, UV-scrolling, colour-animated:
 * OSKM with material animation, osk/mesh.h), ~600 units across, centred on the eye.
 * File: the optional pak `skyfx.osk` (scripts: osk-sky --statics, then osk-mesh on the list it writes, merged), holding
 *   key = osk_path_key(OSK_SKY_STATICS_KEY_PATH), OSK_ASSET_RAW: OskSkyStaticsHeader + OskSkyStatic[count] sorted by
 *   weather form id;
 *   the models (OSKM) under their own keys (osk_path_key("meshes/sky/....nif")) and their textures (OSKT);
 *   the textures of the precipitation records the weathers use (SPGD ICON: textures/effects/fxraindrops.dds ...).
 * Visibility (MEASURED in Skyrim LE, SkyrimClear_A at the Throat of the World): a model whose weather has DATA flag 0x10
 * is always drawn (Sovngarde at noon); any other only at night: none at 19:00 and 19:30, full at 20:00 .. 04:30,
 * none at 05:00 (fade_* below; Skyrim.esm's GMST fAuroraFadeInStart 19.0 does not match what shows). Drawn after the stars, before the clouds, camera-centred on
 * the far plane, without fog, untinted (the WTHR "sky statics" colour row belongs to the TNAM distant cloud statics). */
#define OSK_SKY_STATICS_KEY_PATH "sky/statics.bin"
#define OSK_SKY_STATICS_MAGIC OSK_FOURCC('O', 'S', 'K', 'W')
#define OSK_SKY_STATICS_VERSION 1u

enum { OSK_SKY_STATIC_ALWAYS = 1u << 0 }; /* WTHR DATA flags 0x10 */

typedef struct OskSkyStaticsHeader {
    u32 magic;            /* OSK_SKY_STATICS_MAGIC */
    u16 version;          /* OSK_SKY_STATICS_VERSION */
    u16 count;            /* OskSkyStatic entries after the header */
    f32 fade_in_start;    /* game hour the night models start to appear */
    f32 fade_in_end;      /* fully there */
    f32 fade_out_start;   /* game hour they start to leave */
    f32 fade_out_end;     /* gone */
    u32 reserved[2];
} OskSkyStaticsHeader;    /* 32 B */

typedef struct OskSkyStatic {
    u32 weather;          /* WTHR form id */
    u32 flags;            /* OSK_SKY_STATIC_* */
    u64 model;            /* osk_path_key("meshes/sky/...nif") */
} OskSkyStatic;           /* 16 B */

OSK_STATIC_ASSERT(sizeof(OskSkyStaticsHeader) == 32, "OskSkyStaticsHeader size");
OSK_STATIC_ASSERT(sizeof(OskSkyStatic) == 16, "OskSkyStatic size");

/* 0 when the payload is a valid table. */
static inline int osk_sky_statics_validate(const void *payload, u32 size) {
    const OskSkyStaticsHeader *h = (const OskSkyStaticsHeader *)payload;
    if (!payload || size < sizeof *h || h->magic != OSK_SKY_STATICS_MAGIC || h->version != OSK_SKY_STATICS_VERSION) return -1;
    if ((u64)sizeof *h + (u64)h->count * sizeof(OskSkyStatic) > size) return -2;
    return 0;
}

/* The entry of a weather, NULL when it has no model. */
static inline const OskSkyStatic *osk_sky_static_find(const void *payload, u32 weather) {
    const OskSkyStaticsHeader *h = (const OskSkyStaticsHeader *)payload;
    const OskSkyStatic *e = (const OskSkyStatic *)(h + 1);
    u32 lo = 0, hi = h->count;
    while (lo < hi) {
        const u32 mid = (lo + hi) / 2u;
        if (e[mid].weather < weather) lo = mid + 1u;
        else hi = mid;
    }
    return lo < h->count && e[lo].weather == weather ? &e[lo] : (const OskSkyStatic *)0;
}

/* How much of a night model shows at `hour` (0..24): 0 by day, 1 at night, linear ramps in between. */
static inline f32 osk_sky_static_night(const OskSkyStaticsHeader *h, f32 hour) {
    const f32 in0 = h->fade_in_start, in1 = h->fade_in_end, out0 = h->fade_out_start, out1 = h->fade_out_end;
    if (hour >= in1 || hour <= out0) return 1.0f;               /* evening after the fade in, or the small hours */
    if (hour > in0) return in1 > in0 ? (hour - in0) / (in1 - in0) : 1.0f;
    if (hour < out1) return out1 > out0 ? (out1 - hour) / (out1 - out0) : 0.0f;
    return 0.0f;
}

/* Moon phase texture. moon: 0 = Masser, 1 = Secunda; phase 0..7 (OskEnvState.moon_phase): 0 full, waning to 4 new,
 * waxing. The file names are Skyrim's; which phase day 0 has is an assumption. */
static inline const char *osk_sky_moon_texture(u32 moon, u32 phase) {
    static const char *const k[2][8] = {
        {"textures/sky/masser_full.dds", "textures/sky/masser_three_wan.dds", "textures/sky/masser_half_wan.dds",
         "textures/sky/masser_one_wan.dds", "textures/sky/masser_new.dds", "textures/sky/masser_one_wax.dds",
         "textures/sky/masser_half_wax.dds", "textures/sky/masser_three_wax.dds"},
        {"textures/sky/secunda_full.dds", "textures/sky/secunda_three_wan.dds", "textures/sky/secunda_half_wan.dds",
         "textures/sky/secunda_one_wan.dds", "textures/sky/secunda_new.dds", "textures/sky/secunda_one_wax.dds",
         "textures/sky/secunda_half_wax.dds", "textures/sky/secunda_three_wax.dds"}};
    return k[moon & 1u][phase & 7u];
}

/* Texture keys of a validated payload's layers, NULL when it has none. The payload must be 8-byte aligned. */
static inline const u64 *osk_sky_texture_keys(const void *payload) {
    const OskSkyHeader *h = (const OskSkyHeader *)payload;
    return h->texture_offset ? (const u64 *)((const u8 *)payload + h->texture_offset) : (const u64 *)0;
}

#endif
