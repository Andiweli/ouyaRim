/* engine/hud (Agent G1): Skyrim-style HUD layout (compass strip with direction letters and markers, health/magicka/
 * stamina bars that fade out when full, crosshair, activation prompt, enemy health bar, objective line).
 * Platform-free: osk_hud_build() turns game state into a list of screen-space rects + text lines (960x544 pixels,
 * colours 0xAABBGGRR like osk_gfx_debug_text). The Vita app draws them with osk_gfx_rect() / osk_gfx_debug_text();
 * host tests inspect the list directly. No allocation; state (fade timers) lives in OskHud. */
#ifndef OSK_ENGINE_HUD_H
#define OSK_ENGINE_HUD_H

#include <osk/types.h>

#ifdef __cplusplus
extern "C" {
#endif

#define OSK_HUD_W 960
#define OSK_HUD_H 544
#define OSK_HUD_MAX_RECTS 96
#define OSK_HUD_MAX_TEXTS 24
#define OSK_HUD_MAX_MARKERS 16
#define OSK_HUD_TEXT_LEN 64
#define OSK_HUD_GLYPH_W 12  /* osk_gfx_debug_text: 6x8 cells at 2x */
#define OSK_HUD_GLYPH_H 16
#define OSK_HUD_MAX_QUADS 640 /* T-HUD baked art: sprites + Skyrim-font glyphs */

enum { OSK_HUD_MARK_QUEST = 0, OSK_HUD_MARK_ENEMY = 1, OSK_HUD_MARK_DOOR = 2 };

typedef struct OskHudMarker {
    f32 bearing;   /* world direction from the player, radians (0 = +Y north, clockwise) */
    u8 kind;       /* OSK_HUD_MARK_* */
    u8 pad[3];
} OskHudMarker;

typedef struct OskHudInput {
    f32 dt;
    f32 view_yaw;                 /* camera heading, radians (0 = north, clockwise) */
    f32 av[3];                    /* health, magicka, stamina fractions 0..1 */
    u8 crosshair;                 /* 1: draw the crosshair (first person or aiming) */
    u8 in_combat;                 /* bars stay visible in combat */
    u8 hidden;                    /* nothing at all (menus, loading) */
    u8 dead;
    const char *prompt;           /* activation prompt ("~ Open door"), NULL none */
    const char *objective;        /* active quest objective line, NULL none */
    const char *enemy_name;       /* enemy health bar (last target hit), NULL none */
    f32 enemy_health;             /* 0..1 */
    const OskHudMarker *markers;
    u32 marker_count;
    f32 shout;                    /* shout recharge 0..1 (T-HUD art only); has_shout = 0: drawn full */
    u8 has_shout;
    const char *location;         /* location name banner when entering (T-HUD art only), NULL none */
    const char *subtitle;         /* dialogue subtitle line, NULL none */
    int sneaking;                 /* sneak eye shown (T-HUD art only) */
    f32 detection;                /* 0 hidden .. 1 detected (engine/game/stealth.h) */
    const char *sneak_label;      /* "[HIDDEN]" / "[CAUTION]" / "[DETECTED]", NULL none */
} OskHudInput;

typedef struct OskHudRect { s16 x, y, w, h; u32 rgba; } OskHudRect;
typedef struct OskHudText { s16 x, y; u32 rgba; char text[OSK_HUD_TEXT_LEN]; } OskHudText;

/* T-HUD: textured quad from the baked hud.osk (image = index into the file's images: 0 art atlas, 1 glyph atlas). */
typedef struct OskHudQuad {
    f32 x, y, w, h;     /* screen pixels */
    f32 u0, v0, u1, v1; /* 0..1 of the image */
    u32 rgba;           /* modulation, 0xAABBGGRR */
    u32 image;
} OskHudQuad;

typedef struct OskHudList {
    OskHudRect rects[OSK_HUD_MAX_RECTS];
    OskHudText texts[OSK_HUD_MAX_TEXTS];
    u32 rect_count, text_count;
    OskHudQuad quads[OSK_HUD_MAX_QUADS]; /* drawn before rects and texts */
    u32 quad_count;
} OskHudList;

/* Quest update notification (HUDMenu QuestNotification): an animated title ("STARTED: UNBOUND"), then up to three
 * objective lines that slide in under it. */
#define OSK_HUD_NOTES 4
#define OSK_HUD_NOTE_OBJ 3
typedef struct OskHudNote {
    char title[OSK_HUD_TEXT_LEN * 2];                 /* "" = objectives only (ShowNotification with no text) */
    char obj[OSK_HUD_NOTE_OBJ][OSK_HUD_TEXT_LEN * 2];
    u8 obj_count;
} OskHudNote;

typedef struct OskHud {
    f32 bar_alpha[3];    /* current opacity of each bar */
    f32 full_t[3];       /* seconds the bar has been full */
    f32 last[3];
    f32 enemy_t;         /* seconds since the enemy bar was last fed */
    f32 msg_t;           /* seconds since the objective notification changed */
    char msg[OSK_HUD_TEXT_LEN * 2];
    char last_objective[OSK_HUD_TEXT_LEN * 2];
    f32 loc_t;
    char last_location[OSK_HUD_TEXT_LEN];
    OskHudNote notes[OSK_HUD_NOTES]; /* FIFO, notes[0] showing */
    u32 note_count;
    f32 note_t;          /* seconds into notes[0] */
    f32 sneak_a;         /* sneak eye opacity (StealthMeterInstance FadeIn / FadeOut, 5 frames each) */
} OskHud;

void osk_hud_init(OskHud *h);
/* T-HUD: use the baked Skyrim HUD (hud.osk, shared/include/osk/hud.h; `file` stays owned by the caller and must
 * outlive its use). Returns 0, or -1 when the file is not a valid OSKU v1 (the rect HUD stays in use). NULL
 * restores the rect HUD. Process-wide (one HUD). */
int osk_hud_set_art(const void *file, u32 size);
/* The validated art file (NULL when none): the app uploads its images (OskHudFile images_off) once. */
const void *osk_hud_art(void);
/* Width in pixels of `s` in the baked font closest to `px` (0 without art). */
f32 osk_hud_text_width(const char *font, f32 px, const char *s);
/* Appends the glyph quads of `s` in the baked font closest to `px` to `o` (box x, y = top-left, width w; align 0 left,
 * 1 right, 2 centre), for menus / subtitles in the original font. Returns 0, or -1 without art. */
int osk_hud_text(OskHudList *o, const char *font, f32 px, f32 x, f32 y, f32 w, int align, u32 rgba, const char *s);
/* Same, in a baked text box of the original layout ("text_subtitle", "text_rollover", ...; colour 0 = the box's). */
int osk_hud_anchor_text(OskHudList *o, const char *anchor, u32 rgba, const char *s);
/* Queues a quest update: `status` ("Started", "Completed", "Failed"; GMST sHUDStarted/sHUDCompleted/sHUDFailed) and
 * the quest name make the title "STATUS: NAME" (NULL/"" status = the name alone; NULL/"" name = objectives only), then
 * up to OSK_HUD_NOTE_OBJ new objective texts. Objectives-only updates join a queued note that has room. Shown one at a
 * time with the original timing (baked HUD only; the rect HUD shows the objective line). Returns 0, -1 when full. */
int osk_hud_quest_update(OskHud *h, const char *quest_name, const char *status, const char *const *objectives,
                         u32 objective_count);
/* Builds this frame's primitives (draw order = list order: rects, then texts). */
void osk_hud_build(OskHud *h, const OskHudInput *in, OskHudList *out);
/* Compass helper (exposed for tests): screen x of a bearing, or -1 when outside the strip. */
int osk_hud_compass_x(f32 view_yaw, f32 bearing);

#ifdef __cplusplus
}
#endif

#endif
