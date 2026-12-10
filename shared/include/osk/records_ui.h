/* Records only the menus need (ui_records.osk, tools/oskc/main_uirec.cpp): OSKR tables like osk/records.h. Strings
 * are offsets into the pool 'STRU'. A condition is the plugin's 32-byte CTDA as 8 u32 (form ids resolved). */
#ifndef OSK_RECORDS_UI_H
#define OSK_RECORDS_UI_H

#include <osk/records.h>

#define OSK_REC_COND_U32 8

typedef struct OskRecMgtx { /* 'MGTX', key = MGEF: the sentence the item cards show */
    OskRecStr desc;         /* "Fire damage of <mag> points for <dur> seconds" */
} OskRecMgtx;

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
    OskRecList conds;
} OskRecLscr;               /* 52 -> 56 B */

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
    u32 pad;
} OskRecInvm;               /* 48 B */

#endif
