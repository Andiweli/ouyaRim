/* Private to engine/asset. */
#ifndef OSK_ASSET_PAK_INTERNAL_H
#define OSK_ASSET_PAK_INTERNAL_H
#include "asset/asset_shim.h"
#include "asset/pak.h"

struct OskPak {
    OskShimFile file;
    OskPakHeader header;
    OskPakEntry *entries; /* header.entry_count, sorted by key */
    u32 *seen;       /* bit filter over the keys: most lookups ask for a key that is in another pak */
    u32 seen_mask;   /* bits - 1 (power of two) */
    char *path;
    u32 refs; /* mounts of this path: the last unmount closes it */
};
#endif
