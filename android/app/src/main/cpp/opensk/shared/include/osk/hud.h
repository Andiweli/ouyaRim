/* OSKU: baked HUD art + fonts (T-HUD). Written by `osk-hud bake` from the user's own Skyrim interface movies
 * (interface/exported/hudmenu.gfx, interface/fonts_en.swf via fontconfig.txt); read by engine/hud.
 * One little-endian file (hud.osk), loaded whole at init. Everything is laid out for the 960x544 Vita screen:
 * the 1280x720 Flash stage is scaled by `stage_scale` (0.75) and centred vertically (`stage_y`).
 *
 * Layout: OskHudFile, then the tables at their offsets (4-aligned), image pixels at their offsets (128-aligned).
 * Images: OSK_HUD_IMG_RGBA8 (straight alpha, R in byte 0) or OSK_HUD_IMG_A8 (coverage; sampled as white*a).
 * Sprites: named sub-rectangles of an image + their screen rectangle in the original layout. Meters carry the fill
 * span of their "full" sprite (see OskHudSprite). Fonts: per size glyph tables into an A8 atlas. */
#ifndef OSK_SHARED_HUD_H
#define OSK_SHARED_HUD_H

#include "types.h"

#ifdef __cplusplus
extern "C" {
#endif

#define OSK_HUD_FILE_MAGIC OSK_FOURCC('O', 'S', 'K', 'U')
#define OSK_HUD_FILE_VERSION 1
#define OSK_HUD_NAME_LEN 32

enum { OSK_HUD_IMG_RGBA8 = 0, OSK_HUD_IMG_A8 = 1 };

/* Meter fill behaviour (how the original timeline shrinks the bar). */
enum {
    OSK_HUD_FILL_NONE = 0,
    OSK_HUD_FILL_CENTER = 1, /* shrinks towards the centre (health, enemy health) */
    OSK_HUD_FILL_LEFT = 2,   /* anchored left, empties towards the left edge (magicka) */
    OSK_HUD_FILL_RIGHT = 3   /* anchored right, empties towards the right edge (stamina) */
};

typedef struct OskHudFile {
    u32 magic;   /* OSK_HUD_FILE_MAGIC */
    u16 version; /* OSK_HUD_FILE_VERSION */
    u16 image_count;
    u16 sprite_count;
    u16 font_count;
    u32 glyph_count;
    u32 images_off;  /* OskHudImage[image_count] */
    u32 sprites_off; /* OskHudSprite[sprite_count] */
    u32 fonts_off;   /* OskHudFont[font_count] */
    u32 glyphs_off;  /* OskHudGlyph[glyph_count] */
    f32 stage_scale; /* screen px per stage px */
    f32 stage_y;     /* screen y of stage y 0 */
    f32 compass_px_per_rad; /* compass strip scroll rate (screen px per radian of heading) */
    f32 compass_north_x;    /* strip x (image px from the sprite's u0) of north (0 rad) */
    u32 kern_off;           /* T-HUD2: OskHudKern[kern_count] (0 in older files: no kerning) */
    u32 kern_count;
    u32 reserved[4];
} OskHudFile;

typedef struct OskHudImage {
    u16 width, height;
    u8 format; /* OSK_HUD_IMG_* */
    u8 filter; /* 1 = bilinear, 0 = point */
    u16 pad;
    u32 data_off; /* from file start */
    u32 data_size;
} OskHudImage;

/* Text anchors ("text_*", w = h = 0): x, y = the edit text box's top-left, aux = {box width, box height, font px,
 * align 0 left 1 right 2 centre}, fill_x0 = colour (u32 bits, 0xAABBGGRR), fill_x1 = letter spacing in screen px
 * (HTML letterSpacing; T-HUD2, 0 in older files), flags bit 0 = kerning on (HTML kerning="1"). */
#define OSK_HUD_SPRITE_KERN 1u

typedef struct OskHudSprite {
    char name[OSK_HUD_NAME_LEN]; /* e.g. "compass_frame", "health_full", "crosshair_target", "btn_PS3_A" */
    u16 image;
    u8 fill_mode; /* OSK_HUD_FILL_* (meters) */
    u8 flags;     /* OSK_HUD_SPRITE_* (text anchors) */
    u16 u, v, w, h;  /* atlas rect, image pixels */
    f32 x, y;        /* screen position of the rect's top-left in the original layout (960x544) */
    f32 fill_x0, fill_x1; /* meters: fill span in sprite pixels (0..w) of the full bar */
    f32 aux[4];      /* per-sprite extras (compass: mask window x0, x1 in screen px; reserved otherwise) */
} OskHudSprite;

typedef struct OskHudFont {
    char name[OSK_HUD_NAME_LEN]; /* fontconfig symbol, e.g. "$EverywhereMediumFont" */
    u16 size_px;                 /* em height in screen pixels */
    u16 image;                   /* A8 atlas */
    u32 first_glyph;             /* into the glyph table, sorted by code */
    u32 glyph_count;
    f32 ascent, descent;         /* screen px */
    f32 line_height;             /* ascent + descent + leading, screen px */
} OskHudFont;

/* T-HUD2: kerning pair of a baked font (Flash kerning="1" fields), sorted by (font, left, right). */
typedef struct OskHudKern {
    u16 font;          /* index into the font table */
    u16 left, right;   /* character codes */
    s16 adjust_q4;     /* pen adjustment between them, 1/16 screen px */
} OskHudKern;

typedef struct OskHudGlyph {
    u16 code;          /* Latin-1 / UCS-2 code */
    u16 u, v;          /* atlas rect top-left */
    u8 w, h;           /* atlas rect size (0 for blanks) */
    s8 x_off, y_off;   /* rect top-left relative to the pen on the baseline */
    u16 advance_q4;    /* advance in 1/16 px */
} OskHudGlyph;

#ifdef __cplusplus
}
#endif

#endif
