/* The scripted player of the tests (app_script.h). */
#include "app/app_script.h"
#include "fx/body_emit.h"
#include "actor/actor.h"
#include "app/app_magic.h"
#include "app/imod.h"
#include "combat/combat.h"
#include "core/log.h"
#include "core/profile.h"
#include "fx/particles.h"
#include "inventory/inventory.h"
#include "quest/quest.h"
#include "script/script_vm.h"
#include "ui/ui_console.h"
#include "world/world.h"
#include "world/world_prop.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef OSK_DEVICE
#define printf(...) OSK_LOGI(__VA_ARGS__)
#endif

static struct {
    FILE *f;
    AppScriptOther other;
    int have, walks;
    char line[256];
    u32 shot, shots;
    f32 waited, limit, clock, stick[2];
    u32 press, held;
    int watch; /* the camera follows the nearest dragon */
    f32 aims;  /* it follows the nearest living one, so high up */
} SC;

static u32 buttons(const char *s) {
    static const char *const nm[] = {"up", "down", "left", "right", "cross", "circle", "square", "triangle", "start", "select", "l", "r"};
    static const u32 bit[] = {OSK_BTN_UP, OSK_BTN_DOWN, OSK_BTN_LEFT, OSK_BTN_RIGHT, OSK_BTN_CROSS, OSK_BTN_CIRCLE, OSK_BTN_SQUARE,
                              OSK_BTN_TRIANGLE, OSK_BTN_START, OSK_BTN_SELECT, OSK_BTN_L, OSK_BTN_R};
    u32 b = 0;
    char t[64];
    if (s[0] >= '0' && s[0] <= '9') return (u32)strtoul(s, NULL, 16);
    snprintf(t, sizeof t, "%s", s);
    for (char *q = strtok(t, "+ "); q; q = strtok(NULL, "+ "))
        for (u32 i = 0; i < OSK_ARRAY_COUNT(nm); i++)
            if (!strcmp(q, nm[i])) b |= bit[i];
    return b;
}

/* The nearest person or animal, alive or dead ("@"); no ref_id: nobody. */
static OskActorState nearest_body(const f32 at[3]) {
    OskActorState as[64], body = {0};
    const u32 n = osk_actors_list(as, 64);
    f32 most = 4e6f;
    for (u32 i = 0; i < n; i++) {
        const f32 dx = as[i].pos[0] - at[0], dy = as[i].pos[1] - at[1];
        if (dx * dx + dy * dy < most) most = dx * dx + dy * dy, body = as[i];
    }
    return body;
}

static OskActorState living_body(const f32 at[3]) {
    OskActorState as[64], body = {0};
    const u32 n = osk_actors_list(as, 64);
    f32 most = 4e6f;
    for (u32 i = 0; i < n; i++) {
        const f32 dx = as[i].pos[0] - at[0], dy = as[i].pos[1] - at[1];
        if (!as[i].dead && dx * dx + dy * dy < most) most = dx * dx + dy * dy, body = as[i];
    }
    return body;
}

/* solve SECONDS: the puzzle nearby (pillars and their lever, a claw door's rings) as a player does it: he stands before each part, looks
 * at it until the prompt names it, and presses CROSS. 1 = its door is open. */
static int solve_step(OskQuestSys *qs, const f32 me[3], f32 dt) {
    static u32 part, uses;
    static int spot;
    static f32 t;
    f32 at[3];
    const u32 next = osk_quest_puzzle_next(qs, me, 3000.f, at);
    if (!next) return part ? (part = 0, 1) : 0;
    if (next != part) part = next, spot = 0, uses = 0, t = 0.f, printf("solve: %08x at %.0f %.0f %.0f\n", next, (double)at[0], (double)at[1], (double)at[2]);
    if ((t -= dt) > 0.f) return 0;
    static const f32 kUp[6] = {60.f, 20.f, 100.f, 125.f, 145.f, 180.f}; /* (a claw door's rings lie one above the other) */
    if (spot & 1) { /* he has looked for a while: does it offer itself? */
        if (osk_app_test_aim(NULL) == part) {
            SC.press = OSK_BTN_CROSS, t = 5.f, uses++;
            printf("solve: presses CROSS at %08x (%u), spot %d\n", part, uses, spot / 2);
            return 0;
        }
        if (uses) uses = 0;
        if (++spot >= 96) printf("solve: %08x is NEVER offered\n", part), spot = 0;
    }
    const f32 a = (f32)(spot / 2 % 8) * 0.7853982f, p[3] = {at[0] + sinf(a) * 120.f, at[1] + cosf(a) * 120.f, at[2] + 10.f};
    osk_app_teleport(p, a + 3.14159265f);
    const f32 look[3] = {at[0], at[1], at[2] + kUp[spot / 16]};
    osk_app_test_aim(look);
    spot++, t = 0.3f;
    return 0;
}
/* use REF: he stands round it (a thing or a person), looks at it until the prompt names it, and presses CROSS. 1 = pressed. */
static int use_step(u32 ref, f32 dt) {
    static u32 at_ref;
    static int spot, seen;
    static f32 t;
    f32 m[12];
    if (ref != at_ref) at_ref = ref, spot = 0, seen = 0, t = 0.f;
    if ((t -= dt) > 0.f) return 0;
    OskActorState body = {0};
    if (osk_actors_get_loaded(ref, &body)) memset(m, 0, sizeof m), m[3] = body.pos[0], m[7] = body.pos[1], m[11] = body.pos[2];
    else if (!osk_world_ref_matrix(ref, m)) return 0;
    if (spot & 1 && osk_app_test_aim(NULL) == ref) { /* a player has looked at it for a moment (its scripts are loaded meanwhile) */
        if (!seen) { seen = 1, t = 0.4f; return 0; }
        SC.press = OSK_BTN_CROSS, at_ref = 0;
        return 1;
    }
    seen = 0;
    if (spot & 1) spot++;
    const int k = spot / 2;
    static const f32 up[4] = {40.f, 90.f, 10.f, 140.f}, below[4] = {0.f, 60.f, 110.f, 160.f};
    const f32 w = (f32)(k % 8) * 0.7853982f + body.heading, far = k / 8 % 2 ? 70.f : 115.f;
    const f32 p[3] = {m[3] + sinf(w) * far, m[7] + cosf(w) * far, m[11] + 10.f - below[k / 64 % 4]};
    osk_app_teleport(p, w + 3.14159265f);
    osk_app_test_aim((f32[3]){m[3], m[7], m[11] + up[k / 16 % 4] - below[k / 64 % 4]});
    spot++, t = 0.25f;
    return 0;
}
int app_script_open(const char *file, AppScriptOther other) {
    memset(&SC, 0, sizeof SC);
    if (!(SC.f = fopen(file, "r"))) return 0;
    SC.other = other, SC.limit = 1e9f;
    return 1;
}
void app_script_input(OskInput *in) {
    if (SC.walks) in->ly = 1.f;
    if (SC.stick[0] != 0.f || SC.stick[1] != 0.f) in->lx = SC.stick[0], in->ly = SC.stick[1];
    in->pressed |= SC.press, in->buttons |= SC.press | SC.held, SC.press = 0;
}
u32 app_script_shot(void) {
    const u32 n = SC.shot;
    SC.shot = 0;
    return n;
}
int app_script_state(void) { return SC.f ? 1 : SC.other ? 2 : 0; }
static int over(int r) {
    if (SC.f) fclose(SC.f);
    SC.f = NULL, SC.held = 0, SC.walks = 0;
    return r;
}

/* The camera stays on the nearest dragon. */
static void watch_dragon(const OskAppFrame *F) {
    OskActorState as[64];
    const u32 n = osk_actors_list(as, 64);
    f32 most = 1e9f, at[3] = {0.f, 0.f, 0.f};
    for (u32 i = 0; i < n; i++) {
        const f32 x = as[i].pos[0] - F->player_pos[0], y = as[i].pos[1] - F->player_pos[1];
        if (as[i].dragon && x * x + y * y < most) most = x * x + y * y, at[0] = as[i].pos[0], at[1] = as[i].pos[1], at[2] = as[i].pos[2] + 150.f;
    }
    if (most < 1e9f) osk_app_test_aim(at);
}
int app_script_frame(const OskAppFrame *F, f32 dt) {
    if (SC.watch) watch_dragon(F);
    if (SC.aims && F->player_pos) {
        const OskActorState b = living_body(F->player_pos);
        if (b.ref_id) osk_app_test_aim((f32[3]){b.pos[0], b.pos[1], b.pos[2] + SC.aims});
    }
    OskQuestSys *qs = osk_quest_app_sys();
    if (!SC.f || !F || !qs || F->transition == OSK_APP_TRANSITION_LOADING) return 0; /* (a place is read from the disk in real time) */
    SC.waited += dt, SC.clock += dt;
    for (int guard = 0; guard < 64; guard++) {
        if (!SC.have) {
            do if (!fgets(SC.line, sizeof SC.line, SC.f)) return over(0); while (SC.line[0] == '#' || SC.line[0] == '\n');
            SC.line[strcspn(SC.line, "\n")] = 0;
            SC.have = 1, SC.waited = 0.f;
        }
        char cmd[16] = "", a[200] = "";
        sscanf(SC.line, "%15s %199[^\n]", cmd, a);
        float v[4] = {0};
        u32 q = 0, st = 0;
        if (!strcmp(cmd, "stage")) {
            sscanf(a, "%x %u", &q, &st);
            if (osk_quest_get_stage(qs, q) < (s32)st && SC.waited < SC.limit) return 0;
            if (osk_quest_get_stage(qs, q) < (s32)st) printf("script: GAVE UP on '%s' after %.0f s\n", SC.line, (double)SC.waited);
        } else if (!strcmp(cmd, "wait")) {
            if (SC.waited < (f32)atof(a)) return 0;
        } else if (!strcmp(cmd, "look")) { /* YAW PITCH: at once, degrees, up is positive */
            f32 yaw = 0.f, pitch = 0.f;
            sscanf(a, "%f %f", &yaw, &pitch);
            yaw *= 0.01745329f, pitch *= 0.01745329f;
            const f32 at[3] = {F->view.cam_pos[0] + 4000.f * sinf(yaw) * cosf(pitch), F->view.cam_pos[1] + 4000.f * cosf(yaw) * cosf(pitch),
                               F->view.cam_pos[2] + 4000.f * sinf(pitch)};
            osk_app_test_aim(at);
        } else if (!strcmp(cmd, "eye")) { /* T: what the eye adaptation measures and does, every frame for T seconds */
            f32 e[6];
            osk_app_exposure_probe(e);
            printf("script: EYE %.3f shown %.4f scene %.4f fast %.4f slow %.4f k %.3f up %.2f\n", (double)SC.waited, (double)e[1], (double)e[5], (double)e[4], (double)e[3], (double)e[0], (double)-F->view.view[10]);
            if (SC.waited < (f32)atof(a)) return 0;
#ifdef OSK_DEVICE
        } else if (!strcmp(cmd, "help")) { /* 0, 1: the boxes that explain a thing the first time */
            osk_ui_help_enable(atoi(a));
        } else if (!strcmp(cmd, "shine")) { /* 0, 1: what metals mirror (2: only the work of its vertices) */
            osk_gfx_set_shine(atoi(a));
        } else if (!strcmp(cmd, "pace")) { /* T [0]: for T seconds, a line a second: how long the frames were and what the graphics chip took (0: not that, it costs a little) */
            static u64 last;
            static double dsum, gsum;
            static f32 dmax, gmax, from;
            static u32 frames, slow, samples, draws;
            float pace_t = 0.f;
            int pace_gpu = 1;
            sscanf(a, "%f %d", &pace_t, &pace_gpu);
            const u64 now = osk_time_us();
            if (SC.waited <= 0.f) last = now, dsum = gsum = 0., dmax = gmax = from = 0.f, frames = slow = samples = draws = 0, osk_gfx_set_gpu_timing(pace_gpu ? 6 : 0);
            else {
                const f32 ms = (f32)(now - last) * 0.001f, g = osk_gfx_stats()->gpu_frame_ms;
                last = now, dsum += (double)ms, dmax = ms > dmax ? ms : dmax, slow += ms > 18.f, frames++;
                if (g > 0.f) gsum += (double)g, gmax = g > gmax ? g : gmax, samples++;
                if (osk_gfx_stats()->draw_calls > draws) draws = osk_gfx_stats()->draw_calls;
                if (ms > 18.f && osk_gfx_extra_stats()) { /* what the frame waited for */
                    const OskGfxExtraStats *x = osk_gfx_extra_stats();
                    printf("script: SLOW %.2f s: %.1f ms, own work %.1f, waits %u + %u us, draws %u (%u with lamps, %u lamps), stalls %u us, late %d us, programs %u\n", (double)SC.waited, (double)ms,
                           (double)osk_prof_last_cpu_ms(), (unsigned)x->wait_begin_us, (unsigned)x->wait_end_us, (unsigned)osk_gfx_stats()->draw_calls, (unsigned)x->pl_draws, (unsigned)x->point_lights,
                           (unsigned)x->stall_us, (int)x->flip_late_us, (unsigned)x->programs_created);
                }
                if (SC.waited - from >= 1.f) {
                    printf("script: PACE %4.1f s: %u frames, %.2f ms, worst %.1f, %u over 18; gpu %.2f, worst %.2f (%u); %u draws; %u shader particles, room %.2f\n", (double)SC.waited, (unsigned)frames, dsum / frames, (double)dmax, (unsigned)slow,
                           gsum / (samples ? samples : 1u), (double)gmax, (unsigned)samples, (unsigned)draws,
                           (unsigned)osk_body_emit_live(), (double)osk_body_emit_room());
                    from = SC.waited, dsum = gsum = 0., dmax = gmax = 0.f, frames = slow = samples = draws = 0;
                }
            }
            if (SC.waited < pace_t) return 0;
            osk_gfx_set_gpu_timing(0);
        } else if (!strcmp(cmd, "cpu")) { /* for T seconds: what each kind of effect takes of the processor's time, by turns of 20 frames */
            static const u32 leave[7] = {0, 0, OSK_LEAVE_EMIT, OSK_LEAVE_MEMBRANES, OSK_LEAVE_PARTICLES, OSK_LEAVE_ART, OSK_LEAVE_IMOD};
            static double submit[7], total[7];
            static u32 cnt[7], turn, on, shines;
            if (SC.waited <= 0.f) memset(submit, 0, sizeof submit), memset(total, 0, sizeof total), memset(cnt, 0, sizeof cnt), turn = on = shines = 0;
            if (turn % 20u >= 4u) submit[on] += (double)osk_gfx_stats()->cpu_submit_ms, total[on] += (double)osk_prof_last_cpu_ms(), cnt[on]++;
            if (osk_gfx_extra_stats()->shine_draws > shines) shines = osk_gfx_extra_stats()->shine_draws;
            if (++turn % 20u == 0u) on = (on + 1u) % 7u, g_osk_app_leave_out = leave[on], osk_gfx_set_shine(on != 1u);
            if (SC.waited < (f32)atof(a)) return 0;
            static const char *const what[7] = {"all", "no mirrors", "no given-off", "no body layers", "no particles", "no effect models", "no screen effects"};
            for (u32 i = 0; i < 7u; i++) printf("script: CPU %-18s submit %.2f ms, whole %.2f ms (%u)\n", what[i], submit[i] / (cnt[i] ? cnt[i] : 1u), total[i] / (cnt[i] ? cnt[i] : 1u), (unsigned)cnt[i]);
            printf("script: CPU %u mirror draws\n", (unsigned)shines);
            g_osk_app_leave_out = 0, osk_gfx_set_shine(1);
        } else if (!strcmp(cmd, "leave")) { /* OSK_LEAVE_* bits: what is not drawn from now on (0 = nothing) */
            g_osk_app_leave_out = (u32)strtoul(a, NULL, 0);
        } else if (!strcmp(cmd, "cost")) { /* for T seconds, a line a second: what each kind of effect takes of the graphics chip's time */
            static const u32 leave[6] = {0, OSK_LEAVE_EMIT, OSK_LEAVE_MEMBRANES, OSK_LEAVE_PARTICLES, OSK_LEAVE_ART, OSK_LEAVE_IMOD};
            static double sum[6];
            static u32 cnt[6], on;
            static f32 from;
            if (SC.waited <= 0.f) memset(sum, 0, sizeof sum), memset(cnt, 0, sizeof cnt), on = 0, from = 0.f, osk_gfx_set_gpu_timing(4);
            const f32 ms = osk_gfx_stats()->gpu_frame_ms;
            if (ms > 0.f) sum[on] += (double)ms, cnt[on]++, on = (on + 1u) % 6u, g_osk_app_leave_out = leave[on];
            const int over = SC.waited >= (f32)atof(a);
            if (SC.waited - from >= 1.f || over) {
                double v[6];
                for (u32 i = 0; i < 6; i++) v[i] = cnt[i] ? sum[i] / cnt[i] : 0.;
                printf("script: COST %4.1f s: all %.2f ms; without given-off %.2f, body layers %.2f, particles %.2f, effect models %.2f, screen effects %.2f; room %.2f\n",
                       (double)SC.waited, v[0], v[1], v[2], v[3], v[4], v[5], (double)osk_body_emit_room());
                memset(sum, 0, sizeof sum), memset(cnt, 0, sizeof cnt), from = SC.waited;
            }
            if (!over) return 0;
            g_osk_app_leave_out = 0, osk_gfx_set_gpu_timing(0);
        } else if (!strcmp(cmd, "gpu")) { /* what the graphics chip takes for a frame here, with and without the metals' mirrors */
            static double sum[3];
            static u32 cnt[3], on, seen;
            if (SC.waited <= 0.f) memset(sum, 0, sizeof sum), memset(cnt, 0, sizeof cnt), on = 1, seen = 0, osk_gfx_set_gpu_timing(6);
            const f32 ms = osk_gfx_stats()->gpu_frame_ms;
            if (ms > 0.f) sum[on] += (double)ms, cnt[on]++, osk_gfx_set_shine((int)(on = (on + 1u) % 3u));
            if (osk_gfx_extra_stats()->shine_draws > seen) seen = osk_gfx_extra_stats()->shine_draws;
            if (SC.waited < 9.f) return 0;
            osk_gfx_set_gpu_timing(0), osk_gfx_set_shine(1);
            printf("script: GPU %.2f ms, without mirrors %.2f ms, their vertices alone %.2f ms (%u, %u, %u frames), %u mirrors, %u draws\n", sum[1] / (cnt[1] ? cnt[1] : 1u), sum[0] / (cnt[0] ? cnt[0] : 1u),
                   sum[2] / (cnt[2] ? cnt[2] : 1u), (unsigned)cnt[1], (unsigned)cnt[0], (unsigned)cnt[2], (unsigned)seen, (unsigned)osk_gfx_stats()->draw_calls);
#endif
        } else if (!strcmp(cmd, "walk")) {
            SC.walks = SC.waited < (f32)atof(a);
            if (SC.walks) return 0;
        } else if (!strcmp(cmd, "limit")) SC.limit = (f32)atof(a);
        else if (!strcmp(cmd, "set")) { sscanf(a, "%x %u", &q, &st); osk_quest_set_stage(qs, q, st); }
        else if (!strcmp(cmd, "hours")) for (int i = 0, n = atoi(a); i < n; i++) osk_app_hour_passes(strstr(a, "asleep") != NULL, i == 0, i + 1 == n); /* he waits, or sleeps */
        else if (!strcmp(cmd, "tp")) { sscanf(a, "%f %f %f %f", &v[0], &v[1], &v[2], &v[3]); osk_app_teleport(v, v[3]); }
        else if (!strcmp(cmd, "go")) { /* over the loading screen; done once he is there */
            const int in = !strncmp(a, "in ", 3);
            sscanf(in ? a + 3 : a, "%x %f %f %f %f", &q, &v[0], &v[1], &v[2], &v[3]);
            if (SC.waited == 0.f) { osk_app_travel(in ? 0 : q, in ? q : 0, v, v[3]); return 0; }
            if (F->transition != OSK_APP_TRANSITION_NONE || SC.waited < 1.f) return 0;
        }
        else if (!strcmp(cmd, "activate")) {
            if (a[0] == '@') q = nearest_body(F->player_pos).ref_id;
            else sscanf(a, "%x", &q);
            osk_quest_activate(qs, q, 0x14u);
        }
        else if (!strcmp(cmd, "cast")) {
            sscanf(a, "%x", &q);
            const f32 p[3] = {F->player_pos[0], F->player_pos[1] + 150.f, F->player_pos[2]};
            printf("script: cast %08x: %d effects\n", q, app_magic_cast_now(q, p));
        }
        else if (!strcmp(cmd, "casts")) { /* REF SPEL */
            u32 ref = 0;
            sscanf(a, "%x %x", &ref, &q);
            osk_app_test_cast(ref, q);
        }
        else if (!strcmp(cmd, "explode")) { /* EXPL AHEAD [UP] */
            v[0] = 400.f;
            sscanf(a, "%x %f %f", &q, &v[0], &v[1]);
            printf("script: explosion %08x: %s\n", q, osk_app_test_explode(q, v[0], v[1]) ? "goes off" : "no such record");
        }
        else if (!strcmp(cmd, "hurt")) { char t[64]; snprintf(t, sizeof t, "player.modav health -%s", a); osk_console_exec(t); }
        else if (!strcmp(cmd, "console")) osk_console_exec(a);
        else if (!strcmp(cmd, "bot")) osk_app_set_bot(atoi(a));
        else if (!strcmp(cmd, "die")) osk_app_test_die();
        else if (!strcmp(cmd, "solve")) {
            if (!solve_step(qs, F->player_pos, dt) && SC.waited < (f32)atof(a)) return 0;
            if (SC.waited >= (f32)atof(a)) printf("solve: NOT solved in %.0f s\n", (double)SC.waited);
        }
        else if (!strcmp(cmd, "mash")) {
            char bn[64] = "r";
            f32 secs = 0.f;
            static u32 blows;
            sscanf(a, "%f %63s", &secs, bn);
            const u32 b = buttons(bn);
            if (SC.waited <= dt) blows = osk_app_combat_info()->npc_hits;
            if (fmodf(SC.waited, 0.125f) < dt) SC.press = b;
            if (SC.waited < secs) return 0;
            printf("script: %u blows landed in %.1f s\n", osk_app_combat_info()->npc_hits - blows, (double)SC.waited);
        } else if (!strcmp(cmd, "keep")) {
            char bn[64] = "r";
            f32 secs = 0.f;
            sscanf(a, "%f %63s", &secs, bn);
            const u32 b = buttons(bn);
            if (SC.waited <= dt) SC.press = b;
            SC.held = SC.waited < secs ? b : 0;
            if (SC.waited < secs) return 0;
        } else if (!strcmp(cmd, "hold")) { /* on through the next steps, until "hold 0" */
            SC.press |= SC.held = buttons(a);
        } else if (!strcmp(cmd, "shout")) { /* SHOU WOOP WOOP WOOP: he knows it with these words, and it goes into the voice slot */
            u32 w[3] = {0};
            sscanf(a, "%x %x %x %x", &q, &w[0], &w[1], &w[2]);
            if (SC.waited == 0.f) {
                for (int i = 0; i < 3; i++) if (w[i]) osk_quest_set_word_state(qs, w[i], OSK_QWORD_LEARNED | OSK_QWORD_UNLOCKED);
                osk_quest_add_spell(qs, 0x14u, q, 1);
            }
            if (SC.waited < 1.f) return 0;
            printf("script: shout %08x: %d\n", q, app_magic_equip_shout(q));
        } else if (!strcmp(cmd, "equip")) { /* FORM [hand: 0 right, 1 left] */
            int hand = 0;
            sscanf(a, "%x %d", &q, &hand);
            printf("script: equip %08x into hand %d: %d\n", q, hand, osk_inv_equip_hand(q, hand, 1));
        } else if (!strcmp(cmd, "finish")) { /* NAME|- [CAMERA] */
            char move[48] = "-";
            int cam = -1;
            sscanf(a, "%47s %d", move, &cam);
            osk_app_finish_with(move, cam);
        } else if (!strcmp(cmd, "strike")) { /* goes up to the nearest living one and strikes, until a finishing move begins */
            if (osk_app_finishing() || (SC.waited > (living_body(F->player_pos).dragon ? 60.f : 12.f))) printf("script: %s\n", osk_app_finishing() ? "struck" : "NO finishing move");
            else {
                const f32 t = fmodf(SC.waited, 1.f);
                const OskActorState him = living_body(F->player_pos);
                const f32 far = him.ref_id ? hypotf(F->player_pos[0] - him.pos[0], F->player_pos[1] - him.pos[1]) : 0.f;
                if (him.ref_id && him.dragon) { /* down with it, and to its head */
                    osk_actors_dragon_rend(him.ref_id, 60.f);
                    const int down = osk_actors_can_pair(him.ref_id);
                    if (t < dt && down) {
                        const f32 at[3] = {him.pos[0] + sinf(him.heading) * 420.f, him.pos[1] + cosf(him.heading) * 420.f, him.pos[2] + 10.f};
                        osk_app_teleport(at, him.heading + 3.14159265f);
                    }
                    if (down && far < 500.f && t >= 0.8f && t < 0.8f + dt) SC.press = OSK_BTN_R;
                } else if (him.ref_id && t < dt && far > 125.f) {
                    const f32 w = atan2f(F->player_pos[0] - him.pos[0], F->player_pos[1] - him.pos[1]);
                    osk_app_teleport((f32[3]){him.pos[0] + sinf(w) * 95.f, him.pos[1] + cosf(w) * 95.f, him.pos[2] + 10.f}, w + 3.14159265f);
                } else if (him.ref_id && t < 0.4f) osk_app_test_aim((f32[3]){him.pos[0], him.pos[1], him.pos[2] + 60.f});
                else if (t < 0.4f + dt) SC.press = OSK_BTN_R;
                return 0;
            }
        } else if (!strcmp(cmd, "spell")) { /* HAND (0 left, 1 right) SPEL, 0: none */
            int hand = 1;
            sscanf(a, "%d %x", &hand, &q);
            printf("script: spell %08x into hand %d: %d\n", q, hand, app_magic_hold(q, hand, q != 0));
        } else if (!strcmp(cmd, "use")) {
            sscanf(a, "%x", &q);
            if (!use_step(q, dt) && SC.waited < SC.limit) return 0;
            printf("script: %s %08x after %.1f s\n", SC.waited < SC.limit ? "uses" : "NEVER offered:", q, (double)SC.waited);
        } else if (!strcmp(cmd, "hire")) { /* REF: he comes along, as after "Follow me, I need your help." */
            sscanf(a, "%x", &q);
            OskScriptVM *vm = osk_quest_app_vm();
            const OskScriptValue who = osk_script_obj(q, 0);
            const OskScriptInst dlg = osk_script_instance_find(vm, 0x750BAu, 0, osk_script_name(vm, "dialoguefollowerscript"));
            printf("script: hires %08x: %d\n", q, dlg && osk_script_call(vm, dlg, osk_script_name(vm, "setfollower"), &who, 1));
        } else if (!strcmp(cmd, "work")) {
            char what[320];
            u32 who = 0;
            sscanf(a, "%x %x", &q, &who);
            if (osk_actors_test_furniture(who, q, osk_app_collision(), what, sizeof what) != 2 && SC.waited < SC.limit) return 0;
            printf("script: work %08x: %s after %.1f s\n", q, what, (double)SC.waited);
        } else if (!strcmp(cmd, "eyes")) { /* what the eye adaptation measures and stands at */
            f32 e[6];
            osk_app_exposure_probe(e);
            printf("script: eye: scene %.3f adapt %.3f fast %.3f, the picture itself %.3f\n", (double)e[5], (double)e[3], (double)e[4], (double)e[1]);
        } else if (!strcmp(cmd, "noimod")) { /* takes the screen effects of scripts away (a word wall's dark) */
            osk_imod_reset();
        } else if (!strcmp(cmd, "particles")) { /* the emitters that are at work, in the log */
            osk_particles_log_slots(), osk_body_emit_log();
        } else if (!strcmp(cmd, "prop")) { /* REF: how a placed thing that moves stands */
            OskWorldPropState st;
            sscanf(a, "%x", &q);
            if (osk_world_prop_state(q, &st)) printf("script: PROP %08x \"%s\" %s, value %.3f, %.2f s, source %d\n", q, st.anim, st.animating ? "moving" : "still", (double)st.value, (double)st.duration, st.source);
            else printf("script: PROP %08x as it was placed\n", q);
        } else if (!strcmp(cmd, "hands")) {
            OskInvEquipStats es;
            u32 sp = 0, hs = 0;
            osk_inv_equip_stats(&es);
            const u32 bound = app_magic_bound(&sp, &hs);
            printf("script: HANDS right %08x left %08x shield %08x bow %d | spells L %08x R %08x | bound %08x | arrows %08x x%u | drawn %u\n", es.weapon, es.offhand_weapon, es.shield,
                   es.weapon_anim == 7, app_magic_held(0), app_magic_held(1), bound, es.ammo, es.ammo_count, osk_app_combat_info()->weapon_drawn);
        }
        else if (!strcmp(cmd, "journal")) { /* what the journal and the compass show */
            static u32 qf[2048];
            const u32 nq = osk_quest_list_touched(qs, qf, 2048);
            for (u32 i = 0; i < nq; i++) {
                const OskRecQust *q = (const OskRecQust *)osk_rec_find(osk_quest_tables(qs)->qust, qf[i]);
                const OskRecQuestObjective *o = q ? (const OskRecQuestObjective *)osk_rec_list(osk_quest_tables(qs)->qust, q->objectives, 8) : NULL;
                for (u32 k = 0; q && k < q->objectives.count; k++) {
                    const int os = osk_quest_objective_state(qs, qf[i], o[k].index);
                    if (os > 0) printf("journal: %08x \"%s\" stage %d objective %u state %d\n", qf[i], osk_quest_name(qs, qf[i]), (int)osk_quest_get_stage(qs, qf[i]), o[k].index, os);
                }
            }
            OskQuestTarget qt[32];
            const u32 nt = osk_quest_active_targets(qs, qt, 32);
            for (u32 i = 0; i < nt; i++) printf("journal: marker of %08x objective %u: ref %08x at %.0f %.0f %.0f\n", qt[i].quest, qt[i].objective, qt[i].alias_ref, (double)qt[i].pos[0], (double)qt[i].pos[1], (double)qt[i].pos[2]);
        }
        else if (!strcmp(cmd, "av")) { /* the player's health, magicka, stamina now (regen measurements) */
            const OskAppCombatInfo *ci = osk_app_combat_info();
            printf("HOST av t=%.2f health %.2f/%.0f magicka %.2f/%.0f stamina %.2f/%.0f combat %u\n", (double)SC.clock,
                   (double)ci->av[0], (double)ci->av_max[0], (double)ci->av[1], (double)ci->av_max[1], (double)ci->av[2],
                   (double)ci->av_max[2], (unsigned)ci->in_combat);
        }
        else if (!strcmp(cmd, "killfoes") || !strcmp(cmd, "dump")) {
            OskActorState as[64];
            const u32 n = osk_actors_list(as, 64);
            const f32 r = (f32)atof(a);
            for (u32 i = 0; i < n; i++) {
                const f32 dx = as[i].pos[0] - F->player_pos[0], dy = as[i].pos[1] - F->player_pos[1];
                if (dx * dx + dy * dy > r * r) continue;
                const OskCombatant *c = osk_combatant_get(as[i].ref_id);
                u8 gl[3];
                const f32 op = osk_actors_opacity(as[i].ref_id, gl);
                if (cmd[0] == 'd' && c) printf("script: actor %08x npc %08x obeys %08x hostile %d (rule %d) fighting %d foe %08x health %.0f mood %x lies %.1f opacity %.2f glow %u %u %u\n", as[i].ref_id, as[i].npc_id,
                    osk_quest_commander(qs, as[i].ref_id), (c->flags & OSK_CBT_F_HOSTILE) != 0, osk_quest_actor_hostile_as(qs, as[i].ref_id, as[i].npc_id), (c->flags & OSK_CBT_F_IN_COMBAT) != 0, c->foe, (double)c->av.cur[0], (unsigned)c->mood, (double)c->paralyze_t, (double)op, gl[0], gl[1], gl[2]);
                if (cmd[0] == 'd') printf("script: actor %08x at %.0f %.0f %.0f dead %d sneak %d height %.0f\n", as[i].ref_id, (double)as[i].pos[0], (double)as[i].pos[1], (double)as[i].pos[2], as[i].dead, as[i].sneaking, (double)as[i].cap_height);
                else if (!as[i].dead && c && c->flags & OSK_CBT_F_HOSTILE) osk_actors_command(as[i].ref_id, OSK_ACTOR_CMD_DIE);
            }
        } else if (!strcmp(cmd, "props")) { /* who holds AnimObjects or uses furniture */
            for (u32 k = 0; k < 256; k++) {
                OskActorInfo ai;
                if (osk_actors_debug_info(k, &ai) && (ai.props || ai.furn_state))
                    printf("script: actor %08x holds %u, furniture %08x (kind %u, state %u) at %.0f %.0f %.0f\n", ai.ref_id, ai.props, ai.furn_ref, ai.furn_kind, ai.furn_state, (double)ai.pos[0], (double)ai.pos[1], (double)ai.pos[2]);
            }
        } else if (!strcmp(cmd, "bag")) { /* what the player carries, as the menus name and price it */
            const OskInventory *inv = osk_inv_player();
            for (u32 i = 0; i < inv->n; i++) {
                OskItemInfo it;
                osk_items_get(inv->s[i].form, &it);
                printf("script: bag %08x x%d \"%s\" value %d weight %.1f%s\n", (unsigned)inv->s[i].form, (int)inv->s[i].count, it.name, (int)it.value,
                       (double)it.weight, osk_items_is_list(inv->s[i].form) ? " A LIST" : "");
            }
        } else if (!strcmp(cmd, "press")) SC.press = buttons(a);
        else if (!strcmp(cmd, "stick")) {
            sscanf(a, "%f %f %f", &v[0], &v[1], &v[2]);
            const int on = SC.waited < v[2];
            SC.stick[0] = on || v[2] <= 0.f ? v[0] : 0.f, SC.stick[1] = on || v[2] <= 0.f ? v[1] : 0.f; /* (0 seconds: until the next) */
            if (on) return 0;
        }
        else if (!strcmp(cmd, "swim")) osk_app_test_swim(NULL);
        else if (!strcmp(cmd, "watch")) SC.watch = atoi(a);
        else if (!strcmp(cmd, "aim")) SC.aims = (f32)atof(a); /* UP: the camera stays on the nearest living one, so high above its feet; 0: no more */
        else if (!strcmp(cmd, "view")) osk_app_test_view(atoi(a));
        else if (!strcmp(cmd, "face")) osk_app_race_menu_camera(atoi(a)); /* 0, 1: before the player's face */
        else if (!strcmp(cmd, "near")) {
            f32 m[12];
            v[0] = 150.f, v[2] = 40.f;
            OskActorState body = {0};
            if (a[0] == '@') { /* the nearest person, alive or dead */
                sscanf(a + 1, "%f %f %f", &v[0], &v[1], &v[2]);
                body = nearest_body(F->player_pos);
                q = body.ref_id;
                memset(m, 0, sizeof m), m[3] = body.pos[0], m[7] = body.pos[1], m[11] = body.pos[2];
            } else {
                sscanf(a, "%x %f %f %f", &q, &v[0], &v[1], &v[2]);
                if (osk_actors_get_loaded(q, &body)) memset(m, 0, sizeof m), m[3] = body.pos[0], m[7] = body.pos[1], m[11] = body.pos[2];
                else body.ref_id = 0;
            }
            if (!body.ref_id && !osk_world_ref_matrix(q, m)) printf("script: %08x is not here\n", q);
            else {
                const f32 w = v[1] * 0.01745329f + (body.ref_id && a[0] != '@' ? body.heading : 0.f), p[3] = {m[3] + sinf(w) * v[0], m[7] + cosf(w) * v[0], m[11] + 10.f};
                if (SC.waited == 0.f) osk_app_teleport(p, w + 3.14159265f);
                if (SC.waited < 0.5f) return 0;
                osk_app_test_aim((f32[3]){m[3], m[7], m[11] + v[2]});
            }
        }
        else if (!strcmp(cmd, "shot")) { /* the next step comes a frame later */
            if (SC.waited == 0.f) { SC.shot = 7000u + SC.shots++, printf("script: picture %u = %s\n", SC.shot, a); return 0; }
        }
        else if (!strcmp(cmd, "quit")) return over(1);
        else if (SC.other) {
            const int r = SC.other(cmd, a, F, SC.waited, SC.limit);
            if (!r) return 0;
            if (r < 0) printf("script: NO such step: %s\n", SC.line);
        }
        printf("script: [%.1f s] %s | player %.0f %.0f %.0f\n", (double)SC.waited, SC.line, (double)F->player_pos[0], (double)F->player_pos[1], (double)F->player_pos[2]);
        SC.have = 0;
    }
    return 0;
}

