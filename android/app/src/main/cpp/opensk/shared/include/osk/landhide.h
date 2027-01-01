/* OSLH "hidden land quadrants" sidecar v1. Optional pak `landhide.osk`, one entry:
 *   key = osk_synth_key(OSK_ASSET_RAW, OSK_LANDHIDE_MAGIC, 0, 0), type OSK_ASSET_RAW
 * Payload: OskLandHideHeader, then OskLandHideEntry[count] sorted by (world, gy, gx).
 * CELL XCLC flags bits 0..3 = "force hide land" of quadrant 0..3 (OskTerrainHeader.quad order: SW, SE, NW, NE). The
 * game does not draw that quadrant's landscape: the walled cities (Whiterun, Windhelm, Markarth) have their ground as
 * meshes. Terrain payloads are shared with the parent world, so the flags cannot live there; they are per world.
 * Built by `osk-world --land-hide OUT`. */
#ifndef OSK_LANDHIDE_H
#define OSK_LANDHIDE_H

#include "types.h"
#include <osk/le_begin.h>

#define OSK_LANDHIDE_MAGIC OSK_FOURCC('O', 'S', 'L', 'H')
#define OSK_LANDHIDE_VERSION 1

typedef struct OskLandHideHeader {
    u32 magic;
    u16 version;
    u16 entry_size;
    u32 count;
    u32 reserved;
} OskLandHideHeader;
OSK_STATIC_ASSERT(sizeof(OskLandHideHeader) == 16, "OskLandHideHeader size");

typedef struct OskLandHideEntry {
    u32 world_form_id;
    s16 grid_x, grid_y;
    u32 quads; /* bit q: quadrant q is not drawn */
} OskLandHideEntry;
OSK_STATIC_ASSERT(sizeof(OskLandHideEntry) == 12, "OskLandHideEntry size");

#include <osk/le_end.h>

#endif
