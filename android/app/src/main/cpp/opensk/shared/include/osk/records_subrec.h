/* Subrecord parity tables in records.osk (records contract v1.8; ADDITIVE: new tables only, no existing row layout
 * changes). Same OSKR table layout as records.h (key = load-order form id, sorted key column, fixed rows, u32 lists).
 * Old paks simply lack them: every runtime lookup must treat a missing table as "no data". The layouts were checked
 * against Skyrim.esm.
 *
 *   'DLVW' dialogue views                                      OskRecDlvw   (dialogue_records.cpp)
 *   'ATKD' attack data, keyed by RACE or NPC_                  OskRecAtkd   (records_convert.cpp)
 *   'PLCD' placed hazards / projectiles, keyed by the ref      OskRecPlcd   (subrec_records.cpp, like all below)
 *   'DSTR' destruction stages, keyed by the base form          OskRecDstr
 *   'OBND' object bounds, keyed by the base form               OskRecObnd
 *   'ALTX' alternate textures of models, keyed by the form     OskRecAltx
 *   'COED' owners of container / leveled list entries          OskRecCoed
 *   'FSUB' other fields of base forms                          OskRecFsub
 *   'RSUB' other fields of CELL, REFR and ACHR                 OskRecFsub
 *   'STRX' string pool of the last group (offset 0 = "")
 * Strings are 'STRP' offsets in DLVW and ATKD, 'STRX' offsets in the other tables. */
#ifndef OSK_RECORDS_SUBREC_H
#define OSK_RECORDS_SUBREC_H

#include <osk/records.h>

/* ---------------- DLVW ---------------- */
typedef struct OskRecDlvw {
    OskRecStr edid;
    u32 quest;             /* QNAM */
    OskRecList branches;   /* BNAM: entry = 1 u32 (DLBR form id) */
    OskRecList topics;     /* TNAM: entry = 1 u32 (DIAL form id) */
    u32 category;          /* ENAM */
    u32 show_all_text;     /* DNAM */
} OskRecDlvw;              /* 32 B */
OSK_STATIC_ASSERT(sizeof(OskRecDlvw) == 32, "OskRecDlvw size");

/* ---------------- ATKD ---------------- */
enum { /* OskRecAttack.flags */
    OSK_ATK_IGNORE_WEAPON = 1u << 0,
    OSK_ATK_BASH = 1u << 1,
    OSK_ATK_POWER = 1u << 2,
    OSK_ATK_CHARGE = 1u << 3,
    OSK_ATK_ROTATING = 1u << 4,
    OSK_ATK_CONTINUOUS = 1u << 5,
    OSK_ATK_OVERRIDE_DATA = 1u << 31
};
typedef struct OskRecAttack { /* one ATKD (44 bytes, same order) and the ATKE that follows it */
    f32 damage_mult, chance;
    u32 spell;             /* SPEL */
    u32 flags;             /* OSK_ATK_* */
    f32 attack_angle, strike_angle; /* degrees */
    f32 stagger;
    u32 attack_type;       /* KYWD */
    f32 knockdown, recovery_time, stamina_mult;
    OskRecStr event;       /* ATKE: the behaviour event ("attackStart_Attack1") */
} OskRecAttack;            /* 48 B */
OSK_STATIC_ASSERT(sizeof(OskRecAttack) == 48, "OskRecAttack size");
typedef struct OskRecAtkd {
    OskRecList attacks;    /* entry = OskRecAttack (12 u32) */
    u32 attack_race;       /* NPC_ ATKR: the race whose attacks this actor has (0 = its own race) */
    u32 pad;
} OskRecAtkd;              /* 16 B */
OSK_STATIC_ASSERT(sizeof(OskRecAtkd) == 16, "OskRecAtkd size");

/* ---------------- PLCD ---------------- */
enum { /* OskRecPlcd.flags */
    OSK_PLCD_DISABLED = 1u << 0,      /* initially disabled */
    OSK_PLCD_PERSISTENT = 1u << 1,
    OSK_PLCD_EP_OPPOSITE = 1u << 2,   /* XESP: enabled while the parent is not */
    OSK_PLCD_EP_POP_IN = 1u << 3,
    OSK_PLCD_HAS_SCRIPT = 1u << 4     /* VMAD */
};
typedef struct OskRecPlcd {
    u32 type;              /* record fourcc: PGRE, PHZD, PMIS, PARW, PBEA, PFLA, PCON, PBAR */
    u32 base;              /* NAME: PROJ or HAZD */
    u32 cell;              /* CELL the record is filed under */
    u32 world;             /* WRLD, 0 = interior */
    f32 pos[3], rot[3];    /* DATA */
    f32 scale;             /* XSCL, 1 without */
    u32 enable_parent;     /* XESP */
    u32 owner;             /* XOWN */
    OskRecStr edid;
    OskRecStr script;      /* name of the first VMAD script */
    u32 flags;             /* OSK_PLCD_* */
} OskRecPlcd;              /* 64 B */
OSK_STATIC_ASSERT(sizeof(OskRecPlcd) == 64, "OskRecPlcd size");

/* ---------------- DSTR ---------------- */
enum { /* OskRecDstrStage.flags (DSTD @3) */
    OSK_DSTS_CAP_DAMAGE = 1u << 0,
    OSK_DSTS_DISABLE = 1u << 1,
    OSK_DSTS_DESTROY = 1u << 2,
    OSK_DSTS_IGNORE_EXTERNAL = 1u << 3
};
typedef struct OskRecDstrStage { /* DSTD .. DSTF */
    u8 health_pct, index, model_damage_stage, flags;
    s32 self_damage;       /* per second */
    u32 explosion;         /* EXPL */
    u32 debris;            /* DEBR */
    s32 debris_count;
    OskRecStr model;       /* DMDL of this stage, "meshes/..." */
} OskRecDstrStage;         /* 24 B */
OSK_STATIC_ASSERT(sizeof(OskRecDstrStage) == 24, "OskRecDstrStage size");
typedef struct OskRecDstr {
    s32 health;            /* DEST @0 */
    u32 vats_targetable;   /* DEST @5 */
    OskRecList stages;     /* entry = OskRecDstrStage (6 u32) */
} OskRecDstr;              /* 16 B */
OSK_STATIC_ASSERT(sizeof(OskRecDstr) == 16, "OskRecDstr size");

/* ---------------- OBND: forms whose bounds are all zero have no row ---------------- */
typedef struct OskRecObnd { s16 min[3], max[3]; } OskRecObnd;
OSK_STATIC_ASSERT(sizeof(OskRecObnd) == 12, "OskRecObnd size");

/* ---------------- ALTX ---------------- */
typedef struct OskRecAltTex {
    u32 slot;              /* fourcc of the subrecord: MODS, MO2S..MO5S; DMDS = a destruction stage's model */
    u32 stage;             /* DMDS: which stage (0-based), else 0 */
    OskRecStr node;        /* the 3D name inside the NIF */
    u32 texture_set;       /* TXST */
    u32 index;             /* the 3D index inside the NIF */
} OskRecAltTex;            /* 20 B */
OSK_STATIC_ASSERT(sizeof(OskRecAltTex) == 20, "OskRecAltTex size");
typedef struct OskRecAltx { OskRecList entries; /* OskRecAltTex (5 u32) */ } OskRecAltx;

/* ---------------- COED ---------------- */
typedef struct OskRecCoedEntry {
    u32 index;             /* 0-based CNTO / LVLO entry of the form it belongs to */
    u32 owner;             /* NPC_ or FACT */
    u32 global_or_rank;    /* owner NPC_: GLOB form id; owner FACT: required rank (s32) */
    f32 condition;
} OskRecCoedEntry;         /* 16 B */
typedef struct OskRecCoed { OskRecList entries; /* OskRecCoedEntry (4 u32) */ } OskRecCoed;

/* ---------------- FSUB / RSUB ----------------
 * The scalar subrecords no other table carries. A subrecord is stored as one entry per field, in file order; repeated
 * subrecords and arrays go on with the next field number. Which subrecords and the kind of each field: kFields in
 * tools/oskc/subrec_records.cpp. Values: form ids are resolved, strings and paths are STRX offsets, integers are
 * widened to 32 bits, floats keep their bits. Subrecords made only of null forms or empty strings are left out. */
#define OSK_FSUB_NO_SCOPE 0xFFFFu
typedef struct OskRecFsubEntry {
    u32 tag;               /* subrecord fourcc */
    u16 scope;             /* QUST: the alias id (ALST / ALLS) it belongs to; OSK_FSUB_NO_SCOPE = the form itself */
    u16 field;
    u32 value;
} OskRecFsubEntry;         /* 12 B */
OSK_STATIC_ASSERT(sizeof(OskRecFsubEntry) == 12, "OskRecFsubEntry size");
typedef struct OskRecFsub { OskRecList entries; /* OskRecFsubEntry (3 u32) */ } OskRecFsub;

/* The value of one field, or NULL. `payload` = 'FSUB' or 'RSUB'. */
static inline const u32 *osk_rec_fsub(const void *payload, u32 form, u32 tag, u32 scope, u32 field) {
    const OskRecFsub *r = payload ? (const OskRecFsub *)osk_rec_find(payload, form) : 0;
    u32 i;
    if (!r) return 0;
    const OskRecFsubEntry *e = (const OskRecFsubEntry *)osk_rec_list(payload, r->entries, 3);
    for (i = 0; i < r->entries.count; i++)
        if (e[i].tag == tag && e[i].scope == scope && e[i].field == field) return &e[i].value;
    return 0;
}

#endif
