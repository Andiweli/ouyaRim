/* OSKM: the map's places. CONTRACT FILE. Written by `osk-map` (tools/oskc/main_map.cpp) as map.osk in the data folder: a
 * plain file, little endian: OskMapHeader, OskMapMarker[marker_count], u32[child_count] (worlds shown on the same map in
 * the same coordinates, e.g. WhiterunWorld in Tamriel), f32[marker_count] (REFR XRDS: how near one must come to discover
 * it, 0 = OSK_MAP_REVEAL; files of before 1.2.1 end before this). */
#ifndef OSK_MAP_H
#define OSK_MAP_H

#include "types.h"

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

#endif
