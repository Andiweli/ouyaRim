/* OSKF: what the player sees during an animation of his (first person). CONTRACT FILE (additive).
 *
 * File: an ordinary OSKP pak, `fpcam.osk` in the data root (optional), holding ONE entry:
 *   key = osk_path_key(OSK_FPCAM_KEY_PATH), type = OSK_ASSET_RAW
 * Payload (little-endian): OskFpcamHeader, OskFpcamTrack[track_count] (ascending clip), f32 key[key_count][7].
 *
 * Built offline by `osk-anim fpcam` from the first-person animations' camera bone. A key is where the eye is and how it
 * is turned (x y z, quaternion x y z w: X right, Y ahead, Z up), in the frame of whatever the clip is played on, the
 * way the clip moves the player included. */
#ifndef OSK_FPCAM_H
#define OSK_FPCAM_H

#include <osk/types.h>
#include <osk/le_begin.h>

#define OSK_FPCAM_KEY_PATH "anim/fpcam.bin"
/* the same payload in killmoves.osk (`osk-anim killcam`): the cameras that show a finishing move, by their NIF's path, beside the one it
 * goes with, turned from its aim; "<path>#fov": x is half the picture's height one unit ahead */
#define OSK_KILLCAM_KEY_PATH "anim/killcam.bin"
#define OSK_FPCAM_MAGIC OSK_FOURCC('O', 'S', 'K', 'F')
#define OSK_FPCAM_VERSION 1u

typedef struct OskFpcamHeader {
    u32 magic, version, track_count, key_count;
} OskFpcamHeader;
OSK_STATIC_ASSERT(sizeof(OskFpcamHeader) == 16, "OskFpcamHeader size");

typedef struct OskFpcamTrack {
    u64 clip; /* osk_path_key of the third-person animation it goes with */
    u32 key_first, key_count;
    f32 hz;
    u32 pad;
} OskFpcamTrack;
OSK_STATIC_ASSERT(sizeof(OskFpcamTrack) == 24, "OskFpcamTrack size");

#include <osk/le_end.h>

#endif
