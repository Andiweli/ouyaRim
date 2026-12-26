/* Per-cell side table "OSKX" (contract v1.2; owner Agent B3, moved to shared by lead).
 *
 * Why a side table: OskCellHeader (world.h v1) has no room for full interior lighting (directional
 * rotation, fog power/clip/max, light fade, directional ambient), complete LIGH data (shadow flags,
 * falloff, FOV), door teleport links or room/portal markers. Everything that only interiors, doors or
 * portal culling need lives here, so the hot OSKC payload stays unchanged.
 *
 * Key:
 *   cell_key = the OSKC key of the cell: osk_synth_key(OSK_ASSET_CELL, world, gx, gy) for exterior cells,
 *              osk_synth_key(OSK_ASSET_CELL, 0, cell_form_id, 0) for interiors (world.h).
 *   ext key  = osk_synth_key(OSK_ASSET_RECORDS, OSK_CELLX_KIND, (u32)cell_key, (u32)(cell_key >> 32))
 *   pak entry type = OSK_ASSET_RECORDS. The payload lives in the same pak as its OSKC.
 * Presence: written for EVERY interior cell, and for exterior cells that have at least one door link,
 * room/portal/occluder primitive or light. The OSKC header sets OSK_CELLF_HAS_EXT (bit 15 of
 * OskCellHeader.flags / OskWorldCellEntry.flags, unused in v1) when the side table exists.
 *
 * Layout (all offsets from the start of the payload, 16-byte aligned sections, little-endian):
 *   OskCellExtHeader
 *   OskDoorLink[door_count]          @ door_offset   (sorted by ref_form_id)
 *   OskCellLightExt[light_count]     @ light_offset  (parallel to OskCellHeader light table: same order/count)
 *   OskCellPrim[prim_count]          @ prim_offset   (rooms, portals, occlusion planes, multibounds)
 *   u32 list[list_count]             @ list_offset   (room link lists, referenced by OskCellPrim)
 */
#ifndef OSK_CELL_EXT_FORMAT_H
#define OSK_CELL_EXT_FORMAT_H

#include <osk/types.h>

#define OSK_CELLX_MAGIC OSK_FOURCC('O', 'S', 'K', 'X')
#define OSK_CELLX_KIND OSK_FOURCC('C', 'E', 'X', 'T')
#define OSK_CELLX_VERSION 1

/* Proposed OskCellHeader.flags bit (world.h bits 0..3 are used in v1). */
#define OSK_CELLF_HAS_EXT (1u << 15)

/* ---------------- lighting (resolved CELL XCLL + LGTM lighting template) ---------------- */
enum {
    OSK_LIGHTING_SRC_XCLL = 1u << 0,          /* cell had its own XCLL */
    OSK_LIGHTING_SRC_TEMPLATE = 1u << 1,      /* at least one field came from the LTMP template */
    OSK_LIGHTING_SRC_TEMPLATE_MISSING = 1u << 2, /* inheritance requested but template absent/unreadable */
    OSK_LIGHTING_SRC_NONE = 1u << 3           /* neither XCLL nor template: zeros (exterior cells) */
};

/* Skyrim XCLL "inherit" bits (XCLL @88): field comes from the lighting template when set. */
enum {
    OSK_LINHERIT_AMBIENT = 1u << 0,
    OSK_LINHERIT_DIRECTIONAL = 1u << 1,
    OSK_LINHERIT_FOG_COLOR = 1u << 2,
    OSK_LINHERIT_FOG_NEAR = 1u << 3,
    OSK_LINHERIT_FOG_FAR = 1u << 4,
    OSK_LINHERIT_DIR_ROTATION = 1u << 5,
    OSK_LINHERIT_DIR_FADE = 1u << 6,
    OSK_LINHERIT_CLIP_DISTANCE = 1u << 7,
    OSK_LINHERIT_FOG_POWER = 1u << 8,
    OSK_LINHERIT_FOG_MAX = 1u << 9,
    OSK_LINHERIT_LIGHT_FADE = 1u << 10
};

typedef struct OskCellLighting {
    u8 ambient[4];            /* rgb, [3] unused (XCLL @0) */
    u8 directional[4];        /* rgb (XCLL @4) */
    u8 fog_near_color[4];     /* (XCLL @8) */
    u8 fog_far_color[4];      /* (XCLL @72) */
    f32 fog_near;             /* (XCLL @12) */
    f32 fog_far;              /* (XCLL @16) */
    f32 directional_rot[2];   /* XY, Z rotation in RADIANS (source: s32 degrees, XCLL @20/@24) */
    f32 directional_fade;     /* (XCLL @28) */
    f32 fog_clip;             /* fog clip distance (XCLL @32) */
    f32 fog_power;            /* (XCLL @36) */
    f32 fog_max;              /* (XCLL @76) */
    f32 light_fade_begin;     /* (XCLL @80) */
    f32 light_fade_end;       /* (XCLL @84) */
    u8 dalc[6][4];            /* directional ambient X+, X-, Y+, Y-, Z+, Z- (XCLL @40..63; LGTM: DALC) */
    u8 specular[4];           /* (XCLL @64) */
    f32 fresnel_power;        /* (XCLL @68) */
    u32 inherit_flags;        /* OSK_LINHERIT_* as stored in XCLL @88 (0 if no XCLL) */
    u32 source;               /* OSK_LIGHTING_SRC_* */
    u32 template_form_id;     /* LTMP (LGTM) form id or 0 */
    u32 reserved[5];
} OskCellLighting;            /* 120 B */
OSK_STATIC_ASSERT(sizeof(OskCellLighting) == 120, "OskCellLighting size");

/* ---------------- door teleport links ---------------- */
enum {
    OSK_DOORLINK_NO_ALARM = 1u << 0,        /* XTEL flags bit 0 */
    OSK_DOORLINK_DEST_INTERIOR = 1u << 1,   /* destination cell is an interior */
    OSK_DOORLINK_DEST_UNRESOLVED = 1u << 2, /* destination door ref/cell not found in the load order */
    OSK_DOORLINK_LOCKED = 1u << 3,          /* this door ref has XLOC (lock data) */
    OSK_DOORLINK_DEST_PERSISTENT_CELL = 1u << 4 /* dest door is in a world's persistent cell: grid from dest_pos */
};

typedef struct OskDoorLink {
    u32 ref_form_id;          /* this DOOR REFR */
    u16 ref_index;            /* index into this cell's OskCellRef table (0xFFFF if not stored) */
    u16 flags;                /* OSK_DOORLINK_* */
    u32 dest_door_form_id;    /* XTEL destination door REFR */
    u32 dest_cell_form_id;    /* CELL holding the destination door (world's persistent cell for many exterior doors) */
    u64 dest_cell_key;        /* OSKC key to load: interior or exterior (grid from dest_pos for persistent doors) */
    u32 dest_world_form_id;   /* 0 = interior */
    s16 dest_grid_x, dest_grid_y; /* exterior grid (0,0 for interiors) */
    f32 dest_pos[3];          /* XTEL teleport marker position (where the player is placed) */
    f32 dest_rot[3];          /* XTEL teleport marker rotation (radians, REFR Euler convention) */
} OskDoorLink;                /* 56 B */
OSK_STATIC_ASSERT(sizeof(OskDoorLink) == 56, "OskDoorLink size");

/* ---------------- full light data (parallel to OskCellLight) ---------------- */
typedef struct OskCellLightExt {
    u32 form_id;              /* REFR form id (== OskCellLight.form_id) */
    u32 base_form_id;         /* LIGH form id */
    u32 flags;                /* full LIGH DATA flags (@12): 0x1 dynamic, 0x2 can carry, 0x4 negative, 0x8 flicker,
                                 0x20 off by default, 0x40 flicker slow, 0x80 pulse, 0x100 pulse slow,
                                 0x400 shadow spotlight, 0x800 shadow hemisphere, 0x1000 shadow omni,
                                 0x4000 portal-strict */
    f32 base_radius;          /* LIGH DATA radius before the REFR XRDS override */
    f32 falloff_exponent;     /* LIGH DATA @16 */
    f32 fov;                  /* LIGH DATA @20 (degrees, spot/hemisphere shadow lights) */
    f32 near_clip;            /* LIGH DATA @24 */
    f32 flicker_period_inv;   /* LIGH DATA @28 (1 / period) */
    f32 intensity_amplitude;  /* LIGH DATA @32 */
    f32 movement_amplitude;   /* LIGH DATA @36 */
    f32 fade;                 /* effective fade = LIGH FNAM (+ REFR XLIG fade offset when present) */
    f32 fov_offset;           /* REFR XLIG @0 (0 if absent) */
    f32 end_distance_cap;     /* REFR XLIG @8 (0 if absent) */
    f32 shadow_depth_bias;    /* REFR XLIG @12 (0 if absent) */
    u16 ref_index;            /* index into the OskCellRef table */
    u16 has_mesh;             /* base LIGH has a MODL (rendered ref too) */
    u32 reserved;
} OskCellLightExt;            /* 64 B */
OSK_STATIC_ASSERT(sizeof(OskCellLightExt) == 64, "OskCellLightExt size");

/* ---------------- rooms / portals / occluders (for later portal culling) ---------------- */
enum {
    OSK_PRIM_ROOM = 1,        /* RoomMarker REFR (XRMR/XLRM): convex box room bound */
    OSK_PRIM_PORTAL = 2,      /* PortalMarker REFR (XPOD from/to room) */
    OSK_PRIM_PLANE = 3,       /* PlaneMarker (occlusion plane) */
    OSK_PRIM_MULTIBOUND = 4,  /* MultiBoundMarker (XMBO) */
    OSK_PRIM_OTHER = 5        /* any other REFR with an XPRM primitive (e.g. collision/activator boxes) */
};

typedef struct OskCellPrim {
    u32 ref_form_id;
    u16 ref_index;            /* index into OskCellRef (markers are stored as refs with OSK_REFF_MARKER) */
    u8 kind;                  /* OSK_PRIM_* */
    u8 prim_type;             /* XPRM type as stored: 1 box, 2 sphere, 3 portal box, 4 plane (0 = no XPRM) */
    u32 link_a;               /* portal: origin room REFR (0 = outside/none); room: first index into list[] */
    u32 link_b;               /* portal: destination room REFR; room: linked room count */
    f32 extents[3];           /* XPRM bounds as stored (XMBO when there is no XPRM). Rooms carry identical XMBO and XPRM.
                                 Whether these are half or full extents is NOT verified yet (room 704x128x720,
                                 portal 245x1x214 in BleakFallsBarrow01); treat as half extents provisionally. */
    f32 world[12];            /* object->world 3x4 (same convention as OskCellRef.world, scale included) */
    u32 base_form_id;
    u32 aux;                  /* room: LNAM lighting template (LGTM) of the room, 0 otherwise; portal: 0 */
} OskCellPrim;                /* 84 B */
OSK_STATIC_ASSERT(sizeof(OskCellPrim) == 84, "OskCellPrim size");

typedef struct OskCellExtHeader {
    u32 magic;                /* OSK_CELLX_MAGIC */
    u16 version;              /* OSK_CELLX_VERSION */
    u16 flags;                /* copy of OskCellHeader.flags */
    u64 cell_key;             /* key of the OSKC this table belongs to */
    u32 cell_form_id;
    u32 world_form_id;        /* 0 = interior */
    OskCellLighting lighting;
    u32 door_count, door_offset;
    u32 light_count, light_offset;
    u32 prim_count, prim_offset;
    u32 list_count, list_offset;
    u32 acoustic_space;       /* XCAS ASPC form id */
    u32 music_type;           /* XCMO MUSC form id */
    u32 image_space;          /* XCIM IMGS form id */
    u32 encounter_zone;       /* XEZN ECZN form id */
    u32 location;             /* XLCN LCTN form id */
    u32 water_form;           /* XCWT WATR form id */
    u32 owner;                /* XOWN (NPC_/FACT) */
    u32 cell_data_flags;      /* CELL DATA flags as stored (0x1 interior, 0x2 has water, 0x80 behave like exterior, ...) */
    u32 reserved[4];
} OskCellExtHeader;           /* 224 B */
OSK_STATIC_ASSERT(sizeof(OskCellExtHeader) == 224, "OskCellExtHeader size");

#endif
