/* Quest stage replay (host tool + Vita bench share this). Owner: Q1.
 *
 * Runs the real quest runtime over real data (records.osk + scripts.osk) frame by frame at 60 Hz with the app's
 * script budget. The target quest is started; whenever its stage has not advanced for `stall_frames` frames (the
 * scripts are waiting on things this engine does not simulate yet: AI packages, dialogue, combat, the player), the
 * replay sets the next defined stage, as a player/AI would. Reports which stages the scripts reached by
 * themselves, which were forced, all quests the cascade touched, and the per-frame cost. */
#include "replay.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "core/log.h"
#include "core/profile.h"
#include "dialogue/dialogue.h"
#include "quest/quest_internal.h"

static int cmp_u32(const void *a, const void *b) {
    u32 x = *(const u32 *)a, y = *(const u32 *)b;
    return x < y ? -1 : x > y;
}

/* stage log: which stages of the target quest were set by scripts vs by the replay */
/* forced: 0 script (scenes, fragments, cascades), 1 forced by the replay, 2 during a simulated player topic choice */
/* related: quests whose stage a script set in the same frame as a natural stage of the target (its fragments drive
 * them: MQ101 -> MQ101DragonAttack). Their stage changes and scenes count as progress, not as a stall. */
static struct {
    u32 quest; int forcing; u32 n; u32 stage[512]; u8 forced[512]; u32 timeouts[512]; u32 other_stages; OskQuestSys *qs;
    u32 frame, target_frame, related[16], nrelated, related_moved, timeout_base;
} g_log;
static int log_related(u32 quest) {
    for (u32 i = 0; i < g_log.nrelated; i++) if (g_log.related[i] == quest) return 1;
    return 0;
}
static void bot_progress(void);
static void on_stage(void *user, u32 quest, u32 stage) {
    (void)user;
    if (quest == g_log.quest || log_related(quest)) bot_progress();
    if (quest != g_log.quest) {
        g_log.other_stages++;
        if (log_related(quest)) g_log.related_moved = 1;
        else if (g_log.frame == g_log.target_frame && g_log.nrelated < 16) {
            g_log.related[g_log.nrelated++] = quest;
            g_log.related_moved = 1;
        }
        return;
    }
    if (!g_log.forcing) g_log.target_frame = g_log.frame;
    if (g_log.n < 512) {
        g_log.stage[g_log.n] = stage;
        g_log.forced[g_log.n] = (u8)g_log.forcing;
        g_log.timeouts[g_log.n] = g_log.qs ? g_log.qs->q2.scene_phase_timeouts - g_log.timeout_base : 0;
        g_log.n++;
    }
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
    c->scene_phase_timeout = 20.f;
    c->talk = 1;
    c->bot = 1;
}

/* Simulated player: talk to the target quest's filled actor aliases and pick the first available topic that belongs
 * to the quest and was not picked before. Returns 1 if a line started. */
static u32 g_picked[256], g_npicked;
static int replay_talk(OskQuestSys *qs, u32 quest) {
    int qi = osk_q_index(qs, quest);
    if (qi < 0) return 0;
    const OskRecQust *q = &qs->qrows[qi];
    const OskRecQuestAlias *a = (const OskRecQuestAlias *)osk_q_list(qs->t.qust, q->aliases, 16);
    for (u32 i = 0; i < q->aliases.count; i++) {
        if (a[i].kind != OSK_QALIAS_REF) continue;
        u32 actor = qs->alias_fill[q->aliases.first + i];
        const OskRecRefLoc *l = actor ? osk_q_refl(qs, actor) : NULL;
        if (!l || !(l->flags & OSK_REFL_ACTOR)) continue;
        if (!osk_dialogue_begin(actor)) continue;
        /* skip the greeting */
        OskDialogueInput skip = {0, 0, 0, 0, 1};
        for (int k = 0; k < 64 && osk_dialogue_active() && osk_dialogue_view()->speaking; k++) osk_dialogue_update(0.1f, &skip);
        const OskDialogueView *v = osk_dialogue_view();
        for (u32 c = 0; osk_dialogue_active() && c < v->nchoices; c++) {
            const OskRecDial *d = (const OskRecDial *)osk_rec_find(qs->t.dial, v->choice_topic[c]);
            if (!d || d->quest != quest) continue;
            int seen = 0;
            for (u32 k = 0; k < g_npicked; k++) seen |= g_picked[k] == v->choice_topic[c];
            if (seen) continue;
            if (g_npicked < 256) g_picked[g_npicked++] = v->choice_topic[c];
            OSK_LOGI("replay: player talks to %s (%08x), picks \"%s\"", v->speaker_name, (unsigned)actor, v->choices[c]);
            osk_dialogue_choose(c);
            return 1;
        }
        osk_dialogue_end();
    }
    return 0;
}

#include "asset/pak.h"
#include "audio/audio.h"
#include <osk/actors.h>

/* Same voice-type source as the app (osk_actors_traits_npc): ACHR.npc -> NPCA.traits_npc from actor_records.osk.
 * Used by the dialogue module and (Q3) by the quest conditions (GetIsVoiceType/GetIsRace/GetIsSex via the world fns). */
static void *g_achr, *g_npca;
static void *load_table(OskPak *p, u32 fourcc) {
    const OskPakEntry *e = p ? osk_pak_find(p, osk_synth_key(OSK_ASSET_RECORDS, OSK_REC_KIND_TABLE, fourcc, 0)) : NULL;
    void *m = e ? malloc(e->size) : NULL;
    if (m && osk_pak_read_sync(p, e, 0, m, e->size) != (s64)e->size) { free(m); m = NULL; }
    return m;
}
static u32 replay_traits_npc(void *user, u32 ref) {
    (void)user;
    const OskRecActorRef *r = g_achr ? (const OskRecActorRef *)osk_rec_find(g_achr, ref) : NULL;
    if (!r || !r->npc) return 0;
    const OskRecNpcLook *l = g_npca ? (const OskRecNpcLook *)osk_rec_find(g_npca, r->npc) : NULL;
    return l && l->traits_npc ? l->traits_npc : r->npc;
}
static void replay_actor_tables(const char *data_root) {
    char ap[512];
    snprintf(ap, sizeof ap, "%sactor_records.osk", data_root);
    OskPak *arp = osk_pak_mount(ap);
    g_achr = load_table(arp, OSK_FOURCC('A', 'C', 'H', 'R'));
    g_npca = load_table(arp, OSK_FOURCC('N', 'P', 'C', 'A'));
    if (arp) osk_pak_unmount(arp);
}
static void replay_actor_tables_free(void) {
    free(g_achr);
    free(g_npca);
    g_achr = g_npca = NULL;
}
static void replay_world_fns(OskQuestSys *qs) {
    OskQuestWorldFns wf;
    memset(&wf, 0, sizeof wf);
    wf.actor_traits_npc = replay_traits_npc;
    osk_quest_sys_set_world_fns(qs, &wf);
}


/* ---------------------------------------------------------------- T-QUEST: simulated player
 * A deterministic stand-in for a player (HOST replays have no input): it follows the player's own AI package when
 * scripts made the player AI-driven or put it in a scene package action; else, with movement controls enabled, it walks
 * behind an actor escorting it, else to the active objective target of the replayed quest (doors between spaces taken
 * through the 'DOOR' table, activating what it arrives at), and it fights hostile actors of the replayed quest's
 * aliases near it (abstract: a hostile within 1200 units dies after 3 s, counted as a bot kill). Its position is what
 * trigger volumes, distance conditions and Is3DLoaded see. Speeds: run 300 units/s. */
typedef struct Bot {
    f32 pos[3];
    u32 world, cell;
    u32 fight, last_act;
    f32 fight_t, act_cool;
    u32 kills, activations, door_hops, teleports;
    f32 walked;
    f32 idle_t, trig_t, trig_pos[3]; /* at the objective with nothing happening: walk through pending set-stage triggers */
    u32 trig, trig_walks, wait_trig;
    f32 via_t, via_pos[3];
    u32 via;
    u32 lead, follows; /* the last actor that talked to the player: followed while its package travels */
    f32 lead_t;
} Bot;
static Bot g_bot;
static void bot_progress(void) { g_bot.idle_t = 0; g_bot.trig = 0; g_bot.trig_t = 0; g_bot.via = 0; g_bot.via_t = 0; }

static void bot_moved(void *user, const f32 pos[3], f32 rot_z, u32 world, u32 cell) {
    (void)user; (void)rot_z;
    memcpy(g_bot.pos, pos, 12);
    g_bot.world = cell ? 0 : world;
    g_bot.cell = cell;
    g_bot.teleports++;
}
static f32 bot_d2(const f32 a[3], const f32 b[3]) {
    f32 dx = a[0] - b[0], dy = a[1] - b[1];
    return sqrtf(dx * dx + dy * dy);
}
static int bot_same(u32 w1, u32 c1, u32 w2, u32 c2) { return c1 ? c1 == c2 : (!c2 && w1 == w2); }
/* Walks towards (goal, space); returns 1 within radius. */
static int bot_walk(OskQuestSys *qs, const f32 goal[3], u32 gw, u32 gc, f32 radius, f32 speed, f32 dt) {
    f32 tgt[3];
    u32 door = 0;
    f32 dest[3] = {0, 0, 0};
    u32 dw = 0, dc = 0;
    if (bot_same(g_bot.world, g_bot.cell, gw, gc)) {
        if (bot_d2(g_bot.pos, goal) <= radius) return 1;
        memcpy(tgt, goal, 12);
    } else {
        door = osk_quest_door_route(qs, g_bot.world, g_bot.cell, g_bot.pos, gw, gc, tgt, dest, &dw, &dc);
        if (!door) return 0;
    }
    f32 d = bot_d2(g_bot.pos, tgt), step = speed * dt;
    if (d <= step + (door ? 64.f : 1.f)) {
        if (door) {
            osk_quest_activate(qs, door, 0x14);
            memcpy(g_bot.pos, dest, 12);
            g_bot.world = dc ? 0 : dw;
            g_bot.cell = dc;
            g_bot.door_hops++;
            return 0;
        }
        memcpy(g_bot.pos, tgt, 12);
    } else {
        f32 k = step / d;
        for (int i = 0; i < 3; i++) g_bot.pos[i] += (tgt[i] - g_bot.pos[i]) * k;
    }
    g_bot.walked += step < d ? step : d;
    return !door && bot_d2(g_bot.pos, goal) <= radius;
}

static void bot_init(OskQuestSys *qs, u32 quest, u32 start_ref) {
    memset(&g_bot, 0, sizeof g_bot);
    g_bot.world = 0x3C;
    u32 ref = start_ref;
    if (!ref && quest == 0x0003372Bu) { /* MQ101: the prisoners' cart (alias Cart1), as the new game places the player */
        int qi = osk_q_index(qs, quest);
        const OskRecQust *q = qi >= 0 ? &qs->qrows[qi] : NULL;
        const OskRecQuestAlias *a = q ? (const OskRecQuestAlias *)osk_q_list(qs->t.qust, q->aliases, 16) : NULL;
        for (u32 i = 0; q && i < q->aliases.count && !ref; i++)
            if (!strcmp(osk_quest_strp(qs, a[i].name), "Cart1")) ref = osk_quest_alias_ref(qs, quest, a[i].id);
    }
    if (!ref) ref = 0x00013806u; /* RiverwoodStartMarker (the app's debug start) */
    u32 w = 0, c = 0;
    if (osk_quest_ref_position(qs, ref, g_bot.pos, &w, &c)) { g_bot.world = c ? 0 : w; g_bot.cell = c; }
    OSK_LOGI("replay bot: start at %08x (%.0f %.0f %.0f) world %08x cell %08x", (unsigned)ref, (double)g_bot.pos[0],
             (double)g_bot.pos[1], (double)g_bot.pos[2], (unsigned)g_bot.world, (unsigned)g_bot.cell);
}

static void bot_step(OskQuestSys *qs, u32 quest, f32 dt) {
    static f32 trace_t;
    static int trace = -1;
    if (trace < 0) trace = getenv("OSK_BOT_TRACE") != NULL;
    if (trace && (trace_t += dt) >= 2.f) {
        trace_t = 0;
        OskQuestTarget tg[4];
        u32 nt = osk_quest_active_targets(qs, tg, 4);
        OSK_LOGI("TRACE bot at (%.0f %.0f %.0f) w%08X c%08X | driven %d controls %x | target %08X (%.0f %.0f %.0f) c%08X",
                 (double)g_bot.pos[0], (double)g_bot.pos[1], (double)g_bot.pos[2], (unsigned)g_bot.world, (unsigned)g_bot.cell,
                 osk_quest_player_ai_driven(qs), (unsigned)osk_quest_player_controls(qs), nt ? (unsigned)tg[0].alias_ref : 0u,
                 nt ? (double)tg[0].pos[0] : 0., nt ? (double)tg[0].pos[1] : 0., nt ? (double)tg[0].pos[2] : 0., nt ? (unsigned)tg[0].cell : 0u);
    }
    f32 seat[3];
    if (osk_quest_player_vehicle(qs, seat)) { /* riding a cart (Actor.SetVehicle): sit where the cart is */
        memcpy(g_bot.pos, seat, 12);
        return;
    }
    if (osk_dialogue_active()) return;
    OskQuestAiDirective d;
    if (osk_quest_ai_directive(qs, 0x14, &d) && (osk_quest_player_ai_driven(qs) || (osk_quest_player_controls(qs) & OSK_QCTL_MOVEMENT))) {
        static const f32 kSp[4] = {95.f, 220.f, 380.f, 140.f};
        if (d.kind == OSK_QAI_DIR_GOTO || d.kind == OSK_QAI_DIR_USE || d.kind == OSK_QAI_DIR_FOLLOW || d.kind == OSK_QAI_DIR_HOLD)
            bot_walk(qs, d.goal, d.world, d.cell, d.kind == OSK_QAI_DIR_FOLLOW ? 200.f : d.radius * 0.5f, kSp[d.speed & 3], dt);
        return;
    }
    if (osk_quest_player_controls(qs) & OSK_QCTL_MOVEMENT) return;
    if (osk_quest_race_menu_open(qs)) return;
    /* fight: hostile aliases of the quest near the player */
    if (g_bot.fight) {
        f32 p[3];
        u32 w = 0, c = 0;
        if (!osk_quest_ref_position(qs, g_bot.fight, p, &w, &c) || osk_quest_ref_disabled(qs, g_bot.fight) ||
            !osk_quest_actor_hostile(qs, g_bot.fight)) g_bot.fight = 0;
        else if ((g_bot.fight_t += dt) >= 3.f) {
            osk_quest_actor_hit(qs, g_bot.fight, 0x14, 0);
            osk_quest_actor_combat_state(qs, g_bot.fight, 0, 0);
            osk_quest_actor_killed(qs, g_bot.fight, 0x14);
            OSK_LOGI("replay bot: killed hostile %08x %s", (unsigned)g_bot.fight, osk_quest_ref_name(qs, g_bot.fight));
            g_bot.kills++;
            g_bot.fight = 0;
        } else {
            bot_walk(qs, p, w, c, 150.f, 300.f, dt);
            return;
        }
    }
    {
        int qi = osk_q_index(qs, quest);
        const OskRecQust *q = qi >= 0 ? &qs->qrows[qi] : NULL;
        const OskRecQuestAlias *a = q ? (const OskRecQuestAlias *)osk_q_list(qs->t.qust, q->aliases, 16) : NULL;
        for (u32 i = 0; q && i < q->aliases.count; i++) {
            if (a[i].kind != OSK_QALIAS_REF) continue;
            u32 f = qs->alias_fill[q->aliases.first + i];
            if (!f || f == 0x14 || osk_quest_ref_disabled(qs, f) || !osk_quest_actor_hostile(qs, f)) continue;
            f32 p[3];
            u32 w = 0, c = 0;
            if (!osk_quest_ref_position(qs, f, p, &w, &c) || !bot_same(g_bot.world, g_bot.cell, c ? 0 : w, c)) continue;
            if (bot_d2(p, g_bot.pos) > 1200.f) continue;
            g_bot.fight = f;
            g_bot.fight_t = 0;
            /* abstract fight: both enter combat and trade a hit */
            osk_quest_actor_combat_state(qs, f, 0x14, 1);
            osk_quest_actor_hit(qs, f, 0x14, 0);
            osk_quest_actor_hit(qs, 0x14, f, 0);
            return;
        }
    }
    /* a scene of the quest waits on a stage a set-stage trigger close by sets ("go on, through there": MQ101 267 in the
     * keep): walk into it */
    {
        u32 wq = 0, ws = 0;
        f32 tp[3];
        if (osk_quest_scene_waiting_stage(qs, quest, &wq, &ws)) {
            u32 t = osk_quest_stage_trigger(qs, wq, ws, g_bot.world, g_bot.cell, g_bot.pos, 6000.f, tp);
            if (t) {
                if (t != g_bot.wait_trig) {
                    g_bot.wait_trig = t;
                    g_bot.trig_walks++;
                    OSK_LOGI("replay bot: a scene waits on %s %u: walking into trigger %08x", osk_quest_name(qs, wq),
                             (unsigned)ws, (unsigned)t);
                }
                bot_walk(qs, tp, g_bot.world, g_bot.cell, 8.f, 300.f, dt);
                return;
            }
        }
    }
    /* a scene of the quest waits for the player to come over ("come here, let me get those bonds off") */
    {
        f32 within = 0, p[3];
        u32 w = 0, c = 0, who = osk_quest_scene_player_goal(qs, quest, &within);
        if (who && osk_quest_ref_position(qs, who, p, &w, &c)) {
            f32 r = within > 32.f ? within * 0.5f : 16.f;
            bot_walk(qs, p, c ? 0 : w, c, r, 300.f, dt);
            return;
        }
    }
    /* the actor that just talked to the player ("follow me!") walks off: go with it */
    if (g_bot.lead) {
        OskQuestAiDirective ld;
        f32 p[3];
        u32 w = 0, c = 0;
        g_bot.lead_t += dt;
        if (g_bot.lead_t < 180.f && osk_quest_ai_directive(qs, g_bot.lead, &ld) && !ld.done && ld.kind == OSK_QAI_DIR_GOTO &&
            osk_quest_ref_position(qs, g_bot.lead, p, &w, &c)) {
            bot_walk(qs, p, c ? 0 : w, c, 200.f, 300.f, dt);
            return;
        }
        if (g_bot.lead_t > 3.f) g_bot.lead = 0; /* arrived / not leading anywhere */
    }
    /* an actor escorting the player: keep up behind it */
    OskQuestAiDirective dirs[96];
    u32 nd = osk_quest_ai_directives(qs, dirs, 96);
    for (u32 i = 0; i < nd; i++) {
        if (dirs[i].proc != OSK_AIPROC_ESCORT || dirs[i].target != 0x14 || dirs[i].done) continue;
        f32 p[3];
        u32 w = 0, c = 0;
        if (!osk_quest_ref_position(qs, dirs[i].ref, p, &w, &c)) continue;
        bot_walk(qs, p, c ? 0 : w, c, 200.f, 300.f, dt);
        return;
    }
    /* waited at the objective: a player looks around; walk into the nearest set-stage trigger of the replayed quest
     * (or a quest its fragments drive) that would fire now -- the level's own path (MQ101: tower -> inn -> street) */
    /* exteriors only: interiors are corridors behind gates the replay cannot see (no collision): there the bot
     * keeps to the objectives, which the scripts move as the gates open */
    if (g_bot.idle_t >= 3.f && !g_bot.cell) {
        if ((g_bot.trig_t -= dt) <= 0.f) {
            u32 qq[17];
            u32 nq = 0;
            qq[nq++] = quest;
            for (u32 i = 0; i < g_log.nrelated; i++) qq[nq++] = g_log.related[i];
            u32 t = osk_quest_pending_stage_trigger(qs, qq, nq, g_bot.world, g_bot.cell, g_bot.pos, 6000.f, g_bot.trig_pos);
            if (t && t != g_bot.trig) {
                g_bot.trig_walks++;
                OSK_LOGI("replay bot: walking into trigger %08x (%.0f %.0f %.0f)", (unsigned)t, (double)g_bot.trig_pos[0],
                         (double)g_bot.trig_pos[1], (double)g_bot.trig_pos[2]);
            }
            g_bot.trig = t;
            g_bot.trig_t = 1.f;
        }
        if (g_bot.trig) {
            bot_walk(qs, g_bot.trig_pos, g_bot.world, g_bot.cell, 8.f, 300.f, dt);
            return;
        }
        /* nothing to walk into: the door next to the objective marker ("Enter the Keep": the marker stands at it) */
        int greeter = 0; /* someone is on the way to talk to the player (Force Greet): wait for them */
        {
            OskQuestAiDirective dd[96];
            u32 n = osk_quest_ai_directives(qs, dd, 96);
            for (u32 k = 0; k < n && !greeter; k++) greeter = dd[k].proc == OSK_AIPROC_FORCE_GREET && !dd[k].done;
        }
        if (!greeter && g_bot.idle_t >= 10.f && !osk_q_ai_quest_travelling(qs, quest) && (g_bot.act_cool -= dt) <= 0.f) {
            f32 dp[3], dest[3];
            u32 dw = 0, dc = 0;
            u32 door = osk_quest_door_near(qs, g_bot.world, g_bot.cell, g_bot.pos, 512.f, dp);
            g_bot.act_cool = 2.f;
            if (door && osk_quest_activate(qs, door, 0x14) && osk_quest_door_dest(qs, door, dest, &dw, &dc)) {
                g_bot.activations++;
                memcpy(g_bot.pos, dest, 12);
                g_bot.world = dw;
                g_bot.cell = dc;
                g_bot.door_hops++;
                bot_progress();
                OSK_LOGI("replay bot: through door %08x next to the objective -> cell %08x world %08x", (unsigned)door,
                         (unsigned)dc, (unsigned)dw);
                return;
            }
        }
    }
    /* the active objective of the replayed quest */
    OskQuestTarget tg[8];
    u32 nt = osk_quest_active_targets(qs, tg, 8);
    for (u32 i = 0; i < nt; i++) {
        if (tg[i].quest != quest) continue;
        /* a set-stage trigger near the way to the objective: the street the level leads through (MQ101DragonAttack 164
         * enables Ralof outside the keep) -- straight lines would cut past it */
        if (bot_same(g_bot.world, g_bot.cell, tg[i].cell ? 0 : tg[i].world, tg[i].cell) && (g_bot.via_t -= dt) <= 0.f) {
            u32 qq[17];
            u32 nq = 0;
            qq[nq++] = quest;
            for (u32 k = 0; k < g_log.nrelated; k++) qq[nq++] = g_log.related[k];
            u32 t = osk_quest_pending_stage_trigger(qs, qq, nq, g_bot.world, g_bot.cell, g_bot.pos, g_bot.cell ? 1500.f : 2000.f, g_bot.via_pos);
            if (t && t != g_bot.via) {
                g_bot.trig_walks++;
                OSK_LOGI("replay bot: trigger %08x near the way to the objective (%.0f %.0f %.0f)", (unsigned)t,
                         (double)g_bot.via_pos[0], (double)g_bot.via_pos[1], (double)g_bot.via_pos[2]);
            }
            g_bot.via = t;
            g_bot.via_t = 1.f;
        }
        if (g_bot.via && bot_same(g_bot.world, g_bot.cell, tg[i].cell ? 0 : tg[i].world, tg[i].cell)) {
            if (bot_walk(qs, g_bot.via_pos, g_bot.world, g_bot.cell, 8.f, 300.f, dt)) g_bot.via_t = 0.f;
            return;
        }
        if (bot_walk(qs, tg[i].pos, tg[i].cell ? 0 : tg[i].world, tg[i].cell, 160.f, 300.f, dt)) {
            g_bot.idle_t += dt;
            if ((g_bot.act_cool -= dt) <= 0.f && tg[i].alias_ref && tg[i].alias_ref != g_bot.last_act) {
                int ok = osk_quest_activate(qs, tg[i].alias_ref, 0x14);
                g_bot.activations++;
                g_bot.act_cool = 2.f;
                f32 dp[3];
                u32 dw = 0, dc = 0;
                if (ok && osk_quest_door_dest(qs, tg[i].alias_ref, dp, &dw, &dc)) {
                    /* a door objective: go through it (the game loads the other side) */
                    memcpy(g_bot.pos, dp, 12);
                    g_bot.world = dw;
                    g_bot.cell = dc;
                    g_bot.door_hops++;
                    OSK_LOGI("replay bot: through door %08x -> cell %08x world %08x", (unsigned)tg[i].alias_ref, (unsigned)dc, (unsigned)dw);
                } else if (ok) g_bot.last_act = tg[i].alias_ref; /* blocked / locked doors: try again */
            }
        }
        return;
    }
}

/* --then: one line per finished quest of the chain (same counting as the final report) */
static void log_segment(OskQuestSys *qs, u32 quest, u32 frame) {
    u32 nat = 0, strict = 0, dlg = 0, forced = 0;
    int clean = 1;
    char line[2048];
    u32 o = 0;
    for (u32 i = 0; i < g_log.n; i++) {
        if (g_log.forced[i] == 1 || g_log.timeouts[i] > 0) clean = 0;
        nat += g_log.forced[i] == 0;
        strict += clean && g_log.forced[i] == 0;
        dlg += g_log.forced[i] == 2;
        forced += g_log.forced[i] == 1;
        if (o + 16 < sizeof line)
            o += (u32)snprintf(line + o, sizeof line - o, " %u%s", g_log.stage[i], g_log.forced[i] == 1 ? "f" : g_log.forced[i] == 2 ? "d" : "");
    }
    line[o] = 0;
    OSK_LOGI("HOST chain %08x %s: natural %u (strict %u), during simulated topic choice %u, forced %u, final %d completed %d, "
             "ended at frame %u (%.1f s game) | order:%s",
             (unsigned)quest, osk_quest_edid(qs, quest), nat, strict, dlg, forced, osk_quest_get_stage(qs, quest),
             osk_quest_is_completed(qs, quest), (unsigned)frame, (double)frame / 60.0, line);
}

int osk_replay_run(const OskReplayConfig *rc, OskReplayResult *res) {
    memset(res, 0, sizeof *res);
    OskQuestAppConfig ac;
    osk_quest_app_default_config(&ac);
    ac.data_root = rc->data_root;
    ac.start_game_quests = rc->start_game_quests;
    ac.assume_loaded = 1;
    ac.vm_mem_kb = rc->vm_mem_kb;
    ac.instant_scenes = rc->instant_scenes;
    ac.scene_phase_timeout = rc->scene_phase_timeout;
    u64 t_init = osk_time_us();
    if (osk_quest_init(&ac) != OSK_OK) { OSK_LOGE("replay: quest init failed (data root '%s')", rc->data_root); return -1; }
    res->init_ms = (f32)(osk_time_us() - t_init) / 1000.f;
    OskQuestSys *qs = osk_quest_app_sys();
    OskScriptVM *vm = osk_quest_app_vm();
    u32 tq = rc->quest; /* the quest being measured (--then switches to the next one when it ends) */
    u32 then_i = 0;
    int qi = osk_q_index(qs, tq);
    if (qi < 0) { OSK_LOGE("replay: quest %08x not in QUST", (unsigned)tq); osk_quest_shutdown(); return -1; }
    const OskRecQust *q = &qs->qrows[qi];
    const OskRecQuestStage *sg = (const OskRecQuestStage *)osk_q_list(qs->t.qust, q->stages, 4);
    u32 nst = q->stages.count;
    (void)q;
    OskScriptStats s0;
    osk_script_stats(vm, &s0);
    memset(&g_log, 0, sizeof g_log);
    g_log.quest = tq;
    g_log.qs = qs;
    g_log.target_frame = ~0u;
    OskQuestHooks hk;
    memset(&hk, 0, sizeof hk);
    hk.stage = on_stage;
    if (rc->bot) hk.player_moved = bot_moved;
    osk_quest_sys_set_hooks(qs, &hk);
    replay_actor_tables(rc->data_root);
    replay_world_fns(qs);
    OskDialogueConfig dc;
    osk_dialogue_default_config(&dc);
    dc.use_audio = 0;
    dc.actor_traits_npc = replay_traits_npc;
    osk_dialogue_init(qs, &dc);
    g_npicked = 0;
    /* frame 0: start-game quests already queued their OnInit; start the target */
    osk_quest_start(qs, tq);
    const f32 dt = 1.f / 60.f;
    f32 pos[3] = {0, 0, 0};
    if (rc->bot) bot_init(qs, tq, rc->start_ref);
    s32 last_stage = -1;
    u32 still = 0, next_forced = 0;
    int sim_talk = 0;
    u32 *frame_us = (u32 *)malloc(sizeof(u32) * rc->max_frames);
    u64 busy_us = 0, instr = 0, active_us = 0;
    u32 active_frames = 0;
    u32 f = 0;
    for (; f < rc->max_frames; f++) {
        g_log.frame = f + 1;
        u64 t0 = osk_time_us();
        OskScriptStats a, b;
        osk_script_stats(vm, &a);
        if (rc->bot) {
            bot_step(qs, tq, dt);
            memcpy(pos, g_bot.pos, 12);
            osk_quest_set_player_space(g_bot.world, g_bot.cell);
        }
        osk_quest_update(dt, pos, rc->budget_us);
        {
            static u32 watch = 0;
            static int wi = -1;
            if (wi < 0) { const char *w = getenv("OSK_REPLAY_WATCH"); watch = w ? (u32)strtoul(w, NULL, 16) : 0; wi = 0; }
            if (watch && (f % 300) == 0) {
                OskQuestAiDirective wd;
                f32 wp[3] = {0};
                u32 ww = 0, wc = 0;
                int tr = osk_quest_ai_directive(qs, watch, &wd);
                osk_quest_ref_position(qs, watch, wp, &ww, &wc);
                OSK_LOGI("WATCH %08x f %u tracked %d pkg %08x proc %u done %d at (%.0f %.0f %.0f) w %08x c %08x | bot (%.0f %.0f)",
                         (unsigned)watch, (unsigned)f, tr, tr ? (unsigned)wd.package : 0u, tr ? (unsigned)wd.proc : 0u,
                         tr ? wd.done : -1, (double)wp[0], (double)wp[1], (double)wp[2], (unsigned)ww, (unsigned)wc,
                         (double)g_bot.pos[0], (double)g_bot.pos[1]);
            }
        }
        if (osk_dialogue_active()) {
            OskDialogueInput none = {0, 0, 0, 0, 0};
            if (rc->bot && osk_dialogue_view()->speaker && osk_dialogue_view()->speaker != g_bot.lead) {
                g_bot.lead = osk_dialogue_view()->speaker;
                g_bot.lead_t = 0;
                g_bot.follows++;
            }
            osk_dialogue_update(dt, &none);
            /* the simulated player leaves once the line is over */
            if (!osk_dialogue_view()->speaking) osk_dialogue_end();
            /* 'd' only for conversations the replay opened (replay_talk); a Force Greet is the game's own */
            g_log.forcing = osk_dialogue_active() && sim_talk ? 2 : 0;
            if (!osk_dialogue_active()) sim_talk = 0;
        } else {
            if (g_log.forcing == 2) g_log.forcing = 0;
            sim_talk = 0;
        }
        osk_script_stats(vm, &b);
        u32 us = (u32)(osk_time_us() - t0);
        if (frame_us) frame_us[f] = us;
        {
            static s32 slow_us = -2; /* OSK_REPLAY_SLOW=<us>: log every frame at least that long */
            if (slow_us == -2) { const char *e = getenv("OSK_REPLAY_SLOW"); slow_us = e && *e ? atoi(e) : -1; }
            if (slow_us >= 0 && us >= (u32)slow_us) OSK_LOGI("SLOW frame %u: %u us", (unsigned)f, (unsigned)us);
        }
        busy_us += us;
        instr += b.instructions - a.instructions;
        if (b.instructions != a.instructions) { active_us += us; active_frames++; }
        if (b.instructions - a.instructions > res->max_frame_instr) res->max_frame_instr = (u32)(b.instructions - a.instructions);
        s32 st = osk_quest_get_stage(qs, tq);
        /* a scene of the target quest is playing: the game is busy, not stalled */
        int busy_scene = 0;
        for (u32 k = 0; k < OSK_Q_MAX_SCENES; k++) {
            const OskRecScen *sc = qs->scenes[k].scene && qs->t.scen ? (const OskRecScen *)osk_rec_find(qs->t.scen, qs->scenes[k].scene) : NULL;
            if (sc && (sc->quest == tq || log_related(sc->quest))) busy_scene = 1;
        }
        /* an actor of the quest is still walking a package (escort into the keep...): busy, not stalled */
        if (!busy_scene && (osk_q_ai_quest_travelling(qs, tq))) busy_scene = 1;
        for (u32 k = 0; k < g_log.nrelated && !busy_scene; k++) busy_scene = osk_q_ai_quest_travelling(qs, g_log.related[k]);
        if (busy_scene || g_log.related_moved) still = 0;
        g_log.related_moved = 0;
        if (st != last_stage) {
            last_stage = st;
            still = 0;
        } else if (++still >= rc->stall_frames && rc->talk && !osk_dialogue_active() && replay_talk(qs, tq)) {
            res->talks++;
            sim_talk = 1;
            g_log.forcing = 2;
            still = 0;
        } else if (still >= rc->stall_frames && !osk_dialogue_active()) {
            /* force the first defined stage above the current one that is not done yet */
            u32 k = next_forced;
            while (k < nst && (sg[k].index <= (u32)(st > 0 ? st : 0) || osk_quest_stage_done(qs, tq, sg[k].index))) k++;
            if (k >= nst) break;
            next_forced = k;
            g_log.forcing = 1;
            osk_quest_set_stage(qs, tq, sg[k].index);
            g_log.forcing = 0;
            res->stages_forced++;
            still = 0;
        }
        if (!osk_quest_is_running(qs, tq) && f > 10) {
            if (then_i >= rc->nthen) break;
            /* chain: report this quest, then measure the next one in the same world state (MQ101 -> MQ102) */
            log_segment(qs, tq, f);
            u32 nq = rc->then[then_i++];
            int nqi = osk_q_index(qs, nq);
            if (nqi < 0) break;
            tq = nq;
            sg = (const OskRecQuestStage *)osk_q_list(qs->t.qust, qs->qrows[nqi].stages, 4);
            nst = qs->qrows[nqi].stages.count;
            u32 keep_rel[16], nkeep = g_log.nrelated;
            memcpy(keep_rel, g_log.related, sizeof keep_rel);
            u32 base_timeouts = qs->q2.scene_phase_timeouts;
            memset(&g_log, 0, sizeof g_log);
            g_log.quest = tq;
            g_log.qs = qs;
            g_log.target_frame = ~0u;
            g_log.timeout_base = base_timeouts;
            memcpy(g_log.related, keep_rel, sizeof keep_rel); /* the previous quest's helpers still run */
            g_log.nrelated = nkeep;
            int already = osk_quest_is_running(qs, tq);
            if (!already) osk_quest_start(qs, tq);
            OSK_LOGI("replay: next quest %08x %s (%s), stage %d", (unsigned)tq, osk_quest_edid(qs, tq),
                     already ? "started by the previous quest" : "started by the replay", osk_quest_get_stage(qs, tq));
            last_stage = -1;
            still = 0;
            next_forced = 0;
            if (rc->bot) bot_progress();
        }
    }
    res->frames = f;
    /* stages reached */
    for (u32 k = 0; k < nst; k++) res->stages_done += osk_quest_stage_done(qs, tq, sg[k].index);
    res->stages_total = nst;
    res->final_stage = osk_quest_get_stage(qs, tq);
    res->completed = osk_quest_is_completed(qs, tq);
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
    int clean = 1; /* no forcing and no scene phase timeout so far */
    for (u32 i = 0; i < g_log.n; i++) {
        if (g_log.forced[i] == 1 || g_log.timeouts[i] > 0) clean = 0;
        res->stages_by_script += g_log.forced[i] != 1;
        res->stages_by_dialogue += g_log.forced[i] == 2;
        res->stages_natural += g_log.forced[i] == 0;
        res->stages_natural_strict += clean && g_log.forced[i] == 0;
    }
    {
        OskQuestQ2Stats q2;
        osk_quest_q2_stats(qs, &q2);
        OskDialogueStats ds;
        osk_dialogue_stats(&ds);
        res->scenes_started = q2.scenes_started;
        res->scenes_finished = q2.scenes_finished;
        res->scene_lines = q2.scene_lines;
        res->scene_timeouts = q2.scene_phase_timeouts;
        res->alias_cond_filled = q2.alias_cond_filled;
        res->alias_cond_failed = q2.alias_cond_failed;
        res->alias_event_filled = q2.alias_event_filled;
        res->cond_evals = q2.cond_evals;
        res->cond_unknown = q2.cond_unknown;
        res->story_events = q2.story_events;
        res->story_started = q2.story_quests_started;
        res->alias_fill_us_max = q2.alias_fill_us_max;
        res->dialogue_list_us_max = ds.list_us_max;
        OSK_LOGI("replay Q2: stages natural %u (%u before the first forcing / scene phase timeout), during simulated topic choice %u (%u talks), forced %u | scenes %u started %u "
                 "finished, %u lines, %u phase timeouts | condition aliases %u filled %u failed (max %u us), event aliases %u | "
                 "conditions %u evaluated, %u unknown | story events %u, quests started by them %u",
                 res->stages_natural, res->stages_natural_strict, res->stages_by_dialogue, res->talks, res->stages_forced, res->scenes_started,
                 res->scenes_finished, res->scene_lines, res->scene_timeouts, res->alias_cond_filled, res->alias_cond_failed,
                 res->alias_fill_us_max, res->alias_event_filled, res->cond_evals, res->cond_unknown, res->story_events,
                 res->story_started);
        OSK_LOGI("replay starts (T-QSPIKE): deferred %u, most updates for one start %u, longest start %u us of fills, longest "
                 "start slice %u us", q2.starts_deferred, q2.start_updates_max, q2.start_us_max, q2.start_run_us_max);
        OskQuestQ3Stats q3;
        osk_quest_q3_stats(qs, &q3);
        res->scene_heard = ds.scene_heard;
        res->scene_unheard = ds.scene_unheard;
        OSK_LOGI("replay Q3: scene lines heard %u, silent %u (no listener in the replay: every line counts as heard) | kills %u "
                 "(KILL events %u, quests started %u) | location changes %u (quests started %u) | clock syncs %u",
                 ds.scene_heard, ds.scene_unheard, q3.kills, q3.kill_events, q3.kill_quests_started, q3.loc_changes,
                 q3.loc_quests_started, q3.clock_syncs);
    }
    {
        OskQuestAiStats as;
        osk_quest_ai_stats(qs, &as);
        res->ai = as;
        OSK_LOGI("replay AI: tracked %u (peak %u) | packages started %u completed %u changes %u, fragments %u | evals %u, "
                 "conditions %u | moves logical %u live %u, door hops %u | triggers enter %u leave %u (checks %u) | anim "
                 "regs %u emulated events %u | abstract kills %u, activations %u | scene pkg blocking %u done %u | update "
                 "us max %u | load events %u unload %u",
                 as.tracked, as.tracked_peak, as.packages_started, as.packages_completed, as.package_changes,
                 as.fragments_run, as.evals, as.cond_evals, as.moves_logical, as.moves_live, as.door_hops, as.trig_enter,
                 as.trig_leave, as.trig_checks, as.anim_regs, as.anim_events_emulated, as.abstract_kills, as.activations,
                 as.scene_pkg_blocking, as.scene_pkg_done, as.update_us_max, as.load_events, as.unload_events);
        OSK_LOGI("replay AI passes (T-QSPIKE): triggers %u runs avg %.1f us max %u | alias scan + load scan %u runs avg %.1f us max %u",
                 as.trig_runs, as.trig_runs ? (double)as.trig_us_sum / as.trig_runs : 0.0, as.trig_us_max, as.scan_runs,
                 as.scan_runs ? (double)as.scan_us_sum / as.scan_runs : 0.0, as.scan_us_max);
    }
    res->bot_kills = g_bot.kills;
    res->bot_activations = g_bot.activations;
    res->bot_door_hops = g_bot.door_hops;
    if (rc->bot)
        OSK_LOGI("replay bot: walked %.0f units, %u door hops, %u script teleports, %u activations, %u kills, %u trigger "
                 "walks, %u follows; ends at (%.0f %.0f %.0f) world %08x cell %08x", (double)g_bot.walked, g_bot.door_hops, g_bot.teleports,
                 g_bot.activations, g_bot.kills, g_bot.trig_walks, g_bot.follows, (double)g_bot.pos[0], (double)g_bot.pos[1], (double)g_bot.pos[2],
                 (unsigned)g_bot.world, (unsigned)g_bot.cell);
    res->other_quest_stages = g_log.other_stages;
    if (frame_us && f) {
        const char *dump = getenv("OSK_REPLAY_FRAMES"); /* T-QSPIKE: raw per-frame us (u32 LE) for cross-run analysis */
        if (dump && *dump) {
            FILE *fp = fopen(dump, "ab");
            if (fp) { fwrite(&f, 4, 1, fp); fwrite(frame_us, 4, f, fp); fclose(fp); }
        }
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
             osk_quest_edid(qs, tq), (unsigned)tq, res->frames, (double)res->frames / 60.0, res->stages_done,
             res->stages_total, res->stages_forced, res->final_stage, res->completed);
    for (u32 i = 0; i < g_log.nrelated; i++)
        OSK_LOGI("replay: related quest %08x %s (stages set by the target's fragments; its scenes are not a stall)",
                 (unsigned)g_log.related[i], osk_quest_name(qs, g_log.related[i]));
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
            o += (u32)snprintf(line + o, sizeof line - o, " %u%s", g_log.stage[i], g_log.forced[i] == 1 ? "f" : g_log.forced[i] == 2 ? "d" : "");
        line[o] = 0;
        OSK_LOGI("  stage order (f = forced by the replay, d = during a simulated topic choice):%s", line);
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
        OskQuestTarget tg[8];
        u32 nt = osk_quest_active_targets(qs, tg, 8);
        for (u32 i = 0; i < nt; i++)
            OSK_LOGI("  target %s obj %u: ref %08x at (%.0f %.0f %.0f) world %08x cell %08x%s", osk_quest_edid(qs, tg[i].quest),
                     (unsigned)tg[i].objective, (unsigned)tg[i].alias_ref, (double)tg[i].pos[0], (double)tg[i].pos[1],
                     (double)tg[i].pos[2], (unsigned)tg[i].world, (unsigned)tg[i].cell, tg[i].approx ? " (location marker)" : "");
    }
    /* save/load round trip (correctness): the blob must load back into the same system */
    if (rc->save_check) {
        u32 cap = 4u << 20;
        void *buf = malloc(cap);
        u32 n = buf ? osk_quest_save(qs, buf, cap) : 0;
        int stage_before = osk_quest_get_stage(qs, tq);
        OskResult lr = n ? osk_quest_load(qs, buf, n) : OSK_ERR_NOMEM;
        res->save_bytes = n;
        res->save_ok = n && lr == OSK_OK && osk_quest_get_stage(qs, tq) == stage_before;
        OSK_LOGI("replay: save %u bytes, load %s", n, res->save_ok ? "ok" : "FAILED");
        free(buf);
    }
    osk_dialogue_shutdown();
    osk_quest_shutdown();
    replay_actor_tables_free();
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

/* Dialogue demo over real data: starts the start-game quests, finds the actor named `name` (REFL actor with that NPC_
 * FULL name), greets, lists topics and says the first `steps` topics. Prints text, voice path, which voice pak holds it
 * and the line length (clip duration from the audio module, H3). The audio module runs unthreaded (no device) with
 * voices.osk + voices_generic.osk mounted, so durations are the runtime's own lookup. */
int osk_replay_talk(const char *data_root, const char *name, u32 steps) {
    OskQuestAppConfig ac;
    osk_quest_app_default_config(&ac);
    ac.data_root = data_root;
    ac.assume_loaded = 1;
    if (osk_quest_init(&ac) != OSK_OK) return -1;
    OskQuestSys *qs = osk_quest_app_sys();
    for (int i = 0; i < 30; i++) osk_quest_update(1.f / 60.f, (const f32[3]){0, 0, 0}, 0);
    static const char *const vpaks[2] = {"voices.osk", "voices_generic.osk"};
    OskPak *voices[2] = {NULL, NULL};
    OskAudioConfig acfg = {0};
    acfg.threaded = 0;
    int audio = osk_audio_init(&acfg) == OSK_OK;
    for (int i = 0; i < 2; i++) {
        char vp[512];
        snprintf(vp, sizeof vp, "%s%s", data_root, vpaks[i]);
        voices[i] = osk_pak_mount(vp);
        if (voices[i] && audio) osk_audio_mount(vp);
    }
    replay_actor_tables(data_root);
    replay_world_fns(qs);
    OskDialogueConfig dc;
    osk_dialogue_default_config(&dc);
    dc.use_audio = 0;
    dc.actor_traits_npc = replay_traits_npc;
    if (osk_dialogue_init(qs, &dc) != OSK_OK) { osk_quest_shutdown(); return -1; }
    const OskRecTableHeader *h = (const OskRecTableHeader *)qs->t.refl;
    const u32 *keys = (const u32 *)((const u8 *)qs->t.refl + h->keys_offset);
    const OskRecRefLoc *rows = (const OskRecRefLoc *)((const u8 *)qs->t.refl + h->rows_offset);
    u32 actor = 0;
    for (u32 i = 0; i < h->count && !actor; i++)
        if ((rows[i].flags & OSK_REFL_ACTOR) && !strcmp(osk_quest_ref_name(qs, keys[i]), name)) actor = keys[i];
    if (!actor) { printf("no actor named %s\n", name); osk_dialogue_shutdown(); osk_quest_shutdown(); return -1; }
    printf("talk: %s = ACHR %08x, voice type %08x (quest REFL walk %08x)\n", name, (unsigned)actor,
           (unsigned)osk_dialogue_voice_type(actor), (unsigned)osk_quest_voice_type(qs, actor));
    {   /* Q3: the player stands next to the actor (scene lines within hearing range are voiced) */
        f32 lp[3];
        u32 lw = 0, lc = 0;
        if (osk_quest_ref_position(qs, actor, lp, &lw, &lc)) osk_dialogue_set_listener(lp, lw, lc);
    }
    u64 t0 = osk_time_us();
    int ok = osk_dialogue_begin(actor);
    printf("talk: begin %d in %u us (HOST)\n", ok, (unsigned)(osk_time_us() - t0));
    OskDialogueInput skip = {0, 0, 0, 0, 1};
    u32 found = 0, missing = 0;
    for (u32 step = 0; step <= steps && osk_dialogue_active(); step++) {
        const OskDialogueView *v = osk_dialogue_view();
        u32 last_info = 0, resp = 0;
        for (int k = 0; k < 16 && osk_dialogue_active() && v->speaking; k++) {
            char path[256] = "";
            u64 key = 0;
            resp = v->info == last_info ? resp + 1 : 0;
            last_info = v->info;
            const OskRecInfo *in = (const OskRecInfo *)osk_rec_find(qs->t.info, v->info);
            if (in) {
                const OskRecInfo *src = (!in->responses.count && in->shared) ? (const OskRecInfo *)osk_rec_find(qs->t.info, in->shared) : in;
                const OskRecInfoResponse *r = src ? (const OskRecInfoResponse *)osk_rec_list(qs->t.info, src->responses, 4) : NULL;
                if (r && resp < src->responses.count) key = osk_dialogue_voice_key(v->info, r[resp].number, actor, path, sizeof path);
            }
            const char *where = "(not in a voice pak)";
            for (int i = 0; i < 2 && key; i++)
                if (voices[i] && osk_pak_find(voices[i], key)) { where = vpaks[i]; break; }
            if (key && strcmp(where, "(not in a voice pak)")) found++;
            else if (key) missing++;
            printf("  %s [INFO %08x]: \"%s\"\n      voice %s %s%s | clip %.2f s, line %.2f s (%s)\n", v->speaker_name,
                   (unsigned)v->info, v->line, path[0] ? path : "(none)", key ? "in " : "", key ? where : "",
                   (double)(key ? osk_audio_clip_duration(key) : -1.f), (double)v->line_seconds,
                   v->line_timed_by_clip ? "clip" : "text estimate");
            osk_dialogue_update(0.1f, &skip);
        }
        if (!osk_dialogue_active()) break;
        printf("  choices (%u):", v->nchoices);
        for (u32 c = 0; c < v->nchoices; c++) printf(" [%u] %s;", c, v->choices[c]);
        printf("\n");
        if (step == steps || !v->nchoices) break;
        osk_dialogue_choose(step % v->nchoices);
        for (int i = 0; i < 4; i++) osk_quest_update(1.f / 60.f, (const f32[3]){0, 0, 0}, 0); /* fragments run on the VM */
    }
    printf("talk: voice files found %u, missing %u\n", found, missing);
    for (int i = 0; i < 30; i++) osk_quest_update(1.f / 60.f, (const f32[3]){0, 0, 0}, 0);
    OskDialogueStats ds;
    osk_dialogue_stats(&ds);
    OskQuestStats qst;
    osk_quest_sys_stats(qs, &qst);
    u32 forms[512];
    u32 nt = osk_quest_list_touched(qs, forms, 512);
    for (u32 i = 0; i < nt; i++)
        if (osk_quest_is_running(qs, forms[i]) && osk_quest_get_stage(qs, forms[i]) > 0 && !strncmp(osk_quest_edid(qs, forms[i]), "MS", 2))
            printf("talk: running %s stage %d\n", osk_quest_edid(qs, forms[i]), osk_quest_get_stage(qs, forms[i]));
    printf("talk: lines %u (timed by clip %u, by text %u), topic list max %u us, greeting pick max %u us (HOST)\n", ds.lines,
           ds.timed_by_clip, ds.timed_by_text, ds.list_us_max, ds.pick_us_max);
    printf("talk: scene lines heard %u, silent %u (listener at the actor)\n", ds.scene_heard, ds.scene_unheard);
    for (int i = 0; i < 2; i++)
        if (voices[i]) osk_pak_unmount(voices[i]);
    if (audio) osk_audio_shutdown();
    replay_actor_tables_free();
    osk_dialogue_shutdown();
    osk_quest_shutdown();
    return 0;
}
