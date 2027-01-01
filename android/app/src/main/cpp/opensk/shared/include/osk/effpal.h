/* OSFP effect palette fits v1 (T-EFFECT2, 2026-12-10). CONTRACT FILE (additive: no existing payload changes).
 *
 * Purpose: a greyscale-to-palette effect (OSK_MAT_PALETTE_COLOR) takes its colour from a palette texture at
 * (texture green g, row v = vertex colour x base colour): a dependent read per pixel of the most overdrawn surfaces
 * (waterfall mist, rapids, smoke). Many of the palettes are smooth: their colour is bilinear in (g, v) to a few percent.
 * This side table holds that fit, so the colour can be computed per vertex (engine/shaders/inc_effect2_vert.cg).
 *
 * File: an ordinary OSKP pak (pak.h), normally `effpal.osk` in the data root (optional), holding ONE entry:
 *   key = osk_path_key(OSK_EFFPAL_KEY_PATH), type = OSK_ASSET_RAW
 * Payload (little-endian): OskEffPalHeader (16 B), OskEffPal[count] sorted by palette_key ascending (binary search).
 * Only palettes whose fit is good enough (osk-effpal --rms / --max) are listed; every other one keeps its texture.
 * The table also lists the plants' diffuse textures (textures/landscape/{trees,plants,grass}, textures/plants): all four
 * corners = the texture's mean colour weighted by alpha and brightness, the subsurface colour of the foliage soft light.
 * And per material of a body with soft, rim or back light (BSLightingShader 0x800, 0x1000, 0x2000: furs, a dragon's wings, ice):
 * key = osk_edge_key(diffuse) and osk_edge_key(normal map), corner 0 = the mean colour of its subsurface map (texture slot 2),
 * corner 1 = of its back light map (slot 7), 0 without; corners 2, 3 = 0.
 *
 * Built offline by `osk-effpal` (tools/oskc/main_effpal.cpp), which opens the BSAs read-only. */
#ifndef OSK_EFFPAL_H
#define OSK_EFFPAL_H

#include <osk/types.h>
#include <osk/le_begin.h>

#define OSK_EFFPAL_KEY_PATH "fx/effpal.bin"
#define OSK_EFFPAL_MAGIC OSK_FOURCC('O', 'S', 'F', 'P')
#define OSK_EFFPAL_VERSION 1u

typedef struct OskEffPalHeader {
    u32 magic;   /* OSK_EFFPAL_MAGIC */
    u16 version; /* OSK_EFFPAL_VERSION */
    u16 flags;   /* 0 */
    u32 count;
    u32 reserved;
} OskEffPalHeader; /* 16 B */
OSK_STATIC_ASSERT(sizeof(OskEffPalHeader) == 16, "OskEffPalHeader size");

typedef struct OskEffPal {
    u64 palette_key;    /* osk_path_key(palette texture) = OskMaterial.env_mask_key of the effect */
    u8 corner[4][3];    /* rgb at (g, v) = (0,0) (0,1) (1,0) (1,1), display space */
    u16 rms, max_err;   /* of the fit, 1/65535, for tools */
} OskEffPal;            /* 24 B */
OSK_STATIC_ASSERT(sizeof(OskEffPal) == 24, "OskEffPal size");

#include <osk/le_end.h>

static inline u64 osk_edge_key(u64 texture_key) { return texture_key ? texture_key ^ 0x65646765206c6967ull : 0; }

#endif
