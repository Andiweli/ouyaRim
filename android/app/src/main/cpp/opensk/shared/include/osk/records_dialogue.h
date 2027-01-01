/* Conditions, dialogue, scenes and story manager tables in records.osk (OSKR, see records.h).
 * PROPOSED contract v1 (records v1.4; owner Agent Q2, 2026-12-08). Same table layout as records.h:
 * key = osk_synth_key(OSK_ASSET_RECORDS, OSK_REC_KIND_TABLE, fourcc, 0), sorted u32 keys + fixed rows + u32 lists.
 *
 *   'CNDP' condition pool: OskRecCond[count] (32 B) at rows_offset, keys_offset = 0. Every condition block of every
 *          table below is a contiguous run {first, count} in this pool (OskRecCondRef). CTDA order is kept: the
 *          evaluator applies Skyrim's OR-before-AND grouping over the run.
 *   'QCND' quest-side conditions keyed by QUST: dialogue conditions, story-manager-event conditions, alias fill
 *          conditions + match hints, journal log conditions, objective target conditions
 *   'DIAL' topics keyed by DIAL: owning quest, branch, subtype, priority, prompt, INFO list (CK order)
 *   'INFO' topic infos keyed by INFO: conditions, responses (text in 'STRD'), voice file stem, choices (TCLT),
 *          flags, speaker, shared-info link
 *   'INSO' how a line sounds, keyed by INFO: only the lines with an output model of their own (ONAM); optional
 *   'SCEN' scenes keyed by SCEN: owning quest, actors (alias ids), phases, actions
 *   'SMND' story manager nodes keyed by SMQN/SMBN/SMEN: type, parent, previous sibling, conditions, quests
 *   'VTYP' voice types keyed by VTYP: lowercase editor id (voice file directory)
 *   'FLST' form lists keyed by FLST (T-QUEST3): LNAM entries, load-order resolved, in record order (optional table)
 *   'STRD' dialogue string pool (response texts, voice stems) — a pool payload like 'STRP' (records.h)
 * Little-endian, C11/C++17, used in place. */
#ifndef OSK_RECORDS_DIALOGUE_H
#define OSK_RECORDS_DIALOGUE_H

#include <osk/records.h>
#include <osk/le_begin.h>

/* ---------------- conditions ---------------- */
enum { /* CTDA type byte: low 5 bits flags, high 3 bits compare operator */
    OSK_COND_F_OR = 0x01,
    OSK_COND_F_USE_ALIASES = 0x02,  /* reference parameters are alias ids of the owning quest */
    OSK_COND_F_USE_GLOBAL = 0x04,   /* comparison value is a GLOB form id */
    OSK_COND_F_USE_PACKDATA = 0x08,
    OSK_COND_F_SWAP = 0x10          /* swap subject and target */
};
enum { OSK_COND_EQ = 0, OSK_COND_NE, OSK_COND_GT, OSK_COND_GE, OSK_COND_LT, OSK_COND_LE };
enum { /* run on */
    OSK_COND_RUN_SUBJECT = 0, OSK_COND_RUN_TARGET = 1, OSK_COND_RUN_REFERENCE = 2, OSK_COND_RUN_COMBAT_TARGET = 3,
    OSK_COND_RUN_LINKED_REF = 4, OSK_COND_RUN_ALIAS = 5, OSK_COND_RUN_PACKAGE_DATA = 6, OSK_COND_RUN_EVENT_DATA = 7
};

typedef struct OskRecCond {
    u8 op;              /* OSK_COND_EQ.. (CTDA type >> 5) */
    u8 flags;           /* OSK_COND_F_* (CTDA type & 0x1F) */
    u16 func;           /* Skyrim condition function index (CTDA @8) */
    union { f32 f; u32 glob; } value; /* comparison value, or GLOB form id with OSK_COND_F_USE_GLOBAL (resolved) */
    u32 param1;         /* form parameters load-order resolved; ints / alias ids raw */
    u32 param2;
    u8 run_on;          /* OSK_COND_RUN_* */
    u8 kind;            /* OSK_CONDK_* parameter interpretation the converter applied (debug) */
    u16 pad;
    u32 reference;      /* run on reference: resolved ref form id */
    s32 param3;         /* run on alias: alias id (CTDA @28, -1 = none) */
    u32 str;            /* CIS1/CIS2 string parameter, offset into 'STRD' (0 = none) */
} OskRecCond;           /* 32 B */

enum { OSK_CONDK_RAW = 0, OSK_CONDK_FORMS = 1 };

typedef struct OskRecCondRef {
    u32 first;          /* index into 'CNDP' */
    u32 count;
} OskRecCondRef;

/* Condition function indices the runtime knows (Skyrim numbering, verified against parameter record types in
 * records_report.txt "condition census"). */
enum {
    OSK_CF_GET_DISTANCE = 1, OSK_CF_GET_LOCKED = 5, OSK_CF_GET_ACTOR_VALUE = 14, OSK_CF_GET_CURRENT_TIME = 18,
    OSK_CF_GET_IN_SAME_CELL = 32, OSK_CF_GET_DISABLED = 35, OSK_CF_GET_DEAD = 46, OSK_CF_GET_ITEM_COUNT = 47,
    OSK_CF_GET_GOLD = 48, OSK_CF_GET_SLEEPING = 49, OSK_CF_GET_TALKED_TO_PC = 50, OSK_CF_GET_QUEST_RUNNING = 56,
    OSK_CF_GET_STAGE = 58, OSK_CF_GET_STAGE_DONE = 59, OSK_CF_GET_IN_CELL = 67, OSK_CF_GET_IS_CLASS = 68,
    OSK_CF_GET_IS_RACE = 69, OSK_CF_GET_IS_SEX = 70, OSK_CF_GET_IN_FACTION = 71, OSK_CF_GET_IS_ID = 72,
    OSK_CF_GET_FACTION_RANK = 73, OSK_CF_GET_GLOBAL_VALUE = 74, OSK_CF_GET_RANDOM_PERCENT = 77, OSK_CF_GET_LEVEL = 80,
    OSK_CF_GET_DEAD_COUNT = 84, OSK_CF_GET_PC_IS_CLASS = 129, OSK_CF_GET_PC_IS_RACE = 130, OSK_CF_GET_PC_IS_SEX = 131,
    OSK_CF_GET_PC_IN_FACTION = 132, OSK_CF_GET_IS_REFERENCE = 136, OSK_CF_IS_TALKING = 141,
    OSK_CF_GET_DAY_OF_WEEK = 170, OSK_CF_GET_TALKED_TO_PC_PARAM = 172, OSK_CF_GET_EQUIPPED = 182,
    OSK_CF_IS_SCENE_PLAYING = 248, OSK_CF_IS_IN_DIALOGUE_WITH_PLAYER = 249, OSK_CF_GET_LOCATION_CLEARED = 250,
    OSK_CF_GET_BASE_ACTOR_VALUE = 277, OSK_CF_IS_IN_COMBAT = 289, OSK_CF_IS_IN_INTERIOR = 300,
    OSK_CF_GET_IN_WORLDSPACE = 310, OSK_CF_IS_ESSENTIAL = 354, OSK_CF_GET_IN_CURRENT_LOC = 359,
    OSK_CF_GET_IN_CURRENT_LOC_ALIAS = 360, OSK_CF_HAS_LINKED_REF = 362, OSK_CF_IS_CHILD = 365, OSK_CF_IS_IN_LIST = 372,
    OSK_CF_GET_RELATIONSHIP_RANK = 403, OSK_CF_EXISTS = 414, OSK_CF_GET_IS_VOICE_TYPE = 426,
    OSK_CF_GET_PLAYER_TEAMMATE = 453, OSK_CF_HAS_KEYWORD = 560, OSK_CF_HAS_SPELL = 264, OSK_CF_LOCATION_HAS_KEYWORD = 562,
    OSK_CF_GET_IS_EDITOR_LOCATION = 565, OSK_CF_GET_IS_ALIAS_REF = 566, OSK_CF_GET_IS_EDITOR_LOC_ALIAS = 567,
    OSK_CF_GET_EVENT_DATA = 576, OSK_CF_GET_QUEST_COMPLETED = 543, OSK_CF_IS_SCENE_ACTION_COMPLETE = 550,
    OSK_CF_HAS_REF_TYPE = 561, OSK_CF_LOCATION_HAS_REF_TYPE = 563, OSK_CF_GET_KEYWORD_DATA_FOR_LOCATION = 606,
    OSK_CF_HAS_SAME_EDITOR_LOC_AS_REF_ALIAS = 181, OSK_CF_IS_IN_SCENE = 590, OSK_CF_GET_REF_TYPE_DEAD_COUNT = 591, OSK_CF_GET_REF_TYPE_ALIVE_COUNT = 592, OSK_CF_GET_LOCATION_ALIAS_CLEARED = 598,
    OSK_CF_GET_LOC_ALIAS_REF_TYPE_DEAD_COUNT = 600, OSK_CF_GET_LOC_ALIAS_REF_TYPE_ALIVE_COUNT = 601,
    OSK_CF_IS_IN_SAME_CURRENT_LOC_AS_REF = 603, OSK_CF_IS_IN_SAME_CURRENT_LOC_AS_REF_ALIAS = 604,
    OSK_CF_LOC_ALIAS_IS_LOCATION = 605, OSK_CF_GET_VM_QUEST_VARIABLE = 629, OSK_CF_GET_VM_SCRIPT_VARIABLE = 630,
    OSK_CF_GET_IS_CURRENT_PACKAGE = 161 /* T-QUEST */,
    OSK_CF_GET_IN_CONTAINER = 624, OSK_CF_IS_IN_FRIEND_STATE_WITH_PLAYER = 638, OSK_CF_GET_BRIBE_SUCCESS = 654,
    OSK_CF_GET_INTIMIDATE_SUCCESS = 655 /* T-QUEST4 */, OSK_CF_HAS_PERK = 448 /* T-QUEST8 */,
    /* states of the moment (the app answers), and things that are so only with systems of the game we have not got */
    OSK_CF_IS_MOVING = 25, OSK_CF_GET_DISEASE = 39, OSK_CF_GET_DETECTED = 45, OSK_CF_GET_ALARMED = 61, OSK_CF_IS_RAINING = 62,
    OSK_CF_GET_SHOULD_ATTACK = 66, OSK_CF_IS_SNOWING = 75, OSK_CF_GET_QUEST_VARIABLE = 79, OSK_CF_IS_WEAPON_MAGIC_OUT = 101,
    OSK_CF_IS_GUARD = 125, OSK_CF_GET_TRESPASS_WARNING_LEVEL = 144, OSK_CF_IS_TRESPASSING = 145,
    OSK_CF_GET_IS_CURRENT_WEATHER = 149, OSK_CF_GET_OPEN_STATE = 157, OSK_CF_GET_SITTING = 159, OSK_CF_GET_DESTROYED = 203,
    OSK_CF_IS_SPELL_TARGET = 223, OSK_CF_GET_IS_GHOST = 237, OSK_CF_GET_OFFERS_SERVICES_NOW = 255, OSK_CF_IS_WEAPON_OUT = 263,
    OSK_CF_IS_PLEASANT = 266, OSK_CF_IS_SMALL_BUMP = 274, OSK_CF_IS_SNEAKING = 286, OSK_CF_GET_FRIEND_HIT = 288,
    OSK_CF_IS_ACTOR_A_VICTIM = 314, OSK_CF_IS_RIDING_MOUNT = 327, OSK_CF_IS_PLAYERS_LAST_RIDDEN_MOUNT = 339,
    OSK_CF_IS_ACTOR = 353, OSK_CF_IS_PLAYER_MOVING_INTO_NEW_SPACE = 358, OSK_CF_GET_CRIME_GOLD_VIOLENT = 375,
    OSK_CF_GET_CRIME_GOLD_NONVIOLENT = 376, OSK_CF_IS_BRIBED_BY_PLAYER = 402, OSK_CF_IS_KILLER = 408,
    OSK_CF_GET_GROUP_MEMBER_COUNT = 415, OSK_CF_GET_HEALTH_PERCENTAGE = 430, OSK_CF_GET_IN_CURRENT_LOC_FORM_LIST = 444,
    OSK_CF_GET_FACTION_RELATION = 449, OSK_CF_GET_CRIME_GOLD = 459, OSK_CF_GET_DESTRUCTION_STAGE = 470, OSK_CF_IS_PROTECTED = 476,
    OSK_CF_CAN_PAY_CRIME_GOLD = 497, OSK_CF_GET_DAYS_IN_JAIL = 499, OSK_CF_GET_ALLOW_WORLD_INTERACTIONS = 503,
    OSK_CF_IS_COMBAT_TARGET = 513, OSK_CF_HAS_LOADED_3D = 555, OSK_CF_GET_EQUIPPED_SHOUT = 579, OSK_CF_IS_BLEEDING_OUT = 580,
    OSK_CF_GET_IS_FLYING = 594, OSK_CF_SPELL_HAS_KEYWORD = 596, OSK_CF_LOC_ALIAS_HAS_KEYWORD = 610, OSK_CF_IS_CASTING = 632,
    OSK_CF_GET_FLYING_STATE = 633, OSK_CF_IS_IN_FAVOR_STATE = 635, OSK_CF_GET_ACTOR_VALUE_PERCENT = 640, OSK_CF_IS_UNIQUE = 641,
    OSK_CF_IS_LINKED_TO = 650, OSK_CF_GET_KEYWORD_DATA_FOR_CURRENT_LOCATION = 651, OSK_CF_GET_IN_SHARED_CRIME_FACTION = 652,
    OSK_CF_GET_ARRESTED_STATE = 656, OSK_CF_GET_ARRESTING_ACTOR = 657, OSK_CF_IS_ALLOWED_TO_FLY = 698,
    OSK_CF_IS_COMMANDED_ACTOR = 700, OSK_CF_GET_COMBAT_TARGET_HAS_KEYWORD = 707,
    OSK_CF_HAS_MAGIC_EFFECT = 214, OSK_CF_HAS_MAGIC_EFFECT_KEYWORD = 699 /* T-QUEST6 */
};

/* ---------------- QCND ---------------- */
enum { /* alias match hint (converter-derived candidate filter for "find matching" fills) */
    OSK_QAHINT_NONE = 0,
    OSK_QAHINT_BASE = 1,     /* GetIsID == 1 (AND) on the subject: candidates = refs of that base */
    OSK_QAHINT_KEYWORD = 2,  /* HasKeyword == 1: candidates = refs whose base has the keyword (runtime check) */
    OSK_QAHINT_LOCATION = 3, /* GetInCurrentLoc == 1: refs in that location */
    OSK_QAHINT_ACTOR = 4     /* only actor functions used: candidates = actors */
};
typedef struct OskRecQuestAliasCond {
    u32 alias_id;
    u32 flags;          /* alias FNAM (copy) */
    OskRecCondRef cond;
    u32 hint;           /* OSK_QAHINT_* */
    u32 hint_form;      /* base / keyword / location */
    u32 event_data;     /* ALFD story event data id (fourcc-ish, 0 = none) for fill-from-event aliases */
    u32 kind;           /* OSK_QALIAS_REF / OSK_QALIAS_LOC */
} OskRecQuestAliasCond; /* 8 u32 */

typedef struct OskRecQuestLogCond {
    u32 stage;
    u32 log;            /* log entry index within the stage */
    OskRecCondRef cond;
} OskRecQuestLogCond;   /* 4 u32 */

typedef struct OskRecQuestTargetCond {
    u32 objective;
    u32 target;         /* target index within the objective */
    OskRecCondRef cond;
} OskRecQuestTargetCond; /* 4 u32 */

typedef struct OskRecQcnd {
    OskRecCondRef dialogue;  /* QUST top-level CTDA (before NEXT): gate every topic of the quest */
    OskRecCondRef event;     /* QUST story-manager event conditions (CTDA after NEXT) */
    OskRecList aliases;      /* OskRecQuestAliasCond (8 u32), every alias with conditions or an event fill */
    OskRecList logs;         /* OskRecQuestLogCond (4 u32) */
    OskRecList targets;      /* OskRecQuestTargetCond (4 u32) */
    u32 pad[2];
} OskRecQcnd;           /* 48 B */

/* ---------------- DIAL ---------------- */
enum { /* DATA category (byte 1) */
    OSK_DIAL_CAT_TOPIC = 0, OSK_DIAL_CAT_FAVOR = 1, OSK_DIAL_CAT_SCENE = 2, OSK_DIAL_CAT_COMBAT = 3,
    OSK_DIAL_CAT_FAVORS = 4, OSK_DIAL_CAT_DETECTION = 5, OSK_DIAL_CAT_SERVICE = 6, OSK_DIAL_CAT_MISC = 7
};
#define OSK_DIAL_BRANCH_START 0x80000000u
typedef struct OskRecDial {
    OskRecStr name;     /* FULL (player prompt), 'STRP' */
    OskRecStr edid;     /* editor id, 'STRP' */
    u32 quest;          /* QNAM */
    u32 branch;         /* BNAM DLBR (0 = none) */
    u32 subtype;        /* SNAM fourcc ('CUST' custom, 'HELO' hello, 'IDLE', ...) */
    f32 priority;       /* PNAM */
    u8 dflags;          /* DATA @0 */
    u8 category;        /* DATA @1 OSK_DIAL_CAT_* */
    u16 subtype_id;     /* DATA @2 */
    u32 branch_flags;   /* DLBR DNAM flags of the branch (0x1 top-level, 0x2 blocking, 0x4 exclusive);
                           OSK_DIAL_BRANCH_START (bit 31): this topic is the branch's starting topic (DLBR SNAM) */
    OskRecList infos;   /* 1 u32 INFO form ids, CK order (first passing info wins) */
} OskRecDial;           /* 40 B */

/* ---------------- INFO ---------------- */
enum { /* ENAM flags */
    OSK_INFO_F_GOODBYE = 0x0001, OSK_INFO_F_RANDOM = 0x0002, OSK_INFO_F_SAY_ONCE = 0x0004,
    OSK_INFO_F_RANDOM_END = 0x0020, OSK_INFO_F_INVIS_CONTINUE = 0x0040, OSK_INFO_F_WALK_AWAY = 0x0080,
    OSK_INFO_F_WALK_AWAY_INVIS = 0x0100, OSK_INFO_F_FORCE_SUBTITLE = 0x0200, OSK_INFO_F_CAN_MOVE = 0x0400,
    OSK_INFO_F_NO_LIP = 0x0800, OSK_INFO_F_AUDIO_OUTPUT_OVERRIDE = 0x2000, OSK_INFO_F_SPENDS_FAVOR = 0x4000
};
typedef struct OskRecInfoResponse {
    u32 text;           /* NAM1, offset into 'STRD' */
    u32 emotion;        /* TRDT @0 type | (TRDT @4 value << 8) */
    u32 number;         /* TRDT @12 response number (voice file suffix) */
    u32 sound;          /* TRDT @16 SNDR override (0 = voice file) */
} OskRecInfoResponse;   /* 4 u32 */

typedef struct OskRecInfo {
    u32 topic;          /* owning DIAL */
    u16 flags;          /* ENAM @0 OSK_INFO_F_* */
    u16 reset_hours;    /* ENAM @2 */
    OskRecStr prompt;   /* RNAM override player prompt, 'STRP' (0 = topic FULL) */
    OskRecCondRef cond;
    u32 shared;         /* DNAM: responses come from this INFO */
    u32 speaker;        /* ANAM speaker (NPC_) when set */
    u32 voice;          /* voice file stem "plugin:stem" in 'STRD' (0 = no voice file found in the archives) */
    u32 prev;           /* PNAM previous info (CK order, informational) */
    OskRecList responses; /* OskRecInfoResponse (4 u32) */
    OskRecList choices;   /* 1 u32 TCLT DIAL form ids (topics offered after this line) */
} OskRecInfo;           /* 52 B */

/* ---------------- INSO (optional; records.osk v13) ---------------- */
typedef struct OskRecInfoSound {
    f32 min_distance, max_distance; /* SOPM ANAM */
    u8 curve[5];        /* percent of the volume at five even steps from min to max */
    u8 send;            /* NAM1 @3: percent of it that goes to the room's reverb */
    u8 positional;      /* NAM1 @0 bit 0: 0 = as loud everywhere, in the middle */
    u8 pad;
} OskRecInfoSound;      /* 16 B */

/* ---------------- SCEN ---------------- */
enum { OSK_SCEN_ACT_DIALOGUE = 0, OSK_SCEN_ACT_PACKAGE = 1, OSK_SCEN_ACT_TIMER = 2 };
typedef struct OskRecSceneAction {
    u32 type;           /* ANAM OSK_SCEN_ACT_* */
    s32 actor;          /* ALID actor alias id */
    u32 start_phase;    /* SNAM */
    u32 end_phase;      /* ENAM */
    u32 topic;          /* DATA dialogue topic */
    u32 flags;          /* FNAM */
    f32 timer;          /* SNAM after action (timer seconds) / HTID */
    u32 index;          /* INAM action index (fragment numbering) */
} OskRecSceneAction;    /* 8 u32 */

typedef struct OskRecScenePhase {
    OskRecStr name;     /* NAM0 */
    OskRecCondRef start;   /* phase start conditions */
    OskRecCondRef done;    /* phase completion conditions */
    u32 pad;
} OskRecScenePhase;     /* 6 u32 */

/* a scene's actor: not to be activated by the player, may be missing (LNAM); and what happens to the scene (DNAM) when they die, fight, are talked to, or watch a
 * fight */
#define OSK_SCEN_ACTOR_NO_ACTIVATION 0x1u
#define OSK_SCEN_ACTOR_OPTIONAL 0x2u
#define OSK_SCEN_ACTOR_DEATH_END 0x200u
#define OSK_SCEN_ACTOR_COMBAT_PAUSE 0x400u
#define OSK_SCEN_ACTOR_COMBAT_END 0x800u
#define OSK_SCEN_ACTOR_DIALOGUE_PAUSE 0x1000u
#define OSK_SCEN_ACTOR_DIALOGUE_END 0x2000u
#define OSK_SCEN_ACTOR_WATCH_PAUSE 0x4000u
#define OSK_SCEN_ACTOR_WATCH_END 0x8000u
typedef struct OskRecScen {
    u32 quest;          /* PNAM */
    u32 flags;          /* FNAM: 0x1 begin on quest start, 0x2 stop the quest when the scene ends, 0x8 repeat while true, 0x10 interruptible */
    OskRecCondRef cond; /* scene conditions (repeat / start) */
    OskRecList actors;  /* 2 u32: alias id, OSK_SCEN_ACTOR_* (ALID, LNAM | DNAM << 8) */
    OskRecList phases;  /* OskRecScenePhase (6 u32), phase index = position */
    OskRecList actions; /* OskRecSceneAction (8 u32) */
} OskRecScen;           /* 40 B */

/* ---------------- SCAX (optional; records.osk from 2026-12-13) ----------------
 * Per scene action data the runtime SCEN row does not carry: who the actor looks at, the action's emotion and the
 * looping delays. Keyed by the SCEN form; `actions` has one OskRecSceneActionX per OskRecSceneAction, same order. */
enum { /* SCEN action FNAM bits used by the runtime */
    OSK_SCEN_AF_FACE_TARGET = 0x8000, OSK_SCEN_AF_LOOPING = 0x10000, OSK_SCEN_AF_HEADTRACK_PLAYER = 0x20000
};
typedef struct OskRecSceneActionX {
    s32 headtrack;      /* HTID: actor alias the actor looks at (-1 = none) */
    f32 delay_min;      /* DMIN: looping delay min (seconds) */
    f32 delay_max;      /* DMAX */
    u32 emotion;        /* DEMO type | DEVA value << 8 */
} OskRecSceneActionX;   /* 4 u32 */
typedef struct OskRecScax {
    OskRecList actions; /* OskRecSceneActionX (4 u32) */
} OskRecScax;           /* 8 B */

/* ---------------- SMND ---------------- */
enum { OSK_SM_QUEST = 0, OSK_SM_BRANCH = 1, OSK_SM_EVENT = 2 };
typedef struct OskRecSmnd {
    u32 type;           /* OSK_SM_* */
    u32 parent;         /* PNAM */
    u32 prev;           /* SNAM previous sibling (0 = first child) */
    u32 flags;          /* DNAM node flags (low u16) | quest flags << 16 (SMQN) */
    u32 event;          /* SMEN ENAM event fourcc (0 for others) */
    u32 max_quests;     /* SMQN XNAM / MNAM (number of quests to run, 0 = all) */
    OskRecCondRef cond;
    OskRecList quests;  /* 1 u32 (SMQN NNAM), order as stored */
} OskRecSmnd;           /* 40 B */

/* ---------------- FLST (T-QUEST3, optional) ---------------- */
typedef struct OskRecFlst {
    OskRecList forms;   /* 1 u32 per LNAM entry (form ids; nested lists stay FLST ids) */
} OskRecFlst;           /* 8 B */

/* ---------------- VTYP ---------------- */
typedef struct OskRecVtyp {
    u32 edid;           /* lowercase editor id, offset into 'STRD' */
} OskRecVtyp;

#if defined(__cplusplus)
static_assert(sizeof(OskRecCond) == 32, "OskRecCond");
static_assert(sizeof(OskRecQcnd) == 48, "OskRecQcnd");
static_assert(sizeof(OskRecQuestAliasCond) == 32, "OskRecQuestAliasCond");
static_assert(sizeof(OskRecDial) == 40, "OskRecDial");
static_assert(sizeof(OskRecInfo) == 52, "OskRecInfo");
static_assert(sizeof(OskRecInfoSound) == 16, "OskRecInfoSound");
static_assert(sizeof(OskRecSceneAction) == 32, "OskRecSceneAction");
static_assert(sizeof(OskRecScenePhase) == 24, "OskRecScenePhase");
static_assert(sizeof(OskRecScen) == 40, "OskRecScen");
static_assert(sizeof(OskRecSmnd) == 40, "OskRecSmnd");
#else
OSK_STATIC_ASSERT(sizeof(OskRecCond) == 32, "OskRecCond");
OSK_STATIC_ASSERT(sizeof(OskRecInfo) == 52, "OskRecInfo");
OSK_STATIC_ASSERT(sizeof(OskRecInfoSound) == 16, "OskRecInfoSound");
OSK_STATIC_ASSERT(sizeof(OskRecScen) == 40, "OskRecScen");
OSK_STATIC_ASSERT(sizeof(OskRecSmnd) == 40, "OskRecSmnd");
#endif

#include <osk/le_end.h>

#endif
