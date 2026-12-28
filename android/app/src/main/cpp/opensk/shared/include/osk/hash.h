/* Asset keys. CONTRACT FILE.
 *
 * Every converted asset is addressed by a 64-bit key.
 *  - Source-derived assets (meshes, textures): osk_path_key(path) where `path` is the Skyrim
 *    data-relative path ("meshes\\architecture\\whiterun\\wrbuild01.nif"). Normalisation:
 *    ASCII lowercase, '\\' -> '/', leading "data/" and leading '/' stripped. The extension is KEPT
 *    (so a .nif and a .dds with the same stem never collide).
 *  - Synthetic assets (cells, terrain, world index): osk_synth_key(kind, a, b, c). Kind values are
 *    OskAssetType so synthetic keys never collide with each other across types; the top bit is set
 *    so they never collide with path keys (path keys have the top bit cleared).
 */
#ifndef OSK_HASH_H
#define OSK_HASH_H

#include "types.h"

#define OSK_FNV64_OFFSET 0xcbf29ce484222325ULL
#define OSK_FNV64_PRIME 0x100000001b3ULL

static inline u64 osk_fnv1a64(const void *data, size_t len, u64 h) {
    const u8 *p = (const u8 *)data;
    for (size_t i = 0; i < len; i++) {
        h ^= p[i];
        h *= OSK_FNV64_PRIME;
    }
    return h;
}

/* Normalised path key; see header comment. */
static inline u64 osk_path_key(const char *path) {
    const char *s = path;
    if ((s[0] == 'd' || s[0] == 'D') && (s[1] == 'a' || s[1] == 'A') && (s[2] == 't' || s[2] == 'T') &&
        (s[3] == 'a' || s[3] == 'A') && (s[4] == '/' || s[4] == '\\'))
        s += 5;
    while (*s == '/' || *s == '\\') s++;
    u64 h = OSK_FNV64_OFFSET;
    for (; *s; s++) {
        u8 c = (u8)*s;
        if (c >= 'A' && c <= 'Z') c = (u8)(c + 32);
        if (c == '\\') c = '/';
        h ^= c;
        h *= OSK_FNV64_PRIME;
    }
    return h & 0x7fffffffffffffffULL;
}

/* The key of "PATH@part" from that of PATH: a part of a model that hangs on a bone of its own (tools/oskc/nif_parts.h). */
static inline u64 osk_part_key(u64 path_key, u32 part) {
    const u8 add[3] = {'@', (u8)('0' + (part < 10u ? part : part / 10u)), (u8)('0' + part % 10u)};
    return osk_fnv1a64(add, part < 10u ? 2 : 3, path_key) & 0x7fffffffffffffffULL;
}

/* Synthetic key for generated assets. kind = OskAssetType. */
static inline u64 osk_synth_key(u32 kind, u32 a, u32 b, u32 c) {
    u32 v[4] = {kind, a, b, c};
    return osk_fnv1a64(v, sizeof(v), OSK_FNV64_OFFSET) | 0x8000000000000000ULL;
}

#endif
