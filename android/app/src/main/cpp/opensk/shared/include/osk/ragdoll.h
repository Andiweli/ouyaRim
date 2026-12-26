/* OSKG: the ragdolls of the actor skeletons. CONTRACT FILE (additive: no existing payload changes).
 *
 * File: an ordinary OSKP pak, `ragdoll.osk` in the data root (optional), holding ONE entry:
 *   key = osk_path_key(OSK_RAGDOLL_KEY_PATH), type = OSK_ASSET_RAW
 * Payload (little-endian): OskRagdollHeader, OskRagdollDef[def_count] (ascending skel_key), OskRagdollBody[body_count].
 *
 * Built offline by osk-ragdoll from the skeleton .nif of every set in osk/anim_sets.h: one rigid body (a capsule on a
 * bone) per body, tied to its parent by a ball joint with limits or a hinge. All lengths are game units in the frame
 * of the body's own bone (joint_parent, axis_parent, perp_parent: in the parent body's bone). Bodies come parents
 * first; the first one of a skeleton is its root. */
#ifndef OSK_RAGDOLL_H
#define OSK_RAGDOLL_H

#include <osk/types.h>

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

#endif
