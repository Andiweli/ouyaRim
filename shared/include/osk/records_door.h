/* Doors that swing (osk-doors -> doors.osk): what moves in a DOOR base's model when it opens.
 *
 * A model's "Open" sequence turns some of its nodes. Each topmost such node becomes a mesh of its own (a part, in the
 * model's space as it is shut); the rest, if any, is the frame. A part at time t of the opening is drawn at
 * reference * part transform(t); the Close sequence is the opening backwards.
 *
 * Some scripted models rest the other way round: the retractable bridges and the PortGatePole03s lie in the NIF as their
 * "lower" / "open" animation leaves them, and a script's OnLoad raises or shuts them. Their keys are kept backwards
 * (OSK_DOORF_REVERSED: t = 0 the model as it is = lowered / open, t = 1 raised / shut), so that one nobody touched stands
 * as its model has it. Raised, it is in the way: each part's own collision (in the model's space, under the collision
 * key of the part's mesh) goes where the part is.
 *
 * Tables in doors.osk (osk/records.h):
 *   'DRAN' key = DOOR/ACTI/FURN form   row = OskRecDoorAnim    lists = OSK_DOOR_KEYS x 7 f32 bits a part (position, quaternion xyzw)
 *   'DROP' key = REFR form         row = u32 1             doors that stand open when the game begins (ONAM)
 *   'DXAP' key = REFR form         row = OskRecList        lists = {REFR, DOOR base, f32 delay}: doors that are not scripted
 *                                                          and open when the key (a lever, a chain) is used
 *   'DWAL' key = REFR form         row = u32 layer         CollisionMarker boxes a person runs into (invisible walls)
 */
#pragma once
#include <osk/types.h>

#define OSK_DOOR_PARTS 12
#define OSK_DOOR_KEYS 9 /* evenly spread over the opening, shut first */

enum { /* DOOR FNAM */
    OSK_DOORF_AUTOMATIC = 2, OSK_DOORF_HIDDEN = 4, OSK_DOORF_MINIMAL = 8, OSK_DOORF_SLIDING = 16,
    OSK_DOORF_WALL = 32 /* not a door: a wall a dragon comes through (FURN), opened once */,
    OSK_DOORF_SCRIPTED = 64 /* not a door: a gate, a bridge, a lever; a script's PlayAnimation moves it */,
    OSK_DOORF_REVERSED = 128 /* scripted, and the model rests open / lowered: t = 1 is shut / raised */
};

typedef struct OskRecDoorPart {
    u32 mesh[2];    /* mesh key, low word first */
    u32 keys;       /* first f32 in the lists */
    u32 pad;
    f32 sphere[4];  /* shut, in the model's space */
} OskRecDoorPart;   /* 32 B */

typedef struct OskRecDoorAnim {
    u32 flags;              /* OSK_DOORF_* */
    f32 open_s, close_s;    /* how long it takes */
    u32 open_sound, close_sound; /* SNDR */
    u32 parts;
    u32 frame[2];           /* mesh key of what does not move (0 = nothing); its collision has the mesh's collision key */
    f32 frame_sphere[4];
    OskRecDoorPart part[OSK_DOOR_PARTS];
} OskRecDoorAnim;           /* 304 B */
OSK_STATIC_ASSERT(sizeof(OskRecDoorAnim) == 432, "OskRecDoorAnim size");
