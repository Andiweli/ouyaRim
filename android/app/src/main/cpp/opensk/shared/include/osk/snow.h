/* OSKN projected-snow table v1 (T-SNOW, 2026-12-10). CONTRACT FILE (additive: no existing payload changes).
 *
 * Purpose: a Skyrim STAT's DNAM field (max angle + MATO form) puts a "directional material" on the object: snow on
 * the upward faces of rocks, walls and roofs. The mesh and cell paks do not carry it; this side table does, keyed by
 * the STAT, so no pak has to be rebuilt.
 *
 * File: an ordinary OSKP pak (pak.h), normally `snow.osk` in the data root (optional), holding ONE entry:
 *   key = osk_path_key(OSK_SNOW_KEY_PATH), type = OSK_ASSET_RAW
 * Payload (little-endian, offsets from the payload start):
 *   OskSnowHeader (32 B)
 *   OskSnowParam[param_count] @ param_offset (one per distinct angle + MATO pair, at most OSK_SNOW_MAX_PARAMS)
 *   OskSnowStat[stat_count]   @ stat_offset, sorted by base_form_id ascending (binary search)
 *
 * Built offline by `osk-snow --data <Skyrim/Data>` (tools/oskc/main_snow.cpp), which opens the ESMs read-only.
 * Form ids are load-order resolved (same space as OskCellRef.base_form_id).
 *
 * Runtime rule: at every vertex, with n = the unit world-space normal and va = the vertex colour alpha,
 *   w = saturate(ramp_scale * n.z * va + ramp_bias)
 * and the snow colour replaces w of the surface colour (before light, vertex colour and fog). The original compares
 *   n.z * va - cos(max angle) with falloff_scale * noise(uv)    per pixel (hard edge);
 * the ramp is the fraction of that noise texture's texels which the left side exceeds (its 2nd..98th percentile).
 */
#ifndef OSK_SNOW_H
#define OSK_SNOW_H

#include <osk/types.h>

#define OSK_SNOW_KEY_PATH "env/snow.bin"
#define OSK_SNOW_MAGIC OSK_FOURCC('O', 'S', 'K', 'N')
#define OSK_SNOW_VERSION 1u
#define OSK_SNOW_MAX_PARAMS 255u /* a draw carries param index + 1 in a byte, 0 = no snow */

/* TWO_PASS: the MATO is not a single-pass one (its colour is drawn from a model's textures in a second pass); the
 * converter only includes those whose texture is plain snow and stores that texture's mean colour. */
/* GLOW: the lichen on the rocks of Falmer caves: no colour of the surface but OSK_SNOW_GLOW_TEX by the rock's own texture
 * coordinates, on the triangles with a vertex that faces the way it is thrown within the angle (TESV.exe 0xb262b0). */
enum { OSK_SNOWF_TWO_PASS = 1u << 0, OSK_SNOWF_GLOW = 1u << 1 };
#define OSK_SNOW_GLOW_TEX "textures/clutter/falmerglow01.dds|glows|2.5 200" /* (its 10, a quarter of it: lichen_f; [ESTIMATED] 200: the original shows 3 to 5 % of the rock lit, only the cores) */

typedef struct OskSnowHeader {
    u32 magic;          /* OSK_SNOW_MAGIC */
    u16 version;        /* OSK_SNOW_VERSION */
    u16 flags;          /* 0 */
    u32 param_count;
    u32 param_offset;
    u32 stat_count;
    u32 stat_offset;
    u32 reserved[2];
} OskSnowHeader;        /* 32 B */
OSK_STATIC_ASSERT(sizeof(OskSnowHeader) == 32, "OskSnowHeader size");

typedef struct OskSnowParam {
    f32 ramp_scale, ramp_bias;
    u8 color[3];        /* snow albedo, 0..255, display space as the diffuse textures */
    u8 flags;           /* OSK_SNOWF_* */
    u32 mato_form_id;   /* source, for tools */
} OskSnowParam;         /* 16 B */
OSK_STATIC_ASSERT(sizeof(OskSnowParam) == 16, "OskSnowParam size");

typedef struct OskSnowStat {
    u32 base_form_id;   /* STAT */
    u32 param;          /* index into the param table */
} OskSnowStat;          /* 8 B */
OSK_STATIC_ASSERT(sizeof(OskSnowStat) == 8, "OskSnowStat size");

#endif
