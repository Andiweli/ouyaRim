/* OSCW "cell water" sidecar v1. Optional pak `cellwater.osk`, one entry:
 *   key = osk_synth_key(OSK_ASSET_RAW, OSK_CELLWATER_MAGIC, 0, 0), type OSK_ASSET_RAW
 * Payload: OskCellWaterHeader, then OskCellWaterEntry[count] sorted by (world, gy, gx): every exterior cell that shows
 * water, with its height and WATR type (OskCellHeader.water_height / water_form_id).
 * Distant cells are drawn as terrain alone, without their cell payload, and that terrain hides the LOD block holding the
 * distant water: without this table the sea bed shows between the near cells and the LOD (Windhelm).
 * Built by `osk-world --cell-water OUT --paks worlds.osk,world_tamriel.osk`. */
#ifndef OSK_CELLWATER_H
#define OSK_CELLWATER_H

#include "types.h"

#define OSK_CELLWATER_MAGIC OSK_FOURCC('O', 'S', 'C', 'W')
#define OSK_CELLWATER_VERSION 1

typedef struct OskCellWaterHeader {
    u32 magic;
    u16 version;
    u16 entry_size;
    u32 count;
    u32 reserved;
} OskCellWaterHeader;
OSK_STATIC_ASSERT(sizeof(OskCellWaterHeader) == 16, "OskCellWaterHeader size");

typedef struct OskCellWaterEntry {
    u32 world_form_id;
    s16 grid_x, grid_y;
    f32 height;
    u32 water_form_id; /* 0 = the world's default type */
} OskCellWaterEntry;
OSK_STATIC_ASSERT(sizeof(OskCellWaterEntry) == 16, "OskCellWaterEntry size");

#endif
