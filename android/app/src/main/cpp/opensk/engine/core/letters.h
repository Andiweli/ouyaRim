/* The letters of a language with thousands of them (osk/letters.h), for all text on the screen: a letter that a font of the
 * HUD or of a menu has not got is taken from here. Without letters.osk (every other language) there are none. */
#pragma once
#include <osk/letters.h>

typedef struct OskLetterPic {
    int image;          /* as `up` returned it */
    f32 x, y, w, h;     /* from the pen on the baseline, y down, at the size asked for; w 0 = a blank */
    f32 advance;
    f32 u0, v0, u1, v1; /* 0..1 of the image */
    f32 rise;           /* its line is at least this high above the baseline; 0 = as high as its font */
    int own;            /* it has colours of its own, not the text's */
} OskLetterPic;

/* `file` was allocated with malloc and is kept (its tables). `up` puts one page, w x h swizzled BC4 blocks, on the GPU: its id > 0.
 * The caller may cut the file off at pages_off afterwards and hand over the new place with osk_letters_moved. 0, or -1 = no good. */
int osk_letters_open(const void *file, u32 size, int (*up)(const void *blocks, u32 w, u32 h));
void osk_letters_moved(const void *file);
int osk_letters_there(void);
/* Letter `code` as large as a font of `px`: 0 = there is none. `shown`: the size it has on the screen (picks the picture). */
int osk_letters_get(u32 code, f32 px, f32 shown, OskLetterPic *out);
/* Pictures that stand in a text like a letter (those of a book: ui_swf_book.c): `fn` is asked for the codes OSK_LETTERS_PICTURES
 * and the 255 after it, which no font has. NULL = there are none. */
#define OSK_LETTERS_PICTURES 0xE800u
void osk_letters_pictures(int (*fn)(u32 code, OskLetterPic *out));
