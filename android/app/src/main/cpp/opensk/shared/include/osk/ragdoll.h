/* OSKG: the ragdolls of the actor skeletons. CONTRACT FILE (additive: no existing payload changes).
 *
 * File: an ordinary OSKP pak, `ragdoll.osk` in the data root (optional), holding ONE entry:
 *   key = osk_path_key(OSK_RAGDOLL_KEY_PATH), type = OSK_ASSET_RAW
 * Payload (little-endian): OskRagdollHeader, OskRagdollDef[def_count] (ascending skel_key), OskRagdollBody[body_count].
 *
 * Built offline by osk-ragdoll from the skeleton .nif of every set in osk/anim_sets.h: one rigid body (a capsule on a
 * bone) per body, tied to its parent by a ball joint with limits or a hinge. All lengths are game units in the frame
 * of the body's own bone (joint_parent, axis_parent, perp_parent: in the parent body's bone). Bodies come parents
 * first; the first one of a skeleton is its root.
 *
 * A second entry (optional), key = osk_path_key(OSK_RAGDOLL_POSES_KEY_PATH): how the placed dead lie (ACHR XRGD), as the level
 * designers left them. Payload: OskRagdollPosesHeader, OskRagdollPoseSkel[skel_count] (ascending skel_key), u32 bone[bone_count],
 * OskRagdollPose[pose_count] (ascending ref), s16 rot[rot_count][3]. */
#ifndef OSK_RAGDOLL_H
#define OSK_RAGDOLL_H

#include <osk/types.h>
#include <osk/le_begin.h>

#define OSK_RAGDOLL_KEY_PATH "actors/ragdoll.bin"
#define OSK_RAGDOLL_MAGIC OSK_FOURCC('O', 'S', 'K', 'G')
#define OSK_RAGDOLL_VERSION 1u
#define OSK_RAGDOLL_MAX_BODIES 48u

enum { OSK_RAGJ_NONE = 0, OSK_RAGJ_BALL = 1, OSK_RAGJ_LIMITED = 2, OSK_RAGJ_HINGE = 3 };

typedef struct OskRagdollHeader {
    u32 magic, version, def_count, body_count;
} OskRagdollHeader;
OSK_STATIC_ASSERT(sizeof(OskRagdollHeader) == 16, "OskRagdollHeader size");

typedef struct OskRagdollDef {
    u64 skel_key; /* osk_path_key of the set's skeleton .hkx (osk/anim_sets.h) */
    u32 body_first, body_count;
} OskRagdollDef;
OSK_STATIC_ASSERT(sizeof(OskRagdollDef) == 16, "OskRagdollDef size");

typedef struct OskRagdollBody {
    u32 bone;          /* osk_anim_name_hash(bone name) */
    s16 parent;        /* body index within the skeleton, -1 for the root */
    u8 joint, pad;     /* OSK_RAGJ_* */
    f32 a[3], b[3], radius; /* the capsule */
    f32 com[3], mass;
    f32 joint_child[3], joint_parent[3];
    f32 axis_child[3], perp_child[3], axis_parent[3], perp_parent[3]; /* LIMITED: twist axis, plane; HINGE: axis, zero direction */
    f32 limit[5]; /* LIMITED: cone, plane min / max, twist min / max; HINGE: min, max (radians) */
} OskRagdollBody;
OSK_STATIC_ASSERT(sizeof(OskRagdollBody) == 144, "OskRagdollBody size");

#define OSK_RAGDOLL_POSES_KEY_PATH "actors/ragdoll_poses.bin"
#define OSK_RAGDOLL_POSES_MAGIC OSK_FOURCC('O', 'S', 'K', 'L')
#define OSK_RAGDOLL_POSES_VERSION 1u
#define OSK_RAGDOLL_POSE_OWN 0xFFFFFFFFu

typedef struct OskRagdollPosesHeader {
    u32 magic, version, skel_count, bone_count, pose_count, rot_count, pad[2];
} OskRagdollPosesHeader;
OSK_STATIC_ASSERT(sizeof(OskRagdollPosesHeader) == 32, "OskRagdollPosesHeader size");

typedef struct OskRagdollPoseSkel { /* the bones a pose turns, in its order; [0] is the root body's */
    u64 skel_key;
    u32 plain;      /* 1: its bodies name no body parts (an animal): any pose of that many bones may be its own */
    u16 bone_first; /* osk_anim_name_hash(bone name) */
    u16 bone_count;
} OskRagdollPoseSkel;
OSK_STATIC_ASSERT(sizeof(OskRagdollPoseSkel) == 16, "OskRagdollPoseSkel size");

/* The root body's bone is at the reference's own position and turned in its heading; every other bone is turned in its parent
 * bone. rot: x, y, z of the unit quaternion * 32767, w >= 0. */
typedef struct OskRagdollPose {
    u32 ref, skel; /* skel: which skeleton's bones rot turns (an older file of the game's had the tail of the beast races on
                    * everybody: such a pose goes by the names); OSK_RAGDOLL_POSE_OWN = the actor's own, if it is a plain one */
    u32 rot_first, rot_count;
} OskRagdollPose;
OSK_STATIC_ASSERT(sizeof(OskRagdollPose) == 16, "OskRagdollPose size");
#include <osk/le_end.h>

#endif
