/* engine/hud internals shared by hud.c (rect HUD) and hud_art.c (baked Skyrim HUD, T-HUD). */
#ifndef OSK_ENGINE_HUD_INTERNAL_H
#define OSK_ENGINE_HUD_INTERNAL_H

#include "hud/hud.h"

#include "core/letters.h"
#include <osk/hud.h>

/* A letter of the baked font `f` (glyphs `all`, pictures `im`), or of the ones for all fonts (osk/letters.h). */
typedef struct HudGlyph {
    f32 advance, x, y, w, h; /* from the pen on the baseline; w 0 = a blank */
    f32 u0, v0, u1, v1;
    u32 image;
} HudGlyph;
int hud_glyph(const OskHudFont *f, const OskHudGlyph *all, const OskHudImage *im, u32 code, HudGlyph *o);
void hud_glyph_quad(OskHudList *o, const HudGlyph *g, u32 image_base, f32 x, f32 y, u32 rgba);
/* May a line end before letter `c` that follows `prev`? 1 = here, and a blank `c` is left out. */
static inline int hud_break(u32 prev, u32 c) { return c == ' ' || c == 0x3000u || osk_letter_break(prev, c); }
/* past the blanks a line ended with */
static inline const char *hud_line_start(const char *s) {
    for (;; s++) {
        if ((u8)s[0] == 0xE3u && (u8)s[1] == 0x80u && (u8)s[2] == 0x80u) s += 2;
        else if (*s != ' ' && *s != '\n') return s;
    }
}

int hud_art_active(void);
/* h->enemy_pct for this frame (24 fps `frames` went by): eased for the same enemy, at once for another one. */
void hud_enemy_meter(OskHud *h, const OskHudInput *in, f32 frames);
void hud_art_build(OskHud *h, const OskHudInput *in, OskHudList *o, const f32 bar_alpha[3]);

#endif
