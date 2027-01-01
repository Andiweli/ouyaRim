/* OSTL: the beast races' tails. CONTRACT FILE (additive: no existing payload changes).
 *
 * File: an ordinary OSKP pak, `tails.osk` in the data root (optional), holding ONE entry:
 *   key = osk_path_key(OSK_TAILS_KEY_PATH), type = OSK_ASSET_RAW
 * Payload (little-endian): OskTailsHeader, OskTailsRow[row_count] (ascending key), OskTailsClip[clip_count], then the clips:
 * OSKA payloads (osk/anim.h), each 16-byte aligned.
 *
 * Skyrim plays a Khajiit's or an Argonian's tail from a project of its own (meshes/auxbones/tail): five bones, one clip for
 * most of what the body plays, under the same name. A row says which tail clip goes with a body clip. The clips' bone numbers
 * are those of the bodies' beast skeletons in anims.osk (osk/anim_sets.h: the human skeleton with TailBone01..05 after it),
 * so one is sampled into the same pose as the body's clip. */
#ifndef OSK_TAILS_H
#define OSK_TAILS_H

#include <osk/types.h>
#include <osk/le_begin.h>

#define OSK_TAILS_KEY_PATH "actors/tails.bin"
#define OSK_TAILS_MAGIC OSK_FOURCC('O', 'S', 'T', 'L')
#define OSK_TAILS_VERSION 1u
#define OSK_TAILS_BONES 5u

enum { OSK_TAIL_HOLD = 1u << 0 }; /* row: the tail clip's last pose, held (seated: how the tail lay once he sat down) */

typedef struct OskTailsHeader {
    u32 magic, version, row_count, clip_count;
    u32 idle;                    /* the clip of a body clip without a row (mt_idle) */
    u32 first_bone;              /* TailBone01's number; the others follow it */
    u32 bone[OSK_TAILS_BONES];   /* osk_anim_name_hash of the five */
    u32 total_size;
} OskTailsHeader;
OSK_STATIC_ASSERT(sizeof(OskTailsHeader) == 48, "OskTailsHeader size");

typedef struct OskTailsRow {
    u64 key;                     /* osk_path_key of the body's clip */
    u32 clip, flags;             /* OSK_TAIL_* */
} OskTailsRow;
OSK_STATIC_ASSERT(sizeof(OskTailsRow) == 16, "OskTailsRow size");

typedef struct OskTailsClip {
    u32 offset, size;            /* from the payload's start */
} OskTailsClip;

#include <osk/le_end.h>

#endif
