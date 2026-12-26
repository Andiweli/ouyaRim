/* OSTT texture mip-tail sidecar v1 (T-S1, 2026-12-08). CONTRACT FILE (additive: no existing payload changes).
 *
 * Purpose: every streamed texture has a tiny low-resolution version available with NO storage read, so a mesh can
 * be drawn textured (never with the white fallback) as soon as its own payload arrives, and the full mip chain is
 * read later in screen-importance order. On the memory card a random read costs ~3.3 ms fixed + ~82 us/KiB
 * (HARDWARE, hwcal 0.3.0), so the previous header read + tail read + full read per texture cost 3 random reads.
 *
 * File: an ordinary OSKP pak (pak.h), normally `textures_tail.osk`, holding ONE entry:
 *   key  = osk_synth_key(OSK_ASSET_TEXTAIL, 0, 0, 0), type = OSK_ASSET_TEXTAIL
 * Payload layout (all offsets from the payload start, little-endian):
 *   OskTexTailHeader (64 B)
 *   OskTexTailEntry[entry_count] @ entry_offset, sorted by key ascending (binary search)
 *   tail bytes @ data_offset: per entry, the levels first_mip..mip_count-1 of the source OSKT payload copied
 *   verbatim (bytes [src.data_offset + src.mip_offset[first_mip], src.data_offset + src.data_size)); GXM layout of
 *   a texture whose base is level first_mip (texture.h mip-tail rule, verified layout in INTERFACES.md).
 *
 * Built offline from already-converted texture paks (`osk-textail`, tools/oskc/main_textail.cpp); no Skyrim data.
 * first_mip = first level whose width AND height are <= max_dim (16 by default). Cube maps and OSK_TEXCLASS_LOD textures
 * (distant terrain tiles, LOD and tree-billboard atlases: a tiny mip of an atlas has wrong per-object colours and no
 * alpha cutouts) are not included; they load whole through the normal (draw-gated) path.
 * Staleness: each entry records the source pak entry's offset and size. The runtime uses a tail only when the
 * currently mounted pak entry for that key has the same offset and size (a regenerated texture pak silently
 * disables stale tails; rebuild the sidecar after republishing a texture pak).
 * A tail with first_mip == 0 is the complete texture (no upgrade read needed).
 * Progressive upgrades: with OSK_TEXTAIL_F_CHAIN_OK the runtime can read just levels k.. of the source payload
 * (one contiguous range at its end) for a mid-distance object instead of the full chain.
 */
#ifndef OSK_TEXTAIL_H
#define OSK_TEXTAIL_H

#include "types.h"

#define OSK_TEXTAIL_MAGIC OSK_FOURCC('O', 'S', 'T', 'T')
#define OSK_TEXTAIL_VERSION 1
#define OSK_TEXTAIL_DEFAULT_MAX_DIM 16

enum {
    /* every level of the source chain is tightly packed with the standard size (UBC: max(1,ceil(w/4)) x
     * max(1,ceil(h/4)) blocks of 8/16 B; RGBA8/RGB565/L8: w*h*bpp), so the runtime may read any mip tail
     * [src_data_offset + full_data_size - chain_bytes(k), ...) of the source payload (progressive upgrades) */
    OSK_TEXTAIL_F_CHAIN_OK = 1u << 0
};

typedef struct OskTexTailHeader {
    u32 magic;          /* OSK_TEXTAIL_MAGIC */
    u16 version;        /* OSK_TEXTAIL_VERSION */
    u16 header_size;    /* sizeof(OskTexTailHeader) */
    u32 entry_count;
    u32 entry_offset;   /* OskTexTailEntry[entry_count] */
    u32 data_offset;    /* tail bytes */
    u32 data_size;
    u32 max_dim;        /* tail levels have width, height <= max_dim */
    u32 source_count;   /* number of source texture paks */
    u32 reserved[8];
} OskTexTailHeader;
OSK_STATIC_ASSERT(sizeof(OskTexTailHeader) == 64, "OskTexTailHeader size");

typedef struct OskTexTailEntry {
    u64 key;            /* texture key (same as the OSKT pak entry) */
    u64 src_offset;     /* source OskPakEntry.offset (staleness check) */
    u32 src_size;       /* source OskPakEntry.size (staleness check) */
    u32 tail_offset;    /* from OskTexTailHeader.data_offset */
    u32 tail_size;      /* bytes of levels first_mip.. */
    u32 full_data_size; /* source OskTextureHeader.data_size (all levels) */
    u16 width, height;  /* source level-0 size */
    u16 flags;          /* source OskTextureHeader.flags (OSK_TEXF_*) */
    u8 mip_count;       /* source mip count */
    u8 format;          /* OskTexFormat */
    u8 layout;          /* OskTexLayout */
    u8 tex_class;       /* OskTexClass */
    u8 first_mip;       /* tail base level */
    u8 tail_flags;      /* OSK_TEXTAIL_F_* */
    u32 src_data_offset; /* source OskTextureHeader.data_offset (start of level 0 in the source payload) */
} OskTexTailEntry;
OSK_STATIC_ASSERT(sizeof(OskTexTailEntry) == 48, "OskTexTailEntry size");

#endif
