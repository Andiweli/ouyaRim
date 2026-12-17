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

#ifdef __cplusplus
}
#endif
#endif
