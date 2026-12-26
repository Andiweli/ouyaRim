/* engine/hud internals shared by hud.c (rect HUD) and hud_art.c (baked Skyrim HUD, T-HUD). */
#ifndef OSK_ENGINE_HUD_INTERNAL_H
#define OSK_ENGINE_HUD_INTERNAL_H

#include "hud/hud.h"

int hud_art_active(void);
/* h->enemy_pct for this frame (24 fps `frames` went by): eased for the same enemy, at once for another one. */
void hud_enemy_meter(OskHud *h, const OskHudInput *in, f32 frames);
void hud_art_build(OskHud *h, const OskHudInput *in, OskHudList *o, const f32 bar_alpha[3]);

#endif
