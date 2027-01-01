/* Runtime for Skyrim's own interface movies (startmenu, inventorymenu, ...): display list, timelines, text and the
 * ActionScript 2 the movies are written in, fed by a .oswf pak (osk-hud swf <data> <movie> <out>). The engine talks to a
 * movie the way the original does: it calls functions by path, hands over arrays of entries, answers the movie's
 * GameDelegate requests and sends it key codes. Nothing here touches the GPU: swf_draw hands textured quads in 960x544
 * screen pixels to a callback. One movie per player; everything it allocated goes away with swf_close. */
#pragma once
#include <osk/types.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct SwfPlayer SwfPlayer;
typedef struct SwfStr SwfStr;
typedef struct SwfObj SwfObj;

enum { SWF_UNDEF, SWF_NULL, SWF_BOOL, SWF_NUM, SWF_STR, SWF_OBJ };
typedef struct SwfVal {
    u8 t;
    union {
        double n;
        int b;
        SwfStr *s;
        SwfObj *o;
    };
} SwfVal;

/* Request from the movie (ExternalInterface.call): args[0..] as the movie passed them. For GameDelegate requests `name`
 * is the request, args[0] its id (swf_respond) and the rest its parameters. */
typedef SwfVal (*SwfExt)(void *user, SwfPlayer *p, const char *name, int argc, const SwfVal *argv);

typedef struct SwfImage {
    u32 w, h, fmt; /* fmt 0 RGBA8, 1 A8, 2 swizzled BC3, 3 swizzled BC4 coverage (power-of-two sides) */
    const u8 *px;
} SwfImage;

#define SWF_BUTTONS -4 /* OUYA: the sheet with this console's buttons (ouya_buttons.h) */
#define SWF_PICTURE -2 /* a picture from outside the movie (MovieClipLoader.loadClip) */
#define SWF_SAVE_PICTURE -3 /* the one beside a save list */
#define SWF_LETTERS -16 /* and below: SWF_LETTERS - the GPU's image of a letter (core/letters.h) */
/* Corners top-left, top-right, bottom-right, bottom-left. img -1 = plain colour. rgba 0xAABBGGRR. */
typedef struct SwfQuad {
    int img;
    float x[4], y[4], u0, v0, u1, v1;
    u32 rgba, add; /* shown: image * rgba + add */
    u8 axis; /* 1 = upright rectangle */
} SwfQuad;
typedef void (*SwfEmit)(void *user, const SwfQuad *q);

/* `pak` must stay valid until swf_close. Runs the movie's first frame. NULL on a bad file. */
SwfPlayer *swf_open(const void *pak, u32 size, SwfExt ext, void *user);
void swf_close(SwfPlayer *p);
u32 swf_image_count(const SwfPlayer *p);
SwfImage swf_image(const SwfPlayer *p, u32 i);
void swf_advance(SwfPlayer *p, float dt);             /* timelines (at the movie's rate), timers, scripts */
void swf_draw(SwfPlayer *p, SwfEmit emit, void *user);
/* The same as far as the edges of the screen, where it is higher or wider than the stage (gfx/gfx_screen.h). */
void swf_draw_wide(SwfPlayer *p, SwfEmit emit, void *user);
/* The same elsewhere: the stage's corner at (x, y), only what is inside clip (x0 y0 x1 y1). */
void swf_draw_at(SwfPlayer *p, float scale, float x, float y, const float clip[4], SwfEmit emit, void *user);
void swf_key(SwfPlayer *p, int code, int down);       /* ActionScript key codes */
/* The mouse at this point of the 960x544 screen; down 1 press, 0 release, -1 move. 1 = it is over something that listens to it. */
int swf_mouse(SwfPlayer *p, float x, float y, int down);
SwfVal swf_hover(SwfPlayer *p);                       /* that clip */
SwfVal swf_focus(SwfPlayer *p);                       /* what the keys are for */
SwfVal swf_under(SwfPlayer *p, float x, float y);     /* what it would be there */
const char *swf_button_at(SwfPlayer *p, float x, float y); /* a button's picture and the words beside it, there on the screen: "PS3_A", NULL = none */
int swf_box(SwfPlayer *p, SwfVal clip, float b[4]); /* where it is on that screen: x0 y0 x1 y1; 0 = it is not */
int swf_seen(SwfVal clip);                            /* it is not faded out, nor what it is in */
int swf_over(SwfPlayer *p, SwfVal clip, float x, float y); /* is this point of the 960x544 screen on the clip (its box)? */
void swf_pointer(float x, float y, SwfEmit emit, void *user); /* Amiga: an arrow with its corner there */

/* Values. Objects, arrays and strings made by the host live until the next swf_advance unless the movie keeps them. */
SwfVal swf_undef(void);
SwfVal swf_num(double n);
SwfVal swf_bool(int b);
SwfVal swf_string(SwfPlayer *p, const char *utf8);
extern const char *(*swf_say)(const char *en); /* the words for the few texts of the movies that have no "$" key; NULL = as they are */
SwfVal swf_object(SwfPlayer *p);
SwfVal swf_array(SwfPlayer *p);
void swf_push(SwfPlayer *p, SwfVal array, SwfVal v);
void swf_set(SwfPlayer *p, SwfVal obj, const char *name, SwfVal v);
SwfVal swf_get(SwfPlayer *p, SwfVal obj, const char *name);
SwfVal swf_path(SwfPlayer *p, const char *path);      /* "Menu_mc.InventoryLists_mc" from the root */
double swf_tonum(SwfPlayer *p, SwfVal v);
int swf_tobool(SwfPlayer *p, SwfVal v);
const char *swf_tostr(SwfPlayer *p, SwfVal v);        /* valid until the next swf_advance */
/* Function objects: calls path "a.b.fn" with this = a.b. Missing functions return undefined. */
SwfVal swf_call(SwfPlayer *p, const char *path, int argc, const SwfVal *argv);
SwfVal swf_method(SwfPlayer *p, SwfVal obj, const char *name, int argc, const SwfVal *argv);
typedef SwfVal (*SwfNative)(SwfPlayer *p, SwfVal self, int argc, const SwfVal *argv);
SwfVal swf_func(SwfPlayer *p, SwfNative fn);
/* GameDelegate: deliver a call the movie registered with addCallBack / answer request `id`. */
void swf_alias(SwfPlayer *p, const char *key, const char *before); /* one of the game's "$" texts gets `before` in front in this movie */
SwfVal swf_delegate(SwfPlayer *p, const char *name, int argc, const SwfVal *argv);
void swf_respond(SwfPlayer *p, SwfVal id, int argc, const SwfVal *argv);
void *swf_user(SwfPlayer *p);

typedef struct SwfStats { u32 objects, strings, heap_kb, ops, quads, errors; } SwfStats;
SwfStats swf_stats(const SwfPlayer *p);

#ifdef __cplusplus
}
#endif
