/* OSKP runtime archive format v1. CONTRACT FILE.
 *
 * File layout:
 *   [OskPakHeader 64 B]
 *   [payloads ... each starting at an OSK_PAK_DATA_ALIGN-aligned file offset]
 *   [OskPakEntry[entry_count], sorted by key ascending  @ toc_offset]
 *   [names: NUL-terminated source paths for debugging/traceability @ names_offset (optional)]
 *
 * Little-endian (both Vita and host are LE). The runtime reads the header + TOC once at mount
 * (binary search on key), then streams individual payloads with a single read each. Payloads are
 * self-describing (each asset type has its own header, see mesh.h/texture.h/world.h) and are
 * designed to be used IN PLACE after one read: all internal references are offsets from the start
 * of the payload, never pointers.
 */
#ifndef OSK_PAK_H
#define OSK_PAK_H

#include "types.h"

#define OSK_PAK_MAGIC OSK_FOURCC('O', 'S', 'K', 'P')
#define OSK_PAK_VERSION 1
#define OSK_PAK_DATA_ALIGN 64u

typedef enum OskAssetType {
    OSK_ASSET_RAW = 0,
    OSK_ASSET_MESH = 1,       /* OskMeshHeader (mesh.h) */
    OSK_ASSET_TEXTURE = 2,    /* OskTextureHeader (texture.h) */
    OSK_ASSET_CELL = 3,       /* OskCellHeader (world.h) */
    OSK_ASSET_TERRAIN = 4,    /* OskTerrainHeader (world.h) */
    OSK_ASSET_WORLD = 5,      /* OskWorldHeader (world.h) */
    OSK_ASSET_SHADER = 6,     /* raw .gxp */
    OSK_ASSET_RECORDS = 7,    /* game record tables (gameplay, F/B2 define in INTERFACES.md) */
    OSK_ASSET_SKELETON = 8,   /* OSKS (anim.h) */
    OSK_ASSET_ANIM = 9,       /* OSKA (anim.h) */
    OSK_ASSET_COLLISION = 10, /* OSKH (collision.h) */
    OSK_ASSET_SOUND = 11,     /* OskSoundHeader (audio.h) */
    OSK_ASSET_SCRIPT = 12,    /* Papyrus script image (script.h); v1 payloads still use RAW + own magics */
    OSK_ASSET_TEXTAIL = 13,   /* texture mip-tail sidecar OSTT (textail.h, T-S1) */
    OSK_ASSET_OCCLUDER = 14,  /* mesh occluder table OSKO (occluder.h, T-O1) */
    OSK_ASSET_ATSOLID = 15,   /* "alpha test never discards" material table OSAS (atsolid.h, T-ALPHA) */
    OSK_ASSET_OCCMESH = 16,   /* conservative triangle + terrain occluder table OSOM (occmesh.h, T-NEON2) */
    OSK_ASSET_PVS = 17,       /* precomputed visibility of one worldspace OSPV (pvs.h, T-PVS) */
    OSK_ASSET_ACTORLOD = 18   /* reduced-detail levels of one skinned mesh OSAL (actorlod.h, T-ACTORLOD) */
} OskAssetType;

enum {
    OSK_PAK_F_LZ4 = 1u << 0 /* payload compressed with LZ4 block format; raw_size = decoded size (reserved) */
};

typedef struct OskPakHeader {
    u32 magic;        /* OSK_PAK_MAGIC */
    u16 version;      /* OSK_PAK_VERSION */
    u16 header_size;  /* sizeof(OskPakHeader) */
    u32 entry_count;
    u32 flags;
    u64 toc_offset;   /* file offset of OskPakEntry[entry_count] */
    u64 names_offset; /* 0 if absent */
    u64 names_size;
    u32 build_id;     /* converter build/content hash for cache invalidation */
    u32 reserved[5];
} OskPakHeader;
OSK_STATIC_ASSERT(sizeof(OskPakHeader) == 64, "OskPakHeader size");

typedef struct OskPakEntry {
    u64 key;          /* osk_path_key / osk_synth_key */
    u64 offset;       /* absolute file offset, OSK_PAK_DATA_ALIGN aligned */
    u32 size;         /* stored size in bytes */
    u32 raw_size;     /* decoded size (== size if not compressed) */
    u16 type;         /* OskAssetType */
    u16 flags;        /* OSK_PAK_F_* */
    u32 name_offset;  /* offset into names table, 0xFFFFFFFF if none */
} OskPakEntry;
OSK_STATIC_ASSERT(sizeof(OskPakEntry) == 32, "OskPakEntry size");

#endif
