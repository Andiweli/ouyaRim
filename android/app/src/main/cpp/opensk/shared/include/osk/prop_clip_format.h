/* Prop clips (osk-doors -> doors.osk): what every named sequence (NiControllerManager / NiControllerSequence) of a placed
 * model does to its nodes: the clip's name, how long it takes, and each node's way. C11 / C++17, little-endian, used in
 * place. Additive: the other tables of doors.osk are as before, and a reader that does not know these two ignores them.
 * The engine's copy (engine/app/prop_clips.h reads it) of tools/oskc/prop_clip_format.h, word for word and with the same
 * guard, so that a file which includes both sees it once. Change both.
 *
 *   'PCLP' key = base form (DOOR ACTI TACT MSTT FURN CONT FLOR LIGH STAT)   row = OskRecPropModel
 *          lists (u32 units; every `first` below is an index of one u32, models with the same file share theirs):
 *          OskRecPropClip[], OskRecPropNode[], OskRecPropText[]
 *   'PCLS' string pool as 'STRP' (row_size 1, rows = bytes, offset 0 = "")
 *
 *   'PNOD' key = base form   row = OskRecList in entries of OSK_PROP_PART_U32S: OskRecPropPart[], the models of which a clip
 *          moves only a piece (the lid of a chest, a drawer): a mesh for each node that moves, then what stands still (name 0).
 *          Those with a `clip` are for that clip alone, whose light they hold: the material's animation runs on the clip's own
 *          clock (a standing stone's beam, a shrine); it is drawn with them even where nothing moves. After them come those for all others
 *   'PGRF' key = base form   row = OskRecList in u32: OskRecPropState[], then their OskRecPropTo[]: which event of its behaviour
 *          graph starts which clip, what follows when that is over, and what is heard. Only of graphs that play clips of the NIF
 *   'CSND' key = CONT form   row = 2 u32: SNDR of its opening (SNAM) and closing (QNAM), 0 = none
 *   'PHVC' key = base form   row = OskRecList in u32: an OSPA payload (osk/world_prop.h), the parts' ways in each event of the
 *          Havok graph that moves only a piece of the model (a lever in its block); without the events and sounds
 *
 * A node's keys are in the model's space (the root, i.e. the reference): draw what hangs on the node at
 *   reference * key(t) * vertex     (the vertex as the mesh has it, that is, the model at rest)
 * Nodes that hang on other moving nodes have their parents' way in their keys already: take the nearest node above a
 * shape, do not multiply. Key 0 is where the clip begins, key OSK_PROP_KEYS - 1 where it ends; they are the identity
 * where the node stands as in the file. The keys are evenly spread over `seconds`. */
#ifndef OSKC_PROP_CLIP_FORMAT_H
#define OSKC_PROP_CLIP_FORMAT_H

#include <osk/records.h>
#include <osk/le_begin.h>

#define OSK_PROP_KEYS 9

enum { /* OskRecPropModel.flags */
    OSK_PROPM_BEHAVIOR = 1u << 0 /* BSBehaviorGraphExtraData: Havok animates it, its clips are not in the NIF */
};
typedef struct OskRecPropModel {
    u32 flags;
    u32 clips, clip_count;  /* OskRecPropClip; 0 with only a behaviour graph */
    u32 behavior;           /* 'PCLS': path of the Havok project ("meshes/..."), 0 = none */
} OskRecPropModel;          /* 16 B */

enum { OSK_PROPC_LOOP = 0, OSK_PROPC_REVERSE = 1, OSK_PROPC_CLAMP = 2 }; /* NiControllerSequence cycle type */
typedef struct OskRecPropClip {
    u32 name;               /* 'PCLS', as the NIF spells it ("Open", "Down", "AnimIdle01"); compare without case */
    f32 seconds;            /* stop - start at frequency 1 */
    f32 frequency;
    u32 cycle;              /* OSK_PROPC_* */
    u32 nodes, node_count;  /* OskRecPropNode: those that move, turn, appear or disappear */
    u32 texts, text_count;  /* OskRecPropText, by time */
} OskRecPropClip;           /* 32 B */

enum { /* OskRecPropNode.flags */
    OSK_PROPN_WHOLE = 1u << 0,       /* everything the model draws hangs on this node: moving the reference does it */
    OSK_PROPN_VISIBILITY = 1u << 1,  /* the clip shows / hides it */
    OSK_PROPN_SHOWN_FIRST = 1u << 2, /* ... seen when it begins */
    OSK_PROPN_SHOWN_LAST = 1u << 3,  /* ... seen when it ends */
    OSK_PROPN_STILL = 1u << 4,       /* only shown / hidden: its keys are all the identity */
    OSK_PROPN_WHEN = 16              /* the bits from here on: when it comes or goes for good, 0..65535 of the clip */
};
typedef struct OskRecPropNode {
    u32 name;                       /* 'PCLS': NIF node or shape */
    u32 flags;
    f32 key[OSK_PROP_KEYS][7];      /* position, quaternion x y z w */
} OskRecPropNode;                   /* 260 B */

typedef struct OskRecPropText {
    f32 at;                         /* seconds from the beginning */
    u32 text;                       /* 'PCLS': "start", "end", "SoundPlay.<SNDR editor id>" ... */
} OskRecPropText;                   /* 8 B */

typedef struct OskRecPropPart {
    u32 mesh[2];                    /* mesh key, low word first (its collision has the mesh's collision key) */
    f32 sphere[4];                  /* at rest, model space; radius < 0: nothing to draw */
    u32 name;                       /* 'PCLS': the NIF node, 0 = what stands still */
    u32 clip;                       /* 'PCLS': the clip these are for, 0 = all that have none of their own */
} OskRecPropPart;                   /* 32 B */
#define OSK_PROP_PART_U32S 8u

enum { OSK_PROPS_START = 1u << 0 /* what it stands in before anything happened */, OSK_PROPS_PLAYS = 1u << 1 /* it is played when one comes back to it, too */ };
typedef struct OskRecPropState {
    u32 clip;                       /* 'PCLS': the clip it plays */
    u32 sound;                      /* 'PCLS': "SoundPlay.<SNDR editor id>" as it begins, 0 = none */
    u32 flags;                      /* OSK_PROPS_* */
    u32 to, to_count;               /* OskRecPropTo, `to` in u32 from the first state; by an event, the first that has it */
} OskRecPropState;                  /* 20 B */
typedef struct OskRecPropTo {
    u32 event;                      /* 'PCLS': a script's word, a text of the clip, or "end"; without case */
    u32 state;
} OskRecPropTo;                     /* 8 B */

OSK_STATIC_ASSERT(sizeof(OskRecPropModel) == 16 && sizeof(OskRecPropClip) == 32, "OskRecPropClip size");
OSK_STATIC_ASSERT(sizeof(OskRecPropNode) == 260 && sizeof(OskRecPropText) == 8, "OskRecPropNode size");
OSK_STATIC_ASSERT(sizeof(OskRecPropPart) == 32 && sizeof(OskRecPropState) == 20, "OskRecPropPart size");

#include <osk/le_end.h>

#endif
