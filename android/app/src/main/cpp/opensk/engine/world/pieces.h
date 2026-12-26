/* Set pieces (doors.osk 'DPCE', osk/records_door.h): a hallway that falls in, a bridge that breaks. What is drawn of one,
 * as entries for osk_world_set_doors. */
#pragma once
#include "world/world.h"

#include <osk/records_door.h>

/* Where piece `p` is, t (0..1) of the way through, in the model's space. `data`: the pieces' part of the lists. */
void osk_piece_at(const OskRecPieces *s, const u32 *data, u32 p, f32 t, f32 m[12]);
/* t = 0: the model as it was; 1: as it is after; between: its pieces on their way. With `near`, what the next state needs
 * is kept in memory too. Returns the entries written, at most cap. */
u32 osk_pieces_draw(const OskRecPieces *s, const u32 *data, f32 t, int near, u32 form, u32 base, const f32 world[12], f32 scale,
                    OskWorldDoor *out, u32 cap);
