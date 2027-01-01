/* OSKM: the map's places. CONTRACT FILE. Written by `osk-map` (tools/oskc/main_map.cpp) as map.osk in the data folder: a
 * plain file, little endian: OskMapHeader, OskMapMarker[marker_count], u32[child_count] (worlds shown on the same map in
 * the same coordinates, e.g. WhiterunWorld in Tamriel), f32[marker_count] (REFR XRDS: how near one must come to discover
 * it, 0 = OSK_MAP_REVEAL; files of before 1.2.1 end before this). Since 1.5 then an OskMapTail: every map (this one first,
 * then the worlds that have one of their own: Solstheim), where each child world lies on its map, and the places of the
 * other maps: OskMapWorld[map_count], OskMapChild[child_count] (all maps' in turn), OskMapMarker[marker_count],
 * f32[marker_count] (their XRDS). */
#ifndef OSK_MAP_H
#define OSK_MAP_H

#include "types.h"
#include <osk/le_begin.h>

#define OSK_MAP_MAGIC OSK_FOURCC('O', 'S', 'K', 'M')
#define OSK_MAP_VERSION 2
#define OSK_MAP_REVEAL 1000.0f /* iMapMarkerRevealDistance */

typedef struct OskMapHeader {
    u32 magic;
    u32 version;
    u32 world; /* WRLD form id the map shows */
    u32 marker_count;
    u32 child_count;
} OskMapHeader;

/* A map marker reference (REFR with XMRK). */
typedef struct OskMapMarker {
    u32 ref;      /* REFR form id */
    u32 location; /* LCTN it belongs to, 0 = none: how saves named places before version 2 */
    u32 world;    /* WRLD form id */
    f32 pos[3];
    f32 arrive[3], heading; /* where a fast traveller is put */
    u8 type;  /* TNAM: the icon */
    u8 flags; /* FNAM: bit 0 visible, bit 1 can travel to, bit 2 show all hidden */
    char name[46];
} OskMapMarker;
OSK_STATIC_ASSERT(sizeof(OskMapMarker) == 88, "OskMapMarker size");

#define OSK_MAP_TAIL_MAGIC OSK_FOURCC('O', 'S', 'M', '3')
typedef struct OskMapTail {
    u32 magic, map_count, child_count, marker_count;
} OskMapTail;

/* A worldspace with a map of its own (WRLD MNAM). */
typedef struct OskMapWorld {
    u32 world;
    u32 child_count;
    f32 bounds[4]; /* where the camera may be: west, south, east, north */
    f32 height[2]; /* ... and how high: lowest, highest */
    f32 pitch;     /* degrees below the horizon at first */
} OskMapWorld;

/* A world shown on its parent's map (WNAM, PNAM bit 2): p * scale + offset is where p lies there (WRLD ONAM, about the
 * world's middle: TESV.exe 0x4f0ac0). scale 0: not on the map at all (0x4f0300: Sovngarde, Apocrypha). */
typedef struct OskMapChild {
    u32 world;
    f32 scale, offset[3];
} OskMapChild;

#include <osk/le_end.h>

#endif
