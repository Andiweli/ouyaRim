/* Prop animation, the pure part: OSPA payloads (osk/world_prop.h) and the parametric motion of meshes that have none.
 * No state, no allocation. The runtime around it is world_prop_anim.c. */
#ifndef OSK_WORLD_PROP_CLIP_H
#define OSK_WORLD_PROP_CLIP_H

#include <osk/records_door.h>
#include <osk/world_prop.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ---- small 3x4 helpers (row-major, column vectors; o may alias an input) ---- */
void osk_m34_mul(const f32 a[12], const f32 b[12], f32 o[12]);
void osk_m34_point(const f32 m[12], const f32 p[3], f32 o[3]);
void osk_m34_from_quat(const f32 q[4], const f32 pos[3], f32 scale, f32 o[12]);
/* The rotation of m, whose axes have the length `scale`. */
void osk_m34_to_quat(const f32 m[12], f32 scale, f32 q[4]);
void osk_quat_slerp(const f32 a[4], const f32 b[4], f32 t, f32 o[4]);
f32 osk_quat_angle(const f32 a[4], const f32 b[4]); /* radians between two orientations */

/* ---- OSPA ---- */
/* NULL unless every offset, count, name and time in the payload is sound. Payload 4-aligned. */
const OskPropAnimHeader *osk_prop_anim_bind(const void *payload, u32 size);
/* The sequence a script means by `name`: the one called so (no case), else the model's counterpart of an opening or a
 * closing word ("pull" on a lever whose sequences are "down" / "up"). NULL = the model has nothing like it. */
const OskPropSeq *osk_prop_anim_find(const OskPropAnimHeader *h, const char *name);
const char *osk_prop_anim_name(const OskPropAnimHeader *h, u32 name);
const OskPropTrack *osk_prop_anim_tracks(const OskPropAnimHeader *h, const OskPropSeq *s);
const OskPropTextKey *osk_prop_anim_text(const OskPropAnimHeader *h, const OskPropSeq *s);
/* A track's transform at time t (clamped), in the model's space. Returns 1 when it is not the identity, -1 (m is
 * nothing) when it is not to be seen then. */
int osk_prop_anim_sample(const OskPropAnimHeader *h, const OskPropTrack *t, f32 time, f32 m[12]);
/* The doors.osk row of a base ('DRAN': keys every model with an "Open" sequence has today) as an OSPA payload with the
 * sequences "open" and "close". key: OSK_DOOR_KEYS x 7 f32 per part. Returns the size; 0 = no parts (set pieces). With
 * mem NULL only the size. */
u32 osk_prop_anim_from_door(void *mem, u32 cap, const OskRecDoorAnim *a, const f32 (*key)[OSK_DOOR_KEYS][7]);

/* ---- parametric motion ----
 * A prop stands at a value v (0 = as placed); a name moves it to another one:
 *   class     v = 1 is                                         there (v = 1)             back (v = 0)
 *   LEVER     turned 50 degrees about the model's X axis       pull, down, open, play    up, close, reset; push: from
 *                                                                                        rest the other way (v = -1)
 *   PILLAR    one step (120 degrees) about its upright axis    rotate/turn/spin: one step on; with a number (stage2,
 *                                                              rotate03): to that step   reset, close
 *   SLIDE     raised by its own height (portcullis, gate)      open, raise, up, pull     close, lower, down, reset, push
 *   HINGE     swung 90 degrees about its hinge side (door)     open, pull, play          close, reset, push
 *   BRIDGE    swung 90 degrees about the edge it turns on      open, down, lower (a model that stands upright) or
 *                                                              close, up, raise (one that lies flat: v = 0 is lowered)
 * These are stand-ins with the right kind of motion, not the model's own: a payload above always wins. */
enum { OSK_PROP_AUTO = 0, OSK_PROP_LEVER, OSK_PROP_PILLAR, OSK_PROP_SLIDE, OSK_PROP_HINGE, OSK_PROP_BRIDGE,
       OSK_PROP_STILL /* takes time, moves nothing */ };
typedef struct OskPropMotion {
    u8 cls;         /* OSK_PROP_* */
    u8 axis;        /* 0 = the class's own, 1 x, 2 y, 3 z (model space) */
    u8 has_pivot;   /* pivot is given, else taken from the bounds */
    u8 flat;        /* filled in: a BRIDGE that lies lowered as it is placed */
    f32 pivot[3];   /* model space */
    f32 amount;     /* radians (SLIDE: units) at v = 1; 0 = the class's own */
    f32 seconds;    /* 0 .. 1 takes; 0 = the class's own */
} OskPropMotion;
/* What a model path or editor id sounds like ("nordicpuzzlepillar01.nif" -> PILLAR); AUTO = nothing known. */
int osk_prop_class_of(const char *model_or_edid);
/* What an animation name implies for a ref that nobody described; AUTO = nothing. */
int osk_prop_class_of_anim(const char *anim, int is_door);
/* Fills in what is 0 from the mesh's bounds (model space). */
void osk_prop_motion_fit(OskPropMotion *m, const f32 mn[3], const f32 mx[3]);
/* Where `anim` takes a prop that stands at v. Returns 0 when the name says nothing for this class (v stays). */
int osk_prop_motion_target(const OskPropMotion *m, const char *anim, f32 v, f32 *to);
/* Returns 1 when the transform is not the identity. */
int osk_prop_motion_at(const OskPropMotion *m, f32 v, f32 out[12]);

#ifdef __cplusplus
}
#endif
#endif
