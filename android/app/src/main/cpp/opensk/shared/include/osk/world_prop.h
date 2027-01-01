/* OSPA: keyframed prop animation of one mesh (a NIF's NiControllerManager sequences), contract v1.
 *
 * Levers, gates, pillars, bridges, trap doors: what a script's PlayAnimation / PlayGamebryoAnimation plays on a placed
 * ACTI / DOOR / MSTT / STAT. The runtime is engine/world/world_prop_anim.c; without a payload for a mesh it falls back
 * to parametric motion (engine/world/prop_clip.h), so a converter can add payloads mesh by mesh.
 *
 *   key  = osk_prop_anim_key(mesh_key), mesh_key = osk_path_key("meshes/....nif") (the OSKM key of the placed mesh)
 *   type = OSK_ASSET_RECORDS
 *
 * Payload (little-endian, offsets from the payload start, every section 4-aligned, usable in place):
 *   OskPropAnimHeader
 *   OskPropSeq[seq_count]        @ seq_offset
 *   OskPropTrack[track_count]    @ track_offset   (a sequence owns track_first .. + track_count)
 *   OskPropKey[key_count]        @ key_offset     (a track owns key_first .. + key_count, times not decreasing)
 *   OskPropTextKey[text_count]   @ text_offset    (a sequence owns text_first .. + text_count, times not decreasing)
 *   char names[names_size]       @ names_offset   (NUL-terminated strings; the last byte is 0)
 *
 * What a converter writes:
 *   - One OskPropSeq per NiControllerSequence; `name` as in the NIF (looked up without case). Times start at 0:
 *     subtract the sequence's start time and divide by its frequency. CYCLE_LOOP -> OSK_PROP_SEQ_LOOP.
 *   - A key is the node's transform RELATIVE TO THE MODEL AS IT LIES IN THE NIF, in the model's space:
 *         delta(t) = node_to_model(t) * inverse(node_to_model(rest)),   drawn at  reference * delta(t)
 *     (the convention of doors.osk 'DRAN', osk/records_door.h). Identity = the mesh as it is placed.
 *   - The whole model moves as one: a single track with mesh = {0, 0}.
 *   - Only some nodes move: one track per topmost moving node with that node's own mesh (and, for what one bumps into,
 *     a collision payload under osk_collision_key of it), plus one track with key_count 0 for what stands still. Every
 *     sequence lists all of them, in the same order: the tracks of the current sequence are all that is drawn.
 *   - NiTextKeyExtraData other than "start" / "end" -> OskPropTextKey (the runtime reports the end itself).
 */
#ifndef OSK_WORLD_PROP_FORMAT_H
#define OSK_WORLD_PROP_FORMAT_H

#include <osk/hash.h>
#include <osk/pak.h>
#include <osk/types.h>
#include <osk/le_begin.h>

#define OSK_PROP_ANIM_MAGIC OSK_FOURCC('O', 'S', 'P', 'A')
#define OSK_PROP_ANIM_VERSION 1
#define OSK_PROP_TRACKS 48 /* most tracks of one sequence */
#define OSK_PROP_REST "@rest" /* a sequence of that name: how it stands before anything was played, where that is not how the model lies */

static inline u64 osk_prop_anim_key(u64 mesh_key) {
    return osk_synth_key(OSK_ASSET_RECORDS, OSK_PROP_ANIM_MAGIC, (u32)mesh_key, (u32)(mesh_key >> 32));
}

typedef struct OskPropAnimHeader {
    u32 magic;
    u16 version, flags; /* OSK_PROP_ANIM_* */
    u32 total_size;
    u32 seq_count, seq_offset;
    u32 track_count, track_offset;
    u32 key_count, key_offset;
    u32 text_count, text_offset;
    u32 names_size, names_offset;
} OskPropAnimHeader; /* 52 B */
enum { OSK_PROP_ANIM_OWN = 1u << 0 /* a Havok graph's, whole: a sequence for each state of 'PGRF', with its times and events; nothing of the engine's goes over it */ };

enum { OSK_PROP_SEQ_LOOP = 1u << 0, OSK_PROP_SEQ_LAST = 1u << 1 /* its graph hears nothing more after this one */,
       OSK_PROP_SEQ_BLEND_SHIFT = 8 /* flags >> this: sixteenths of a second in which it comes over from where it stood */ };
typedef struct OskPropSeq {
    u32 name;       /* offset in names[] */
    f32 duration;   /* seconds */
    u16 flags;      /* OSK_PROP_SEQ_* */
    u16 track_count;
    u32 track_first;
    u32 text_first, text_count;
} OskPropSeq; /* 24 B */

enum {
    OSK_PROP_TRACK_PASSABLE = 1u << 0, /* never in the way while the prop is away from its rest pose (a door leaf) */
    OSK_PROP_TRACK_LIT = 1u << 1 /* its material changes with the sequence, on the sequence's clock: drawn so even where nothing moves */
};
typedef struct OskPropTrack {
    u32 mesh[2];    /* mesh key, low word first; {0, 0} = the placed mesh itself */
    f32 sphere[4];  /* bounding sphere at rest, model space (unused for {0, 0}) */
    u32 key_first, key_count; /* 0 keys = does not move */
    u32 flags;      /* OSK_PROP_TRACK_* */
} OskPropTrack; /* 36 B */

typedef struct OskPropKey {
    f32 t;
    f32 pos[3];
    f32 rot[4];     /* quaternion xyzw */
    f32 scale;      /* 1 = as it is; under 0.5 = not there (nothing is drawn, nothing in the way) */
} OskPropKey; /* 36 B */

typedef struct OskPropTextKey {
    f32 t;
    u32 name;       /* offset in names[] */
} OskPropTextKey; /* 8 B */

OSK_STATIC_ASSERT(sizeof(OskPropAnimHeader) == 52, "OskPropAnimHeader size");
OSK_STATIC_ASSERT(sizeof(OskPropSeq) == 24, "OskPropSeq size");
OSK_STATIC_ASSERT(sizeof(OskPropTrack) == 36, "OskPropTrack size");
OSK_STATIC_ASSERT(sizeof(OskPropKey) == 36, "OskPropKey size");
OSK_STATIC_ASSERT(sizeof(OskPropTextKey) == 8, "OskPropTextKey size");

#include <osk/le_end.h>

#endif
