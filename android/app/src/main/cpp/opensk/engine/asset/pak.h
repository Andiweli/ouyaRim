/* OSKP archive mounting and key lookup (engine/asset, owner D).
 *
 * Mount reads the header + TOC once (synchronous; call at load time, never in the frame loop).
 * Lookups are binary searches on the sorted TOC. Several paks can be mounted; osk_assets_find()
 * searches the most recently mounted pak first, so later mounts override earlier ones
 * (patch/mod paks mounted after the base pak win).
 * Main thread only for mount/unmount; osk_pak_find/osk_assets_find are read-only and may be called
 * from any thread while no mount/unmount is in progress.
 */
#ifndef OSK_ASSET_PAK_H
#define OSK_ASSET_PAK_H

#include <osk/pak.h>

#ifdef __cplusplus
extern "C" {
#endif

#define OSK_PAK_MAX_MOUNTS 160 /* 64 -> 160: the menus, book and lock paks (2026-12-11). 32 -> 64: the full-game data set has 45 paks; at 32 scripts.osk and the player paks were refused (HARDWARE 31e2d6d: "quests disabled"). Earlier: G1: 16 were all used on main (app 7, audio 4, actor 6, ...); player paks need more. T-INTROVIS: 24 -> 32, the full data set mounts 23-24 before the optional overlays (meshes_fix, actors_npc_fix, actors_npc_fix_tex) */

typedef struct OskPak OskPak;

/* Returns NULL on failure (logged). A path that is mounted already: the same pak, which then takes one more unmount
 * (entry pointers stay good). */
OskPak *osk_pak_mount(const char *path);
/* Caller must ensure no stream request referencing this pak is outstanding. */
void osk_pak_unmount(OskPak *pak);
void osk_pak_unmount_all(void);

const OskPakEntry *osk_pak_find(const OskPak *pak, u64 key);
/* Global lookup across all mounted paks, newest first. *out_pak (optional) receives the owner. */
const OskPakEntry *osk_assets_find(u64 key, OskPak **out_pak);

u32 osk_pak_entry_count(const OskPak *pak);
const OskPakEntry *osk_pak_entries(const OskPak *pak);
u32 osk_pak_build_id(const OskPak *pak);
const char *osk_pak_path(const OskPak *pak);
u32 osk_pak_mount_count(void);
/* i-th mounted pak in mount order (NULL past the end): diagnostics (T-WORLD TOC memory) */
OskPak *osk_pak_mounted(u32 i);

/* Synchronous payload read (load-time only, e.g. world index). Returns bytes or negative OskResult.
 * Reads [offset, offset+size) of the entry's stored payload. */
s64 osk_pak_read_sync(const OskPak *pak, const OskPakEntry *e, u32 offset, void *dst, u32 size);

#ifdef __cplusplus
}
#endif
#endif
