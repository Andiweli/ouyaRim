/* OSLF "light values" sidecar v1. Optional pak `lights.osk`, one entry:
 *   key = osk_synth_key(OSK_ASSET_RAW, OSK_LIGHTFIX_MAGIC, 0, 0), type OSK_ASSET_RAW
 * Payload: OskLightFixHeader, then OskLightFixEntry[count] sorted by form_id: every placed light whose REFR changes the
 * radius or the brightness of its base LIGH, with the values it ends up with. The REFR fields are offsets (XRDS on
 * the base radius, XLIG fade on the base fade); cell paks made before 2026-12-10 stored XRDS as the radius itself,
 * ignored negative ones and left the fade offset out of OskCellLight. Newer cell paks hold the same values already.
 * Built by `osk-world --data <Data> --lights OUT`. */
#ifndef OSK_LIGHTFIX_H
#define OSK_LIGHTFIX_H

#include "types.h"

#define OSK_LIGHTFIX_MAGIC OSK_FOURCC('O', 'S', 'L', 'F')
#define OSK_LIGHTFIX_VERSION 1

typedef struct OskLightFixHeader {
    u32 magic;
    u16 version;
    u16 entry_size;
    u32 count;
    u32 reserved;
} OskLightFixHeader;
OSK_STATIC_ASSERT(sizeof(OskLightFixHeader) == 16, "OskLightFixHeader size");

typedef struct OskLightFixEntry {
    u32 form_id; /* REFR */
    f32 radius;
    f32 fade;
} OskLightFixEntry;
OSK_STATIC_ASSERT(sizeof(OskLightFixEntry) == 12, "OskLightFixEntry size");

#endif
