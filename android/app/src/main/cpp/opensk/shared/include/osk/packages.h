/* AI packages + per-actor schedules (records.osk and actor_records.osk), contract v1 (owner Agent F4, adopted 2026-12-08).
 * Same OSKR table layout as osk/records.h (OskRecTableHeader, sorted u32 key column, rows, u32 lists).
 *
 * Tables (pak type OSK_ASSET_RECORDS, key = osk_synth_key(RECORDS, 'RTAB', fourcc, 0)):
 *   'PACK' key = PACK form id, row OskRecPackage: schedule (PSDT), procedure class (resolved through the PKCU
 *          template chain), preferred speed, location (PLDT) and target (PTDA) as stored, condition summary.
 *   'ASCH' key = ACHR form id, row OskRecActorSched: the actor's packages in priority order (NPC PKID after the
 *          TPLT "use AI packages" chain, then the DPLT default package list) with each package's location RESOLVED
 *          for that actor offline: near reference / in cell / near editor location / near linked reference become a
 *          position + interior cell or exterior world. Only actors with at least one located package get a row.
 *          entries = OskRecSchedEntry (8 u32 each).
 *   'ADOR' key = door REFR form id, row OskDoorLink (osk/cell_ext.h, ref_index = 0xFFFF): door teleports that touch
 *          a cell used by a schedule, BOTH directions. For door A: its own cell = partner.dest_cell_form_id /
 *          partner.dest_world_form_id (partner = row A.dest_door_form_id); its approach point (where an actor walks
 *          to before going through) = partner.dest_pos (the partner's teleport marker sits in front of door A).
 *   'ATTA' key = NPC_ form id (same key as 'NPCA'), row OskRecList: rigid attachments drawn as static meshes with
 *          world = actor_world * model[bone]. entry = 4 u32: mesh key lo, mesh key hi (osk_path_key of the static
 *          .nif), bone name hash (osk_anim_name_hash of the skeleton node, e.g. "WeaponSword", "WeaponBack"),
 *          source form (WEAP). Bone 0: with no mesh the ammunition, with one a staff, in the hand while it is used. An
 *          NPC_ that looks like another but carries other things has a row of its own. Shields come from 'NPCA' (biped slot 0x200 entries that are not skinned -> "SHIELD").
 *   'AOBJ' key = low 32 bits of a clip's path key, row OskRecList of OskClipProp (6 u32 each): the AnimObjects (ANIO)
 *          an actor holds while it plays that clip, read out of the behaviour graphs (tools/oskc/anim_props.h). Drawn as
 *          'ATTA' attachments are. clip_hi is the rest of the key: entries of another clip are to be skipped.
 */
#ifndef OSK_PACKAGES_FORMAT_H
#define OSK_PACKAGES_FORMAT_H

#include <osk/records.h>
#include <osk/le_begin.h>

typedef struct OskClipProp {
    u32 clip_hi;            /* high 32 bits of the clip's path key */
    u32 mesh_lo, mesh_hi;   /* osk_path_key of the static .nif */
    u32 bone;               /* osk_anim_name_hash of the node ("AnimObjectR", "NPC R Hand [RHnd]" ...) */
    f32 from, until;        /* seconds into the clip; < 0 = before its end; until 0 = to its end */
} OskClipProp;              /* 24 B */

/* Procedure class: the dominant procedure of the package's tree (Sleep > Eat > Sit > Sandbox > UseIdleMarker >
 * Patrol > Wander > Follow/Escort > Travel > Wait). The runtime approximates each (see engine/actor). */
enum {
    OSK_PROC_NONE = 0,
    OSK_PROC_SANDBOX = 1,
    OSK_PROC_TRAVEL = 2,
    OSK_PROC_SLEEP = 3,
    OSK_PROC_EAT = 4,
    OSK_PROC_SIT = 5,
    OSK_PROC_IDLE_MARKER = 6,
    OSK_PROC_PATROL = 7,
    OSK_PROC_WANDER = 8,
    OSK_PROC_FOLLOW = 9,
    OSK_PROC_ESCORT = 10,
    OSK_PROC_WAIT = 11,     /* Wait / Hold position / StayAtLocation */
    OSK_PROC_OTHER = 12     /* Activate, Acquire, Guard, Flee, UseMagic, ... */
};

/* PLDT location type as stored (Skyrim). 0xFF = no location input. */
enum {
    OSK_PLOC_NEAR_REF = 0,
    OSK_PLOC_IN_CELL = 1,
    OSK_PLOC_NEAR_CURRENT = 2,
    OSK_PLOC_NEAR_EDITOR = 3,
    OSK_PLOC_OBJECT_ID = 4,
    OSK_PLOC_OBJECT_TYPE = 5,
    OSK_PLOC_NEAR_LINKED_REF = 6,
    OSK_PLOC_AT_PACKAGE_LOC = 7,
    OSK_PLOC_ALIAS_REF = 8,
    OSK_PLOC_ALIAS_LOC = 9,
    OSK_PLOC_NEAR_SELF = 12,
    OSK_PLOC_NONE = 0xFF
};

enum {
    OSK_PACKF_CONDITIONS = 1u << 0,   /* has CTDA conditions (see OskRecPackage.conditions) */
    OSK_PACKF_QUEST = 1u << 1,        /* QNAM owner quest: usually only runs while the quest does */
    OSK_PACKF_TEMPLATE = 1u << 2,     /* procedure class came from the PKCU template chain */
    OSK_PACKF_ALIAS = 1u << 3,        /* location or target is a quest alias (not resolvable offline) */
    OSK_PACKF_COND_STATIC_FALSE = 1u << 4, /* a condition is false at game start for every actor (offline check of
                                              GetGlobalValue/GetIsID-style tests the converter can decide) */
    OSK_PACKF_IS_TEMPLATE = 1u << 5   /* the record is itself a package template */
};

/* How somebody goes on a package, by its PKDT (TESV.exe 0x6fdc30): at the speed it names only with the flag "Preferred Speed"
 * (0x2000), else at a walk; whoever follows or leads runs to catch up besides. Four packages in five name "run" without the
 * flag, the editor's default. */
static inline u8 osk_package_speed(u32 pkdt_flags, u8 speed) { return pkdt_flags & 0x2000u ? speed & 3u : 0u; }

typedef struct OskRecPackage {
    u8 proc;            /* OSK_PROC_* */
    u8 loc_type;        /* OSK_PLOC_* */
    u8 speed;           /* PKDT @6: 0 walk, 1 jog, 2 run, 3 fast walk */
    u8 flags;           /* OSK_PACKF_* */
    s8 month;           /* PSDT @0: -1 any */
    s8 day_of_week;     /* PSDT @1: -1 any, 0 Sundas..6 Loredas, 7 weekdays, 8 weekends, 9 M/W/F, 10 T/Th */
    u8 date;            /* PSDT @2: 0 any */
    s8 hour;            /* PSDT @3: -1 any */
    s8 minute;          /* PSDT @4 */
    u8 pad0[3];
    s32 duration;       /* PSDT @8, minutes (0 = until something else wins) */
    u32 loc_form;       /* PLDT union (REFR / CELL / ...) */
    s32 loc_radius;     /* PLDT radius */
    u32 target_form;    /* PTDA union */
    s32 target_type;    /* PTDA type (0 specific ref, 1 object id, 2 object type, 3 linked ref, 4 alias, 6 self; -1 none) */
    u32 template_form;  /* PKCU template (0 = none) */
    u32 pkdt_flags;     /* PKDT @0 general flags */
    OskRecList conditions; /* entry = 4 u32: function index | (CTDA operator/flags byte << 16), param1, param2,
                              comparison value (f32 bits). As stored, not evaluated (see OSK_PACKF_COND_STATIC_FALSE). */
} OskRecPackage;        /* 48 B */

enum {
    OSK_SCHED_F_STAY = 1u << 0,       /* no location to go to (near self / current location / object type): stay */
    OSK_SCHED_F_EXTERIOR = 1u << 1,   /* world != 0 */
    OSK_SCHED_F_FROM_DOOR = 1u << 2,  /* position = a door teleport marker of the cell (IN_CELL without a ref) */
    OSK_SCHED_F_TREE = 1u << 3        /* its procedure tree may send him to a linked reference elsewhere: asked first, then the location */
};

typedef struct OskRecSchedEntry {
    u32 package;        /* PACK form id ('PACK' row) */
    u32 cell;           /* interior CELL form id (0 = exterior) */
    u32 world;          /* WRLD form id (0 = interior) */
    f32 pos[3];
    f32 radius;         /* sandbox / wander radius (PLDT radius, defaulted when 0) */
    u32 flags;          /* OSK_SCHED_F_* */
} OskRecSchedEntry;     /* 32 B = 8 u32 list entries */

enum {
    OSK_ASCH_F_MOVES = 1u << 0        /* at least one entry is in another cell or far (> 1024) from the placement */
};

typedef struct OskRecActorSched {
    u32 npc;            /* NPC_ whose packages were used (after templates) */
    u32 flags;          /* OSK_ASCH_F_* */
    OskRecList entries; /* entry = 8 u32 (OskRecSchedEntry), priority order */
} OskRecActorSched;     /* 16 B */

#if defined(__cplusplus)
static_assert(sizeof(OskRecPackage) == 48, "OskRecPackage");
static_assert(sizeof(OskRecSchedEntry) == 32, "OskRecSchedEntry");
static_assert(sizeof(OskRecActorSched) == 16, "OskRecActorSched");
#else
OSK_STATIC_ASSERT(sizeof(OskRecPackage) == 48, "OskRecPackage");
OSK_STATIC_ASSERT(sizeof(OskRecSchedEntry) == 32, "OskRecSchedEntry");
OSK_STATIC_ASSERT(sizeof(OskRecActorSched) == 16, "OskRecActorSched");
#endif

#include <osk/le_end.h>

#endif
