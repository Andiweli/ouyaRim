/* Records only the menus need (ui_records.osk, tools/oskc/main_uirec.cpp): OSKR tables like osk/records.h. Strings
 * are offsets into the pool 'STRU'. A condition is the plugin's 32-byte CTDA as 8 u32 (form ids resolved; of
 * GetVMQuestVariable the second parameter is the variable's name, a string). */
#ifndef OSK_RECORDS_UI_H
#define OSK_RECORDS_UI_H

#include <osk/records.h>
#include <osk/le_begin.h>

#define OSK_REC_COND_U32 8

typedef struct OskRecMgtx { /* 'MGTX', key = MGEF: the sentence the item cards show */
    OskRecStr desc;         /* "Fire damage of <mag> points for <dur> seconds" */
} OskRecMgtx;               /* also 'ITDS', key = a weapon or piece of armour with a DESC of its own */

typedef struct OskRecPerk { /* 'PERK' */
    OskRecStr name, desc;
    u32 next;               /* the next rank */
    u8 ranks, level, hidden, pad;
    OskRecList conds;       /* entry = OSK_REC_COND_U32 */
} OskRecPerk;               /* 24 B */

typedef struct OskRecTree { /* 'PTRE', key = the AVIF of a skill */
    OskRecStr name, desc;
    OskRecList nodes;       /* entry = 6 u32: index, perk (0 = the root star), grid x, grid y, f32 dx, f32 dy */
    OskRecList links;       /* entry = 2 u32: node index from, to */
} OskRecTree;               /* 24 B */

typedef struct OskRecCobj { /* 'COBJ' */
    u32 created, bench;     /* the thing made; the workbench's KYWD */
    u32 count;
    OskRecList items;       /* entry = 2 u32: form, count */
    OskRecList conds;
} OskRecCobj;               /* 28 B */

typedef struct OskRecLscr { /* 'LSCR' loading screens */
    u64 model_key;          /* osk_path_key of the turning model, 0 none */
    OskRecStr text, model;
    f32 scale, offset[3];
    s16 rot[3], yaw_range[2], pad;
    f32 from[3], to[3];     /* its camera's way: there at 0 s, here 30 s later */
    OskRecList conds;
} OskRecLscr;               /* 80 B */

typedef struct OskRecMesg { /* 'MESG' */
    OskRecStr title, text;
    u32 flags;              /* 1 = message box (else a HUD line) */
    OskRecList buttons;     /* entry = 1 u32: STRU */
} OskRecMesg;               /* 20 B */

typedef struct OskRecInvm { /* 'INVM', key = an item, or the STAT a spell is shown by: its model as the menus hold it */
    u64 model_key;          /* osk_path_key, as the world's */
    OskRecStr model;
    u16 rot[3];             /* the model's BSInvMarker: thousandths of a radian about x, y, z */
    u16 marker;             /* 1 = the model has one (else rot 0, zoom 1) */
    f32 zoom;
    f32 sphere[4];          /* the model's bound */
    u32 hide;               /* bit = a submesh left out (a weapon's scabbard) */
    OskRecList face;        /* spells: entry = OskRecInvmFace */
    u32 pad;
} OskRecInvm;               /* 56 B */
typedef struct OskRecInvmFace { /* a submesh that faces the viewer (NiBillboardNode) */
    u32 submesh;
    f32 inv[12];            /* 3x4, the mesh's space -> the node's: x right, y up, z to the viewer */
} OskRecInvmFace;

typedef struct OskRecUnam { /* 'UNAM': the names of cells, worlds, doors and furniture, for the HUD's prompts */
    OskRecStr name;
} OskRecUnam;

enum { OSK_BENCH_NONE, OSK_BENCH_FORGE /* and what else makes things */, OSK_BENCH_WHEEL, OSK_BENCH_ENCHANT, OSK_BENCH_ENCHANT2, OSK_BENCH_ALCHEMY, OSK_BENCH_ALCHEMY2, OSK_BENCH_ARMOR };
typedef struct OskRecFurn { /* 'UFRN' */
    u32 keyword;            /* the KYWD of a workbench's recipes */
    u8 bench, skill;        /* OSK_BENCH_*, actor value */
    u8 sleep, pad;
    OskRecList keywords;    /* entry = u32: all of them that recipes ask for (a Hearthfire workbench has one for each thing it makes) */
} OskRecFurn;

typedef struct OskRecVend { /* 'VEND', key = a FACT whose members trade */
    u32 chest, base;        /* REFR of the merchant's container, its CONT */
    u32 list;               /* FLST of keywords: what they deal in */
    u16 from, to;           /* hours */
    u8 only_stolen, not_list, pad[2];
} OskRecVend;               /* 20 B */

typedef struct OskRecLock { /* 'ULCK', key = a locked REFR */
    u32 level;              /* 1 novice, 25, 50, 75, 100; 255 = only with the key */
    u32 key;                /* KEYM, 0 none */
} OskRecLock;

typedef struct OskRecOwn { /* 'UOWN', key = REFR (a thing or a container) or CELL (what is in it) */
    u32 owner;              /* NPC_ or FACT */
} OskRecOwn;

typedef struct OskRecHarvest { /* 'UHRV', key = a FLOR or TREE that can be picked */
    u32 item;               /* INGR, ALCH, MISC, LVLI */
    OskRecStr verb;         /* 0 = "Harvest" */
    u32 flags;              /* OSK_HARVESTF_* (rows of 8 B, before 2026-12-19, have none) */
} OskRecHarvest;
enum { OSK_HARVESTF_GONE = 1u }; /* its model has nothing left to show once harvested: coin purses, hanging game */

typedef struct OskRecAliasItem { /* 'UALI', key = 1, 2, ...: what a quest gives whoever fills an alias */
    u32 quest, alias;
    u32 item, count;        /* the item may be a LVLI */
} OskRecAliasItem;

typedef struct OskRecUbok { /* 'UBOK', key = a BOOK: what the player holds while reading */
    u64 model_key;          /* osk_path_key */
    u8 note, journal;       /* a single sheet; a bound one of the taller kind */
    u8 pad[6];
} OskRecUbok;

typedef struct OskRecUsnd { /* 'USND', key = an item: its sounds (SNDR, 0 = the usual ones) */
    u32 up, down;           /* taken or put on; dropped or taken off */
} OskRecUsnd;

#include <osk/le_end.h>

#endif
