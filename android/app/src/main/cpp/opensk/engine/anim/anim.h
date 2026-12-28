/* engine/anim: in-place skeleton (OSKS) + clip (OSKA) runtime. Portable C11, no allocation anywhere:
 * payloads are used where they were loaded, poses / matrices live in caller-provided memory.
 *
 * Typical per-character frame (see docs/anim/README.md):
 *     osk_anim_pose_bind(&skel, &pose);              // bind pose (bones the clip does not drive)
 *     osk_anim_sample(&walk, t, &pose);              // overwrite the clip's channels
 *     osk_anim_events(&walk, t_prev, dt, 1, cb, me); // footsteps etc.
 *     osk_anim_model_matrices(&skel, &pose, mtx);    // 3x4 row-major, column vectors (D-006)
 * Two-clip blend: sample into pose A and pose B, then osk_anim_blend(&A, &A, &B, w, skel.bone_count).
 *
 * Thread safety: everything is reentrant (pure functions over const payloads); animation jobs can run on
 * worker cores with one pose scratch per job.
 */
#ifndef OSK_ANIM_H
#define OSK_ANIM_H

#include "anim/anim_format_inc.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Pose arrays hold OSK_ANIM_MAX_BONES bones plus a 4-lane sink that absorbs writes of padding lanes
 * (bone == OSK_ANIM_NO_BONE), so the sampling loop has no per-lane branch. */
#define OSK_ANIM_POSE_CAP (OSK_ANIM_MAX_BONES + 4)
#define OSK_ANIM_SINK OSK_ANIM_MAX_BONES

typedef struct OskAnimSkeleton {
    const OskSkelHeader *hdr;
    const s16 *parent;
    const u32 *name_hash;
    const OskSkelNameLookup *lookup;
    const f32 *bind; /* 8 rows (qx qy qz qw tx ty tz s) of bone_stride floats */
    u64 key;        /* pak key of the OSKS */
    u32 bone_count;
    u32 bone_stride;
    const OskSkelLag *lag; /* what trails behind (osk_anim_lag) */
    u32 lag_count;
} OskAnimSkeleton;

typedef struct OskAnimClip {
    const OskAnimHeader *hdr;
    const u8 *base;
    f32 duration;
    f32 fps;
    u32 frame_count;
    const u16 *track_bones[6]; /* static and dynamic rotation, translation and scale indices */
    u16 *remap;                /* caller-owned track tables, NULL for the in-place view */
    const OskSkelHeader *remapped_for;
    u64 key;                   /* its pak key, when whoever bound it has said so (game/tails.h) */
} OskAnimClip;

/* Local-space pose, SoA (NEON-friendly). ~8.3 KB; keep one per sampled clip per job. */
typedef struct OskAnimPose {
    f32 qx[OSK_ANIM_POSE_CAP], qy[OSK_ANIM_POSE_CAP], qz[OSK_ANIM_POSE_CAP], qw[OSK_ANIM_POSE_CAP];
    f32 tx[OSK_ANIM_POSE_CAP], ty[OSK_ANIM_POSE_CAP], tz[OSK_ANIM_POSE_CAP];
    f32 s[OSK_ANIM_POSE_CAP];
} OskAnimPose;

#define OSK_ANIM_LAGS 32
typedef struct OskAnimLagState { f32 pos[3], q[4]; } OskAnimLagState; /* where a trailing bone is, in the world */

/* 3x4 row-major affine acting on column vectors: [r00 r01 r02 tx | r10 r11 r12 ty | r20 r21 r22 tz]. */
typedef f32 OskAnimMat34[12];

/* 1 when the NEON sampling path is compiled in (define OSK_ANIM_SCALAR to force scalar). */
int osk_anim_simd(void);
/* T-NEON2 (cpu_opt.txt / OSK_CPU_OPT): default-OFF toggle for NEON blend, model-matrix and skin-matrix paths. */
void osk_anim_set_neon_opt(int on);
int osk_anim_neon_opt(void);

/* Validates a payload (bounds of every section) and fills the view. Payload must stay resident.
 * Required alignment: 4 bytes (16 recommended). */
OskResult osk_anim_skeleton_bind(OskAnimSkeleton *out, const void *payload, u32 size, u64 key);
OskResult osk_anim_clip_bind(OskAnimClip *out, const void *payload, u32 size);
/* A raw view requires the clip's source skeleton in order to verify the target's bone order.
 * A remapped view matches the exact target it was prepared for (source may be NULL). */
int osk_anim_clip_matches(const OskAnimClip *c, const OskAnimSkeleton *source, const OskAnimSkeleton *target);

/* Prepare a view for target from the original track indices, even if in is already remapped. out may alias in.
 * When the bone order differs, storage must hold osk_anim_clip_remap_bytes(in) bytes and out->remap will point to it.
 * Pass NULL storage to try the in-place view. Failure leaves out untouched. */
u32 osk_anim_clip_remap_bytes(const OskAnimClip *c);
int osk_anim_clip_remap(OskAnimClip *out, const OskAnimClip *in, const OskAnimSkeleton *source,
                        const OskAnimSkeleton *target, u16 *storage);

/* Bone index for osk_anim_name_hash(name), or -1. Binary search over the sorted lookup table. */
int osk_anim_skeleton_find(const OskAnimSkeleton *s, u32 name_hash);

/* Resets every bone of `pose` to the bind pose. */
void osk_anim_pose_bind(const OskAnimSkeleton *s, OskAnimPose *pose);

/* Wraps (loop) or clamps (no loop) an unbounded time into [0, duration]. */
f32 osk_anim_time(const OskAnimClip *c, f32 t, int loop);

/* Samples the clip at time t (clamped to [0, duration]) and overwrites the channels it animates. Linear
 * interpolation between keys, nlerp for rotations. Bones the clip does not animate are left untouched. */
void osk_anim_sample(const OskAnimClip *c, f32 t, OskAnimPose *pose);

/* out = blend(a, b, w) for bones [0, bone_count): nlerp (shortest arc) rotations, lerp translation/scale.
 * w = 0 -> a, w = 1 -> b. out may alias a or b. */
void osk_anim_blend(OskAnimPose *out, const OskAnimPose *a, const OskAnimPose *b, f32 w, u32 bone_count);

/* Model-space bone matrices (parents before children, as stored). out[bone_count]. */
void osk_anim_model_matrices(const OskAnimSkeleton *s, const OskAnimPose *pose, OskAnimMat34 *out);
/* The bones that trail (skeleton->lag), after everything else has moved the others: `world` places the model (one scale), st
 * [lag_count] keeps where they are from call to call, dt seconds since the last one (<= 0: they start where they rest). */
void osk_anim_lag(const OskAnimSkeleton *s, OskAnimLagState *st, const f32 world[12], f32 dt, OskAnimMat34 *model);

/* Skinning palette: out[i] = model[palette_bone[i]] * inv_bind[i] (inv_bind from the mesh's skin data). */
void osk_anim_skin_matrices(const OskAnimMat34 *model, const u16 *palette_bone, const OskAnimMat34 *inv_bind,
                            u32 count, OskAnimMat34 *out);

/* Event dispatch over the playback interval [t0, t0 + dt) (dt >= 0, t0 in [0, duration]).
 * loop != 0: the interval wraps at duration (an event at `duration` fires as the loop wraps; at most 8 wraps
 * per call). loop == 0: the interval is clamped to [0, duration] and an event exactly at `duration` fires
 * when the interval reaches the end. Returns the number of events fired. */
typedef void (*OskAnimEventFn)(void *user, const OskAnimEvent *ev, const char *text);
u32 osk_anim_events(const OskAnimClip *c, f32 t0, f32 dt, int loop, OskAnimEventFn fn, void *user);
const char *osk_anim_event_text(const OskAnimClip *c, const OskAnimEvent *ev);

/* Local transform of one bone at time t (q xyzw, t xyz); returns 0 when the clip leaves that bone at the
 * skeleton bind value (outputs untouched). Linear scan of the channel tables: for single bones (root
 * motion, IK targets), not for whole poses. */
int osk_anim_sample_bone(const OskAnimClip *c, u32 bone, f32 t, f32 q[4], f32 tr[3]);

/* Root motion over [t0, t0 + dt): model-space displacement and yaw delta (radians about +Z).
 * Uses the clip's root keys when OSK_ANIM_F_ROOT_MOTION is set, else the animated translation/yaw of the
 * skeleton's root bone ("NPC Root [Root]"). Skyrim LE clips are authored in place (their root bone is static;
 * real displacement lives in animationdatasinglefile.txt), so expect ~0 until the converter imports that. */
void osk_anim_root_motion(const OskAnimClip *c, const OskAnimSkeleton *s, f32 t0, f32 dt, int loop, f32 dpos[3],
                          f32 *dyaw);

#ifdef __cplusplus
}
#endif

#endif
