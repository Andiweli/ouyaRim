/* osk-quest-replay (HOST): quest stage replay over real converted data. Owner: Q1.
 *   osk-quest-replay [--data DIR/] [--quest 0x0003372B] [--budget 1500] [--stall 240] [--no-start-game]
 *                    [--frames N] [--verbose] [--save-check] [--quiet] [--instant-scenes] [--no-talk] [--scene-timeout S]
 *                    [--no-bot] [--start 0xREF]   (T-QUEST: simulated player on by default)
 *   osk-quest-replay --storm N   every stage fragment of the first N quests with fragments (throughput)
 * Numbers printed are HOST measurements (desktop CPU), not Vita numbers. */
#include "replay.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "core/log.h"
#include "platform/platform.h"

int main(int argc, char **argv) {
    OskReplayConfig c;
    osk_replay_default(&c);
    const char *home = getenv("HOME");
    static char root[512];
    snprintf(root, sizeof root, "%s/OpenSK-Vita-data/", home ? home : ".");
    c.data_root = root;
    int quiet = 0, storm = 0;
    u32 scene = 0;
    const char *talk = NULL, *setters = NULL;
    for (int i = 1; i < argc; i++) {
        const char *a = argv[i];
        const char *n = i + 1 < argc ? argv[i + 1] : "";
        if (!strcmp(a, "--data")) { c.data_root = n; i++; }
        else if (!strcmp(a, "--quest")) { if (n[0] >= '0' && n[0] <= '9') c.quest = (u32)strtoul(n, NULL, 0); else c.quest_edid = n; i++; }
        else if (!strcmp(a, "--budget")) { c.budget_us = (u32)atoi(n); i++; }
        else if (!strcmp(a, "--stall")) { c.stall_frames = (u32)atoi(n); i++; }
        else if (!strcmp(a, "--frames")) { c.max_frames = (u32)atoi(n); i++; }
        else if (!strcmp(a, "--vm-kb")) { c.vm_mem_kb = (u32)atoi(n); i++; }
        else if (!strcmp(a, "--no-start-game")) c.start_game_quests = 0;
        else if (!strcmp(a, "--verbose")) c.verbose = 1;
        else if (!strcmp(a, "--save-check")) c.save_check = 1;
        else if (!strcmp(a, "--quiet")) quiet = 1;
        else if (!strcmp(a, "--instant-scenes")) c.instant_scenes = 1;
        else if (!strcmp(a, "--no-talk")) c.talk = 0;
        else if (!strcmp(a, "--no-bot")) c.bot = 0;
        else if (!strcmp(a, "--walk-speakers")) c.walk_speakers = 1;
        else if (!strcmp(a, "--then")) {
            if (c.nthen < OSK_REPLAY_MAX_THEN) { c.then_edid[c.nthen] = (n[0] >= '0' && n[0] <= '9') ? NULL : n; c.then[c.nthen++] = (u32)strtoul(n, NULL, 0); }
            i++;
        }
        else if (!strcmp(a, "--start")) { c.start_ref = (u32)strtoul(n, NULL, 0); i++; }
        else if (!strcmp(a, "--scene-timeout")) { c.scene_phase_timeout = (f32)atof(n); i++; }
        else if (!strcmp(a, "--storm")) { storm = atoi(n); i++; }
        else if (!strcmp(a, "--talk")) { talk = n; i++; }
        else if (!strcmp(a, "--setters")) { setters = n; i++; }
        else if (!strcmp(a, "--scene")) { scene = (u32)strtoul(n, NULL, 0); i++; }
        else { fprintf(stderr, "unknown argument %s\n", a); return 2; }
    }
    if (quiet) osk_log_set_level(OSK_LOG_WARN);
    if (scene) return osk_replay_scene(c.data_root, scene) == 0 ? 0 : 1;
    if (setters) return osk_replay_setters(c.data_root, setters) == 0 ? 0 : 1;
    if (talk) return osk_replay_talk(c.data_root, talk, 4) == 0 ? 0 : 1;
    if (storm) {
        OskStormResult s;
        if (osk_replay_storm(c.data_root, (u32)storm, &s) != 0) return 1;
        printf("HOST storm: %u quests, %u stages, %llu instr, %llu native calls, %u VM errors, %.1f ms => %.2f M instr/s\n",
               s.quests, s.stages, (unsigned long long)s.instructions, (unsigned long long)s.native_calls, s.errors,
               (double)s.busy_ms, (double)s.minstr_per_s);
        return 0;
    }
    OskReplayResult r;
    if (osk_replay_run(&c, &r) != 0) return 1;
    printf("HOST replay %08x: started %u stages %u/%u (forced %u) final %d completed %u | %llu instr, %u errors | %.2f M instr/s | "
           "frame us avg %.1f p50 %u p99 %u max %u (budget %u) | quests started %u objectives %u | init %.1f ms%s\n",
           (unsigned)r.quest, r.started, r.stages_done, r.stages_total, r.stages_forced, r.final_stage, r.completed,
           (unsigned long long)r.instructions, r.errors, (double)r.minstr_per_s, (double)r.frame_us_avg, r.frame_us_p50,
           r.frame_us_p99, r.frame_us_max, c.budget_us, r.quests_started, r.objectives_shown, (double)r.init_ms,
           c.save_check ? (r.save_ok ? " | save/load ok" : " | save/load FAILED") : "");
    printf("HOST replay Q2: natural %u (strict %u), during simulated topic choice %u (%u talks), forced %u (%u after forcing a quest it "
           "waited on) | waits on quests %u, game-time waits %u, setter uses %u | scenes %u/%u, %u lines, "
           "%u phase timeouts | cond aliases %u/%u (max %u us) | conditions %u (%u unknown) | dialogue list max %u us\n",
           r.stages_natural, r.stages_natural_strict, r.stages_by_dialogue, r.talks, r.stages_forced + r.stages_forced_dep, r.stages_forced_dep,
           r.waits_on, r.waits, r.interacts, r.scenes_finished, r.scenes_started, r.scene_lines,
           r.scene_timeouts, r.alias_cond_filled, r.alias_cond_filled + r.alias_cond_failed, r.alias_fill_us_max, r.cond_evals,
           r.cond_unknown, r.dialogue_list_us_max);
    return 0;
}
