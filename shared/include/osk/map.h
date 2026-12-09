/* OSKM world map v1 (T-GLITCH3). CONTRACT FILE. Written by `osk-map` (tools/oskc/main_map.cpp) as map.osk in the pak
 * folder; a plain file like menus.osk / hud.osk (not a pak). Loaded by the Vita app the first time the map opens.
 *
 * Layout (little endian):
 *   OskMapHeader (72 B)
 *   OskMapMarker[marker_count] @ marker_off, sorted by ref (binary search)
 *   u32[child_count] @ child_off: child worlds drawn on this map (same coordinates, e.g. WhiterunWorld in Tamriel)
 *   image @ image_off (128-byte aligned): one level, `format` (OSK_TEX_UBC1) in `layout` (OSK_TEX_LAYOUT_SWIZZLED),
 *   width x height texels, row 0 = north. Texel (u, v) in 0..1 covers world
 *     x = origin[0] + u * width * units_per_texel,  y = origin[1] - v * height * units_per_texel
 *   (origin = the north-west corner). The art is the world's LOD16 terrain texture, hill-shaded from its LOD normal
 *   map and graded towards the game's map look; texels outside the world are dark.
 *   Player arrow: `arrow_frames` frames of arrow_size x arrow_size texels in a row starting at texel (arrow_x,
 *   arrow_y) (outside `usable`), frame i points at heading i * 2pi / arrow_frames (0 = north, clockwise). BC1
 *   punch-through alpha: transparent texels have alpha 0.
 *   Solid fill: an 8x8 opaque white square right after the last arrow frame (texel arrow_x + arrow_frames *
 *   arrow_size, arrow_y); the map screen draws its tinted panels with it (one image, quads in order).
 */
#ifndef OSK_MAP_H
#define OSK_MAP_H

#include "types.h"

#define OSK_MAP_MAGIC OSK_FOURCC('O', 'S', 'K', 'M')
#define OSK_MAP_VERSION 1

typedef struct OskMapHeader {
    u32 magic;            /* OSK_MAP_MAGIC */
    u16 version;          /* OSK_MAP_VERSION */
    u16 header_size;      /* sizeof(OskMapHeader) */
    u32 world;            /* WRLD form id the map shows */
    u16 width, height;    /* image texels (powers of two) */
    u8 format;            /* OskTexFormat (OSK_TEX_UBC1) */
    u8 layout;            /* OskTexLayout (OSK_TEX_LAYOUT_SWIZZLED) */
    u16 marker_count;
    f32 origin[2];        /* world x, y of the image's north-west corner */
    f32 units_per_texel;
    f32 usable[4];        /* world rect the player may pan over: x0, y0 (south-west), x1, y1 (north-east) */
    u32 marker_off;
    u32 image_off;
    u32 image_size;
    u16 arrow_x, arrow_y; /* first arrow frame, texels */
    u8 arrow_size, arrow_frames;
    u16 child_count;
    u32 child_off;
} OskMapHeader;
OSK_STATIC_ASSERT(sizeof(OskMapHeader) == 72, "OskMapHeader size");

/* Map marker reference (REFR with XMRK): its TNAM type selects the HUD art "marker_loc_<type>". */
typedef struct OskMapMarker {
    u32 ref;   /* REFR form id */
    u8 type;   /* TNAM marker type */
    u8 flags;  /* FNAM: bit 0 visible, bit 1 can travel to, bit 2 show all hidden */
    u16 pad;
} OskMapMarker;
OSK_STATIC_ASSERT(sizeof(OskMapMarker) == 8, "OskMapMarker size");

#endif
