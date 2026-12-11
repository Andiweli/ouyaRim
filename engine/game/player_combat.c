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
    if (osk_pcombat_drawing(pc)) { /* with the string drawn one walks */
        in->lx *= 0.45f, in->ly *= 0.45f;
        in->pressed &= ~s->btn_jump;
    }
    if (pc->action == OSK_BODY_ACT_STAGGER) {
        in->lx = in->ly = 0.f;
        in->pressed &= ~s->btn_jump;
    }
}

static void start(OskPlayerCombat *pc, u32 action) {
    pc->action = action;
    pc->action_t = 0.f;
    const int attack = action == OSK_BODY_ACT_ATTACK_R || action == OSK_BODY_ACT_ATTACK_L || action == OSK_BODY_ACT_POWER || action == OSK_BODY_ACT_BOW_DRAW;
    pc->rate = attack && pc->speed > 0.f ? pc->speed : 1.f;
    pc->action_len = osk_body_action_duration(action) / pc->rate;
    pc->hit_t = osk_body_action_hit_time(action) / pc->rate;
    pc->let_go = 0;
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
    if (pc->ranged && pc->weapon_drawn) { /* a bow: the button held draws the string, let go looses the arrow */
        if (osk_pcombat_drawing(pc)) {
            const f32 drawn = pc->action == OSK_BODY_ACT_BOW_HOLD ? OSK_BOW_DRAW_S : pc->action_t * pc->rate;
            if (!(held & s->btn_attack)) pc->let_go = 1;
            if (pressed & s->btn_ready) start(pc, OSK_BODY_ACT_UNEQUIP);
            else if (pc->let_go && drawn >= OSK_BOW_MIN_S) {
                pc->shot = 1;
                pc->shot_power = drawn >= OSK_BOW_DRAW_S ? 1.f : fmaxf(drawn / OSK_BOW_DRAW_S, OSK_BOW_MIN_POWER);
                pc->attacks++;
                pc->combat_t = 0.f;
                start(pc, OSK_BODY_ACT_BOW_LOOSE);
            }
        } else if (pressed & s->btn_attack) {
            if (pc->action == OSK_BODY_ACT_BOW_LOOSE) pc->attack_queued = 1;
            else if (!busy(pc)) {
                if (pc->has_ammo) start(pc, OSK_BODY_ACT_BOW_DRAW);
                else pc->no_ammo = 1;
            }
        }
        pressed &= ~s->btn_attack;
        pc->attack_held = 0;
    }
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
    int want_block = pc->weapon_drawn && !pc->ranged && (held & s->btn_block) && !pc->attack_held;
    if (want_block && pc->action == OSK_BODY_ACT_NONE) start(pc, OSK_BODY_ACT_BLOCK);
    if (!want_block && pc->action == OSK_BODY_ACT_BLOCK) pc->action = OSK_BODY_ACT_NONE;
    pc->def.blocking = (u8)(pc->action == OSK_BODY_ACT_BLOCK || pc->action == OSK_BODY_ACT_BLOCK_HIT);
    /* action clock */
    if (pc->action != OSK_BODY_ACT_NONE) {
        pc->action_t += dt;
        if (pc->action == OSK_BODY_ACT_EQUIP && pc->action_t >= pc->action_len * 0.5f) pc->weapon_drawn = 1;
        if (pc->action == OSK_BODY_ACT_UNEQUIP && pc->action_t >= pc->action_len * 0.5f) pc->weapon_drawn = 0;
        if (pc->action != OSK_BODY_ACT_BLOCK && pc->action != OSK_BODY_ACT_BOW_HOLD && pc->action_t >= pc->action_len) {
            u32 was = pc->action;
            pc->action = OSK_BODY_ACT_NONE;
            if (was == OSK_BODY_ACT_BLOCK_HIT && want_block) start(pc, OSK_BODY_ACT_BLOCK);
            if (was == OSK_BODY_ACT_BOW_DRAW) {
                const u8 go = pc->let_go;
                start(pc, OSK_BODY_ACT_BOW_HOLD);
                pc->let_go = go;
            } else if (pc->attack_queued && pc->ranged) {
                pc->attack_queued = 0;
                if (pc->weapon_drawn && pc->has_ammo) {
                    start(pc, OSK_BODY_ACT_BOW_DRAW);
                    pc->let_go = !(held & s->btn_attack);
                }
            } else if (pc->attack_queued && pc->weapon_drawn) {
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
