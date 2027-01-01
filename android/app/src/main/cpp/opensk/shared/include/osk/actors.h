/* Actor placement + appearance tables (records.osk), contract v1 (owner Agent F3, adopted 2026-12-08).
 * Same OSKR table layout as osk/records.h (OskRecTableHeader, sorted u32 key column, rows, u32 lists).
 *
 * Tables (pak type OSK_ASSET_RECORDS):
 *   'ACHR' key = osk_synth_key(RECORDS, 'RTAB', 'ACHR', 0)  key = ACHR ref form id, row OskRecActorRef
 *   'NPCA' key = osk_synth_key(RECORDS, 'RTAB', 'NPCA', 0)  key = NPC_ form id, row OskRecNpcLook: the RESOLVED
 *          appearance (templates, levelled lists, outfit, race skin, coverage) of every NPC placed by an ACHR.
 *          The runtime needs nothing else to pick meshes.
 *   'BODY' key = osk_synth_key(RECORDS, 'RTAB', 'BODY', 0)  key = NPC_ form id, row OskRecNpcLook: who somebody is under
 *          what they wear: no outfit (outfit, covered = 0), every skin part, the head. For everyone the runtime picks
 *          and dresses itself, at their level: the traits NPC_ of whoever comes from a levelled list, or has levelled
 *          gear (optional, records format 10; without it 'NPCA' is what everybody looks like).
 *   'ARMA' key = osk_synth_key(RECORDS, 'RTAB', 'ARMA', 0)  key = ARMA form id, row OskRecArma
 *   'HDPT' key = osk_synth_key(RECORDS, 'RTAB', 'HDPT', 0)  key = HDPT form id, row OskRecHdpt
 *   'ASTR' string pool (same layout as 'STRP') for the OskRecStr fields of the four tables above.
 *   per-cell actor index, one table per worldspace:
 *          key = osk_synth_key(RECORDS, OSK_ACTOR_KIND_CELLS, world_form_id, 0)   (world 0 = interiors)
 *          exteriors: key_kind OSK_REC_KEY_GRID, key = osk_rec_grid_key(gx, gy) (grid of the ACHR position, so
 *          actors stored in the persistent world cell land in the cell they stand in);
 *          interiors: key_kind OSK_REC_KEY_FORM_ID, key = CELL form id.
 *          row = OskRecList (entry = 1 u32: ACHR form id, ascending).
 *   Levelled actors (additive since records format 8; an older actor_records.osk has no such table). The lists
 *   themselves are records.osk's 'LVLN' (OskRecLvl, osk/records.h: each LVLO's level, form, count):
 *   'ALVL' key = osk_synth_key(RECORDS, 'RTAB', 'ALVL', 0)  key = ACHR ref form id, row OskRecActorLevel: what the level
 *          of a placement whose NPC goes through a levelled list depends on (its encounter zone, its XLCM modifier),
 *          and the level its 'ACHR' npc / 'NPCA' look was picked at (osk-records --pc-level, default 1: a new game).
 *   'XLIB' key = osk_synth_key(RECORDS, 'RTAB', 'XLIB', 0)  key = REFR form id, row OskRecStandIn (it has an 'ALVL' row
 *          too where a zone or a modifier counts).
 *   osk_lvln_choose (on an OskRecLvl's entries) is the pick both the converter and the runtime use.
 */
#ifndef OSK_ACTORS_FORMAT_H
#define OSK_ACTORS_FORMAT_H

#include <osk/records.h>
#include <osk/le_begin.h>

#define OSK_ACTOR_KIND_CELLS OSK_FOURCC('A', 'C', 'T', 'C')
#define OSK_REC_KEY_GRID 2

static inline u32 osk_rec_grid_key(s32 gx, s32 gy) {
    return ((u32)(u16)(s16)gx << 16) | (u32)(u16)(s16)gy;
}

enum {
    OSK_ACTOR_F_INITIALLY_DISABLED = 1u << 0, /* REFR flag 0x800 */
    OSK_ACTOR_F_PERSISTENT = 1u << 1,         /* REFR flag 0x400 */
    OSK_ACTOR_F_PARENT_OPPOSITE = 1u << 2,    /* XESP flag 0x1: enabled when the parent is DISABLED */
    OSK_ACTOR_F_HAS_LOOK = 1u << 3,           /* `npc` has an 'NPCA' row */
    OSK_ACTOR_F_LEVELLED = 1u << 4,           /* base is an LVLN; npc = deterministic pick (ref id hash) */
    OSK_ACTOR_F_DEFAULT_ENABLED = 1u << 5,    /* enabled at game start: own flag + XESP parent chain resolved offline
                                                 (quest/script state can change it at runtime) */
    OSK_ACTOR_F_STARTS_DEAD = 1u << 6         /* ACHR flag 0x200: placed dead at game start (even non-persistent) */
};

typedef struct OskRecActorRef {
    u32 base;           /* NAME: NPC_ or LVLN form id */
    u32 npc;            /* resolved NPC_ (base, or the LVLN pick), key into 'NPCA'; 0 = unresolved */
    u32 cell;           /* parent CELL form id (exteriors: may be the persistent world cell) */
    u32 world;          /* WRLD form id, 0 = interior */
    s16 grid_x, grid_y; /* exteriors: grid of pos */
    f32 pos[3];         /* DATA */
    f32 rot[3];         /* DATA, radians (Skyrim: R = Rx(-rx) Ry(-ry) Rz(-rz), see world_FORMAT_NOTES) */
    f32 scale;          /* XSCL (1 if absent) */
    u32 flags;          /* OSK_ACTOR_F_* */
    u32 enable_parent;  /* XESP parent ref (0 = none) */
} OskRecActorRef;       /* 56 B */

/* 'ALVL' (records.osk, key = ACHR ref form id; optional, records format 9): what decides the level of who is placed there.
 * Only refs with an encounter zone (their own, else their cell's, else their world's) or a level modifier have a row. */
typedef struct OskRecActorLevel {
    u32 zone;           /* ECZN, 0 = none */
    u8 mod;             /* XLCM + 1: 1 easy, 2 medium, 3 hard, 4 very hard (fLeveledActorMult*), 0 = none */
    u8 min_level, max_level; /* the zone's; max 0 = no maximum */
    u8 zone_flags;      /* OSK_ECZN_F_* */
} OskRecActorLevel;     /* 8 B */

/* 'XLIB' (records.osk, key = REFR form id; optional, records format 18): things that stand in for one from a levelled list
 * (REFR XLIB: 2,702 potions, books, weapons, pieces of armour and soul gems; their own base, DummyPotion ..., is only an
 * editor marker). When its cell loads the list is rolled, for the level its 'ALVL' row gives, and the reference is what
 * came of it from then on; when nothing came it is rolled again the next time (exe 0x4ec5e0). Bundles of arrows have a row
 * as well, for how many they are (REFR XCNT), and so has whatever never comes back (flag 0x40000000).
 * 'CZON' (records.osk, key = CELL or WRLD form id; format 18): its encounter zone (XEZN), a u32. */
enum { OSK_STANDIN_F_NO_SETTLE = 1, OSK_STANDIN_F_NO_RESPAWN = 2 }; /* REFR flags 0x20000000, 0x40000000 */
typedef struct OskRecStandIn {
    u32 list;           /* LVLI, 0 = it is what it is */
    u16 count;          /* XCNT, 0 = one */
    u16 flags;          /* OSK_STANDIN_F_* */
} OskRecStandIn;        /* 8 B */

/* NPCA mesh list entry = 4 u32: mesh key lo, mesh key hi (osk_path_key of the skinned .nif), biped slot mask the
 * mesh covers (ARMA BODT), source form (ARMA, or NPC_/HDPT for heads). Order: race skin parts not covered by the
 * outfit, outfit addons (higher ARMA priority first), then the head (FaceGen geometry or head parts). */
enum {
    OSK_LOOK_F_FEMALE = 1u << 0,
    OSK_LOOK_F_FACEGEN = 1u << 1,    /* head = facegeom NIF (all head parts merged by the game's FaceGen) */
    OSK_LOOK_F_HEAD_PARTS = 1u << 2, /* head = HDPT models (no FaceGen file) */
    OSK_LOOK_F_TEMPLATED = 1u << 3   /* traits or inventory came from a TPLT chain */
};
/* OskRecNpcLook.flags bits 8..15: 1 + the first head entry of `meshes` (FaceGen head or head parts; all to the end of
 * the list are), 0 = none. */
#define OSK_LOOK_HEAD_SHIFT 8
static inline u32 osk_look_head_first(u32 flags, u32 count) {
    const u32 at = flags >> OSK_LOOK_HEAD_SHIFT & 0xFFu;
    return at ? at - 1u : count;
}
/* A mesh for these biped slots is a shield: a static model on the arm (39 alone; the wispmother's body is 30 and 39). */
static inline int osk_look_is_shield(u32 slots) { return (slots & 0x200u) != 0 && !(slots & 0x5u); }
/* Does what is worn hide this part of a head mesh? body_part = its dismember partition (osk/skin.h), covered = the biped
 * slots of the worn ARMAs (OskRecNpcLook.covered). Partitions 130, 131, 141, 142 and 143 are there while nothing covers
 * slot 30 .. 43: 131 hair under a helmet, 141 long hair under a hood, 143 ears. A closed helmet (slot 30, the head)
 * leaves the neck only. */
static inline int osk_head_part_hidden(u32 body_part, u32 covered) {
    if (covered & 1u) return body_part != 230u;
    return (body_part == 131u || (body_part >= 141u && body_part <= 143u)) && (covered >> (body_part - 130u) & 1u);
}

typedef struct OskRecNpcLook {
    u64 skeleton_key;   /* osk_path_key(race skeleton .nif for the sex); anims.osk OSKS key = same path, .hkx */
    u64 skeleton_hkx_key; /* osk_path_key("meshes/actors/.../character assets/skeleton.hkx") when derivable, else 0 */
    u32 race;           /* RACE form id (after templates) */
    u32 traits_npc;     /* NPC_ whose traits (race/sex/face) were used */
    u32 outfit;         /* OTFT used (0 = none) */
    u32 flags;          /* OSK_LOOK_F_* */
    f32 height;         /* NPC NAM6 * RACE height[sex] (multiply into the ACHR scale) */
    f32 weight;         /* NPC NAM7 0..100 (selects _0/_1 meshes; resolved offline) */
    OskRecStr name;     /* FULL (debug), offset into 'ASTR' */
    u32 covered;        /* union of outfit biped slots */
    OskRecList meshes;  /* entry = 4 u32 (see above) */
    /* ---- appended T-CHARS (2026-12-09): present only when the table's row_size >= 64 (osk_rec_npc_look_colors) ---- */
    u8 skin_color[4];   /* traits NPC_ QNAM "texture lighting" rgb * 255; [3] = 1 valid, 0 = none. The actor's skin
                           colour T for SKIN-class (BSLightingShaderProperty type 5) shapes, osk/mesh.h [v1.6] */
    u8 hair_color[4];   /* traits NPC_ HCLF -> CLFM CNAM rgb; [3] = 1 valid. HAIR-class tint = 2 * rgb / 255 (FaceGen hair
                           shapes carry exactly that as their NIF tint); used for head-part (non-FaceGen) looks */
    /* ---- appended 2026-12-20: present only when the table's row_size >= OSK_REC_NPC_LOOK_SIZE ---- */
    u32 inventory_npc;  /* NPC_ whose inventory and outfit were used, through levelled lists too ("use inventory") */
    u32 pad0;           /* 'BODY' rows: the race whose armour this one wears where a piece has none for its own (RACE RNAM) */
} OskRecNpcLook;        /* 72 B (64 B before inventory_npc, 56 B before T-CHARS) */
#define OSK_REC_NPC_LOOK_V1_SIZE 56u
#define OSK_REC_NPC_LOOK_COLORS_SIZE 64u /* rows from here on have the colours */
#define OSK_REC_NPC_LOOK_SIZE 72u

/* 'ASKN' (key = RACE form id; optional: only races whose bare skin is not the one of the models it is on; Argonians, Khajiit, the
 * Afflicted, Astrid): texture keys (0 = the model's) by sex, [0] body and feet [1] hands, diffuse / normal / subsurface + specular. */
typedef struct OskRecRaceSkin {
    u64 tex[2][2][3];
} OskRecRaceSkin; /* 96 B */

typedef struct OskRecArma {
    u64 model_key[2];   /* biped models, male (MOD2) / female (MOD3), path as stored; 0 = none */
    OskRecStr model[2];
    u32 biped_flags;    /* BODT @0 */
    u32 race;           /* RNAM */
    u8 priority[2];     /* DNAM @0 male, @1 female */
    u8 weight_slider[2];/* DNAM @2, @3 (0x2 = enabled: _0/_1 variants) */
    u32 pad0;
    OskRecList races;   /* entry = 1 u32 (additional races, MODL) */
    OskRecStr first[2]; /* what the player sees of it in first person, male (MOD4) / female (MOD5) [records v23] */
} OskRecArma;           /* 56 B */

typedef struct OskRecHdpt {
    u64 model_key;
    OskRecStr model;
    u8 type;            /* PNAM: 0 misc, 1 face, 2 eyes, 3 hair, 4 facial hair, 5 scar, 6 eyebrows */
    u8 flags;           /* DATA: 0x1 playable, 0x2 male, 0x4 female, 0x8 is extra part, 0x10 use solid tint */
    u16 pad0;
    OskRecList extra;   /* entry = 1 u32 (HNAM extra parts) */
} OskRecHdpt;           /* 24 B */

#if defined(__cplusplus)
static_assert(sizeof(OskRecActorRef) == 56, "OskRecActorRef");
static_assert(sizeof(OskRecActorLevel) == 8, "OskRecActorLevel");
static_assert(sizeof(OskRecNpcLook) == OSK_REC_NPC_LOOK_SIZE, "OskRecNpcLook");
static_assert(sizeof(OskRecArma) == 56, "OskRecArma");
static_assert(sizeof(OskRecHdpt) == 24, "OskRecHdpt");
#else
OSK_STATIC_ASSERT(sizeof(OskRecActorRef) == 56, "OskRecActorRef");
OSK_STATIC_ASSERT(sizeof(OskRecNpcLook) == OSK_REC_NPC_LOOK_SIZE, "OskRecNpcLook");
#endif

enum { /* OskRecLvl.flags = LVLF (osk/records.h) */
    OSK_LVLF_ALL_LEVELS = 1u << 0, /* any entry at or below the level; else only those of the highest such level */
    OSK_LVLF_EACH = 1u << 1,       /* each of count is picked on its own */
    OSK_LVLF_USE_ALL = 1u << 2     /* (LVLI) every entry */
};

/* Which of n entries (3 u32 each: level, form, count, as records.osk 'LVLN' OskRecLvl.entries) the game picks at `level`: with OSK_LVLF_ALL_LEVELS any at or below it, else one
 * of those of the highest level at or below it; none at or below it: one of the lowest level (an actor always comes).
 * `seed` chooses among them. -1 = an empty list. */
static inline int osk_lvln_choose(const u32 *e, u32 n, u32 flags, u32 level, u32 seed) {
    u32 best = 0, lowest = 0xFFFFu, pool = 0, i;
    int any = 0;
    if (!n) return -1;
    for (i = 0; i < n; i++) {
        const u32 lv = e[i * 3u];
        if (lv < lowest) lowest = lv;
        if (lv <= level && (!any || lv > best)) best = lv, any = 1;
    }
    for (i = 0; i < n; i++) {
        const u32 lv = e[i * 3u];
        pool += !any ? lv == lowest : flags & OSK_LVLF_ALL_LEVELS ? lv <= level : lv == best;
    }
    seed %= pool;
    for (i = 0; i < n; i++) {
        const u32 lv = e[i * 3u];
        if (!(!any ? lv == lowest : flags & OSK_LVLF_ALL_LEVELS ? lv <= level : lv == best)) continue;
        if (!seed--) return (int)i;
    }
    return -1;
}

#include <osk/le_end.h>

#endif
