/* Vita script/quest bench (title OSKQ00001). Owner: Q1.
 * Runs the MQ101 stage replay (real records.osk + scripts.osk from ux0:data/opensk/) with the app's 1.5 ms
 * budget, then an unbudgeted replay for raw interpreter throughput, and writes the results to
 * ux0:data/opensk/script_bench_log.txt (data: ux0:data/opensk/script_bench/{records,scripts}.osk, else
 * ux0:data/opensk/). In Vita3K the numbers are EMULATOR (correctness only); on hardware the
 * same VPK gives the real-Vita cycles-per-op figure. Done marker: "SCRIPT_BENCH_DONE". */
#include "replay.h"

#include "core/log.h"
#include "core/mem.h"
#include "platform/platform.h"

#include <psp2/kernel/processmgr.h>

#include <stdio.h>

int _newlib_heap_size_user = 96 * 1024 * 1024;

int main(void) {
    if (osk_platform_init() != OSK_OK) return 1;
    osk_log_set_file("ux0:data/opensk/script_bench_log.txt");
    osk_platform_set_clocks(444, 222, 222);
    OSK_LOGI("script bench: start (results from this VPK are labelled by where it runs: Vita3K = EMULATOR)");
    OskReplayConfig c;
    osk_replay_default(&c);
    /* Own subfolder (ux0:data/opensk/script_bench/) so other agents' paks in ux0:data/opensk/ are never replaced;
     * falls back to the shared data root. */
    static const char *k_dir = "ux0:data/opensk/script_bench/";
    FILE *probe = fopen("ux0:data/opensk/script_bench/records.osk", "rb");
    c.data_root = probe ? k_dir : osk_data_root();
    if (probe) fclose(probe);
    OSK_LOGI("script bench: data root %s", c.data_root);
    c.verbose = 1;
    c.save_check = 1;
    OskReplayResult r;
    int ok = osk_replay_run(&c, &r) == 0;
    OSK_LOGI("SCRIPT_BENCH budgeted: ok %d stages %u/%u forced %u final %d errors %u instr %llu M_instr_per_s %.3f "
             "frame_us avg %.1f p50 %u p99 %u max %u save %u",
             ok, r.stages_done, r.stages_total, r.stages_forced, r.final_stage, r.errors, (unsigned long long)r.instructions,
             (double)r.minstr_per_s, (double)r.frame_us_avg, r.frame_us_p50, r.frame_us_p99, r.frame_us_max, r.save_ok);
    c.budget_us = 0;
    c.verbose = 0;
    c.save_check = 0;
    c.start_game_quests = 0;
    ok = osk_replay_run(&c, &r) == 0;
    OSK_LOGI("SCRIPT_BENCH unbudgeted MQ101 only: ok %d stages %u/%u instr %llu busy %.1f ms M_instr_per_s %.3f max_frame_us %u",
             ok, r.stages_done, r.stages_total, (unsigned long long)r.instructions, (double)r.busy_ms, (double)r.minstr_per_s,
             r.frame_us_max);
    OskStormResult sr;
    ok = osk_replay_storm(c.data_root, 100, &sr) == 0;
    OSK_LOGI("SCRIPT_BENCH storm (first 100 quests with fragments): ok %d quests %u stages %u instr %llu natives %llu errors %u "
             "busy %.1f ms M_instr_per_s %.3f",
             ok, sr.quests, sr.stages, (unsigned long long)sr.instructions, (unsigned long long)sr.native_calls, sr.errors,
             (double)sr.busy_ms, (double)sr.minstr_per_s);
    OSK_LOGI("SCRIPT_BENCH_DONE");
    osk_log_flush();
    sceKernelExitProcess(0);
    return 0;
}
