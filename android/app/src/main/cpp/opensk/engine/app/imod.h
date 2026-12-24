/* Imagespace modifiers (IMAD) at run time: ImageSpaceModifier.Apply / ApplyCrossFade / PopTo / Remove /
 * RemoveCrossFade from scripts. Each applied modifier plays its key frames (records.osk 'IMAD', osk/records_magic.h)
 * and the modifiers in effect are combined into one OskEnvImod (the env module folds it into the sun, the sky and the
 * colour grade) plus a screen colour overlay (the fade colour, drawn over everything by the renderer).
 *
 * Tracks the renderer has no pass for (blur, double vision, radial blur, depth of field, motion blur) are counted in
 * the fidelity ledger ("approx imad.<track>") when a modifier in effect uses them. */
#ifndef OSK_APP_IMOD_H
#define OSK_APP_IMOD_H

#include <osk/types.h>
#include "env/env.h"

enum { OSK_IMOD_APPLY = 1, OSK_IMOD_REMOVE, OSK_IMOD_POPTO, OSK_IMOD_APPLY_XFADE, OSK_IMOD_REMOVE_XFADE };

/* `table` = the records.osk IMAD table (NULL: every call is a no-op counted in the ledger). */
void osk_imod_init(const void *table);
void osk_imod_reset(void);

/* op OSK_IMOD_*: APPLY (value = strength), REMOVE, POPTO (form -> other at strength value), APPLY_XFADE / REMOVE_XFADE
 * (value = cross-fade seconds). */
void osk_imod_op(int op, u32 form, u32 other, f32 value);

/* Advances the modifiers by dt and fills the combined result (out->active = 0 when nothing is in effect). overlay =
 * rgba of the screen colour overlay. Returns the number of modifiers in effect. */
u32 osk_imod_update(f32 dt, OskEnvImod *out, f32 overlay[4]);

#endif
