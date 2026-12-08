/* Quest stage replay (host tool + Vita bench share this). Owner: Q1.
 *
 * Runs the real quest runtime over real data (records.osk + scripts.osk) frame by frame at 60 Hz with the app's
 * script budget. The target quest is started; whenever its stage has not advanced for `stall_frames` frames (the
 * scripts are waiting on things this engine does not simulate yet: AI packages, dialogue, combat, the player), the
 * replay sets the next defined stage, as a player/AI would. Reports which stages the scripts reached by
 * themselves, which were forced, all quests the cascade touched, and the per-frame cost. */
#include "replay.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "core/log.h"
#include "core/profile.h"
#include "quest/quest_internal.h"

static int cmp_u32(const void *a, const void *b) {
    u32 x = *(const u32 *)a, y = *(const u32 *)b;
    return x < y ? -1 : x > y;
}

/* stage log: which stages of the target quest were set by scripts vs by the replay */
static struct { u32 quest; int forcing; u32 n; u32 stage[512]; u8 forced[512]; u32 other_stages; } g_log;
static void on_stage(void *user, u32 quest, u32 stage) {
    (void)user;
    if (quest != g_log.quest) { g_log.other_stages++; return; }
    if (g_log.n < 512) { g_log.stage[g_log.n] = stage; g_log.forced[g_log.n] = (u8)g_log.forcing; g_log.n++; }
}

void osk_replay_default(OskReplayConfig *c) {
    memset(c, 0, sizeof *c);
    c->data_root = "";
    c->quest = 0x0003372Bu; /* MQ101 "Unbound" (Helgen) */
    c->budget_us = 1500;
    c->stall_frames = 240;
    c->max_frames = 60 * 60 * 20;
    c->start_game_quests = 1;
    c->vm_mem_kb = 6144;
}

int osk_replay_run(const OskReplayConfig *rc, OskReplayResult *res) {
    memset(res, 0, sizeof *res);
    OskQuestAppConfig ac;
    osk_quest_app_default_config(&ac);
    ac.data_root = rc->data_root;
    ac.start_game_quests = rc->start_game_quests;
    ac.assume_loaded = 1;
    ac.vm_mem_kb = rc->vm_mem_kb;
    u64 t_init = osk_time_us();
    if (osk_quest_init(&ac) != OSK_OK) { OSK_LOGE("replay: quest init failed (data root '%s')", rc->data_root); return -1; }
    res->init_ms = (f32)(osk_time_us() - t_init) / 1000.f;
    OskQuestSys *qs = osk_quest_app_sys();
    OskScriptVM *vm = osk_quest_app_vm();
    int qi = osk_q_index(qs, rc->quest);
    if (qi < 0) { OSK_LOGE("replay: quest %08x not in QUST", (unsigned)rc->quest); osk_quest_shutdown(); return -1; }
    const OskRecQust *q = &qs->qrows[qi];
    const OskRecQuestStage *sg = (const OskRecQuestStage *)osk_q_list(qs->t.qust, q->stages, 4);
    u32 nst = q->stages.count;
    OskScriptStats s0;
    osk_script_stats(vm, &s0);
    memset(&g_log, 0, sizeof g_log);
    g_log.quest = rc->quest;
    OskQuestHooks hk;
    memset(&hk, 0, sizeof hk);
    hk.stage = on_stage;
    osk_quest_sys_set_hooks(qs, &hk);
    /* frame 0: start-game quests already queued their OnInit; start the target */
    osk_quest_start(qs, rc->quest);
    const f32 dt = 1.f / 60.f;
    const f32 pos[3] = {0, 0, 0};
    s32 last_stage = -1;
    u32 still = 0, next_forced = 0;
    u32 *frame_us = (u32 *)malloc(sizeof(u32) * rc->max_frames);
    u64 busy_us = 0, instr = 0, active_us = 0;
    u32 active_frames = 0;
    u32 f = 0;
    for (; f < rc->max_frames; f++) {
        u64 t0 = osk_time_us();
        OskScriptStats a, b;
        osk_script_stats(vm, &a);
        osk_quest_update(dt, pos, rc->budget_us);
        osk_script_stats(vm, &b);
        u32 us = (u32)(osk_time_us() - t0);
        if (frame_us) frame_us[f] = us;
        busy_us += us;
        instr += b.instructions - a.instructions;
        if (b.instructions != a.instructions) { active_us += us; active_frames++; }
        if (b.instructions - a.instructions > res->max_frame_instr) res->max_frame_instr = (u32)(b.instructions - a.instructions);
        s32 st = osk_quest_get_stage(qs, rc->quest);
        if (st != last_stage) {
            last_stage = st;
            still = 0;
        } else if (++still >= rc->stall_frames) {
            /* force the first defined stage above the current one that is not done yet */
            u32 k = next_forced;
            while (k < nst && (sg[k].index <= (u32)(st > 0 ? st : 0) || osk_quest_stage_done(qs, rc->quest, sg[k].index))) k++;
            if (k >= nst) break;
            next_forced = k;
            g_log.forcing = 1;
            osk_quest_set_stage(qs, rc->quest, sg[k].index);
            g_log.forcing = 0;
            res->stages_forced++;
            still = 0;
        }
        if (!osk_quest_is_running(qs, rc->quest) && f > 10) break;
    }
    res->frames = f;
    /* stages reached */
    for (u32 k = 0; k < nst; k++) res->stages_done += osk_quest_stage_done(qs, rc->quest, sg[k].index);
    res->stages_total = nst;
    res->final_stage = osk_quest_get_stage(qs, rc->quest);
    res->completed = osk_quest_is_completed(qs, rc->quest);
    OskScriptStats s1;
    osk_script_stats(vm, &s1);
    res->instructions = s1.instructions - s0.instructions;
    res->native_calls = s1.native_calls - s0.native_calls;
    res->errors = s1.errors - s0.errors;
    res->events_dropped = (u32)s1.events_dropped;
    res->busy_ms = (f32)busy_us / 1000.f;
    res->minstr_per_s = active_us ? (f32)((double)instr / (double)active_us) : 0.f; /* over frames that ran code */
    res->active_frames = active_frames;
    res->active_ms = (f32)active_us / 1000.f;
    for (u32 i = 0; i < g_log.n; i++) res->stages_by_script += !g_log.forced[i];
    res->other_quest_stages = g_log.other_stages;
    if (frame_us && f) {
        qsort(frame_us, f, sizeof(u32), cmp_u32);
        res->frame_us_p50 = frame_us[f / 2];
        res->frame_us_p99 = frame_us[(u32)((u64)f * 99 / 100)];
        res->frame_us_max = frame_us[f - 1];
        res->frame_us_avg = (f32)busy_us / (f32)f;
    }
    free(frame_us);
    OskQuestStats qst;
    osk_quest_sys_stats(qs, &qst);
    res->quests_started = qst.quests_started;
    res->objectives_shown = qst.objectives_shown;
    res->scenes_instant = qst.scenes_instant;
    res->classes_loaded = s1.classes_loaded;
    res->instances = s1.instances;
    res->heap_used = (u32)s1.heap_used;

    OSK_LOGI("replay %s (%08x): %u frames (%.1f s game), stages done %u/%u (forced %u), final stage %d, completed %d",
             osk_quest_edid(qs, rc->quest), (unsigned)rc->quest, res->frames, (double)res->frames / 60.0, res->stages_done,
             res->stages_total, res->stages_forced, res->final_stage, res->completed);
    OSK_LOGI("replay: stages set by scripts %u (incl. cascades from forced ones), stages set in other quests %u",
             res->stages_by_script, res->other_quest_stages);
    OSK_LOGI("replay: %llu instructions, %llu native calls, %u VM errors, busy %.1f ms (%u frames ran code, %.1f ms) => %.2f M "
             "instr/s; frame us avg %.1f p50 %u p99 %u max %u (budget %u); max instr/frame %u",
             (unsigned long long)res->instructions, (unsigned long long)res->native_calls, res->errors, (double)res->busy_ms,
             res->active_frames, (double)res->active_ms, (double)res->minstr_per_s, (double)res->frame_us_avg, res->frame_us_p50, res->frame_us_p99, res->frame_us_max,
             rc->budget_us, res->max_frame_instr);
    OSK_LOGI("replay: quests started %u, objectives shown %u, instant scenes %u, classes %u, instances %u, VM heap %u B, "
             "events dropped %u, init %.1f ms",
             res->quests_started, res->objectives_shown, res->scenes_instant, res->classes_loaded, res->instances, res->heap_used,
             res->events_dropped, (double)res->init_ms);
    if (rc->verbose) {
        char line[2048];
        u32 o = 0;
        for (u32 i = 0; i < g_log.n && o + 16 < sizeof line; i++)
            o += (u32)snprintf(line + o, sizeof line - o, " %u%s", g_log.stage[i], g_log.forced[i] ? "f" : "");
        line[o] = 0;
        OSK_LOGI("  stage order (f = forced by the replay):%s", line);
        if (g_log.n > 8) {
            o = 0;
            for (u32 i = g_log.n - 8; i < g_log.n; i++)
                o += (u32)snprintf(line + o, sizeof line - o, " %u%s", g_log.stage[i], g_log.forced[i] ? "f" : "");
            OSK_LOGI("  last 8 of %u stage sets:%s", g_log.n, line);
        }
        u32 forms[256];
        u32 n = osk_quest_list_touched(qs, forms, 256);
        for (u32 i = 0; i < n; i++)
            OSK_LOGI("  touched %08x %-28s stage %4d %s%s", (unsigned)forms[i], osk_quest_edid(qs, forms[i]),
                     osk_quest_get_stage(qs, forms[i]), osk_quest_is_running(qs, forms[i]) ? "running" : "stopped",
                     osk_quest_is_completed(qs, forms[i]) ? " completed" : "");
        const char *what[16];
        u32 cnt[16];
        u32 nk = osk_script_error_kinds(vm, what, cnt, 16);
        for (u32 i = 0; i < nk; i++) OSK_LOGI("  VM error kind: %u x %s", cnt[i], what[i]);
        char obj[160];
        u32 oq = 0;
        if (osk_quest_active_objective(qs, obj, sizeof obj, &oq)) OSK_LOGI("  active objective (%s): %s", osk_quest_edid(qs, oq), obj);
    }
    /* save/load round trip (correctness): the blob must load back into the same system */
    if (rc->save_check) {
        u32 cap = 4u << 20;
        void *buf = malloc(cap);
        u32 n = buf ? osk_quest_save(qs, buf, cap) : 0;
        int stage_before = osk_quest_get_stage(qs, rc->quest);
        OskResult lr = n ? osk_quest_load(qs, buf, n) : OSK_ERR_NOMEM;
        res->save_bytes = n;
        res->save_ok = n && lr == OSK_OK && osk_quest_get_stage(qs, rc->quest) == stage_before;
        OSK_LOGI("replay: save %u bytes, load %s", n, res->save_ok ? "ok" : "FAILED");
        free(buf);
    }
    osk_quest_shutdown();
    return 0;
}

/* Stage storm: every quest's stage fragments in ascending order, unbudgeted, real natives (instant scenes,
 * Is3DLoaded = true). Waits advance 0.25 s of VM time per step (at most 8 steps per stage). Interpreter throughput
 * over real vanilla fragments including native calls. */
int osk_replay_storm(const char *data_root, u32 max_quests, OskStormResult *res) {
    memset(res, 0, sizeof *res);
    OskQuestAppConfig ac;
    osk_quest_app_default_config(&ac);
    ac.data_root = data_root;
    ac.start_game_quests = 0;
    ac.assume_loaded = 1;
    ac.vm_mem_kb = 8192;
    if (osk_quest_init(&ac) != OSK_OK) return -1;
    OskQuestSys *qs = osk_quest_app_sys();
    OskScriptVM *vm = osk_quest_app_vm();
    OskScriptStats s0, s1;
    osk_script_stats(vm, &s0);
    u64 busy = 0;
    for (u32 qi = 0; qi < qs->nquest && res->quests < max_quests; qi++) {
        const OskRecQust *q = &qs->qrows[qi];
        u32 quest = qs->qkeys[qi];
        const OskScrBindForm *bf = osk_script_bindings_find(qs->bind, quest);
        if (!bf || !bf->frag_count) continue;
        res->quests++;
        const OskRecQuestStage *sg = (const OskRecQuestStage *)osk_q_list(qs->t.qust, q->stages, 4);
        u64 t0 = osk_time_us();
        osk_quest_start(qs, quest);
        for (u32 k = 0; k < q->stages.count; k++) {
            if (osk_quest_set_stage(qs, quest, sg[k].index)) res->stages++;
            for (int step = 0; step < 8; step++) {
                osk_script_run(vm, step ? 0.25f : 0.f, 0, 200000);
                OskScriptStats st;
                osk_script_stats(vm, &st);
                if (st.stacks_live == st.stacks_waiting && step) break;
                if (!st.stacks_live) break;
            }
        }
        busy += osk_time_us() - t0;
    }
    osk_script_stats(vm, &s1);
    res->instructions = s1.instructions - s0.instructions;
    res->native_calls = s1.native_calls - s0.native_calls;
    res->errors = s1.errors - s0.errors;
    res->busy_ms = (f32)busy / 1000.f;
    res->minstr_per_s = busy ? (f32)((double)res->instructions / (double)busy) : 0.f;
    res->classes = s1.classes_loaded;
    OSK_LOGI("storm: %u quests, %u stages set, %llu instructions, %llu native calls, %u VM errors, %.1f ms => %.2f M instr/s "
             "(incl. native calls, class loads and quest bookkeeping), classes %u",
             res->quests, res->stages, (unsigned long long)res->instructions, (unsigned long long)res->native_calls, res->errors,
             (double)res->busy_ms, (double)res->minstr_per_s, res->classes);
    osk_quest_shutdown();
    return 0;
}
