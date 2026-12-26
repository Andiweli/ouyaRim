/* OSKU: placed objects the sun does not reach (T-SUNSHADE). CONTRACT FILE (additive: no existing payload changes).
 *
 * File: an ordinary OSKP pak, `sunshade.osk` in the data root (optional), holding ONE entry:
 *   key = osk_path_key(OSK_SUNSHADE_KEY_PATH), type = OSK_ASSET_RAW
 * Payload (little-endian): OskSunShadeHeader, then u32[count]: ref form ids, ascending, then u32[count]: bits 0..1 =
 * the thirds of the sun taken away from it, bit 2 + s = its model's submesh s gets none (s < OSK_SUNSHADE_SUBS; a floor
 * under another model's roof). With OSK_SUNSHADE_BY_HOUR (small things), bits 2h .. 2h + 1 are the thirds while the
 * light comes from OSK_SUNSHADE_X[h] instead (h < 7, morning to evening; its direction is (x, 20, 150)).
 *
 * Built offline by osk-sunshade from the world and mesh paks: rays from each exterior reference's surface along the
 * directions Skyrim's light takes over the day, against what stands there when it does (osk/mesh.h
 * OSK_SUBMESH_NO_SUN does the same for a model's own inside). Skyrim does this with sun shadow maps. */
#ifndef OSK_SUNSHADE_H
#define OSK_SUNSHADE_H

#include <osk/types.h>

#define OSK_SUNSHADE_KEY_PATH "env/sunshade.bin"
#define OSK_SUNSHADE_MAGIC OSK_FOURCC('O', 'S', 'K', 'U')
#define OSK_SUNSHADE_VERSION 3u
#define OSK_SUNSHADE_SUBS 21u
#define OSK_SUNSHADE_HOURS 7u
#define OSK_SUNSHADE_BY_HOUR (1u << 23)
#define OSK_SUNSHADE_X {200.f, 133.f, 66.f, 0.f, -66.f, -133.f, -200.f}

typedef struct OskSunShadeHeader {
    u32 magic, version, count, reserved;
} OskSunShadeHeader;
OSK_STATIC_ASSERT(sizeof(OskSunShadeHeader) == 16, "OskSunShadeHeader size");

/* Per vertex (osk-sunshade --verts): `sunverts.osk`, one entry per exterior cell that has any, key =
 * osk_path_key(OSK_SUNVERTS_KEY_FMT with world form id, grid x, grid y), type OSK_ASSET_RAW. Payload: OskSunVertsHeader,
 * OskSunVertsRef[count] by ascending form id, then the bytes: vertex_count x u8[4] for each (at `offset` from their
 * start), 255 = the sun reaches this vertex, while the light comes from (OSK_SUNVERT_X[i], 20, 150). Only for things part
 * in the sun and part out of it; they stand in place of the thirds above and of OSK_SUBMESH_NO_SUN. `mesh` and
 * vertex_count name the model they were made for: for another one they are not used. */
#define OSK_SUNVERTS_KEY_FMT "env/sunverts/%08x/%d_%d"
#define OSK_SUNVERTS_MAGIC OSK_FOURCC('O', 'S', 'K', 'J')
#define OSK_SUNVERTS_VERSION 1u
#define OSK_SUNVERT_KNOTS 4u
#define OSK_SUNVERT_X {200.f, 67.f, -67.f, -200.f}

typedef struct OskSunVertsHeader {
    u32 magic, version, count, reserved;
} OskSunVertsHeader;
typedef struct OskSunVertsRef {
    u32 form_id, vertex_count, offset, reserved;
    u64 mesh;
} OskSunVertsRef;
OSK_STATIC_ASSERT(sizeof(OskSunVertsRef) == 24, "OskSunVertsRef size");

#endif
