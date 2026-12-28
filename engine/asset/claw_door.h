/* The keyhole of a claw door and its claw. In the original the claw is a node of its own in the keyhole's model, seen only
 * while it is put in and turned; the converter keeps both in one mesh, so it stuck in the lock for good and went into the
 * ground with the door. Here the placed mesh loses the claw's submeshes, and the claw is a mesh of its own under a key of its
 * own, read from the same entry of the pak: world/world_prop_claw.h moves it. No new data. Anything unexpected in the file
 * leaves the mesh as it was.
 * A doors.osk of format 13 on has the lock and the claw as parts, with their ways ('PHVC'): then none of this happens. */
#ifndef OSK_ASSET_CLAW_DOOR_H
#define OSK_ASSET_CLAW_DOOR_H

#include <stdio.h>
#include <string.h>

#include <osk/hash.h>
#include <osk/mesh.h>
#include <osk/pak.h>

#include "asset/pak.h"
#include "gfx/gfx_meshlod.h"

#define OSK_CLAW_DOORS 10u
#define OSK_CLAW_X -15.f /* what is before this is the claw, what is behind it the lock (all ten models) */

static inline u64 osk_claw_key(u64 mesh) { return osk_synth_key(OSK_ASSET_MESH, OSK_FOURCC('C', 'L', 'A', 'W'), (u32)mesh, (u32)(mesh >> 32)); }

/* The placed mesh of the keyhole `key` belongs to, 0 = it is none, or doors.osk has its parts. *claw: 1 = `key` is that of its claw. */
static inline u64 osk_claw_door(u64 key, int *claw) {
    static const char *const names[OSK_CLAW_DOORS] = {"01", "coral", "diamond", "ebony", "emerald", "glass", "iron", "ivory", "ruby", "sapphire"};
    static u64 door[OSK_CLAW_DOORS], own[OSK_CLAW_DOORS], part[OSK_CLAW_DOORS]; /* (the same values, whoever writes them) */
    for (u32 i = 0; i < OSK_CLAW_DOORS; i++) {
        if (!own[i]) {
            char path[128];
            snprintf(path, sizeof path, "meshes/dungeons/nordic/doors/animated/puzzledoor/puzzledoorkeyhole%s.nif", names[i]);
            door[i] = osk_path_key(path);
            snprintf(path, sizeof path, "meshes/dungeons/nordic/doors/animated/puzzledoor/puzzledoorkeyhole%s.nif#h1", names[i]);
            part[i] = osk_path_key(path), own[i] = osk_claw_key(door[i]);
        }
        if (key == door[i] || key == own[i]) return *claw = key == own[i], osk_assets_find(part[i], NULL) ? 0 : door[i];
    }
    return 0;
}
/* Where a mesh is read from. */
static inline u64 osk_claw_source(u64 key) {
    int claw;
    const u64 door = osk_claw_door(key, &claw);
    return door ? door : key;
}

/* `pl` is the whole payload in writable memory. 1 = only the lock, or only the claw, is left. */
static inline int osk_claw_door_split(u64 key, u8 *pl, u32 size) {
    int claw = 0;
    OskMeshHeader *h = (OskMeshHeader *)(void *)pl;
    if (!osk_claw_door(key, &claw) || size < sizeof *h || h->magic != OSK_MESH_MAGIC || (h->flags & ~(u32)OSK_MESH_F_LODS) || !h->submesh_count ||
        (u64)h->submesh_offset + (u64)h->submesh_count * sizeof(OskSubmesh) > size)
        return 0;
    const u32 ns = h->submesh_count;
    OskSubmesh *sm = (OskSubmesh *)(void *)(pl + h->submesh_offset);
    const OskMeshLodTable *lt = h->flags & OSK_MESH_F_LODS ? osk_meshlod_table(h, size) : NULL;
    if (h->flags && (!lt || lt->submesh_count != ns)) return 0;
    u32 left = 0, at = 0;
    for (u32 i = 0; i < ns; i++) left += (sm[i].sphere[0] < OSK_CLAW_X) == claw;
    if (!left || left == ns) return 0;
    if (lt) {
        OskMeshLodRange *lr = (OskMeshLodRange *)(void *)(pl + ((const u8 *)osk_meshlod_ranges(lt) - pl));
        for (u32 l = 0; l < lt->level_count; l++)
            for (u32 i = 0; i < ns; i++)
                if ((sm[i].sphere[0] < OSK_CLAW_X) == claw) lr[at++] = lr[l * ns + i];
        ((OskMeshLodTable *)(void *)(pl + ((const u8 *)lt - pl)))->submesh_count = (u16)left;
        at = 0;
    }
    for (u32 i = 0; i < ns; i++)
        if ((sm[i].sphere[0] < OSK_CLAW_X) == claw) sm[at++] = sm[i];
    h->submesh_count = (u16)left;
    return 1;
}

#endif /* OSK_ASSET_CLAW_DOOR_H */
