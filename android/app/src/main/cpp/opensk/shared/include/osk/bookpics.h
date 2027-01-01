/* OSKB: the pictures in Skyrim's books and notes ("<img src='img://Textures/Interface/Books/...'>"): treasure maps, the hand of the
 * Dark Brotherhood, drawings, the painted first letters. Written by `osk-hud bookpics` (bookpics.osk); the book menu
 * (engine/ui/ui_swf_book.c) reads one when a page that has it is looked at.
 *
 * Layout: OskBookPicsFile, OskBookPic[count] ascending by key, then the pictures: swizzled BC3, power-of-two sides. */
#ifndef OSK_SHARED_BOOKPICS_H
#define OSK_SHARED_BOOKPICS_H

#include "types.h"
#include "le_begin.h"

#define OSK_BOOKPICS_MAGIC OSK_FOURCC('O', 'S', 'K', 'B')
#define OSK_BOOKPICS_VERSION 1
#define OSK_BOOKPICS_MAX 1024
#define OSK_BOOKPIC_SIDE 512
#define OSK_BOOKPIC_UNSIZED 64 /* how wide and high the game shows one without width and height */

typedef struct OskBookPicsFile {
    u32 magic, version;
    u32 size; /* of the file */
    u32 count;
} OskBookPicsFile;

typedef struct OskBookPic {
    u64 key; /* osk_path_key of what follows "img://" */
    u32 off; /* from the start of the file; w * h bytes */
    u16 w, h;
} OskBookPic;
#include "le_end.h"

#endif
