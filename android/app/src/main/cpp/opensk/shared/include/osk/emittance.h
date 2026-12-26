/* OSKE external-emittance table v1 (2026-12-09). CONTRACT FILE (additive: no existing payload changes).
 *
 * Purpose: Skyrim's "External Emittance" (SLSF1 bit 29 on BSEffectShaderProperty / BSLightingShaderProperty) takes
 * the emissive colour of a placed reference from OUTSIDE the mesh: the REFR's XEMI field names a LIGH (constant
 * colour) or a REGN, whose weather's Effect Lighting colour follows the time of day. The city LOD window strips
 * (WRLODWindowGlow01 = "WhiterunLODlights", XEMI -> FXLightRegionInvertWindowWhiterun -> FXWthrInvertWindowsWhiterun:
 * 124,70,16 at sunrise, black by day, 243,118,54 at sunset, 242,176,55 at night; its Sunlight row is a white that is
 * not used) are invisible by day and glow warm yellow at night; interior window
 * glows follow the exterior daylight the other way round. Without this table those meshes draw at their stored
 * emissive colour all day (the "white dashes above Whiterun" glitch).
 *
 * File: an ordinary OSKP pak (pak.h), normally `emittance.osk` in the data root (optional), holding ONE entry:
 *   key = osk_path_key(OSK_EMIT_KEY_PATH), type = OSK_ASSET_RAW
 * Payload (little-endian, offsets from the payload start):
 *   OskEmitHeader (32 B)
 *   OskEmitCurve[curve_count] @ curve_offset (one per distinct XEMI target)
 *   OskEmitRef[ref_count]     @ ref_offset, sorted by ref_form_id ascending (binary search)
 *
 * Built offline by `osk-emittance --data <Skyrim/Data>` (tools/oskc/main_emittance.cpp), which opens the ESMs
 * read-only. Form ids are load-order resolved (same space as OskCellRef.form_id).
 *
 * Runtime rule (engine/world/world_emit.c): every frame the curve colours are blended with the climate's
 * time-of-day weights (env OskEnvState.tod_weight / osk_env_tod_weights) and the draws of a listed ref carry the
 * colour as OskDrawItem.tint; the renderer multiplies the material's emissive / effect base colour (EMIT rgb) by it.
 * The mesh's External_Emittance flag is not stored in mesh paks: the tint applies to every submesh of a listed ref
 * (non-emissive submeshes have EMIT = 0, so only glow and effect shapes change).
 */
#ifndef OSK_EMITTANCE_H
#define OSK_EMITTANCE_H

#include <osk/types.h>

#define OSK_EMIT_KEY_PATH "env/emittance.bin"
#define OSK_EMIT_MAGIC OSK_FOURCC('O', 'S', 'K', 'E')
#define OSK_EMIT_VERSION 1u

/* REGION_FALLBACK: a REGN without a weather data block (ordinary exterior regions named by interior windows); the
 * original's behaviour is unverified, the converter assumes plain daylight (the FXLightRegionSunlight curve). */
enum { OSK_EMIT_SRC_REGION = 0, OSK_EMIT_SRC_LIGHT = 1, OSK_EMIT_SRC_REGION_FALLBACK = 2 };

typedef struct OskEmitHeader {
    u32 magic;          /* OSK_EMIT_MAGIC */
    u16 version;        /* OSK_EMIT_VERSION */
    u16 flags;          /* 0 */
    u32 curve_count;
    u32 curve_offset;
    u32 ref_count;
    u32 ref_offset;
    u32 light_count;    /* placed LIGHs (were reserved[0..1], 0 in older files): the REFR's XEMI colour multiplies the */
    u32 light_offset;   /* light itself. OskEmitRef[light_count], sorted by ref_form_id; at noon the street fires of Whiterun are
                           250,197,118 x fade 3 x (83,60,34)/255 in Skyrim's own shader constants */
} OskEmitHeader;        /* 32 B */
OSK_STATIC_ASSERT(sizeof(OskEmitHeader) == 32, "OskEmitHeader size");

typedef struct OskEmitCurve {
    u32 source_form_id; /* the XEMI target (REGN or LIGH) */
    u8 color[4][3];     /* rgb per time of day: sunrise, day, sunset, night (OSK_TOD_*); LIGH: all four equal.
                           REGN: chance-weighted mean of the Effect Lighting row (NAM0 row 9; Whiterun's windows
                           242,176,55 at night, 0 by day) over the region's RDWT list */
    u8 kind;            /* OSK_EMIT_SRC_* */
    u8 pad[3];
} OskEmitCurve;         /* 20 B */
OSK_STATIC_ASSERT(sizeof(OskEmitCurve) == 20, "OskEmitCurve size");

typedef struct OskEmitRef {
    u32 ref_form_id;    /* REFR */
    u32 curve;          /* index into the curve table */
} OskEmitRef;           /* 8 B */
OSK_STATIC_ASSERT(sizeof(OskEmitRef) == 8, "OskEmitRef size");

#endif
