/* Horse Riding, Mounted Combat, Furniture Sitting & Object Grab/Carry / Telekinesis (Skyrim LE). */
#include "game/mount.h"

#include <math.h>
#include <string.h>

#include "game/game_math.h"

#define HORSE_SKIN 0.5f
#define MOUNT_RESUME_DIST 256.f /* the rider of a saved game is in the saddle, not further from the horse */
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
    m->resume_ref = 0;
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
    if (m) m->resume_ref = 0;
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

    /* Horse swimming check (1 quick water height lookup when world != NULL; 0 cost on dry land). */
    f32 water_z = 0.f;
    const int in_water = world && osk_collision_water_height(world, m->pos[0], m->pos[1], &water_z) &&
                         (water_z - m->pos[2]) >= OSK_HORSE_SWIM_DEPTH;
    m->swimming = (u8)(in_water ? 1 : 0);
    if (m->swimming) {
        m->sprinting = 0;
        if (target_speed > OSK_HORSE_SPEED_SWIM) target_speed = OSK_HORSE_SPEED_SWIM;
        else if (target_speed < -OSK_HORSE_SPEED_BACK * 0.75f) target_speed = -OSK_HORSE_SPEED_BACK * 0.75f;
    }

    /* Horse jump (disabled while swimming). */
    if (want_jump && m->grounded && !m->swimming && m->stamina >= OSK_HORSE_JUMP_STAMINA) {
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
    const f32 accel = m->swimming ? 5.0f : (m->grounded ? 10.0f : 2.5f);
    const f32 blend = gm_minf(1.0f, accel * dt);
    m->vel[0] += (want_vx - m->vel[0]) * blend;
    m->vel[1] += (want_vy - m->vel[1]) * blend;
    if (m->swimming) {
        /* Float smoothly at swimming depth (surface - OSK_HORSE_SWIM_DEPTH) */
        const f32 swim_z = water_z - OSK_HORSE_SWIM_DEPTH;
        m->vel[2] = (swim_z - m->pos[2]) * 6.0f;
        m->grounded = 0;
    } else if (!m->grounded) {
        m->vel[2] -= OSK_HORSE_GRAVITY * dt;
    }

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
    out->ridden_ref = m->active ? m->horse_ref : m->resume_ref;
    if (out->ridden_ref) {
        gm_copy(out->ridden_pos, m->pos);
        out->ridden_heading = m->heading;
        out->stamina = m->stamina;
        out->max_stamina = m->max_stamina;
        out->stamina_exhausted = m->stamina_exhausted;
    }
}

int osk_mount_save_apply(OskMountState *m, const void *chunk, u32 size) {
    if (!m || !chunk || size < OSK_MOUNT_SAVE_V1) return 0;
    OskMountSave v;
    u32 ver;
    memcpy(&ver, chunk, sizeof ver);
    if (ver >= 2u && size < sizeof v) return 0;
    memset(&v, 0, sizeof v);
    memcpy(&v, chunk, ver >= 2u ? sizeof v : OSK_MOUNT_SAVE_V1);
    if (v.ridden_ref && (!finite3(v.ridden_pos) || !isfinite(v.ridden_heading) || !isfinite(v.max_stamina) || v.max_stamina <= 0.f ||
                         !(v.stamina >= 0.f && v.stamina <= v.max_stamina)))
        return 0;
    if (v.version < 1u || !finite3(v.owned_horse_pos) || !isfinite(v.owned_horse_heading)) return 0;
    m->owned_horse_ref = v.owned_horse_ref;
    gm_copy(m->owned_horse_pos, v.owned_horse_pos);
    m->owned_horse_heading = wrap_pi(v.owned_horse_heading);
    m->active = 0;
    m->resume_ref = v.ridden_ref;
    if (v.ridden_ref) {
        m->horse_ref = v.ridden_ref; /* osk_mount_enter keeps the stamina of the same horse */
        gm_copy(m->pos, v.ridden_pos);
        m->heading = wrap_pi(v.ridden_heading);
        m->stamina = v.stamina;
        m->max_stamina = v.max_stamina;
        m->stamina_exhausted = (u8)(v.stamina_exhausted != 0);
    }
    m->rev++;
    return 1;
}

int osk_mount_resume(OskMountState *m, const f32 player_pos[3]) {
    const u32 ref = osk_mount_pending(m);
    if (!ref || !player_pos) return 0;
    m->resume_ref = 0;
    const f32 dx = player_pos[0] - m->pos[0], dy = player_pos[1] - m->pos[1], dz = player_pos[2] - m->pos[2];
    if (!(dx * dx + dy * dy + dz * dz < MOUNT_RESUME_DIST * MOUNT_RESUME_DIST)) return 0; /* walked off since */
    const f32 pos[3] = {m->pos[0], m->pos[1], m->pos[2]};
    return osk_mount_enter(m, ref, pos, m->heading);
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

int osk_mount_can_dismount(const OskMountState *m) {
    if (!m || !m->active) return 0;
    /* Skyrim LE: cannot dismount while swimming or falling mid-air */
    if (m->swimming || !m->grounded) return 0;
    return 1;
}

int osk_mount_exit_safe(OskMountState *m, const OskCollisionWorld *world, f32 out_dismount_pos[3]) {
    if (!osk_mount_can_dismount(m)) return 0;
    const f32 ch = cosf(m->heading), sh = sinf(m->heading);
    /* Try left side first (Skyrim default), then right side if wall blocks left. */
    f32 chosen[3] = {
        m->pos[0] - ch * OSK_HORSE_DISMOUNT_OFFSET,
        m->pos[1] + sh * OSK_HORSE_DISMOUNT_OFFSET,
        m->pos[2]
    };
    if (world) {
        OskRayHit hit;
        const f32 origin[3] = {m->pos[0], m->pos[1], m->pos[2] + 56.f};
        const f32 left_dir[3] = {-ch, sh, 0.f};
        if (osk_collision_raycast(world, origin, left_dir, OSK_HORSE_DISMOUNT_OFFSET + 20.f, &hit)) {
            const f32 right_dir[3] = {ch, -sh, 0.f};
            if (!osk_collision_raycast(world, origin, right_dir, OSK_HORSE_DISMOUNT_OFFSET + 20.f, &hit)) {
                chosen[0] = m->pos[0] + ch * OSK_HORSE_DISMOUNT_OFFSET;
                chosen[1] = m->pos[1] - sh * OSK_HORSE_DISMOUNT_OFFSET;
            } else {
                chosen[0] = m->pos[0];
                chosen[1] = m->pos[1];
            }
        }
    }
    osk_mount_exit(m, NULL);
    if (out_dismount_pos) gm_copy(out_dismount_pos, chosen);
    return 1;
}

int osk_mount_trample_check(const OskMountState *m, const f32 victim_pos[3], f32 victim_radius,
                            f32 *out_damage, f32 *out_knockback) {
    if (out_damage) *out_damage = 0.f;
    if (out_knockback) *out_knockback = 0.f;
    if (!m || !m->active || m->swimming || !victim_pos) return 0;
    const f32 spd = sqrtf(m->vel[0] * m->vel[0] + m->vel[1] * m->vel[1]);
    if (spd < OSK_HORSE_TRAMPLE_SPEED) return 0;
    const f32 dx = victim_pos[0] - m->pos[0], dy = victim_pos[1] - m->pos[1], dz = victim_pos[2] - m->pos[2];
    const f32 reach = OSK_HORSE_CAPSULE_RADIUS + (victim_radius > 0.f ? victim_radius : 24.f) + 16.f;
    if (dx * dx + dy * dy > reach * reach || fabsf(dz) > 96.f) return 0;
    const f32 s_mult = spd / OSK_HORSE_SPEED_GALLOP;
    if (out_damage) *out_damage = 18.0f * s_mult;
    if (out_knockback) *out_knockback = 240.0f * s_mult;
    return 1;
}

void osk_mount_horse_ai_update(OskHorseAiState *h, const f32 threat_pos[3], int under_attack, f32 dt) {
    if (!h || !(dt > 0.f) || !isfinite(dt)) return;
    if (under_attack && threat_pos) {
        const f32 dx = h->pos[0] - threat_pos[0], dy = h->pos[1] - threat_pos[1];
        const f32 d = sqrtf(dx * dx + dy * dy);
        if (h->brave) {
            /* Shadowmere / brave combat mount turns toward threat and charges/kicks */
            h->mode = OSK_HORSE_AI_FIGHT;
            h->timer = 6.0f;
            if (d > 110.f) {
                h->heading = atan2f(-dx, -dy);
                const f32 step = OSK_HORSE_SPEED_TROT * dt;
                h->pos[0] -= (dx / d) * step;
                h->pos[1] -= (dy / d) * step;
            }
        } else {
            /* Normal/wild horse flees away from threat */
            h->mode = OSK_HORSE_AI_FLEE;
            h->timer = 8.0f;
            const f32 ux = d > 1.f ? dx / d : sinf(h->heading);
            const f32 uy = d > 1.f ? dy / d : cosf(h->heading);
            h->heading = atan2f(ux, uy);
            const f32 step = OSK_HORSE_SPEED_GALLOP * dt;
            h->pos[0] += ux * step;
            h->pos[1] += uy * step;
        }
        return;
    }
    if (h->timer > 0.f) {
        h->timer -= dt;
        if (h->mode == OSK_HORSE_AI_FLEE && h->timer > 0.f) {
            const f32 step = OSK_HORSE_SPEED_TROT * dt;
            h->pos[0] += sinf(h->heading) * step;
            h->pos[1] += cosf(h->heading) * step;
            return;
        }
    }
    const f32 hx = h->home_pos[0] - h->pos[0], hy = h->home_pos[1] - h->pos[1];
    const f32 hd = sqrtf(hx * hx + hy * hy);
    if (hd > 64.f) {
        h->mode = OSK_HORSE_AI_RETURN;
        h->heading = atan2f(hx, hy);
        const f32 step = gm_minf(hd, OSK_HORSE_SPEED_WALK * dt);
        h->pos[0] += (hx / hd) * step;
        h->pos[1] += (hy / hd) * step;
    } else {
        h->mode = OSK_HORSE_AI_IDLE;
    }
}

int osk_grab_start_at(OskGrabState *g, u32 ref_id, const f32 body_com[3], const f32 grab_point[3], f32 mass) {
    if (!body_com || !grab_point || !finite3(body_com) || !finite3(grab_point)) return 0;
    if (!osk_grab_start(g, ref_id, body_com, mass)) return 0;
    for (int i = 0; i < 3; i++) g->grab_offset[i] = grab_point[i] - body_com[i];
    g->ragdoll_body_idx = -1;
    return 1;
}

int osk_grab_start_ragdoll(OskGrabState *g, u32 actor_ref, int body_idx, const f32 limb_pos[3], f32 mass) {
    const f32 eff_mass = (isfinite(mass) && mass > 0.f) ? gm_clampf(mass, 1.f, OSK_GRAB_HAND_MAX_MASS) : 25.f;
    if (!grab_start_common(g, OSK_GRAB_MODE_HAND, actor_ref, limb_pos, eff_mass, OSK_GRAB_HAND_HOLD_DIST * 0.9f,
                           OSK_GRAB_HAND_MAX_MASS, OSK_GRAB_HAND_BREAK_DIST, OSK_GRAB_HAND_MAX_SPEED * 0.65f, 11.0f))
        return 0;
    g->is_ragdoll = 1;
    g->ragdoll_body_idx = (s8)body_idx;
    return 1;
}

int osk_grab_update_ex(OskGrabState *g, const f32 eye[3], const f32 fwd[3], f32 dt, f32 out_vel[3], f32 out_ang_vel[3]) {
    if (out_ang_vel) gm_set(out_ang_vel, 0.f, 0.f, 0.f);
    if (!g || !g->active) {
        if (out_vel) gm_set(out_vel, 0.f, 0.f, 0.f);
        return 0;
    }
    const f32 prev_vel[3] = {g->obj_vel[0], g->obj_vel[1], g->obj_vel[2]};
    if (!osk_grab_update(g, eye, fwd, dt, out_vel)) return 0;
    /* Off-center grab torque: tau = r x (F_spring + gravity_sag) -> realistic pendulum swing! */
    const f32 r2 = g->grab_offset[0] * g->grab_offset[0] + g->grab_offset[1] * g->grab_offset[1] +
                   g->grab_offset[2] * g->grab_offset[2];
    if (r2 > 1e-3f && dt > 1e-5f) {
        const f32 acc[3] = {
            (g->obj_vel[0] - prev_vel[0]) / dt,
            (g->obj_vel[1] - prev_vel[1]) / dt,
            (g->obj_vel[2] - prev_vel[2]) / dt + 686.7f /* gravity pull on hanging COM */
        };
        const f32 tau[3] = {
            g->grab_offset[1] * acc[2] - g->grab_offset[2] * acc[1],
            g->grab_offset[2] * acc[0] - g->grab_offset[0] * acc[2],
            g->grab_offset[0] * acc[1] - g->grab_offset[1] * acc[0]
        };
        const f32 inv_I = 1.0f / (r2 + 64.0f);
        const f32 damp = expf(-4.0f * dt);
        for (int i = 0; i < 3; i++) {
            g->obj_ang_vel[i] = (g->obj_ang_vel[i] + tau[i] * inv_I * dt) * damp;
            g->obj_ang_vel[i] = gm_clampf(g->obj_ang_vel[i], -12.0f, 12.0f);
        }
    } else {
        for (int i = 0; i < 3; i++) g->obj_ang_vel[i] *= expf(-6.0f * dt);
    }
    if (out_ang_vel) gm_copy(out_ang_vel, g->obj_ang_vel);
    return 1;
}

/* ============================================================================
 * 4. DRAGON RIDING (BEND WILL FLIGHT / ORBIT / TARGET / LAND / FAST-TRAVEL)
 * ============================================================================ */

void osk_dragon_ride_init(OskDragonRideState *d) {
    if (!d) return;
    memset(d, 0, sizeof *d);
}

int osk_dragon_ride_mount(OskDragonRideState *d, u32 dragon_ref, const f32 pos[3], f32 heading) {
    if (!d || !dragon_ref || !pos || !finite3(pos)) return 0;
    memset(d, 0, sizeof *d);
    d->active = 1;
    d->phase = OSK_DRIDE_MOUNTING;
    d->dragon_ref = dragon_ref;
    gm_copy(d->pos, pos);
    gm_copy(d->orbit_center, pos);
    d->heading = wrap_pi(isfinite(heading) ? heading : 0.f);
    d->orbit_angle = d->heading;
    d->rev++;
    return 1;
}

void osk_dragon_ride_lock_target(OskDragonRideState *d, u32 target_ref, const f32 target_pos[3]) {
    if (!d || !d->active) return;
    d->target_ref = target_ref;
    if (target_pos && finite3(target_pos)) {
        gm_copy(d->target_pos, target_pos);
        gm_copy(d->orbit_center, target_pos);
    }
    d->rev++;
}

int osk_dragon_ride_command_attack(OskDragonRideState *d) {
    if (!d || !d->active || !d->target_ref) return 0;
    if (d->phase == OSK_DRIDE_ORBIT || d->phase == OSK_DRIDE_ATTACK_TARGET) {
        d->phase = OSK_DRIDE_ATTACK_TARGET;
        d->attack_ordered = 1;
        d->phase_t = 0.f;
        d->rev++;
        return 1;
    }
    return 0;
}

int osk_dragon_ride_request_land(OskDragonRideState *d, const f32 land_pos[3], f32 nav_area) {
    if (!d || !d->active || !land_pos || !finite3(land_pos)) return 0;
    if (nav_area < OSK_DRIDE_LAND_NAVMESH_MIN) return 0; /* fDragonLandingForPlayerNavMeshSize = 250 */
    const f32 dx = land_pos[0] - d->pos[0], dy = land_pos[1] - d->pos[1];
    if (dx * dx + dy * dy > OSK_DRIDE_LAND_SEARCH_DIST * OSK_DRIDE_LAND_SEARCH_DIST) return 0; /* 3000 u */
    gm_copy(d->land_pos, land_pos);
    d->land_requested = 1;
    d->land_req_timer = OSK_DRIDE_LAND_REQ_TIMER; /* fFlyingMountLandingRequestTimer = 3.0 s */
    d->phase = OSK_DRIDE_LANDING;
    d->phase_t = 0.f;
    d->rev++;
    return 1;
}

int osk_dragon_ride_fast_travel(OskDragonRideState *d, const f32 dest_pos[3], f32 dest_heading) {
    if (!d || !d->active || !dest_pos || !finite3(dest_pos)) return 0;
    d->phase = OSK_DRIDE_FAST_TRAVEL;
    gm_copy(d->orbit_center, dest_pos);
    d->pos[0] = dest_pos[0];
    d->pos[1] = dest_pos[1];
    d->pos[2] = dest_pos[2] + OSK_DRIDE_ORBIT_ALT;
    d->heading = wrap_pi(isfinite(dest_heading) ? dest_heading : 0.f);
    d->orbit_angle = d->heading;
    d->phase = OSK_DRIDE_ORBIT;
    d->phase_t = 0.f;
    d->rev++;
    return 1;
}

void osk_dragon_ride_update(OskDragonRideState *d, f32 dt, f32 out_rider_pos[3]) {
    if (!d || !d->active || !(dt > 0.f) || !isfinite(dt)) return;
    if (dt > 0.1f) dt = 0.1f;
    d->phase_t += dt;
    switch ((OskDragonRidePhase)d->phase) {
    case OSK_DRIDE_MOUNTING:
        if (d->phase_t >= 1.0f) {
            d->phase = OSK_DRIDE_TAKEOFF;
            d->phase_t = 0.f;
        }
        break;
    case OSK_DRIDE_TAKEOFF: {
        const f32 target_z = d->orbit_center[2] + OSK_DRIDE_ORBIT_ALT;
        d->pos[2] += 450.f * dt;
        d->pos[0] += sinf(d->heading) * 320.f * dt;
        d->pos[1] += cosf(d->heading) * 320.f * dt;
        if (d->pos[2] >= target_z) {
            d->pos[2] = target_z;
            d->phase = OSK_DRIDE_ORBIT;
            d->phase_t = 0.f;
        }
        break;
    }
    case OSK_DRIDE_ORBIT: {
        d->orbit_angle = wrap_pi(d->orbit_angle + 0.45f * dt);
        d->pos[0] = d->orbit_center[0] + sinf(d->orbit_angle) * OSK_DRIDE_ORBIT_RADIUS;
        d->pos[1] = d->orbit_center[1] + cosf(d->orbit_angle) * OSK_DRIDE_ORBIT_RADIUS;
        d->pos[2] = d->orbit_center[2] + OSK_DRIDE_ORBIT_ALT;
        d->heading = wrap_pi(d->orbit_angle + 1.5707963f);
        break;
    }
    case OSK_DRIDE_ATTACK_TARGET: {
        /* Dive/strafe pass toward locked target, then return to orbit */
        const f32 dx = d->target_pos[0] - d->pos[0], dy = d->target_pos[1] - d->pos[1];
        const f32 dz = (d->target_pos[2] + 320.f) - d->pos[2];
        const f32 dist = sqrtf(dx * dx + dy * dy + dz * dz);
        if (dist > 280.f && d->phase_t < 4.5f) {
            const f32 spd = 650.f * dt;
            d->pos[0] += (dx / dist) * spd;
            d->pos[1] += (dy / dist) * spd;
            d->pos[2] += (dz / dist) * spd;
            d->heading = atan2f(dx, dy);
        } else {
            d->attack_ordered = 0;
            d->phase = OSK_DRIDE_ORBIT;
            d->phase_t = 0.f;
        }
        break;
    }
    case OSK_DRIDE_LANDING: {
        if (d->land_req_timer > 0.f) {
            d->land_req_timer -= dt;
            if (d->land_req_timer < 0.f) d->land_req_timer = 0.f;
        }
        const f32 dx = d->land_pos[0] - d->pos[0], dy = d->land_pos[1] - d->pos[1], dz = d->land_pos[2] - d->pos[2];
        const f32 dist = sqrtf(dx * dx + dy * dy + dz * dz);
        if (dist > 32.f) {
            const f32 step = gm_minf(dist, 550.f * dt);
            d->pos[0] += (dx / dist) * step;
            d->pos[1] += (dy / dist) * step;
            d->pos[2] += (dz / dist) * step;
            if (dx * dx + dy * dy > 16.f) d->heading = atan2f(dx, dy);
        } else {
            gm_copy(d->pos, d->land_pos);
            d->land_requested = 0;
        }
        break;
    }
    default:
        break;
    }
    if (out_rider_pos) {
        out_rider_pos[0] = d->pos[0];
        out_rider_pos[1] = d->pos[1];
        out_rider_pos[2] = d->pos[2] + 128.f; /* neck saddle height */
    }
    d->rev++;
}

int osk_dragon_ride_dismount(OskDragonRideState *d, f32 out_pos[3]) {
    if (!d || !d->active) return 0;
    /* Allow dismount once landed (or during mounting) */
    if (d->phase != OSK_DRIDE_LANDING && d->phase != OSK_DRIDE_MOUNTING) return 0;
    if (d->phase == OSK_DRIDE_LANDING && d->land_requested) return 0;
    if (out_pos) {
        out_pos[0] = d->pos[0] - cosf(d->heading) * 96.f;
        out_pos[1] = d->pos[1] + sinf(d->heading) * 96.f;
        out_pos[2] = d->pos[2];
    }
    d->active = 0;
    d->phase = OSK_DRIDE_NONE;
    d->dragon_ref = 0u;
    d->rev++;
    return 1;
}
