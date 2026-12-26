/* OSKT GPU-ready texture payload v1. CONTRACT FILE.
 *
 * Payload layout:
 *   OskTextureHeader (128 B)
 *   GPU data @ data_offset (128-byte aligned within the payload): the full mip chain, largest
 *   level first, each level stored EXACTLY as SceGxm expects to sample it for `layout`
 *   (block-swizzled for OSK_TEX_LAYOUT_SWIZZLED). mip_offset[i] is the offset of level i from
 *   data_offset; level i dimensions are max(1, width>>i) x max(1, height>>i).
 *
 * Mip-tail residency: the levels k..mip_count-1 occupy one contiguous byte range
 * [data_offset+mip_offset[k], data_offset+data_size), so the streamer can load a reduced-quality
 * version by reading only the tail and initialising the GXM texture at level k's size, PROVIDED
 * the converter lays out each level the way GXM computes the chain for a texture whose base is
 * level k (the converter + renderer agents must verify this against real SceGxm behaviour and
 * document it in INTERFACES.md).
 */
#ifndef OSK_TEXTURE_H
#define OSK_TEXTURE_H

#include "types.h"

#define OSK_TEXTURE_MAGIC OSK_FOURCC('O', 'S', 'K', 'T')
#define OSK_TEXTURE_VERSION 1
#define OSK_TEXTURE_MAX_MIPS 16

typedef enum OskTexFormat {
    OSK_TEX_UBC1 = 1,      /* DXT1  -> SCE_GXM_TEXTURE_FORMAT_UBC1_ABGR */
    OSK_TEX_UBC2 = 2,      /* DXT3  -> UBC2 */
    OSK_TEX_UBC3 = 3,      /* DXT5  -> UBC3 */
    OSK_TEX_UBC4 = 4,      /* ATI1/BC4 */
    OSK_TEX_UBC5 = 5,      /* ATI2/BC5 */
    OSK_TEX_RGBA8 = 6,     /* U8U8U8U8 ABGR memory order (R in byte 0) */
    OSK_TEX_RGB565 = 7,
    OSK_TEX_L8 = 8,
    OSK_TEX_PVRT2 = 9,     /* reserved: PVRTC 2bpp */
    OSK_TEX_PVRT4 = 10     /* reserved: PVRTC 4bpp */
} OskTexFormat;

typedef enum OskTexLayout {
    OSK_TEX_LAYOUT_SWIZZLED = 0, /* power-of-two only */
    OSK_TEX_LAYOUT_LINEAR = 1,
    OSK_TEX_LAYOUT_TILED = 2
} OskTexLayout;

/* Quality class: decides converter max size and runtime residency priority. */
typedef enum OskTexClass {
    OSK_TEXCLASS_DEFAULT = 0,
    OSK_TEXCLASS_HERO = 1,      /* faces, player gear, weapons */
    OSK_TEXCLASS_ARCH = 2,      /* architecture, large statics */
    OSK_TEXCLASS_TERRAIN = 3,   /* landscape layers */
    OSK_TEXCLASS_FOLIAGE = 4,
    OSK_TEXCLASS_LOD = 5,       /* distant LOD atlases */
    OSK_TEXCLASS_UI = 6,
    OSK_TEXCLASS_NORMAL = 7     /* normal maps (lower priority than diffuse) */
} OskTexClass;

enum {
    OSK_TEXF_CUBE = 1u << 0,    /* 6 faces, each a full mip chain, face-major */
    OSK_TEXF_NORMAL_MAP = 1u << 1,
    OSK_TEXF_HAS_ALPHA = 1u << 2,
    OSK_TEXF_SRGB = 1u << 3
};

typedef struct OskTextureHeader {
    u32 magic;          /* OSK_TEXTURE_MAGIC */
    u16 version;
    u16 flags;          /* OSK_TEXF_* */
    u16 width;          /* stored level-0 size (after converter downscale) */
    u16 height;
    u8 mip_count;
    u8 format;          /* OskTexFormat */
    u8 layout;          /* OskTexLayout */
    u8 tex_class;       /* OskTexClass */
    u16 src_width;      /* original DDS size, for validation */
    u16 src_height;
    u32 data_offset;    /* from payload start, 128-aligned */
    u32 data_size;      /* bytes of all mips (all faces for cubes) */
    u32 mip_offset[OSK_TEXTURE_MAX_MIPS]; /* from data_offset */
    u32 face_size;      /* cube: bytes per face (data_size/6), else data_size */
    u32 reserved[8];
} OskTextureHeader;
OSK_STATIC_ASSERT(sizeof(OskTextureHeader) == 128, "OskTextureHeader size");

#endif
