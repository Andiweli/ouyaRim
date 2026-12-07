/* Private to engine/asset. */
#ifndef OSK_ASSET_PAK_INTERNAL_H
#define OSK_ASSET_PAK_INTERNAL_H
#include "asset/asset_shim.h"
#include "asset/pak.h"

struct OskPak {
    OskShimFile file;
    OskPakHeader header;
    OskPakEntry *entries; /* header.entry_count, sorted by key */
    char *path;
};
#endif
