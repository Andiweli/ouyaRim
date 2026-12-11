/* OSKU: placed objects the sun does not reach (T-SUNSHADE). CONTRACT FILE (additive: no existing payload changes).
 *
 * File: an ordinary OSKP pak, `sunshade.osk` in the data root (optional), holding ONE entry:
 *   key = osk_path_key(OSK_SUNSHADE_KEY_PATH), type = OSK_ASSET_RAW
 * Payload (little-endian): OskSunShadeHeader, then u32[count]: ref form ids, ascending, then u32[count]: bits 0..1 =
 * the thirds of the sun taken away from it, bit 2 + s = its model's submesh s gets none (s < OSK_SUNSHADE_SUBS; a floor
 * under another model's roof).
 *
 * Built offline by osk-sunshade from the world and mesh paks: rays from each exterior reference's surface along the
 * directions Skyrim's light takes over the day, against everything that always stands there (osk/mesh.h
 * OSK_SUBMESH_NO_SUN does the same for a model's own inside). Skyrim does this with sun shadow maps. */
#ifndef OSK_SUNSHADE_H
#define OSK_SUNSHADE_H

#include <osk/types.h>

#define OSK_SUNSHADE_KEY_PATH "env/sunshade.bin"
#define OSK_SUNSHADE_MAGIC OSK_FOURCC('O', 'S', 'K', 'U')
#define OSK_SUNSHADE_VERSION 2u
#define OSK_SUNSHADE_SUBS 22u

typedef struct OskSunShadeHeader {
    u32 magic, version, count, reserved;
} OskSunShadeHeader;
OSK_STATIC_ASSERT(sizeof(OskSunShadeHeader) == 16, "OskSunShadeHeader size");

#endif
