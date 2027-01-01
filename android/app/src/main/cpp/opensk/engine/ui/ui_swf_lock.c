/* Picking a lock: Skyrim's lockpicking movie over the 3D lock (ui_model.c). The pick stands at an angle, somewhere is the
 * sweet spot; the nearer to it, the further the lock turns. Forcing it further wears the pick out. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game/play_perks.h"
#include "game/skills.h"
#include "inventory/inventory.h"
#include "ui/ui_data.h"
#include "ui/ui_internal.h"
#include "ui/ui_model.h"
#include "ui/ui_swf_int.h"

#define W ui_swf
#define LOCKPICK 0x0000000Au
#define SKELETON_KEY 0x0003A070u
#define PERK_QUICK_HANDS 0x00058206u
#define PERK_WAX_KEY 0x00107830u
#define PERK_LOCKSMITH 0x00058208u
#define PERK_UNBREAKABLE 0x00058209u
#define PICK_RANGE 90.f    /* degrees to each side */
#define PICK_SPEED 400.f   /* degrees a second, times the stick's cube */
#define LOCK_ANGLE 90.f    /* that far round it is open */
#define LOCK_TURN 80.f     /* degrees a second, the stick all the way */
#define LOCK_BACK 160.f    /* let go */
#define LOCK_INTRO (4.f / 3.f) /* the clips of the models (LKCL): the lock and the shiv come in */
#define PICK_INTRO 1.f     /* a new pick goes in */
#define PICK_BREAKS 1.7f   /* a broken one falls out */
#define OPEN_WAIT 1.5f
#define SQUEAK_A 30.f
#define SQUEAK_B 60.f
#define PICK_CLICKS 18.f   /* moving past each of these the pick may be heard */

/* By difficulty: Skyrim's own settings (fSweetSpot*, fPartialPick*, degrees; fLockpickBreak*, seconds). */
static const struct { const char *name, *set; f32 sweet, partial, breaks; } k_level[5] = {
    {"Novice", "VeryEasy", 30.f, 22.f, 2.f}, {"Apprentice", "Easy", 15.f, 18.f, 1.f}, {"Adept", "Average", 7.5f, 14.f, 0.75f},
    {"Expert", "Hard", 3.75f, 10.f, 0.5f}, {"Master", "VeryHard", 1.875f, 6.f, 0.25f},
};
static const u32 k_perk[5] = {0xF392A, 0xBE125, 0xC3680, 0xC3681, 0xC3682};

static f32 s_lock_penalty_pct;
void osk_ui_lock_set_penalty(f32 penalty_pct) { s_lock_penalty_pct = penalty_pct > 0.f ? penalty_pct : 0.f; }

/* Novice <= 24, Apprentice 25..49, Adept 50..74, Expert 75..99, Master >= 100 */
int ui_lock_tier(u32 lv) { return lv >= 100 ? 4 : lv >= 75 ? 3 : lv >= 50 ? 2 : lv >= 25 ? 1 : 0; }
static f32 by_tier(const char *prefix, const char *tier, f32 fallback) {
    char name[48];
    snprintf(name, sizeof name, "%s%s", prefix, tier);
    return ui_gmst_f(name, fallback);
}
UiLockTuning ui_lock_tuning(int tier, f32 skill, f32 easier, u32 broken_picks) {
    const int t = tier < 0 ? 0 : tier > 4 ? 4 : tier;
    UiLockTuning u;
    u.sweet = by_tier("fSweetSpot", k_level[t].set, k_level[t].sweet) *
                  (ui_gmst_f("fLockpickSkillSweetSpotBase", 0.82f) + ui_gmst_f("fLockpickSkillSweetSpotMult", 0.006f) * skill) * easier +
              (f32)broken_picks * ui_gmst_f("fLockpickBrokenPicksMult", 0.f);
    u.partial = by_tier("fPartialPick", k_level[t].set, k_level[t].partial) *
                (ui_gmst_f("fLockpickSkillPartialPickBase", 0.775f) + ui_gmst_f("fLockpickSkillPartialPickMult", 0.015f) * skill);
    u.breaks = by_tier("fLockpickBreak", k_level[t].name, k_level[t].breaks) *
               (ui_gmst_f("fLockpickBreakSkillBase", 1.f) + ui_gmst_f("fLockpickBreakSkillMult", 0.005f) * skill);
    if (u.sweet < 0.5f) u.sweet = 0.5f;
    if (u.breaks < 0.05f) u.breaks = 0.05f;
    return u;
}

static struct {
    u32 ref, level, key;
    int diff;
    f32 skill, easier;
    f32 arc; /* degrees to each side of the spot a new pick may start in, 0 = straight up (Locksmith) */
    u32 broken_picks;
    f32 angle, spot, sweet, partial, breaks; /* the pick; where it opens, how wide, how wide around that; seconds it lasts */
    f32 lock, max;          /* degrees it is round; how far it goes with the pick where it is */
    f32 health, worn;       /* 1 = new; as the pick was last seen to be */
    f32 shake_pick, shake_lock; /* at its limit both tremble */
    f32 lock_in, pick_in, broken; /* seconds into these clips; broken: 0 = whole */
    f32 open;               /* since it opened */
    f32 moved;              /* how the pick moved last frame */
    int turning, straining, skeleton;
} V;

static void tune(void) {
    const UiLockTuning u = ui_lock_tuning(V.diff, V.skill, V.easier, V.broken_picks);
    V.sweet = u.sweet;
    V.partial = u.partial;
    V.breaks = u.breaks;
}

static int has_perk(u32 p) { return W.ctx && W.ctx->has_perk ? W.ctx->has_perk(p) : 0; }
static int unbreakable(void) {
    return has_perk(PERK_UNBREAKABLE) || osk_inv_count(osk_inv_player(), SKELETON_KEY) > 0;
}
static int lives(void) { return osk_inv_count(osk_inv_player(), LOCKPICK); }
static void info(void) {
    const int k = OSK_AV_LOCKPICKING - OSK_AV_FIRST_SKILL;
    const OskPlayerSkills *s = W.ctx->skills;
    const f32 lv = s ? osk_skills_base(s, k) : 15.f;
    SwfVal a[5] = {swf_num((int)lv), swf_num((int)lv + 1), swf_num(s ? 100.0 * (double)osk_skills_progress(s, k) : 0), swfm_str(k_level[V.diff].name),
                   swf_num(lives())};
    swfm_call("LockpickingMenu_mc.SetLockInfo", 5, a);
}
static f32 chance(void) { return (f32)rand() / (f32)RAND_MAX; }
static void strain(int on) {
    if (V.straining != on) ui_swf_sound_loop("UILockpickingPickTensionLPM", on);
    V.straining = on;
    if (!on) V.shake_pick = V.shake_lock = 0;
}
static void new_pick(void) {
    V.health = 1, V.worn = 0;
    V.pick_in = V.broken = 0;
    V.turning = 0;
    V.skeleton = osk_inv_count(osk_inv_player(), SKELETON_KEY) > 0;
    if (V.arc > 0.f) { /* 0x870560: anywhere that near, as far as the spot itself may be */
        const f32 end = PICK_RANGE - V.sweet * 0.5f, lo = fmaxf(V.spot - V.arc, -end), hi = fminf(V.spot + V.arc, end);
        V.angle = lo + chance() * (hi - lo);
    } else {
        V.angle = 0;
    }
    ui_swf_sound("UILockpickingEnter");
}
static void lock_open(void) {
    const int k = OSK_AV_LOCKPICKING - OSK_AV_FIRST_SKILL;
    OskInvEnchBonuses eb;
    osk_inv_total_bonuses(&eb);
    const f32 base_skill = W.ctx->skills ? osk_skills_value(W.ctx->skills, k) : 15.f;
    /* Apply Fortify Lockpicking and Ataxia lockpicking penalty from blessings. */
    f32 skill = base_skill * (1.f + (eb.fortify_lockpicking - s_lock_penalty_pct) * 0.01f);
    if (skill < 0.f) skill = 0.f;
    SwfVal plat[2] = {swf_num(3), swf_bool(0)};
    swfm_call("LockpickingMenu_mc.InitExtensions", 0, NULL);
    swfm_call("LockpickingMenu_mc.SetPlatform", 2, plat);
    V.diff = ui_lock_tier(V.level);
    V.skill = skill;
    V.easier = has_perk(k_perk[V.diff]) ? 2.f : 1.f;
    V.arc = has_perk(PERK_LOCKSMITH) ? 45.f : 0.f;
    if (W.ctx->perks) { /* the perks, what is worn and drunk, a disease: "Modify Lockpick Sweet Spot"; the skill stays what it is */
        OskLockPerks p;
        osk_pperk_lock(W.ctx->perks, V.ref, &p);
        V.skill = base_skill, V.easier = p.sweet_spot_mult, V.arc = p.start_arc_deg;
    }
    V.broken_picks = 0;
    tune();
    V.spot = ((f32)rand() / (f32)RAND_MAX * 2.f - 1.f) * (PICK_RANGE - V.sweet * 0.5f);
    if (!V.key) {
        OskRecLock ulck;
        if (W.ctx && W.ctx->lock_has_key && W.ctx->lock_has_key(V.ref, &V.key)) {
        } else if (ui_row("ULCK", V.ref, &ulck, sizeof ulck)) {
            V.key = ulck.key;
        }
    }
    if (W.ctx && W.ctx->lock_quick_hands) W.ctx->lock_quick_hands(V.ref, has_perk(PERK_QUICK_HANDS));
    V.open = V.lock = V.lock_in = 0;
    new_pick();
    info();
}

/* how far round it goes with the pick where it is (0x86fd30) */
static f32 limit(void) {
    const f32 off = fabsf(V.angle - V.spot) - V.sweet * 0.5f;
    return off <= 0 ? LOCK_ANGLE : off <= V.partial ? LOCK_ANGLE * (1 - off / V.partial) : 0;
}
static void opened(void) {
    if (V.key && has_perk(PERK_WAX_KEY) && osk_inv_count(osk_inv_player(), V.key) <= 0) {
        OskItemInfo kit;
        osk_inv_add(osk_inv_player(), V.key, 1, 0);
        if (osk_items_get(V.key, &kit)) {
            char msg[96];
            snprintf(msg, sizeof msg, "%s Added", kit.name);
            osk_ui_notice(msg);
        }
    }
    if (W.ctx->picked) W.ctx->picked(V.ref);
    swfm_go(OSK_UI_NONE);
}
/* 0x871330, 0x870c20 */
static void turn_lock(f32 by, f32 dt) {
    const f32 was = V.lock;
    V.lock = fminf(fmaxf(was + by, 0), V.max);
    if (V.lock >= LOCK_ANGLE) {
        strain(0);
        V.open = 0.001f;
        ui_swf_sound("UILockpickingUnlock");
        return;
    }
    if ((was < SQUEAK_A) != (V.lock < SQUEAK_A)) ui_swf_sound("UILockpickingCylinderSqueakA");
    if ((was < SQUEAK_B) != (V.lock < SQUEAK_B)) ui_swf_sound("UILockpickingCylinderSqueakB");
    if (by < 0 || V.lock < V.max) {
        strain(0);
        return;
    }
    if (V.lock != was) ui_swf_sound("UILockpickingCylinderStop");
    strain(1);
    if (!unbreakable() && (V.health -= dt / V.breaks) <= 0) {
        strain(0);
        V.health = 0;
        V.broken = 0.001f;
        V.broken_picks++;
        ui_swf_sound("UILockpickingPickBreak");
        osk_inv_remove(osk_inv_player(), LOCKPICK, 1);
        if (W.ctx->pick_broke) W.ctx->pick_broke();
        info();
        return;
    }
    V.shake_pick = chance() * 4 - 2;
    V.shake_lock = V.lock > 0 ? chance() - 0.5f : chance() * 0.5f;
}
/* 0x86ff10 */
static void move_pick(f32 by) {
    const f32 was = V.angle, from = fmodf(was + PICK_RANGE, PICK_CLICKS);
    V.angle = fminf(fmaxf(was + by, -PICK_RANGE), PICK_RANGE);
    V.worn = 1 - V.health;
    const f32 to = fmodf(V.angle + PICK_RANGE, PICK_CLICKS), moved = V.angle - was;
    if ((moved != 0 && V.moved == 0) || (((moved > 0 && to < from) || (moved < 0 && to > from)) && rand() % 2 == 0)) ui_swf_sound("UILockpickingPickMovement");
    V.moved = moved;
}
#define PICK_BY_MOUSE 240.f /* degrees for the screen's width */
static void lock_tick(f32 dt) {
    if (dt > 0.1f) dt = 0.1f;
    if (V.open > 0) {
        if ((V.open += dt) >= OPEN_WAIT) opened();
        return;
    }
    if (V.broken > 0) {
        if ((V.broken += dt) < PICK_BREAKS) return;
        if (lives() <= 0 && osk_inv_count(osk_inv_player(), SKELETON_KEY) <= 0) {
            osk_ui_notice("You are out of lockpicks.");
            swfm_go(OSK_UI_NONE);
            return;
        }
        tune();
        new_pick();
    }
    V.lock_in += dt, V.pick_in += dt;
    const OskInput *in = W.in;
    const int busy = V.lock_in < LOCK_INTRO || V.pick_in < PICK_INTRO; /* nothing listens while they come in */
    f32 push = sqrtf(in->rx * in->rx + in->ry * in->ry);
    push = in->buttons & (OSK_BTN_R | OSK_BTN_CROSS) ? 1 : push > 0.25f ? fminf(push, 1) : 0;
    if (push > 0 && !busy) {
        if (!V.turning) {
            V.max = limit();
            ui_swf_sound("UILockpickingCylinderTurn");
        }
        V.turning = 1;
        turn_lock(LOCK_TURN * push * dt, dt);
        return;
    }
    V.turning = 0;
    strain(0);
    if (V.lock > 0) turn_lock(-LOCK_BACK * dt, dt);
    if (busy) return;
    f32 x = fabsf(in->lx) > 0.12f ? in->lx : 0;
    if (in->buttons & OSK_BTN_LEFT) x = -0.5f;
    if (in->buttons & OSK_BTN_RIGHT) x = 0.5f;
    move_pick(PICK_SPEED * x * x * x * dt);
}
static void lock_close(void) { strain(0); }
static void lock_request(const char *n, SwfVal id, int argc, const SwfVal *argv) { (void)n, (void)id, (void)argc, (void)argv; }
static int lock_buttons(u32 pressed) {
    if (pressed & (OSK_BTN_CIRCLE | OSK_BTN_START) && V.open <= 0) swfm_go(OSK_UI_NONE);
    return 1;
}
const SwfMenu swf_menu_lock = {lock_open, lock_request, lock_buttons, lock_tick, lock_close, NULL};

void osk_ui_lock_pose(OskUiLockPose *p) {
    p->pick = V.angle + V.shake_pick;
    p->turn = fminf(fmaxf((V.lock + V.shake_lock) / LOCK_ANGLE, 0), 1);
    p->lock_in = fminf(V.lock_in / LOCK_INTRO, 1);
    p->pick_in = fminf(V.pick_in / PICK_INTRO, 1);
    p->worn = V.worn;
    p->broken = fminf(V.broken / PICK_BREAKS, 1);
    p->skeleton = V.skeleton;
}
void osk_ui_open_lock_ex(u32 ref, u32 level, u32 key_form) {
    memset(&V, 0, sizeof V);
    V.ref = ref;
    V.level = level;
    V.key = key_form;
    V.health = 1;
    osk_ui_open(OSK_UI_LOCK);
}
void osk_ui_open_lock(u32 ref, u32 level) {
    osk_ui_open_lock_ex(ref, level, 0);
}
