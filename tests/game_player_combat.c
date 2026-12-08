/* engine/game player combat host tests (Agent G1): tap vs hold attacks, power attack stamina, swing window, block
 * facing, stagger, death + revive, sprint drain, fall damage. Synthetic input; the body is not initialised, so action
 * durations are the built-in fallbacks (light 0.9 s, power 1.5 s). */
#include "game/player_combat.h"
#include "core_check.h"

#include <math.h>
#include <string.h>

#define DT (1.f / 60.f)

static OskGameSettings S;
static OskCombatGmst G;

static void step(OskPlayerCombat *pc, const OskPlayer *pl, u32 held, u32 pressed) {
    OskInput in;
    memset(&in, 0, sizeof in);
    in.buttons = held, in.pressed = pressed;
    osk_pcombat_update(pc, &in, &S, pl, DT, &G);
}

static void hold(OskPlayerCombat *pc, const OskPlayer *pl, u32 btn, f32 secs) {
    step(pc, pl, btn, btn);
    for (f32 t = DT; t < secs; t += DT) step(pc, pl, btn, 0);
}

static void idle(OskPlayerCombat *pc, const OskPlayer *pl, f32 secs) {
    for (f32 t = 0.f; t < secs; t += DT) step(pc, pl, 0, 0);
}

int main(void) {
    osk_game_settings_defaults(&S);
    osk_combat_gmst_defaults(&G);
    OskPlayer pl;
    memset(&pl, 0, sizeof pl);
    pl.grounded = 1;
    OskPlayerCombat pc;
    osk_pcombat_init(&pc);
    CHECK(!pc.weapon_drawn);

    /* attack with the weapon sheathed draws it first */
    hold(&pc, &pl, S.btn_attack, 0.05f);
    CHECK(pc.action == OSK_BODY_ACT_EQUIP);
    idle(&pc, &pl, 1.2f);
    CHECK(pc.weapon_drawn && pc.action == OSK_BODY_ACT_NONE);

    /* tap = light attack (right, then left), no stamina */
    hold(&pc, &pl, S.btn_attack, 0.1f);
    idle(&pc, &pl, DT);
    CHECK(pc.action == OSK_BODY_ACT_ATTACK_R);
    CHECK(fabsf(pc.av.cur[OSK_AV_STAMINA] - 100.f) < 1e-3f);
    /* swing window opens around the hit frame (0.4 * 0.9 s = 0.36 s) */
    int power = -1, opened = 0;
    for (int i = 0; i < 60; i++) {
        if (osk_pcombat_swing_window(&pc, &power)) { opened = 1; break; }
        idle(&pc, &pl, DT);
    }
    CHECK(opened && power == 0);
    CHECK(pc.action_t >= pc.hit_t - 0.1f - 1e-4f);
    osk_pcombat_swing_done(&pc, 1);
    CHECK(!osk_pcombat_swing_window(&pc, NULL)); /* one outcome per swing */
    CHECK(pc.hits_dealt == 1 && pc.in_combat); /* attacking starts combat */
    idle(&pc, &pl, 1.0f);
    CHECK(pc.action == OSK_BODY_ACT_NONE && pc.in_combat);
    hold(&pc, &pl, S.btn_attack, 0.1f);
    idle(&pc, &pl, DT);
    CHECK(pc.action == OSK_BODY_ACT_ATTACK_L);
    idle(&pc, &pl, 1.0f);

    /* hold = power attack: costs fStaminaAttackWeaponBase + weight = 29 */
    hold(&pc, &pl, S.btn_attack, 0.4f);
    CHECK(pc.action == OSK_BODY_ACT_POWER);
    CHECK(fabsf(pc.av.cur[OSK_AV_STAMINA] - 71.f) < 0.5f);
    CHECK(osk_pcombat_swing_window(&pc, &power) == 0 || power == 1);
    idle(&pc, &pl, 1.6f);
    CHECK(pc.action == OSK_BODY_ACT_NONE);
    CHECK(pc.attacks == 3);

    /* chained attack: tap during the swing after the hit frame queues the next one */
    hold(&pc, &pl, S.btn_attack, 0.05f);
    idle(&pc, &pl, 0.55f);
    u32 a0 = pc.attacks;
    hold(&pc, &pl, S.btn_attack, 0.05f);
    idle(&pc, &pl, DT);
    CHECK(pc.attacks == a0 + 1);
    idle(&pc, &pl, 2.0f);

    /* block: held L with weapon drawn; incoming hit from the front is blocked, from behind it is not */
    pl.pos[0] = pl.pos[1] = pl.pos[2] = 0.f;
    pl.heading = 0.f;
    step(&pc, &pl, S.btn_block, S.btn_block);
    CHECK(pc.action == OSK_BODY_ACT_BLOCK && pc.def.blocking);
    OskHit wolf = {6.f, 0.f, 0, 1, {0, 0}};
    f32 front[3] = {0, 80, 0}, back[3] = {0, -80, 0};
    OskHitResult r = osk_pcombat_take_hit(&pc, &wolf, front, &pl, &G);
    CHECK(r.block_hit && r.blocked > 0.f);
    CHECK(pc.action == OSK_BODY_ACT_BLOCK_HIT);
    for (int i = 0; i < 80; i++) step(&pc, &pl, S.btn_block, 0);
    CHECK(pc.action == OSK_BODY_ACT_BLOCK); /* back to block while held */
    r = osk_pcombat_take_hit(&pc, &wolf, back, &pl, &G);
    CHECK(!r.block_hit && r.damage > 0.f);
    idle(&pc, &pl, 0.1f);
    CHECK(pc.action == OSK_BODY_ACT_NONE);

    /* power attack received unblocked: stagger, movement masked */
    wolf.power = 1;
    r = osk_pcombat_take_hit(&pc, &wolf, front, &pl, &G);
    CHECK(r.stagger && pc.action == OSK_BODY_ACT_STAGGER);
    OskInput in = {S.btn_sprint | S.btn_jump, S.btn_jump, 0.f, 1.f, 0.f, 0.f};
    osk_pcombat_filter_input(&pc, &S, &in);
    CHECK(in.ly == 0.f && !(in.pressed & S.btn_jump) && !(in.buttons & S.btn_sprint));
    idle(&pc, &pl, 1.2f);
    CHECK(pc.action == OSK_BODY_ACT_NONE);

    /* regen back to full out of combat */
    idle(&pc, &pl, 12.f);
    CHECK(!pc.in_combat);
    idle(&pc, &pl, 60.f);
    CHECK(pc.av.cur[OSK_AV_HEALTH] > 99.9f && pc.av.cur[OSK_AV_STAMINA] > 99.9f);

    /* sprint drain: 7 * (1 + 0.02 * 9) = 8.26 stamina/s; empty stamina masks sprint */
    pl.sprinting = 1;
    idle(&pc, &pl, 1.0f);
    CHECK(fabsf(pc.av.cur[OSK_AV_STAMINA] - (100.f - 8.26f)) < 0.3f);
    idle(&pc, &pl, 15.f);
    CHECK(pc.av.cur[OSK_AV_STAMINA] < 1.f);
    in.buttons = S.btn_sprint;
    in.pressed = S.btn_sprint;
    osk_pcombat_filter_input(&pc, &S, &in);
    CHECK(!(in.buttons & S.btn_sprint));
    pl.sprinting = 0;
    /* no power attack (stamina 0): becomes a light attack */
    hold(&pc, &pl, S.btn_attack, 0.4f);
    CHECK(pc.action == OSK_BODY_ACT_ATTACK_R || pc.action == OSK_BODY_ACT_ATTACK_L);
    idle(&pc, &pl, 70.f);

    /* fall damage: 1000 units => (400 * 0.1)^1.45 ~ 210 => dead; revive after 6 s */
    pl.landed = 1;
    pl.last_fall_height = 700.f;
    step(&pc, &pl, 0, 0);
    pl.landed = 0;
    CHECK(fabsf(pc.last_fall_damage - powf(10.f, 1.45f)) < 0.05f && !pc.dead);
    pl.landed = 1;
    pl.last_fall_height = 1000.f;
    step(&pc, &pl, 0, 0);
    pl.landed = 0;
    CHECK(pc.dead && pc.action == OSK_BODY_ACT_DEATH);
    in.buttons = S.btn_attack;
    in.lx = 1.f;
    osk_pcombat_filter_input(&pc, &S, &in);
    CHECK(in.buttons == 0 && in.lx == 0.f);
    r = osk_pcombat_take_hit(&pc, &wolf, front, &pl, &G);
    CHECK(r.damage == 0.f); /* no hits on the dead */
    idle(&pc, &pl, 6.5f);
    CHECK(!pc.dead && pc.av.cur[OSK_AV_HEALTH] == pc.av.base[OSK_AV_HEALTH]);
    CHECK(fabsf(osk_pcombat_reach(&pc, &G) - 141.f) < 1e-3f);
    printf("player combat ok\n");
    return 0;
}
