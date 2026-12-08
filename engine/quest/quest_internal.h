/* engine/quest internals shared by quest.c and quest_natives.c. */
#ifndef OSK_QUEST_INTERNAL_H
#define OSK_QUEST_INTERNAL_H

#include "quest/quest.h"

#include <osk/records.h>
#include <osk/records_quest.h>

#define OSK_PLAYER_REF 0x14u
#define OSK_DYN_REF_BASE 0xFF000000u

enum { /* QState.flags */
    QS_RUNNING = 1, QS_COMPLETED = 2, QS_FAILED = 4, QS_ACTIVE = 8, QS_STARTED = 16, QS_TOUCHED = 32, QS_ATTACHED = 64
};

typedef struct QState {
    u16 flags;
    s16 pad;
    s32 stage;          /* current stage (last set), 0 initially */
} QState;

enum { /* RefState.flags */
    RS_DISABLED_SET = 1u << 0, RS_DISABLED = 1u << 1, RS_MOVED = 1u << 2, RS_BLOCK_ACT = 1u << 3,
    RS_LOCKED_SET = 1u << 4, RS_LOCKED = 1u << 5, RS_OPEN = 1u << 6, RS_DEAD = 1u << 7, RS_DELETED = 1u << 8,
    RS_DYNAMIC = 1u << 9, RS_RESTRAINED = 1u << 10, RS_GHOST = 1u << 11
};

typedef struct RefState {
    u32 form;           /* 0 = free slot */
    u32 flags;
    u32 base;           /* dynamic refs (PlaceAtMe) */
    u32 world, cell;
    f32 pos[3];
    f32 rot[3];
    s32 lock_level;
} RefState;

/* Generic key-value slot (open addressing, key 0 = free). Kinds keep the namespaces apart. */
enum { KV_AV = 1, KV_FACTION, KV_REL, KV_REACTION, KV_LOCKW, KV_ITEM, KV_GLOBAL_EXTRA, KV_STAGE_EXTRA, KV_CLEARED,
       KV_SAID, KV_TALKED, KV_SCENE_DONE };

/* Q2 scenes */
#define OSK_Q_MAX_SCENES 16
#define OSK_Q_SCENE_ACTIONS 128
enum { SA_IDLE = 0, SA_RUNNING = 1, SA_DONE = 2 };
typedef struct SceneRun {
    u32 scene;              /* 0 = free */
    s32 phase;              /* current phase index */
    f32 phase_time;
    u8 phase_started;
    u8 pad[3];
    u8 act[OSK_Q_SCENE_ACTIONS];      /* SA_* per action (table order) */
    f32 act_left[OSK_Q_SCENE_ACTIONS];/* seconds left for a running dialogue/timer action */
    u32 act_info[OSK_Q_SCENE_ACTIONS];/* INFO being said (end fragment) */
} SceneRun;
typedef struct KvSlot {
    u64 key;
    u32 val;
    u32 pad;
} KvSlot;

struct OskQuestSys {
    OskQuestConfig cfg;
    OskScriptVM *vm;
    const void *bind;
    OskQuestTables t;
    /* table views */
    u32 nquest;
    const u32 *qkeys;
    const OskRecQust *qrows;
    QState *qstate;          /* [nquest] */
    u8 *stage_done;          /* bit per absolute QUST stage-list entry */
    u8 *obj_state;           /* per absolute objective entry: OSK_QOBJ_* */
    u32 *alias_fill;         /* per absolute alias entry: filled form id */
    f32 *glob_val;           /* per GLOB row */
    RefState *refs;
    u32 ref_cap, ref_used;
    KvSlot *kv;
    u32 kv_cap, kv_used;
    u32 next_dyn;
    /* world */
    f32 player_pos[3];
    u32 player_world, player_cell;
    double game_days;
    /* HUD: most recently displayed open objective */
    u32 hud_quest, hud_obj;
    OskQuestStats st;
    /* name ids */
    u32 n_oninit, n_ondeath, n_onactivate;
    u32 cls_actor, cls_objectreference, cls_quest, cls_referencealias, cls_locationalias, cls_alias;
    u32 logged_present;      /* bit per presentation native kind logged */
    /* Q2 */
    u32 ncond;
    const OskRecCond *conds;
    u32 player_location;
    u32 rng;
    const OskStoryEvent *cur_event; /* while a story event starts quests (fill-from-event aliases, event conditions) */
    SceneRun scenes[OSK_Q_MAX_SCENES];
    OskQuestQ2Stats q2;
    u32 unknown_funcs[16];   /* first unknown condition functions seen (log once) */
    /* Q3 */
    OskQuestWorldFns wf;
    OskQuestItemFns itf;     /* I1: real inventories */
    s32 clock_glob[6];       /* GLOB row of GameYear, GameMonth, GameDay, GameHour, GameDaysPassed, TimeScale (-1 none) */
    f32 clock_written[6];    /* values last written by osk_quest_sys_sync_clock */
    int clock_external;      /* sync_clock called: the game owns the clock */
    OskQuestQ3Stats q3;
};
enum { QCLK_YEAR = 0, QCLK_MONTH, QCLK_DAY, QCLK_HOUR, QCLK_DAYS_PASSED, QCLK_TIMESCALE };

/* table helpers */
static inline const u32 *osk_q_list(const void *tab, OskRecList l, u32 w) { return osk_rec_list(tab, l, w); }
int osk_q_index(const OskQuestSys *qs, u32 quest);  /* row index or -1 */
const char *osk_q_str(const OskQuestSys *qs, u32 off);
RefState *osk_q_ref(OskQuestSys *qs, u32 form, int create);
const OskRecRefLoc *osk_q_refl(const OskQuestSys *qs, u32 form);
u32 osk_q_ref_base(const OskQuestSys *qs, u32 form);
int osk_q_ref_loc(const OskQuestSys *qs, u32 form, f32 pos[3], f32 rot[3], u32 *world, u32 *cell);
int osk_q_ref_loaded(const OskQuestSys *qs, u32 form);
u32 *osk_q_kv(OskQuestSys *qs, u32 kind, u32 a, u32 b, int create);
u32 osk_q_fdir(const OskQuestSys *qs, u32 form); /* table fourcc or 0 */
void osk_q_bind_natives(OskQuestSys *qs);
u32 osk_q_place(OskQuestSys *qs, u32 base, u32 at_ref);
int osk_q_alias_filled_index(const OskQuestSys *qs, u32 quest, u32 alias_id, u32 *abs_index);
/* Q3 */
void osk_q_actor_died(OskQuestSys *qs, u32 victim, u32 killer); /* dead flag, dead count, OnDeath to ref + aliases */
void osk_q_subst_aliases(const OskQuestSys *qs, u32 quest, const char *in, char *out, u32 cap);
const OskRecNpc *osk_q_traits_npc(const OskQuestSys *qs, u32 ref); /* NPC_ row giving race/sex/voice (world fns first) */
/* Q2 */
void osk_q2_init(OskQuestSys *qs);
int osk_q_faction_rank(OskQuestSys *qs, u32 actor, u32 faction); /* -2 not a member */
/* Fills a condition / find-matching / from-event alias; returns the form or 0. */
u32 osk_q2_fill_alias(OskQuestSys *qs, int qi, const OskRecQuestAlias *a);
void osk_q2_quest_started(OskQuestSys *qs, u32 quest);
const OskRecQcnd *osk_q2_qcnd(const OskQuestSys *qs, u32 quest);

/* I1: inventory hooks (quest_world.c): app inventory first, KV_ITEM fallback */
s32 osk_q_item_count(OskQuestSys *qs, u32 container, u32 item);
void osk_q_item_add(OskQuestSys *qs, u32 container, u32 item, s32 count);

#endif
