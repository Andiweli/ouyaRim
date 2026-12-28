/* OSKS skeleton + OSKA animation payloads, contract v1 (owner Agent F2, adopted by lead 2026-12-08).
 *
 * Both payloads are self-describing, little-endian, offsets (from payload start) instead of pointers,
 * every section 16-byte aligned, usable IN PLACE after one read (no fix-up pass).
 *
 * Conventions
 *  - Local bone transform = (rotation quaternion xyzw, translation xyz, uniform scale), Havok hkQsTransform
 *    semantics: v_parent = T + R * (S * v_local). Skyrim units, Z up.
 *  - Model-space matrices are 3x4 row-major acting on column vectors (D-006).
 *  - Bone names are hashed with osk_anim_name_hash() (FNV-1a 32 of the ASCII-lowercased name). NIF skin
 *    bone names ("NPC L Thigh [LThg]") hash identically, so a skinned mesh maps its palette to skeleton
 *    indices by hash (OskSkelNameLookup is sorted for binary search). Recommended: the mesh converter does
 *    this mapping offline when the actor's skeleton is known and stores skeleton indices in the palette;
 *    the runtime lookup exists for meshes shared between skeletons (armour on male/female/beast).
 */
#ifndef OSK_ANIM_FORMAT_H
#define OSK_ANIM_FORMAT_H

#include <osk/types.h>

#define OSK_SKEL_MAGIC OSK_FOURCC('O', 'S', 'K', 'S')
#define OSK_SKEL_VERSION 1
#define OSK_ANIM_MAGIC OSK_FOURCC('O', 'S', 'K', 'A')
#define OSK_ANIM_VERSION 1
#define OSK_ANIM_MAX_BONES 256
#define OSK_ANIM_NO_BONE 0xFFFFu

/* Pak asset types already reserved in pak.h: OSK_ASSET_SKELETON = 8, OSK_ASSET_ANIM = 9.
 * Keys: osk_path_key(source .hkx path), e.g. "meshes/actors/character/character assets/skeleton.hkx". */

static inline u32 osk_anim_name_hash(const char *s) {
    u32 h = 2166136261u;
    for (; *s; s++) {
        u8 c = (u8)*s;
        if (c >= 'A' && c <= 'Z') c = (u8)(c + 32);
        h ^= c;
        h *= 16777619u;
    }
    return h;
}

/* ---- OSKS skeleton --------------------------------------------------------------------------
 * Layout:
 *   OskSkelHeader
 *   s16 parent[bone_count]                 @ parent_offset   (-1 = root; parent < child always)
 *   u32 name_hash[bone_count]              @ name_hash_offset
 *   OskSkelNameLookup[bone_count]          @ lookup_offset   (sorted by hash)
 *   f32 bind[8][bone_stride]               @ bind_offset     SoA local bind pose:
 *        qx, qy, qz, qw, tx, ty, tz, s; each row bone_stride = align4(bone_count) floats
 *        (same SoA layout as the runtime pose, so a pose reset is one memcpy per row)
 *   u32 name_offset[bone_count] + chars    @ names_offset    (optional, 0 if stripped; offsets relative
 *                                                             to names_offset)
 */
typedef struct OskSkelNameLookup {
    u32 hash;
    u16 bone;
    u16 pad;
} OskSkelNameLookup;

enum {
    OSK_SKEL_F_HAS_NAMES = 1u << 0,
    /* T-CHARS4: bones [0, clip_bones) are exactly the bones (names, order, bind) of the skeleton clip_key names, and the
     * rest were appended (beast-race tail bones from skeletonbeast.nif). Clips converted against that base skeleton
     * play on this one; appended bones keep their bind pose. */
    OSK_SKEL_F_EXTENDS = 1u << 1
};

/* A bone that no clip moves: it trails behind its parent (BSLagBoneController of skeleton.nif, TESV.exe 0xb221e0;
 * osk_anim_lag). The scarves and skirt of a wisp mother, an ice wraith's body, a witchlight, dwarven machines' steam. */
typedef struct OskSkelLag {
    u16 bone, reserved;
    f32 move;             /* of the way to where it rests, a second; 0: it does not trail */
    f32 turn;             /* the same of its turning */
    f32 most;             /* units it is behind at most */
} OskSkelLag;             /* 16 B */
OSK_STATIC_ASSERT(sizeof(OskSkelLag) == 16, "OskSkelLag size");

typedef struct OskSkelHeader {
    u32 magic;            /* OSK_SKEL_MAGIC */
    u16 version;          /* OSK_SKEL_VERSION */
    u16 bone_count;       /* 1..OSK_ANIM_MAX_BONES */
    u16 bone_stride;      /* align4(bone_count) */
    u16 flags;            /* OSK_SKEL_F_* */
    u16 root_bone;        /* "NPC Root [Root]" (or bone 0) */
    u16 com_bone;         /* "NPC COM [COM ]" or OSK_ANIM_NO_BONE */
    u32 parent_offset;
    u32 name_hash_offset;
    u32 lookup_offset;
    u32 bind_offset;
    u32 names_offset;     /* 0 if absent */
    u32 names_size;
    u32 total_size;       /* payload size, for validation */
    u16 clip_bones;       /* OSK_SKEL_F_EXTENDS: bone count of the base skeleton whose clips play here (else 0) */
    u16 reserved16;
    u32 lag_offset;       /* OskSkelLag[lag_count], ascending bone; appended bones only (0 before anims 12) */
    u32 lag_count;
} OskSkelHeader;
OSK_STATIC_ASSERT(sizeof(OskSkelHeader) == 56, "OskSkelHeader size");

/* ---- OSKA animation clip ----------------------------------------------------------------------
 * Tracks are split by channel into STATIC (one value for the whole clip) and DYNAMIC (one key per
 * frame). Bones the clip does not touch, and static channels equal to the skeleton bind pose, are
 * omitted entirely (the pose keeps the bind value).
 *
 * Dynamic channels are grouped by 4 ("AoSoA4", NEON-ready). Within a frame block:
 *   rot groups  : per group  s16 x[4], y[4], z[4], w[4]          32 B  (component / 32767, normalised quat;
 *                 the converter makes consecutive keys of a track lie in the same hemisphere, so
 *                 sampling interpolates without a sign test)
 *   trans groups: per group  u16 x[4], y[4], z[4]                24 B  (v = bias + q * scale, per channel)
 *   scale groups: per group  u16 s[4]                             8 B  (s = bias + q * scale)
 * Frame blocks are frame-major (block f holds every dynamic channel at frame f; sampling at time t reads
 * blocks f and f+1, which are adjacent), each frame_stride bytes (multiple of 16).
 * Padding lanes in a group have bone = OSK_ANIM_NO_BONE and zero data.
 *
 * Sections:
 *   OskAnimHeader
 *   u16 rot_static_bone[rot_static_count]   + pad16, s16 rot_static_q[rot_static_count][4]
 *   u16 trans_static_bone[...]              + pad16, f32 trans_static_t[...][3]
 *   u16 scale_static_bone[...]              + pad16, f32 scale_static_s[...]
 *   u16 rot_dyn_bone[rot_groups*4]
 *   u16 trans_dyn_bone[trans_groups*4]      + OskAnimTransDequant[trans_groups]
 *   u16 scale_dyn_bone[scale_groups*4]      + OskAnimScaleDequant[scale_groups]
 *   frames[frame_count][frame_stride]
 *   OskAnimEvent[event_count] (sorted by time) + text pool
 *   OskAnimRootKey[root_key_count] (optional root motion; see below)
 *
 * Timing: frame i is at time i / fps; duration == (frame_count - 1) / fps (Skyrim clips repeat the
 * first pose on the last frame of loops, so a looped clip wraps at `duration` without blending
 * frame_count-1 -> 0).
 *
 * Root motion (Skyrim): animations are authored in place. "NPC Root [Root]" (bone 0) stays at the
 * origin; "NPC COM [COM ]" carries the body sway/bob. The character's displacement is NOT in the .hkx;
 * Skyrim stores it per behaviour project in meshes/animationdatasinglefile.txt keyed by clip id. osk-anim
 * resolves clip id -> .hkx through the behaviour graphs' hkbClipGenerator objects and writes it as
 * OskAnimRootKey[] (flag OSK_ANIM_F_ROOT_MOTION): model-space displacement since clip start (+Y = actor
 * forward) and yaw about +Z, linear between keys, implicit identity key at t = 0. Clip playback speed and
 * crop values from the behaviour are NOT applied (they belong to the behaviour layer).
 *
 * Events: the .hkx annotation track (FootLeft/FootRight...) merged with the behaviour clip generator's
 * triggers from animationdatasinglefile.txt (HitFrame, weaponSwing, SoundPlay.*, AttackWinStart...),
 * duplicates removed, sorted by time.
 */
enum {
    OSK_ANIM_F_ADDITIVE = 1u << 0,    /* hkaAnimationBinding blendHint == ADDITIVE (not used by Skyrim LE) */
    OSK_ANIM_F_ROOT_MOTION = 1u << 1  /* root_key_* valid */
};

typedef struct OskAnimTransDequant {
    f32 bias[3][4];   /* [axis][lane] */
    f32 scale[3][4];
} OskAnimTransDequant;
OSK_STATIC_ASSERT(sizeof(OskAnimTransDequant) == 96, "OskAnimTransDequant size");

typedef struct OskAnimScaleDequant {
    f32 bias[4];
    f32 scale[4];
} OskAnimScaleDequant;

typedef struct OskAnimEvent {
    f32 time;         /* seconds, [0, duration] */
    u32 hash;         /* osk_anim_name_hash(text before the first '.', e.g. "SoundPlay") */
    u32 text_offset;  /* full text ("SoundPlay.NPCHumanFootstep"), offset from events_text_offset */
} OskAnimEvent;

typedef struct OskAnimRootKey {
    f32 time;
    f32 pos[3];       /* model-space displacement from clip start */
    f32 yaw;          /* radians about +Z from clip start */
} OskAnimRootKey;

typedef struct OskAnimHeader {
    u32 magic;              /* OSK_ANIM_MAGIC */
    u16 version;            /* OSK_ANIM_VERSION */
    u16 flags;              /* OSK_ANIM_F_* */
    f32 duration;           /* seconds */
    f32 fps;                /* key rate */
    u32 frame_count;        /* >= 1 */
    u32 frame_stride;       /* bytes per frame block, multiple of 16 */
    u64 skeleton_key;       /* pak key of the OSKS it was converted against */
    u16 skeleton_bones;     /* bone count of that skeleton (validation) */
    u16 rot_static_count;
    u16 trans_static_count;
    u16 scale_static_count;
    u16 rot_groups;         /* dynamic rotation channels / 4 (rounded up) */
    u16 trans_groups;
    u16 scale_groups;
    u16 event_count;
    u32 rot_static_offset;  /* u16 bones, then s16[4] quats at rot_static_data */
    u32 rot_static_data;
    u32 trans_static_offset;
    u32 trans_static_data;
    u32 scale_static_offset;
    u32 scale_static_data;
    u32 rot_dyn_offset;     /* u16 bones[rot_groups*4] */
    u32 trans_dyn_offset;   /* u16 bones[trans_groups*4] */
    u32 trans_dequant_offset;
    u32 scale_dyn_offset;
    u32 scale_dequant_offset;
    u32 frames_offset;
    u32 events_offset;
    u32 events_text_offset;
    u32 root_key_offset;
    u32 root_key_count;
    u32 total_size;
    u32 reserved[3];
} OskAnimHeader;
OSK_STATIC_ASSERT(sizeof(OskAnimHeader) == 128, "OskAnimHeader size");

#endif
