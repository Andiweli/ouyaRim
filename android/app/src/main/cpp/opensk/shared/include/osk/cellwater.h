/* OSCW "cell water" sidecar v3. Optional pak `cellwater.osk`, one entry:
 *   key = osk_synth_key(OSK_ASSET_RAW, OSK_CELLWATER_MAGIC, 0, 0), type OSK_ASSET_RAW
 * Payload: OskCellWaterHeader, then OskCellWaterEntry[count] sorted by (world, gy, gx): every exterior cell that shows
 * water, with its height and WATR type (OskCellHeader.water_height / water_form_id).
 * Distant cells are drawn as terrain alone, without their cell payload, and that terrain hides the LOD block holding the
 * distant water: without this table the sea bed shows between the near cells and the LOD (Windhelm).
 * After them OskWaterPatch[patch_count] sorted by (world, cell): the level water that is placed as an object (ACTI WNAM: the
 * ponds and creeks of the wilds, all water of the interiors), once for every cell it reaches into. What the player swims in.
 * That of a ref which is disabled is in the table too: `ref` tells, a quest may let it in later or lift it (Irkngthand).
 * An interior cell's own water (CELL DATA 0x02, XCLW) is no water: every one there is says 0.0, with floors far below.
 * Built by `osk-world --cell-water OUT --paks worlds.osk,world_tamriel.osk,interiors.osk --variants mesh_variants.txt
 * --mesh-pak meshes.osk`. */
#ifndef OSK_CELLWATER_H
#define OSK_CELLWATER_H

#include "types.h"
#include <osk/le_begin.h>

#define OSK_CELLWATER_MAGIC OSK_FOURCC('O', 'S', 'C', 'W')
#define OSK_CELLWATER_VERSION 3

typedef struct OskCellWaterHeader {
    u32 magic;
    u16 version;
    u16 entry_size;
    u32 count;
    u32 patch_count;
} OskCellWaterHeader;
OSK_STATIC_ASSERT(sizeof(OskCellWaterHeader) == 16, "OskCellWaterHeader size");

typedef struct OskCellWaterEntry {
    u32 world_form_id;
    s16 grid_x, grid_y;
    f32 height;
    u32 water_form_id; /* 0 = the world's default type */
} OskCellWaterEntry;
OSK_STATIC_ASSERT(sizeof(OskCellWaterEntry) == 16, "OskCellWaterEntry size");

typedef struct OskWaterPatch {
    u32 world_form_id; /* 0: an interior */
    u32 cell;          /* osk_cellwater_grid, or the interior's CELL form id */
    f32 pos[3];        /* centre of the surface */
    f32 axis[2];       /* its own x axis (unit) */
    f32 half[2];       /* half its size along that and across */
    u32 water_form_id;
    u32 ref; /* the REFR it is; from here on v3 */
    f32 rise; /* surface over the ref's own position */
} OskWaterPatch;
OSK_STATIC_ASSERT(sizeof(OskWaterPatch) == 48, "OskWaterPatch size");
#define OSK_CELLWATER_PATCH_V2 40

static inline u32 osk_cellwater_grid(s32 gx, s32 gy) { return ((u32)(u16)(s16)gy << 16) | (u32)(u16)(s16)gx; }

#include <osk/le_end.h>

#endif
