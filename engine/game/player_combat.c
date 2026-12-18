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
    pc->weapon.stagger = 0.75f;     /* Iron Sword WEAP DNAM stagger */
    pc->weapon_weight = 9.f;
    pc->weapon_reach = 1.f;
    pc->equip_weight = 9.f;
    pc->def.block_skill = 15.f;
    pc->def.shield = 1;
    pc->def.shield_base_ar = 20.f;  /* Iron Shield base AR until overridden */
    pc->def.weapon_base_dmg = 7.f;
    pc->power_hold_s = 0.35f;
    pc->combat_t = 1e9f;
    pc->death_cam_s = 3.5f;
    pc->zoom_fov_mult = 1.0f;
    pc->time_scale = 1.0f;
    pc->eagle_stamina_dps = 15.0f;
}

f32 osk_pcombat_bow_power(f32 draw_time, f32 bow_speed) {
    if (!isfinite(draw_time)) return OSK_BOW_MIN_POWER;
    f32 t = draw_time - OSK_BOW_MIN_S;
    if (t <= 0.f) return OSK_BOW_MIN_POWER;
    f32 spd = (isfinite(bow_speed) && bow_speed > 0.05f) ? bow_speed : 1.0f;
    f32 max_span = (OSK_BOW_DRAW_S - OSK_BOW_MIN_S) / spd;
    if (t >= max_span) return 1.0f;
    return OSK_BOW_MIN_POWER + (1.0f - OSK_BOW_MIN_POWER) * (t / max_span);
}

OskHit osk_pcombat_make_bash_hit(const OskPlayerCombat *pc, int power_bash) {
    OskHit h;
    memset(&h, 0, sizeof h);
    if (!pc) return h;
    int shield = pc->def.shield && !pc->ranged;
    h.kind = OSK_HIT_BASH;
    h.power = (u8)(power_bash != 0);
    h.weapon_damage = osk_combat_bash_damage(shield, pc->ranged, pc->def.shield_base_ar, power_bash,
                                             shield && pc->perk_deadly_bash);
    h.stagger = power_bash ? 1.5f : 0.8f;
    h.disarm = (u8)(power_bash && pc->perk_disarming_bash);
    return h;
}

void osk_pcombat_sync_player(const OskPlayerCombat *pc, OskPlayer *pl) {
    if (!pc || !pl) return;
    pl->blocking = pc->def.blocking;
    pl->attacking = (u8)(pc->action == OSK_BODY_ACT_ATTACK_R || pc->action == OSK_BODY_ACT_ATTACK_L ||
                         pc->action == OSK_BODY_ACT_POWER);
    pl->bow_drawn = (u8)osk_pcombat_drawing(pc);
    pl->perk_ranger = pc->perk_ranger;
    pl->perk_shield_charge = pc->perk_shield_charge;
}

static int busy(const OskPlayerCombat *pc) {
    return pc->action != OSK_BODY_ACT_NONE && pc->action != OSK_BODY_ACT_BLOCK;
}

static u8 classify_power_dir(const OskInput *in, const OskGameSettings *s, const OskPlayer *pl) {
    if (pl && pl->sprinting) return OSK_PATK_SPRINT;
    if (!in || !s) return OSK_PATK_STANDING;
    f32 fwd = s->stick_y_down_positive ? -in->ly : in->ly;
    f32 right = in->lx;
    if (fwd > 0.5f) return OSK_PATK_FORWARD;
    if (fwd < -0.5f) return OSK_PATK_BACKWARD;
    if (fabsf(right) > 0.5f) return OSK_PATK_SIDEWAYS;
    return OSK_PATK_STANDING;
}

void osk_pcombat_filter_input(const OskPlayerCombat *pc, const OskGameSettings *s, OskInput *in) {
    if (pc->dead) {
        in->buttons = in->pressed = 0;
        in->lx = in->ly = 0.f;
        return;
    }
    int block_no_charge = pc->action == OSK_BODY_ACT_BLOCK && !(pc->def.shield && pc->perk_shield_charge);
    if (pc->av.cur[OSK_AV_STAMINA] < 1.f || block_no_charge || busy(pc)) {
        in->buttons &= ~s->btn_sprint;
        in->pressed &= ~s->btn_sprint;
    }
    if (osk_pcombat_drawing(pc)) { /* with the string drawn one walks unless Ranger perk is held */
        if (!pc->perk_ranger) in->lx *= 0.45f, in->ly *= 0.45f;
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
    f32 spd = (pc->dual_wield && pc->offhand_swing && pc->offhand_speed > 0.f) ? pc->offhand_speed
              : (pc->speed > 0.f ? pc->speed : 1.f);
    if (action == OSK_BODY_ACT_BOW_DRAW && pc->perk_quick_shot) spd *= 1.30f;
    if (pc->dual_wield && attack && action != OSK_BODY_ACT_BOW_DRAW) {
        if (pc->perk_dual_flurry >= 2) spd *= 1.35f;
        else if (pc->perk_dual_flurry == 1) spd *= 1.20f;
    }
    pc->rate = attack ? spd : 1.f;
    pc->action_len = osk_body_action_duration(action) / pc->rate;
    pc->hit_t = osk_body_action_hit_time(action) / pc->rate;
    pc->let_go = 0;
    pc->hit_resolved = 0;
}

void osk_pcombat_update(OskPlayerCombat *pc, const OskInput *in, const OskGameSettings *s, const OskPlayer *pl, f32 dt,
                        const OskCombatGmst *g) {
    pc->combat_t += dt;
    /* Keep in_combat active while hostile enemies remain engaged (don't drop unconditionally after 10s). */
    pc->in_combat = (u8)(pc->combat_t < 10.f || pc->hostiles_engaged > 0);
    /* fall damage (on landing): respects water submersion >= 0.7, height_scale, and Cushioned Heavy Armor perk */
    if (pl && pl->landed && !pc->dead) {
        f32 d = osk_combat_fall_damage_ex(pl->last_fall_height, 0, pl->height_scale, pl->submersion,
                                          pc->perk_cushioned && pc->wearing_heavy_armor, g);
        pc->last_fall_damage = d;
        if (d > 0.f && osk_av_damage(&pc->av, OSK_AV_HEALTH, d, g)) {
            pc->dead = 1;
            pc->dead_t = 0.f;
            pc->reload_requested = 0;
            start(pc, OSK_BODY_ACT_DEATH);
        }
    }
    /* underwater drowning damage */
    if (pl && pl->drown_damage > 0.f && !pc->dead) {
        if (osk_av_damage(&pc->av, OSK_AV_HEALTH, pl->drown_damage, g)) {
            pc->dead = 1;
            pc->dead_t = 0.f;
            pc->reload_requested = 0;
            start(pc, OSK_BODY_ACT_DEATH);
        }
    }
    if (pc->dead) {
        pc->action = OSK_BODY_ACT_DEATH;
        pc->action_t += dt;
        pc->dead_t += dt;
        pc->def.blocking = 0;
        pc->eagle_zoom = 0;
        pc->zoom_fov_mult = 1.0f;
        pc->time_scale = 1.0f;
        pc->shield_charging = 0;
        f32 cam_s = pc->death_cam_s > 0.f ? pc->death_cam_s : 3.5f;
        if (pc->dead_t >= cam_s) {
            if (pc->debug_auto_revive) {
                if (pc->dead_t > REVIVE_S) {
                    pc->dead = 0;
                    pc->dead_t = 0.f;
                    pc->reload_requested = 0;
                    pc->av.cur[0] = pc->av.base[0], pc->av.cur[1] = pc->av.base[1], pc->av.cur[2] = pc->av.base[2];
                    pc->action = OSK_BODY_ACT_NONE;
                    pc->combat_t = 1e9f;
                }
            } else {
                pc->reload_requested = 1;
            }
        }
        return;
    }
    /* sprint drain */
    if (pl && pl->sprinting) osk_av_damage(&pc->av, OSK_AV_STAMINA, osk_combat_sprint_drain(pc->equip_weight, g) * dt, g);
    /* buttons */
    u32 held = in ? in->buttons : 0, pressed = in ? in->pressed : 0;
    const int swimming = pl && pl->swimming;
    if (swimming) {
        /* Skyrim LE forbids attacking, shooting, blocking, and bashing while swimming. */
        if (osk_pcombat_drawing(pc) || pc->action == OSK_BODY_ACT_BLOCK) pc->action = OSK_BODY_ACT_NONE;
        pc->attack_held = 0;
        pc->bash_held = 0;
        pc->attack_queued = 0;
        pc->def.blocking = 0;
        pc->eagle_zoom = 0;
        pc->zoom_fov_mult = 1.0f;
        pc->time_scale = 1.0f;
        pc->shield_charging = 0;
        held &= ~(s->btn_attack | s->btn_block);
        pressed &= ~(s->btn_attack | s->btn_block);
    }
    if ((pressed & s->btn_ready) && !busy(pc)) start(pc, pc->weapon_drawn ? OSK_BODY_ACT_UNEQUIP : OSK_BODY_ACT_EQUIP);
    if (pc->ranged && pc->weapon_drawn && !swimming) {
        /* Bow: hold attack draws string, release fires immediately at Skyrim LE draw power (min 0.35),
         * ready cancels draw without sheathing, block activates Eagle Eye (+ Steady Hand) while drawing
         * or triggers Bow Bash when not drawing. */
        if (osk_pcombat_drawing(pc)) {
            if (!(held & s->btn_attack)) pc->let_go = 1;
            if (pressed & s->btn_ready) {
                /* Draw-cancel: lower bow back to ready stance without sheathing */
                pc->action = OSK_BODY_ACT_NONE;
                pc->action_t = 0.f;
                pc->let_go = 0;
                pc->eagle_zoom = 0;
                pc->zoom_fov_mult = 1.0f;
                pc->time_scale = 1.0f;
                pressed &= ~s->btn_ready;
            } else if (pc->let_go) {
                f32 bspd = (pc->speed > 0.f ? pc->speed : 1.f) * (pc->perk_quick_shot ? 1.30f : 1.0f);
                pc->shot = 1;
                pc->shot_power = pc->action == OSK_BODY_ACT_BOW_HOLD ? 1.0f : osk_pcombat_bow_power(pc->action_t, bspd);
                pc->shot_power_shot = (u8)(pc->perk_power_shot && pc->shot_power >= 0.5f);
                pc->shot_bullseye = pc->perk_bullseye;
                pc->eagle_zoom = 0;
                pc->zoom_fov_mult = 1.0f;
                pc->time_scale = 1.0f;
                pc->attacks++;
                pc->combat_t = 0.f;
                start(pc, OSK_BODY_ACT_BOW_LOOSE);
            } else if (pc->perk_eagle_eye && (held & s->btn_block) && pc->av.cur[OSK_AV_STAMINA] > 0.f) {
                pc->eagle_zoom = 1;
                pc->zoom_fov_mult = 0.55f;
                pc->time_scale = pc->perk_steady_hand >= 2 ? 0.50f : pc->perk_steady_hand == 1 ? 0.75f : 1.0f;
                f32 dps = pc->eagle_stamina_dps > 0.f ? pc->eagle_stamina_dps : 15.0f;
                /* TESV.exe FUN_0074ef80: emptying stamina during Eagle Eye uses fBowZoomStaminaRegenDelay (3.0s), not 5.0s. */
                f32 prev_delay = pc->av.delay[OSK_AV_STAMINA];
                f32 zoom_delay = (g && g->bow_zoom_stamina_regen_delay > 0.f) ? g->bow_zoom_stamina_regen_delay : 3.0f;
                if (osk_av_damage(&pc->av, OSK_AV_STAMINA, dps * dt, g)) {
                    pc->av.delay[OSK_AV_STAMINA] = prev_delay > zoom_delay ? prev_delay : zoom_delay;
                    pc->eagle_zoom = 0;
                    pc->zoom_fov_mult = 1.0f;
                    pc->time_scale = 1.0f;
                }
            } else {
                pc->eagle_zoom = 0;
                pc->zoom_fov_mult = 1.0f;
                pc->time_scale = 1.0f;
            }
        } else {
            pc->eagle_zoom = 0;
            pc->zoom_fov_mult = 1.0f;
            pc->time_scale = 1.0f;
            if ((pressed & s->btn_block) && !busy(pc) && pc->av.cur[OSK_AV_STAMINA] > 0.f) {
                /* Bow Bash */
                osk_av_damage(&pc->av, OSK_AV_STAMINA, osk_combat_bash_cost(0), g);
                pc->bash_event = 1;
                pc->attacks++;
                pc->combat_t = 0.f;
            } else if (pressed & s->btn_attack) {
                if (pc->action == OSK_BODY_ACT_BOW_LOOSE) pc->attack_queued = 1;
                else if (!busy(pc)) {
                    if (pc->has_ammo) start(pc, OSK_BODY_ACT_BOW_DRAW);
                    else pc->no_ammo = 1;
                }
            }
        }
        pressed &= ~s->btn_attack;
        pc->attack_held = 0;
    } else {
        pc->eagle_zoom = 0;
        pc->zoom_fov_mult = 1.0f;
        pc->time_scale = 1.0f;
    }

    /* Dual-wielding offhand attack (btn_block = left hand) and dual power attack (both btn_attack + btn_block held). */
    if (!swimming && pc->dual_wield && !pc->ranged) {
        if (pressed & s->btn_block) {
            pc->offhand_held = 1;
            pc->offhand_hold_t = 0.f;
            if (!pc->weapon_drawn && !busy(pc)) { start(pc, OSK_BODY_ACT_EQUIP); pc->offhand_held = 0; }
        }
        if (pc->offhand_held) {
            pc->offhand_hold_t += dt;
            int released = !(held & s->btn_block);
            int power = pc->offhand_hold_t >= pc->power_hold_s;
            int both = (held & s->btn_attack) != 0;
            if (released || power) {
                pc->offhand_held = 0;
                if (both && power) pc->attack_held = 0;
                if (pc->weapon_drawn && (!busy(pc) || (pc->action_t > pc->hit_t + 0.12f && pc->action != OSK_BODY_ACT_STAGGER &&
                                                       pc->action != OSK_BODY_ACT_EQUIP && pc->action != OSK_BODY_ACT_UNEQUIP))) {
                    if (power && pc->av.cur[OSK_AV_STAMINA] > 0.f) {
                        pc->power_dir = classify_power_dir(in, s, pl);
                        pc->offhand_swing = (u8)!both;
                        pc->dual_power = (u8)(both != 0);
                        f32 w = both ? (pc->weapon_weight + pc->offhand_weight) : pc->offhand_weight;
                        f32 am = pc->power_stamina_mult > 0.f ? pc->power_stamina_mult : (both ? 1.25f : 1.0f);
                        start(pc, OSK_BODY_ACT_POWER);
                        osk_av_damage(&pc->av, OSK_AV_STAMINA,
                                      osk_combat_power_attack_cost_ex(w, am, pc->perk_power_stance, g), g);
                    } else {
                        pc->power_dir = OSK_PATK_NONE;
                        pc->offhand_swing = 1;
                        pc->dual_power = 0;
                        start(pc, OSK_BODY_ACT_ATTACK_L);
                    }
                    pc->attacks++;
                    pc->combat_t = 0.f;
                }
            }
        }
    } else {
        pc->offhand_held = 0;
    }

    /* Bash while holding block (shield / weapon bash, Power Bash, Disarming Bash) */
    if (!swimming && pc->weapon_drawn && !pc->ranged && !pc->dual_wield && pc->action == OSK_BODY_ACT_BLOCK) {
        if (pressed & s->btn_attack) {
            pc->bash_held = 1;
            pc->bash_hold_t = 0.f;
            pressed &= ~s->btn_attack;
        }
    }
    if (pc->bash_held) {
        pc->bash_hold_t += dt;
        int rel = !(held & s->btn_attack);
        int pbash = pc->perk_power_bash && pc->bash_hold_t >= pc->power_hold_s;
        if (rel || pbash || !(held & s->btn_block)) {
            pc->bash_held = 0;
            if ((held & s->btn_block) && pc->av.cur[OSK_AV_STAMINA] > 0.f) {
                osk_av_damage(&pc->av, OSK_AV_STAMINA, osk_combat_bash_cost(pbash), g);
                pc->bash_event = (u8)(pbash ? 2 : 1);
                pc->attacks++;
                pc->combat_t = 0.f;
            }
        }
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
                        int dual_p = pc->dual_wield && ((held & s->btn_block) != 0);
                        if (dual_p) pc->offhand_held = 0;
                        pc->power_dir = classify_power_dir(in, s, pl);
                        pc->offhand_swing = 0;
                        pc->dual_power = (u8)dual_p;
                        f32 w = dual_p ? (pc->weapon_weight + pc->offhand_weight) : pc->weapon_weight;
                        f32 am = pc->power_stamina_mult > 0.f ? pc->power_stamina_mult : (dual_p ? 1.25f : 1.0f);
                        start(pc, OSK_BODY_ACT_POWER);
                        osk_av_damage(&pc->av, OSK_AV_STAMINA,
                                      osk_combat_power_attack_cost_ex(w, am, pc->perk_power_stance, g), g);
                    } else {
                        pc->power_dir = OSK_PATK_NONE;
                        pc->offhand_swing = 0;
                        pc->dual_power = 0;
                        start(pc, pc->dual_wield ? OSK_BODY_ACT_ATTACK_R
                                                 : (pc->swing_left ? OSK_BODY_ACT_ATTACK_L : OSK_BODY_ACT_ATTACK_R));
                        if (!pc->dual_wield) pc->swing_left ^= 1;
                    }
                    pc->attacks++;
                    pc->combat_t = 0.f;
                } else if (busy(pc)) {
                    pc->attack_queued = 1; /* chain after the current swing's hit frame */
                }
            }
        }
    }
    /* block & Shield Charge (disabled while dual-wielding two weapons) */
    int want_block = !swimming && pc->weapon_drawn && !pc->ranged && !pc->dual_wield && (held & s->btn_block) && !pc->attack_held;
    if (want_block && pc->action == OSK_BODY_ACT_NONE) start(pc, OSK_BODY_ACT_BLOCK);
    if (!want_block && pc->action == OSK_BODY_ACT_BLOCK) pc->action = OSK_BODY_ACT_NONE;
    pc->def.blocking = (u8)(pc->action == OSK_BODY_ACT_BLOCK || pc->action == OSK_BODY_ACT_BLOCK_HIT);
    if (pc->action == OSK_BODY_ACT_BLOCK && pc->def.shield && pc->perk_shield_charge &&
        (held & s->btn_sprint) && pc->av.cur[OSK_AV_STAMINA] > 0.f) {
        pc->shield_charging = 1;
        pc->bash_event = 3;
        if (!pl || !pl->sprinting)
            osk_av_damage(&pc->av, OSK_AV_STAMINA, osk_combat_sprint_drain(pc->equip_weight, g) * dt, g);
    } else {
        pc->shield_charging = 0;
    }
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
            } else if (pc->attack_queued && pc->ranged && !swimming) {
                pc->attack_queued = 0;
                if (pc->weapon_drawn && pc->has_ammo) {
                    start(pc, OSK_BODY_ACT_BOW_DRAW);
                    pc->let_go = !(held & s->btn_attack);
                }
            } else if (pc->attack_queued && pc->weapon_drawn && !swimming) {
                pc->attack_queued = 0;
                pc->power_dir = OSK_PATK_NONE;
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
        pc->reload_requested = 0;
        start(pc, OSK_BODY_ACT_DEATH);
    } else if (r.guard_break) {
        start(pc, OSK_BODY_ACT_STAGGER);
        pc->attack_queued = 0;
    } else if (r.block_hit) {
        start(pc, OSK_BODY_ACT_BLOCK_HIT);
    } else if (r.stagger) {
        start(pc, OSK_BODY_ACT_STAGGER);
        pc->attack_queued = 0;
    }
    return r;
}
