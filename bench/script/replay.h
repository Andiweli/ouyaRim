/* Quest stage replay shared by the host tool (osk-quest-replay) and the Vita bench VPK. Owner: Q1. */
#ifndef OSK_BENCH_REPLAY_H
#define OSK_BENCH_REPLAY_H

#include <osk/types.h>

#include "quest/quest.h"

#define OSK_REPLAY_MAX_THEN 40

typedef struct OskReplayConfig {
    const char *data_root;   /* directory with records.osk + scripts.osk (trailing slash) */
    u32 quest;               /* default MQ101 0x0003372B */
    u32 budget_us;           /* per-frame script budget (app: 1500); 0 = repeatable: nothing is cut off by the wall clock */
    u32 stall_frames;        /* force the next stage after this many frames without progress */
    u32 max_frames;
    int start_game_quests;   /* also run the start-game-enabled quests (realistic background load) */
    u32 vm_mem_kb;
    int verbose;
    int save_check;
    /* Q2 */
    int instant_scenes;      /* 1: Q1 instant scenes; 0 (default): timed scenes with dialogue actions */
    f32 scene_phase_timeout; /* seconds a scene phase may wait for completion conditions (default 20, counted) */
    int talk;                /* 1 (default): before forcing, the "player" picks a topic of the target quest from an
                                actor alias (simulated choice; stages set during it are counted as by dialogue) */
    int bot;                 /* T-QUEST: 1 (default): simulated player (replay.c: follows its packages / escorts /
                                objectives, uses doors, fights hostiles); 0 = player stays at (0,0,0) as before */
    u32 start_ref;           /* bot start (0: MQ101 -> the prisoner cart, else RiverwoodStartMarker) */
    u32 then[OSK_REPLAY_MAX_THEN], nthen; /* --then (T-QUEST5: up to 24, the whole main quest): when the quest ends, keep going and measure these next (MQ101 -> MQ102A -> MQ102) */
    u32 walk_cap;            /* T-QUEST2: frames of bot travel that count as progress without a stage change */
    const char *quest_edid;  /* T-QUEST2: --quest by editor id (resolved after init; overrides quest) */
    const char *then_edid[OSK_REPLAY_MAX_THEN]; /* --then by editor id (NULL = use then[i]) */
    int walk_speakers;       /* T-QUEST5: the bot walks to every quest speaker it talks to (any distance, through doors)
                                instead of talking from afar; the main-quest chain uses it (census: off, frame budget) */
} OskReplayConfig;

typedef struct OskReplayResult {
    u32 frames, stages_done, stages_total, stages_forced, completed;
    s32 final_stage;
    u64 instructions, native_calls;
    u32 errors;
    f32 busy_ms, minstr_per_s, init_ms;
    f32 frame_us_avg;
    u32 frame_us_p50, frame_us_p99, frame_us_max, max_frame_instr;
    u32 quests_started, objectives_shown, scenes_instant, classes_loaded, instances, heap_used;
    u32 save_bytes, save_ok;
    u32 active_frames, stages_by_script, other_quest_stages, events_dropped;
    f32 active_ms;
    /* Q2 */
    u32 stages_by_dialogue, stages_natural, stages_natural_strict, talks, scenes_started, scenes_finished, scene_lines, scene_timeouts;
    u32 scene_heard, scene_unheard; /* Q3 */
    u32 alias_cond_filled, alias_cond_failed, alias_event_filled, cond_evals, cond_unknown, story_events, story_started;
    u32 alias_fill_us_max, dialogue_list_us_max;
    OskQuestAiStats ai;      /* T-QUEST */
    u32 bot_kills, bot_activations, bot_door_hops;
    u32 quest;               /* T-QUEST2: the quest measured last (the end of a --then chain) */
    u32 waits;               /* T-QUEST2: times the bot waited for a game-time script timer */
    u32 waits_on;            /* T-QUEST2: times the target waited on another quest's stage (the player worked on that one) */
    u32 dep_forced;          /* T-QUEST2: stages forced in a quest the target waited on */
    u32 started;             /* T-QUEST2: the (last) target quest ran at some point */
    u32 interacts;           /* T-QUEST2: stalls where the bot went to use a stage setter's reference */
    u32 stages_forced_dep;   /* T-QUEST2: target stages after such a forcing ('F', counted as forced) */
} OskReplayResult;

typedef struct OskStormResult {
    u32 quests, stages, errors, classes;
    u64 instructions, native_calls;
    f32 busy_ms, minstr_per_s;
} OskStormResult;

void osk_replay_default(OskReplayConfig *c);
int osk_replay_storm(const char *data_root, u32 max_quests, OskStormResult *r);
int osk_replay_run(const OskReplayConfig *c, OskReplayResult *r);
u32 osk_replay_find_quest(const OskQuestSys *qs, const char *edid); /* 0 = none */
int osk_replay_setters(const char *data_root, const char *quest_edid); /* T-QUEST2 */
int osk_replay_scene(const char *data_root, u32 scene); /* T-QUEST2 debug dump */
int osk_replay_talk(const char *data_root, const char *npc_name, u32 steps);

#endif
