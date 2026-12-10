/* Player combat: see player_combat.h (Agent G1). */
#include "game/player_combat.h"

#include <math.h>
#include <string.h>

#define REVIVE_S 6.0f /* no save/load yet: the player gets back up after this (debug convenience) */

void osk_pcombat_init(OskPlayerCombat *pc) {
    memset(pc, 0, sizeof *pc);
    osk_av_init(&pc->av, 100.f, 100.f, 100.f);
    pc->weapon.weapon_damage = 7.f; /* Iron Sword (WEAP 00012EB7) until the records override it */
    pc->weapon.skill = 15.f;        /* One-handed at character creation (Nord: 15 + racial boost; overridden by the app) */
    pc->weapon_weight = 9.f;
    pc->weapon_reach = 1.f;
    pc->equip_weight = 9.f;
    pc->def.block_skill = 15.f;
    pc->def.shield = 1;
    pc->power_hold_s = 0.35f;
    pc->combat_t = 1e9f;
}

static int busy(const OskPlayerCombat *pc) {
    return pc->action != OSK_BODY_ACT_NONE && pc->action != OSK_BODY_ACT_BLOCK;
}

void osk_pcombat_filter_input(const OskPlayerCombat *pc, const OskGameSettings *s, OskInput *in) {
    if (pc->dead) {
        in->buttons = in->pressed = 0;
        in->lx = in->ly = 0.f;
        return;
    }
    if (pc->av.cur[OSK_AV_STAMINA] < 1.f || pc->action == OSK_BODY_ACT_BLOCK || busy(pc)) {
        in->buttons &= ~s->btn_sprint;
        in->pressed &= ~s->btn_sprint;
    }
    if (pc->action == OSK_BODY_ACT_STAGGER) {
        in->lx = in->ly = 0.f;
        in->pressed &= ~s->btn_jump;
    }
}

static void start(OskPlayerCombat *pc, u32 action) {
    pc->action = action;
    pc->action_t = 0.f;
    pc->action_len = osk_body_action_duration(action);
    pc->hit_t = osk_body_action_hit_time(action);
    pc->hit_resolved = 0;
}

void osk_pcombat_update(OskPlayerCombat *pc, const OskInput *in, const OskGameSettings *s, const OskPlayer *pl, f32 dt,
                        const OskCombatGmst *g) {
    pc->combat_t += dt;
    pc->in_combat = pc->combat_t < 10.f;
    /* fall damage (on landing) */
    if (pl && pl->landed && !pc->dead) {
        f32 d = osk_combat_fall_damage(pl->last_fall_height, 0, g);
        pc->last_fall_damage = d;
        if (d > 0.f && osk_av_damage(&pc->av, OSK_AV_HEALTH, d, g)) { pc->dead = 1; start(pc, OSK_BODY_ACT_DEATH); }
    }
    if (pc->dead) {
        pc->action = OSK_BODY_ACT_DEATH;
        pc->action_t += dt;
        pc->dead_t += dt;
        if (pc->dead_t > REVIVE_S) {
            pc->dead = 0;
            pc->dead_t = 0.f;
            pc->av.cur[0] = pc->av.base[0], pc->av.cur[1] = pc->av.base[1], pc->av.cur[2] = pc->av.base[2];
            pc->action = OSK_BODY_ACT_NONE;
            pc->combat_t = 1e9f;
        }
        return;
    }
    /* sprint drain */
    if (pl && pl->sprinting) osk_av_damage(&pc->av, OSK_AV_STAMINA, osk_combat_sprint_drain(pc->equip_weight, g) * dt, g);
    /* buttons */
    u32 held = in ? in->buttons : 0, pressed = in ? in->pressed : 0;
    if ((pressed & s->btn_ready) && !busy(pc)) start(pc, pc->weapon_drawn ? OSK_BODY_ACT_UNEQUIP : OSK_BODY_ACT_EQUIP);
    if (pressed & s->btn_attack) {
        pc->attack_held = 1;
        pc->hold_t = 0.f;
        if (!pc->weapon_drawn && !busy(pc)) { start(pc, OSK_BODY_ACT_EQUIP); pc->attack_held = 0; }
    }
    if (pc->attack_held) {
        pc->hold_t += dt;
        int released = !(held & s->btn_attack);
        int power = pc->hold_t >= pc->power_hold_s;
        if (released || power) {
            pc->attack_held = 0;
            if (pc->weapon_drawn) {
                if (!busy(pc) || (pc->action_t > pc->hit_t + 0.12f && pc->action != OSK_BODY_ACT_STAGGER &&
                                  pc->action != OSK_BODY_ACT_EQUIP && pc->action != OSK_BODY_ACT_UNEQUIP)) {
                    if (power && pc->av.cur[OSK_AV_STAMINA] > 0.f) {
                        start(pc, OSK_BODY_ACT_POWER);
                        osk_av_damage(&pc->av, OSK_AV_STAMINA, osk_combat_power_attack_cost(pc->weapon_weight, g), g);
                    } else {
                        start(pc, pc->swing_left ? OSK_BODY_ACT_ATTACK_L : OSK_BODY_ACT_ATTACK_R);
                        pc->swing_left ^= 1;
                    }
                    pc->attacks++;
                    pc->combat_t = 0.f;
                } else if (busy(pc)) {
                    pc->attack_queued = 1; /* chain after the current swing's hit frame */
                }
            }
        }
    }
    /* block */
    int want_block = pc->weapon_drawn && (held & s->btn_block) && !pc->attack_held;
    if (want_block && pc->action == OSK_BODY_ACT_NONE) start(pc, OSK_BODY_ACT_BLOCK);
    if (!want_block && pc->action == OSK_BODY_ACT_BLOCK) pc->action = OSK_BODY_ACT_NONE;
    pc->def.blocking = (u8)(pc->action == OSK_BODY_ACT_BLOCK || pc->action == OSK_BODY_ACT_BLOCK_HIT);
    /* action clock */
    if (pc->action != OSK_BODY_ACT_NONE) {
        pc->action_t += dt;
        if (pc->action == OSK_BODY_ACT_EQUIP && pc->action_t >= pc->action_len * 0.5f) pc->weapon_drawn = 1;
        if (pc->action == OSK_BODY_ACT_UNEQUIP && pc->action_t >= pc->action_len * 0.5f) pc->weapon_drawn = 0;
        if (pc->action != OSK_BODY_ACT_BLOCK && pc->action_t >= pc->action_len) {
            u32 was = pc->action;
            pc->action = OSK_BODY_ACT_NONE;
            if (was == OSK_BODY_ACT_BLOCK_HIT && want_block) start(pc, OSK_BODY_ACT_BLOCK);
            if (pc->attack_queued && pc->weapon_drawn) {
                pc->attack_queued = 0;
                start(pc, pc->swing_left ? OSK_BODY_ACT_ATTACK_L : OSK_BODY_ACT_ATTACK_R);
                pc->swing_left ^= 1;
                pc->attacks++;
            }
        }
    }
    osk_av_regen(&pc->av, pc->in_combat, dt, g);
}

int osk_pcombat_swing_window(const OskPlayerCombat *pc, int *power) {
    u32 a = pc->action;
    if (a != OSK_BODY_ACT_ATTACK_R && a != OSK_BODY_ACT_ATTACK_L && a != OSK_BODY_ACT_POWER) return 0;
    if (pc->hit_resolved) return 0;
    if (power) *power = a == OSK_BODY_ACT_POWER;
    return pc->action_t >= pc->hit_t - 0.1f && pc->action_t <= pc->hit_t + 0.12f;
}

void osk_pcombat_swing_done(OskPlayerCombat *pc, u32 targets_hit) {
    pc->hit_resolved = 1;
    if (targets_hit) {
        pc->hits_dealt += targets_hit;
        pc->combat_t = 0.f;
    }
}

OskHitResult osk_pcombat_take_hit(OskPlayerCombat *pc, const OskHit *hit, const f32 from[3], const OskPlayer *pl,
                                  const OskCombatGmst *g) {
    OskDefense d = pc->def;
    d.blocking = (u8)(pc->def.blocking && pl && osk_combat_facing(pl->pos, pl->heading, from, 1.05f));
    OskHitResult r;
    if (pc->dead) { memset(&r, 0, sizeof r); return r; }
    OskHit scaled = *hit;
    scaled.weapon_damage *= osk_difficulty_taken;
    r = osk_combat_resolve(&scaled, &d, &pc->av, g);
    pc->hits_taken++;
    pc->combat_t = 0.f;
    if (r.killed) {
        pc->dead = 1;
        pc->dead_t = 0.f;
        start(pc, OSK_BODY_ACT_DEATH);
    } else if (r.block_hit) {
        start(pc, OSK_BODY_ACT_BLOCK_HIT);
    } else if (r.stagger) {
        start(pc, OSK_BODY_ACT_STAGGER);
        pc->attack_queued = 0;
    }
    return r;
}
