/* Quest runtime (engine/quest). Owner: Q1.
 *
 * Quest state (running / stage / stages done / objectives), aliases (filled on start from the converter's static
 * resolution), globals, a minimal per-reference state store (enable state, position overrides, death, locks,
 * activation blocking), actor values, factions, relationships and the Papyrus natives that read and write all of it.
 * Data comes from records.osk tables (osk/records_quest.h + records.h) used in place; scripts run on engine/script.
 *
 * Two layers:
 *   osk_quest_sys_*  : an instance over caller-provided tables and VM (host tests, tools, benches).
 *   osk_quest_init / osk_quest_update / osk_quest_hud_text / osk_quest_shutdown (quest_app.c): the app singleton.
 *     It mounts records.osk + scripts.osk from the data root, creates the VM and the system, and runs scripts
 *     each frame under a time budget.
 * Not thread safe: game thread only. */
#ifndef OSK_QUEST_H
#define OSK_QUEST_H

#include <osk/records_quest.h>
#include <osk/types.h>

#include "script/script_vm.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct OskQuestSys OskQuestSys;

/* records.osk payloads (each the start of an OSKR table payload, used in place). Any may be NULL. */
typedef struct OskQuestTables {
    const void *qust, *glob, *refl, *lctn, *fdir, *npc, *fact, *strp;
} OskQuestTables;

/* Presentation hooks (UI, audio, gfx). All optional; without them the natives are logged no-ops.
 * `form` = the Message/Sound/MusicType/ImageSpaceModifier/Weather form; `ref` = target reference. */
typedef struct OskQuestHooks {
    void (*message)(void *user, u32 form, const char *text, int kind); /* kind 0 notification, 1 help, 2 box, 3 Message.Show */
    void (*fade)(void *user, int fade_out, f32 seconds);
    void (*sound)(void *user, u32 sound_form, u32 ref);
    void (*music)(void *user, u32 music_form, int add);
    void (*imagespace)(void *user, u32 imod_form, f32 strength); /* strength 0 = remove */
    void (*weather)(void *user, u32 weather_form, int mode);     /* 1 force active, 2 set active, 0 release */
    void (*camera_shake)(void *user, f32 strength, f32 seconds);
    void (*player_moved)(void *user, const f32 pos[3], f32 rot_z, u32 world, u32 cell); /* MoveTo on the player */
    void (*objective)(void *user, u32 quest, u32 objective, int state, const char *text); /* state: 1 shown 2 done 3 failed */
    void (*stage)(void *user, u32 quest, u32 stage);            /* after a stage is set (before its fragment runs) */
    void *user;
} OskQuestHooks;

typedef struct OskQuestConfig {
    OskScriptVM *vm;
    const void *bindings;      /* scripts.osk bindings payload */
    OskQuestTables tables;
    OskQuestHooks hooks;
    void *mem;                 /* state block (see osk_quest_sys_mem_size) */
    size_t mem_size;
    u32 max_refs;              /* reference state slots (power of two), default 4096 */
    u32 max_values;            /* actor value / faction / relationship / misc key-value slots (power of two), default 8192 */
    u32 detail_radius;         /* Is3DLoaded: refs within this many cells of the player (same world) count as loaded */
    int assume_loaded;         /* 1: Is3DLoaded always true (replays without a world) */
    int instant_scenes;        /* 1: Scene.Start runs the scene's begin, phase and end fragments at once (no dialogue/AI yet) */
    f32 timescale;             /* game seconds per real second (20) */
    f32 start_game_days;       /* GetCurrentGameTime at start */
} OskQuestConfig;

void osk_quest_default_config(OskQuestConfig *cfg);
size_t osk_quest_sys_mem_size(const OskQuestConfig *cfg);
/* Binds the quest natives into cfg->vm (osk_script_bind_native) and installs form_is_a / attach_on_demand. Note:
 * the VM's config hooks must point at osk_quest_vm_form_is_a / osk_quest_vm_attach_on_demand with host_user = the
 * returned system (set them when creating the VM; see osk_quest_vm_hooks). */
OskQuestSys *osk_quest_sys_create(const OskQuestConfig *cfg);
void osk_quest_sys_destroy(OskQuestSys *qs);
/* Replace the presentation/notification hooks (UI, audio and tools install theirs after create). */
void osk_quest_sys_set_hooks(OskQuestSys *qs, const OskQuestHooks *hooks);

/* VM hooks (pass in OskScriptConfig, host_user = system pointer, set after create via osk_quest_vm_bind_user). */
int osk_quest_vm_form_is_a(void *user, u32 form_id, u16 alias, u32 class_name_id);
int osk_quest_vm_attach_on_demand(void *user, OskScriptVM *vm, u32 form_id, u16 alias);
/* Because the VM is created before the system, the VM hooks get a pointer to this slot as host_user. */
typedef struct OskQuestVmUser { OskQuestSys *sys; } OskQuestVmUser;

/* Starts start-game-enabled quests that are not story-manager driven (no ENAM event); returns the number started.
 * new_game_quest (0 = none) is started too (MQ101 0x0003372B: the opening is not start-game enabled). */
u32 osk_quest_sys_start_game(OskQuestSys *qs, u32 new_game_quest);
/* World state from the game: player position (feet), current worldspace (0 in interiors), interior cell. */
void osk_quest_sys_set_player(OskQuestSys *qs, const f32 pos[3], u32 world, u32 interior_cell);
/* Runs scripts: VM clock += dt, budget in microseconds (0 = unlimited). Returns instructions executed. */
u64 osk_quest_sys_update(OskQuestSys *qs, f32 dt, u32 budget_us);

/* ---- quest API (also what the natives call) ---- */
int osk_quest_start(OskQuestSys *qs, u32 quest);
void osk_quest_stop(OskQuestSys *qs, u32 quest);
int osk_quest_set_stage(OskQuestSys *qs, u32 quest, u32 stage); /* 1 if set */
int osk_quest_get_stage(const OskQuestSys *qs, u32 quest);
int osk_quest_stage_done(const OskQuestSys *qs, u32 quest, u32 stage);
int osk_quest_is_running(const OskQuestSys *qs, u32 quest);
int osk_quest_is_completed(const OskQuestSys *qs, u32 quest);
enum { OSK_QOBJ_DISPLAYED = 1, OSK_QOBJ_COMPLETED = 2, OSK_QOBJ_FAILED = 4 };
int osk_quest_objective_state(const OskQuestSys *qs, u32 quest, u32 objective); /* OSK_QOBJ_* bits, -1 unknown */
u32 osk_quest_alias_ref(const OskQuestSys *qs, u32 quest, u32 alias_id);        /* filled form, 0 = empty */
void osk_quest_alias_force(OskQuestSys *qs, u32 quest, u32 alias_id, u32 form);
f32 osk_quest_global(const OskQuestSys *qs, u32 glob);
void osk_quest_set_global(OskQuestSys *qs, u32 glob, f32 v);
const char *osk_quest_name(const OskQuestSys *qs, u32 quest);   /* FULL or editor id, "" */
const char *osk_quest_edid(const OskQuestSys *qs, u32 quest);
/* Active objective text for the HUD (most recently displayed objective that is still open), with <Alias=X>
 * tokens substituted. Returns 0 when none. */
int osk_quest_active_objective(const OskQuestSys *qs, char *buf, u32 cap, u32 *quest_out);

/* Reference state (shared with the world/game layer later). */
int osk_quest_ref_disabled(const OskQuestSys *qs, u32 ref);
int osk_quest_ref_position(const OskQuestSys *qs, u32 ref, f32 pos[3], u32 *world, u32 *cell);

typedef struct OskQuestStats {
    u32 quests, quests_running, quests_started, stages_set, fragments_started, objectives_shown, objectives_done;
    u32 aliases_filled, refs_used, values_used, presentation_calls, scenes_instant;
} OskQuestStats;
void osk_quest_sys_stats(const OskQuestSys *qs, OskQuestStats *out);
/* Iterate quests that ran: returns form ids of quests with state (running or stages set), up to cap. */
u32 osk_quest_list_touched(const OskQuestSys *qs, u32 *forms, u32 cap);

/* ---- persistence: quest state + globals + ref/value stores + the VM blob (osk_script_save) ---- */
u32 osk_quest_save(OskQuestSys *qs, void *out, u32 cap);         /* bytes written, 0 if too small */
OskResult osk_quest_load(OskQuestSys *qs, const void *data, u32 size);

/* ---- app singleton (quest_app.c) ---- */
typedef struct OskQuestAppConfig {
    const char *data_root;     /* directory with records.osk + scripts.osk */
    u32 world_form_id;
    u32 detail_radius;
    u32 vm_mem_kb;             /* default 4096 */
    u32 new_game_quest;        /* 0 = none */
    int start_game_quests;     /* 1: start start-game-enabled quests at init */
    int assume_loaded;         /* replays without a world: Is3DLoaded always true */
    int instant_scenes;        /* default 1 (see OskQuestConfig) */
    f32 timescale;
} OskQuestAppConfig;
void osk_quest_app_default_config(OskQuestAppConfig *cfg);
OskResult osk_quest_init(const OskQuestAppConfig *cfg);
/* Per frame: player position + world, scripts run for at most budget_us (app: 1500). */
void osk_quest_update(f32 dt, const f32 player_pos[3], u32 budget_us);
const char *osk_quest_hud_text(void); /* one line ("" when nothing to show) */
OskQuestSys *osk_quest_app_sys(void);
OskScriptVM *osk_quest_app_vm(void);
void osk_quest_shutdown(void);

#ifdef __cplusplus
}
#endif

#endif
