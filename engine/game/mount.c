/* Horse Riding, Mounted Combat, Furniture Sitting & Object Grab/Carry / Telekinesis (Skyrim LE). */
#include "game/mount.h"

#include <math.h>
#include <string.h>

#include "game/game_math.h"

#define HORSE_SKIN 0.5f
#define MOUNT_BOW_MIN_S 0.8f
#define MOUNT_BOW_DRAW_S 1.6667f
#define MOUNT_BOW_MIN_POWER 0.35f
#define MOUNT_BOW_ARC_RAD GM_DEG(135.0f) /* +/- 135 deg around horse heading */

static f32 wrap_pi(f32 a) {
    while (a > GM_PI) a -= 2.0f * GM_PI;
    while (a < -GM_PI) a += 2.0f * GM_PI;
    return a;
}

static int finite3(const f32 v[3]) {
    return v[0] == v[0] && v[1] == v[1] && v[2] == v[2] && isfinite(v[0]) && isfinite(v[1]) && isfinite(v[2]);
}

/* ============================================================================
 * 1. HORSE RIDING & MOUNTED COMBAT
 * ============================================================================ */

void osk_mount_init(OskMountState *m) {
    if (!m) return;
    memset(m, 0, sizeof *m);
    m->max_stamina = OSK_HORSE_STAMINA_MAX;
    m->stamina = OSK_HORSE_STAMINA_MAX;
    gm_set(m->ground_normal, 0.f, 0.f, 1.f);
}

int osk_mount_enter(OskMountState *m, u32 horse_ref, const f32 pos[3], f32 heading) {
    if (!m || !horse_ref || !pos || !finite3(pos) || !isfinite(heading)) return 0;
    const int same_horse = (m->horse_ref == horse_ref && m->max_stamina > 0.f);
    m->active = 1;
    m->horse_ref = horse_ref;
    gm_copy(m->pos, pos);
    gm_copy(m->prev_pos, pos);
    gm_set(m->vel, 0.f, 0.f, 0.f);
    m->heading = wrap_pi(heading);
    gm_set(m->ground_normal, 0.f, 0.f, 1.f);
    m->grounded = 1;
    m->sprinting = 0;
    m->jumped = 0;
    m->gait = OSK_HORSE_GAIT_IDLE;
    if (!same_horse) {
        m->max_stamina = OSK_HORSE_STAMINA_MAX;
        m->stamina = m->max_stamina;
        m->stamina_exhausted = 0;
        m->stamina_regen_delay = 0.f;
    }
    m->swinging = 0;
    m->swing_hit_done = 0;
    m->swing_t = 0.f;
    m->attack_hold_t = 0.f;
    m->bow_drawn = 0;
    m->bow_shot = 0;
    m->bow_no_ammo = 0;
    m->bow_draw_t = 0.f;
    m->bow_aim_yaw = m->heading;
    if (m->owned_horse_ref == horse_ref) {
        gm_copy(m->owned_horse_pos, pos);
        m->owned_horse_heading = m->heading;
    }
    m->rev++;
    return 1;
}

int osk_mount_exit(OskMountState *m, f32 out_dismount_pos[3]) {
    if (!m || !m->active) return 0;
    /* Dismount to the left of the horse (heading 0 = +Y cw -> right is (+cos, -sin), left is (-cos, +sin)). */
    const f32 cy = cosf(m->heading), sy = sinf(m->heading);
    f32 dismount[3] = {
        m->pos[0] - cy * OSK_HORSE_DISMOUNT_OFFSET,
        m->pos[1] + sy * OSK_HORSE_DISMOUNT_OFFSET,
        m->pos[2]
    };
    if (out_dismount_pos) gm_copy(out_dismount_pos, dismount);
    if (m->owned_horse_ref == m->horse_ref) {
        gm_copy(m->owned_horse_pos, m->pos);
        m->owned_horse_heading = m->heading;
    }
    m->active = 0;
    m->sprinting = 0;
    m->gait = OSK_HORSE_GAIT_IDLE;
    m->swinging = 0;
    m->bow_drawn = 0;
    m->bow_shot = 0;
    gm_set(m->vel, 0.f, 0.f, 0.f);
    m->rev++;
    return 1;
}

void osk_mount_set_owned_horse(OskMountState *m, u32 horse_ref, const f32 pos[3], f32 heading) {
    if (!m) return;
    m->owned_horse_ref = horse_ref;
    if (pos && finite3(pos)) gm_copy(m->owned_horse_pos, pos);
    if (isfinite(heading)) m->owned_horse_heading = wrap_pi(heading);
    m->rev++;
}

u32 osk_mount_owned_horse(const OskMountState *m) { return m ? m->owned_horse_ref : 0u; }

int osk_mount_fast_travel_transfer(OskMountState *m, const f32 dest_pos[3], f32 dest_heading) {
    if (!m || !m->owned_horse_ref || !dest_pos || !finite3(dest_pos) || !isfinite(dest_heading)) return 0;
    gm_copy(m->owned_horse_pos, dest_pos);
    m->owned_horse_heading = wrap_pi(dest_heading);
    if (m->active && m->horse_ref == m->owned_horse_ref) {
        gm_copy(m->pos, dest_pos);
        gm_copy(m->prev_pos, dest_pos);
        m->heading = m->owned_horse_heading;
        gm_set(m->vel, 0.f, 0.f, 0.f);
    }
    m->rev++;
    return 1;
}

int osk_mount_can_climb_slope(const f32 normal[3]) {
    if (!normal || !finite3(normal)) return 0;
    f32 n[3];
    if (gm_normalize(n, normal) < 1e-6f) return 0;
    return n[2] >= cosf(GM_DEG(OSK_HORSE_MAX_SLOPE_DEG));
}

void osk_mount_rider_pos(const OskMountState *m, f32 out_pos[3]) {
    if (!out_pos) return;
    if (!m) {
        gm_set(out_pos, 0.f, 0.f, 0.f);
        return;
    }
    out_pos[0] = m->pos[0];
    out_pos[1] = m->pos[1];
    out_pos[2] = m->pos[2] + OSK_HORSE_SADDLE_HEIGHT;
}

static f32 mount_bow_power(f32 draw_t) {
    const f32 t = draw_t - MOUNT_BOW_MIN_S;
    if (t <= 0.f) return MOUNT_BOW_MIN_POWER;
    const f32 span = MOUNT_BOW_DRAW_S - MOUNT_BOW_MIN_S;
    if (t >= span) return 1.0f;
    return MOUNT_BOW_MIN_POWER + (1.0f - MOUNT_BOW_MIN_POWER) * (t / span);
}

static void update_mounted_combat(OskMountState *m, const OskMountInput *in, f32 dt) {
    m->bow_shot = 0;
    m->bow_no_ammo = 0;
    if (!in) return;
    m->combat_mode = in->combat_mode;

    /* Clamp rider aim yaw within +/- 135 deg around horse heading for mounted archery/melee side. */
    const f32 rel_yaw = wrap_pi(in->aim_yaw - m->heading);
    const f32 clamped_rel = gm_clampf(rel_yaw, -MOUNT_BOW_ARC_RAD, MOUNT_BOW_ARC_RAD);
    m->bow_aim_yaw = wrap_pi(m->heading + clamped_rel);

    if (m->combat_mode == OSK_MOUNT_COMBAT_MELEE) {
        m->bow_drawn = 0;
        m->bow_draw_t = 0.f;
        if (m->swinging) {
            m->swing_t += dt;
            if (m->swing_t >= m->swing_len) {
                m->swinging = 0;
                m->swing_t = 0.f;
                m->swing_hit_done = 0;
            }
        } else {
            if (in->attack_held) m->attack_hold_t += dt;
            const int trigger_power = in->power_attack || (in->attack_held && m->attack_hold_t >= 0.35f);
            const int trigger_light = in->attack_pressed && !trigger_power;
            if (trigger_power || trigger_light) {
                m->swinging = 1;
                m->swing_side = (u8)(rel_yaw < 0.f ? OSK_MOUNT_SIDE_LEFT : OSK_MOUNT_SIDE_RIGHT);
                m->swing_power = (u8)(trigger_power ? 1 : 0);
                m->swing_hit_done = 0;
                m->swing_t = 0.f;
                m->swing_len = trigger_power ? 0.85f : 0.55f;
                m->swing_hit_t = trigger_power ? 0.42f : 0.26f;
                m->attack_hold_t = 0.f;
            }
            if (!in->attack_held) m->attack_hold_t = 0.f;
        }
    } else if (m->combat_mode == OSK_MOUNT_COMBAT_BOW) {
        m->swinging = 0;
        m->attack_hold_t = 0.f;
        if (in->attack_held || in->attack_pressed) {
            if (!m->bow_drawn) {
                if (in->has_ammo) {
                    m->bow_drawn = 1;
                    m->bow_draw_t = 0.f;
                } else {
                    m->bow_no_ammo = 1;
                }
            }
            if (m->bow_drawn) m->bow_draw_t += dt;
        } else if (m->bow_drawn) {
            m->bow_shot = 1;
            m->bow_shot_power = mount_bow_power(m->bow_draw_t);
            m->bow_drawn = 0;
            m->bow_draw_t = 0.f;
        }
    } else {
        m->swinging = 0;
        m->bow_drawn = 0;
        m->bow_draw_t = 0.f;
        m->attack_hold_t = 0.f;
    }
}

void osk_mount_update(OskMountState *m, const OskMountInput *in, f32 dt, const OskCollisionWorld *world) {
    if (!m || !m->active || !(dt > 0.f) || !isfinite(dt)) return;
    if (dt > 0.1f) dt = 0.1f;

    gm_copy(m->prev_pos, m->pos);
    m->jumped = 0;

    const f32 throttle = in ? gm_clampf(in->throttle, -1.f, 1.f) : 0.f;
    const f32 steer = in ? gm_clampf(in->steer, -1.f, 1.f) : 0.f;
    const int walk_cap = in ? (in->walk_toggle != 0) : 0;
    const int want_sprint = in ? (in->sprint_held != 0) : 0;
    const int want_jump = in ? (in->jump_pressed != 0) : 0;

    /* Steering: slightly tighter at walk/trot, wider turn radius at sprint. */
    const f32 turn_scale = m->sprinting ? 0.65f : 1.0f;
    m->heading = wrap_pi(m->heading + steer * OSK_HORSE_TURN_RATE * turn_scale * dt);

    /* Determine gait & target horizontal speed. */
    f32 target_speed = 0.f;
    m->sprinting = 0;
    if (throttle < -0.1f) {
        m->gait = OSK_HORSE_GAIT_BACK;
        target_speed = -OSK_HORSE_SPEED_BACK * fabsf(throttle);
    } else if (throttle > 0.1f) {
        if (walk_cap || throttle < 0.35f) {
            m->gait = OSK_HORSE_GAIT_WALK;
            target_speed = OSK_HORSE_SPEED_WALK;
        } else if (throttle < 0.72f) {
            m->gait = OSK_HORSE_GAIT_TROT;
            target_speed = OSK_HORSE_SPEED_TROT;
        } else {
            const int can_sprint = want_sprint && m->grounded && !m->stamina_exhausted && m->stamina > 0.f;
            if (can_sprint) {
                m->gait = OSK_HORSE_GAIT_SPRINT;
                m->sprinting = 1;
                target_speed = OSK_HORSE_SPEED_SPRINT;
            } else {
                m->gait = OSK_HORSE_GAIT_GALLOP;
                target_speed = OSK_HORSE_SPEED_GALLOP;
            }
        }
    } else {
        m->gait = OSK_HORSE_GAIT_IDLE;
    }

    /* Steep-slope speed scaling (horses climb up to 70 deg, slowing gently above 45 deg). */
    const f32 nz = gm_clampf(m->ground_normal[2], 0.f, 1.f);
    if (m->grounded && nz < 0.7071f && nz >= cosf(GM_DEG(OSK_HORSE_MAX_SLOPE_DEG))) {
        const f32 t = (0.7071f - nz) / (0.7071f - cosf(GM_DEG(OSK_HORSE_MAX_SLOPE_DEG)));
        target_speed *= (1.0f - 0.45f * gm_clampf(t, 0.f, 1.f));
    }

    /* Stamina drain & regeneration. */
    if (m->sprinting) {
        m->stamina -= OSK_HORSE_SPRINT_DRAIN * dt;
        m->stamina_regen_delay = OSK_HORSE_REGEN_DELAY_S;
        if (m->stamina <= 0.f) {
            m->stamina = 0.f;
            m->stamina_exhausted = 1;
            m->sprinting = 0;
        }
    } else {
        if (m->stamina_regen_delay > 0.f) {
            m->stamina_regen_delay -= dt;
        } else if (m->stamina < m->max_stamina) {
            m->stamina += OSK_HORSE_STAMINA_REGEN * dt;
            if (m->stamina >= m->max_stamina) m->stamina = m->max_stamina;
            if (m->stamina_exhausted && m->stamina >= 15.f) m->stamina_exhausted = 0;
        }
    }

    /* Horse jump. */
    if (want_jump && m->grounded && m->stamina >= OSK_HORSE_JUMP_STAMINA) {
        m->vel[2] = OSK_HORSE_JUMP_VEL;
        m->grounded = 0;
        m->jumped = 1;
        m->stamina -= OSK_HORSE_JUMP_STAMINA;
        m->stamina_regen_delay = OSK_HORSE_REGEN_DELAY_S;
    }

    /* Heading 0 = +Y, clockwise (+X = sin, +Y = cos). */
    const f32 sy = sinf(m->heading), cy = cosf(m->heading);
    const f32 want_vx = sy * target_speed;
    const f32 want_vy = cy * target_speed;
    const f32 accel = m->grounded ? 10.0f : 2.5f;
    const f32 blend = gm_minf(1.0f, accel * dt);
    m->vel[0] += (want_vx - m->vel[0]) * blend;
    m->vel[1] += (want_vy - m->vel[1]) * blend;
    if (!m->grounded) m->vel[2] -= OSK_HORSE_GRAVITY * dt;

    f32 motion[3] = {m->vel[0] * dt, m->vel[1] * dt, m->vel[2] * dt};

    if (world) {
        const OskCapsule cap = {OSK_HORSE_CAPSULE_RADIUS, OSK_HORSE_CAPSULE_HEIGHT};
        const f32 walk_cos = cosf(GM_DEG(OSK_HORSE_MAX_SLOPE_DEG));
        OskSlideResult sr;
        memset(&sr, 0, sizeof sr);
        osk_collision_move_slide(world, &cap, m->pos, motion, HORSE_SKIN, walk_cos, 1, &sr);

        /* Ground probe to snap onto slopes up to 70 deg. */
        OskSweepHit gh;
        const f32 probe_dist = m->grounded ? 28.0f : 4.0f;
        if (m->vel[2] <= 0.f && osk_collision_ground_probe(world, &cap, m->pos, probe_dist, HORSE_SKIN, &gh) &&
            osk_mount_can_climb_slope(gh.normal)) {
            m->pos[2] -= gh.t * probe_dist;
            m->grounded = 1;
            m->vel[2] = 0.f;
            gm_copy(m->ground_normal, gh.normal);
        } else if (sr.hit_ground && osk_mount_can_climb_slope(sr.ground_normal)) {
            m->grounded = 1;
            m->vel[2] = 0.f;
            gm_copy(m->ground_normal, sr.ground_normal);
        } else {
            m->grounded = 0;
        }
    } else {
        /* Synthetic flat plane at z = prev_pos[2] (when grounded) or z = 0 floor. */
        const f32 floor_z = m->grounded ? m->pos[2] : 0.f;
        m->pos[0] += motion[0];
        m->pos[1] += motion[1];
        m->pos[2] += motion[2];
        if (!m->grounded && m->pos[2] <= floor_z && m->vel[2] <= 0.f) {
            m->pos[2] = floor_z;
            m->vel[2] = 0.f;
            m->grounded = 1;
            gm_set(m->ground_normal, 0.f, 0.f, 1.f);
        }
    }

    if (m->owned_horse_ref == m->horse_ref) {
        gm_copy(m->owned_horse_pos, m->pos);
        m->owned_horse_heading = m->heading;
    }

    update_mounted_combat(m, in, dt);
    m->rev++;
}

int osk_mount_combat_swing_window(const OskMountState *m, int *out_side, int *out_power) {
    if (!m || !m->active || !m->swinging || m->swing_hit_done) return 0;
    if (m->swing_t >= m->swing_hit_t - 0.08f && m->swing_t <= m->swing_hit_t + 0.12f) {
        if (out_side) *out_side = (int)m->swing_side;
        if (out_power) *out_power = (int)m->swing_power;
        return 1;
    }
    return 0;
}

void osk_mount_combat_swing_done(OskMountState *m) {
    if (m) m->swing_hit_done = 1;
}

f32 osk_mount_melee_damage_mult(const OskMountState *m) {
    if (!m || !m->active) return 1.0f;
    f32 mult = m->swing_power ? 2.0f : 1.0f;
    if (m->gait == OSK_HORSE_GAIT_GALLOP) mult *= 1.25f;
    else if (m->gait == OSK_HORSE_GAIT_SPRINT) mult *= 1.50f;
    return mult;
}

void osk_mount_save_fill(const OskMountState *m, OskMountSave *out) {
    if (!out) return;
    memset(out, 0, sizeof *out);
    if (!m) return;
    out->version = OSK_MOUNT_SAVE_VERSION;
    out->owned_horse_ref = m->owned_horse_ref;
    gm_copy(out->owned_horse_pos, m->owned_horse_pos);
    out->owned_horse_heading = m->owned_horse_heading;
}

int osk_mount_save_apply(OskMountState *m, const void *chunk, u32 size) {
    if (!m || !chunk || size < sizeof(OskMountSave)) return 0;
    OskMountSave v;
    memcpy(&v, chunk, sizeof v);
    if (v.version < 1u || !finite3(v.owned_horse_pos) || !isfinite(v.owned_horse_heading)) return 0;
    m->owned_horse_ref = v.owned_horse_ref;
    gm_copy(m->owned_horse_pos, v.owned_horse_pos);
    m->owned_horse_heading = wrap_pi(v.owned_horse_heading);
    m->rev++;
    return 1;
}

/* ============================================================================
 * 2. FURNITURE SITTING
 * ============================================================================ */

void osk_sit_init(OskSitState *s) {
    if (!s) return;
    memset(s, 0, sizeof *s);
}

int osk_sit_enter(OskSitState *s, u32 furn_ref, const f32 seat_pos[3], f32 seat_yaw, OskFurnKind kind) {
    if (!s || !furn_ref || !seat_pos || !finite3(seat_pos) || !isfinite(seat_yaw)) return 0;
    if (kind <= OSK_SIT_FURN_NONE || kind > OSK_SIT_FURN_BED) return 0;
    memset(s, 0, sizeof *s);
    s->active = 1;
    s->kind = (u8)kind;
    s->furn_ref = furn_ref;
    gm_copy(s->seat_pos, seat_pos);
    s->seat_yaw = wrap_pi(seat_yaw);
    /* Default stand-up point: 48 units in front of seat along seat_yaw (0 = +Y cw). */
    s->entry_pos[0] = seat_pos[0] + sinf(s->seat_yaw) * 48.0f;
    s->entry_pos[1] = seat_pos[1] + cosf(s->seat_yaw) * 48.0f;
    s->entry_pos[2] = seat_pos[2];
    s->rev++;
    return 1;
}

void osk_sit_set_entry_pos(OskSitState *s, const f32 player_pos[3]) {
    if (!s || !s->active || !player_pos || !finite3(player_pos)) return;
    gm_copy(s->entry_pos, player_pos);
    s->has_entry_pos = 1;
    s->rev++;
}

int osk_sit_exit(OskSitState *s, f32 out_stand_pos[3]) {
    if (!s || !s->active) return 0;
    if (out_stand_pos) gm_copy(out_stand_pos, s->entry_pos);
    s->active = 0;
    s->settled = 0;
    s->kind = OSK_SIT_FURN_NONE;
    s->furn_ref = 0u;
    s->rev++;
    return 1;
}

int osk_sit_update(OskSitState *s, f32 look_dyaw, f32 look_dpitch, f32 move_mag, int jump_or_cancel, f32 dt,
                   f32 out_player_pos[3]) {
    if (!s || !s->active) return 0;
    if (dt > 0.f && isfinite(dt)) {
        s->enter_t += dt;
        if (s->enter_t >= 0.35f) s->settled = 1;
    }

    /* Exit immediately on jump/cancel, or on sustained move stick once seated. */
    if (jump_or_cancel || (s->settled && isfinite(move_mag) && move_mag > 0.35f)) {
        osk_sit_exit(s, out_player_pos);
        return 0;
    }

    /* Free-look camera unlocked while feet stay locked to seat_pos. */
    const f32 yaw_limit = (s->kind == OSK_SIT_FURN_BED) ? GM_DEG(75.0f) : GM_DEG(110.0f);
    const f32 pitch_limit = GM_DEG(70.0f);
    if (isfinite(look_dyaw)) s->look_yaw_offset = gm_clampf(s->look_yaw_offset + look_dyaw, -yaw_limit, yaw_limit);
    if (isfinite(look_dpitch)) s->look_pitch = gm_clampf(s->look_pitch + look_dpitch, -pitch_limit, pitch_limit);

    if (out_player_pos) gm_copy(out_player_pos, s->seat_pos);
    s->rev++;
    return 1;
}

/* ============================================================================
 * 3. HOLD-ACTIVATE OBJECT GRAB / CARRY & TELEKINESIS
 * ============================================================================ */

void osk_grab_init(OskGrabState *g) {
    if (!g) return;
    memset(g, 0, sizeof *g);
}

static int grab_start_common(OskGrabState *g, OskGrabMode mode, u32 ref_id, const f32 pos[3], f32 mass,
                             f32 hold_dist, f32 max_mass, f32 break_dist, f32 max_speed, f32 base_omega) {
    if (!g || !ref_id || !pos || !finite3(pos) || !isfinite(mass) || mass <= 0.f || mass > max_mass) return 0;
    memset(g, 0, sizeof *g);
    g->active = 1;
    g->mode = (u8)mode;
    g->ref_id = ref_id;
    g->mass = mass;
    g->hold_dist = hold_dist;
    g->break_dist = break_dist;
    g->max_speed = max_speed;
    /* Heavier items feel slightly weightier while staying critically damped (zeta = 1.0). */
    g->spring_omega = base_omega / sqrtf(1.0f + mass * 0.06f);
    gm_copy(g->obj_pos, pos);
    gm_copy(g->target_pos, pos);
    gm_set(g->obj_vel, 0.f, 0.f, 0.f);
    gm_set(g->last_fwd, 0.f, 1.f, 0.f);
    g->rev++;
    return 1;
}

int osk_grab_start(OskGrabState *g, u32 ref_id, const f32 pos[3], f32 mass) {
    return grab_start_common(g, OSK_GRAB_MODE_HAND, ref_id, pos, mass, OSK_GRAB_HAND_HOLD_DIST,
                             OSK_GRAB_HAND_MAX_MASS, OSK_GRAB_HAND_BREAK_DIST, OSK_GRAB_HAND_MAX_SPEED, 14.0f);
}

int osk_grab_start_telekinesis(OskGrabState *g, u32 ref_id, const f32 pos[3], f32 mass, f32 hold_dist) {
    const f32 dist = (isfinite(hold_dist) && hold_dist > 40.f) ? hold_dist : OSK_GRAB_TK_HOLD_DIST;
    return grab_start_common(g, OSK_GRAB_MODE_TELEKINESIS, ref_id, pos, mass, dist,
                             OSK_GRAB_TK_MAX_MASS, OSK_GRAB_TK_BREAK_DIST, OSK_GRAB_TK_MAX_SPEED, 16.0f);
}

void osk_grab_sync_body(OskGrabState *g, const f32 pos[3], const f32 vel[3]) {
    if (!g || !g->active) return;
    if (pos && finite3(pos)) gm_copy(g->obj_pos, pos);
    if (vel && finite3(vel)) gm_copy(g->obj_vel, vel);
}

int osk_grab_update(OskGrabState *g, const f32 eye[3], const f32 fwd[3], f32 dt, f32 out_vel[3]) {
    if (!g || !g->active || !eye || !fwd || !finite3(eye) || !finite3(fwd) || !(dt > 0.f) || !isfinite(dt)) {
        if (out_vel) gm_set(out_vel, 0.f, 0.f, 0.f);
        return 0;
    }

    f32 dir[3];
    if (gm_normalize(dir, fwd) < 1e-6f) gm_copy(dir, g->last_fwd);
    else gm_copy(g->last_fwd, dir);

    gm_madd(g->target_pos, eye, dir, g->hold_dist);

    f32 x0[3];
    gm_sub(x0, g->obj_pos, g->target_pos);
    const f32 dist = gm_len(x0);
    if (dist > g->break_dist) {
        osk_grab_release(g, 0.f, out_vel);
        return 0;
    }

    /* Exact analytical critically-damped spring-damper (x'' + 2*w*x' + w^2*x = 0):
     *   B = v0 + w * x0
     *   x(dt) = (x0 + B * dt) * exp(-w * dt)
     *   v(dt) = (v0 - w * B * dt) * exp(-w * dt)
     * Unconditionally stable for any dt > 0 with zero oscillation or blowup. */
    const f32 w = g->spring_omega;
    const f32 e = expf(-w * dt);
    f32 new_pos[3], new_vel[3];
    for (int i = 0; i < 3; i++) {
        const f32 b = g->obj_vel[i] + w * x0[i];
        const f32 xi = (x0[i] + b * dt) * e;
        const f32 vi = (g->obj_vel[i] - w * b * dt) * e;
        new_pos[i] = g->target_pos[i] + xi;
        new_vel[i] = vi;
    }

    /* Clamp speed to max_speed so long Telekinesis pulls never tunnel through walls. */
    const f32 spd = gm_len(new_vel);
    if (spd > g->max_speed && spd > 1e-6f) {
        const f32 s = g->max_speed / spd;
        gm_scale(new_vel, new_vel, s);
        gm_madd(new_pos, g->obj_pos, new_vel, dt);
    }

    gm_copy(g->obj_pos, new_pos);
    gm_copy(g->obj_vel, new_vel);
    if (out_vel) gm_copy(out_vel, new_vel);
    g->rev++;
    return 1;
}

u32 osk_grab_release(OskGrabState *g, f32 throw_speed, f32 out_vel[3]) {
    if (!g || !g->active) {
        if (out_vel) gm_set(out_vel, 0.f, 0.f, 0.f);
        return 0u;
    }
    const u32 ref = g->ref_id;
    f32 rel_vel[3];
    if (isfinite(throw_speed) && throw_speed > 0.f) {
        gm_scale(rel_vel, g->last_fwd, throw_speed);
    } else {
        gm_copy(rel_vel, g->obj_vel);
    }
    if (out_vel) gm_copy(out_vel, rel_vel);
    g->active = 0;
    g->mode = OSK_GRAB_MODE_NONE;
    g->ref_id = 0u;
    gm_set(g->obj_vel, 0.f, 0.f, 0.f);
    g->rev++;
    return ref;
}
