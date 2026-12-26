/* engine/game/scabbard (issue 4): which submeshes of a weapon mesh are its scabbard.
 *
 * Skyrim's 3rd-person weapon models carry the sheath as extra shapes ("Scb..."). A drawn weapon leaves them on the
 * hip / back, so the blade is drawn without them; drawing the whole model in the hand hid the blade inside its
 * sheath. osk-uirec already works them out for the inventory: OskRecInvm.hide (ui_records.osk) holds bits of the same
 * mesh's submeshes. The first call (game thread) reads the INVM table once and keeps only the weapons that have one,
 * by mesh key (a few KB); without ui_records.osk every mask is 0 and weapons draw whole, as before. */
#ifndef OSK_GAME_SCABBARD_H
#define OSK_GAME_SCABBARD_H

#include <osk/types.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Submesh bits (submesh < 32) of mesh `mesh_key` (osk_path_key) that are its scabbard; 0 = none / unknown. */
u32 osk_scabbard_mask(u64 mesh_key);
/* Drop the table (tests; the next call reads it again). */
void osk_scabbard_reset(void);

/* issue #4: weapon blood (osk/mesh.h OSK_SUBMESH_WEAPON_BLOOD, osk_res_mesh_blood_subs). Skyrim.esm GMSTs:
 * fWeaponBloodLifetime 10 s, fWeaponBloodFadeDuration 60 s. [ASSUMED] reading: full for the lifetime, then fading
 * out over the fade duration (the engine's falloff threshold, fWeaponBloodFalloffThreshold 0.07, is not modelled:
 * the blood thins evenly instead of shrinking from its edges). */
#define OSK_WEAPON_BLOOD_LIFETIME_S 10.f
#define OSK_WEAPON_BLOOD_FADE_S 60.f
/* The blood's alpha (OskDrawItem.tint[3]) `since` seconds after the weapon struck flesh; 0 = gone. */
static inline u8 osk_weapon_blood_alpha(f32 since) {
    if (since < OSK_WEAPON_BLOOD_LIFETIME_S) return 255;
    const f32 f = 1.f - (since - OSK_WEAPON_BLOOD_LIFETIME_S) * (1.f / OSK_WEAPON_BLOOD_FADE_S);
    return f > 0.f ? (u8)(f * 255.f) : 0;
}

#ifdef __cplusplus
}
#endif
#endif
