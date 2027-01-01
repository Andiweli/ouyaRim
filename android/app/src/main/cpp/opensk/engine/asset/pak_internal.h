/* Private to engine/asset. */
#ifndef OSK_ASSET_PAK_INTERNAL_H
#define OSK_ASSET_PAK_INTERNAL_H
#include "asset/asset_shim.h"
#include "asset/pak.h"
#include <stdatomic.h>

struct OskPak {
    OskShimFile file;
    OskPakHeader header;
    OskPakEntry *entries; /* header.entry_count, sorted by key */
    u32 *seen;       /* bit filter over the keys: most lookups ask for a key that is in another pak */
    u32 seen_mask;   /* bits - 1 (power of two) */
    char *path;
    u32 refs; /* mounts of this path: the last unmount closes it */
    _Atomic(u8 *) ram;    /* the whole file, for as long as it is read ahead (pak_ahead.c) */
    atomic_uint ram_users;
};
OskPak *osk_pak_load(const char *path, int quiet); /* opened and checked, not mounted; `quiet`: no word when it is not there */
void osk_pak_drop(OskPak *pak);
/* The pak when it was read ahead (it is the caller's then), or NULL. `mine`: what the caller loaded instead. */
OskPak *osk_pak_ahead_take(const char *path);
void osk_pak_ahead_mine(const char *path, OskPak *pak);
void *osk_pak_ahead_entry(const OskPak *pak, u64 key);
#endif
