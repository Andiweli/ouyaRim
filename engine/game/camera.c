#include "game/camera.h"

#include <string.h>

#include "game/game_math.h"

void osk_camera_init(OskCamera *c, const OskGameSettings *s, f32 yaw) {
    memset(c, 0, sizeof(*c));
    c->settings = s;
    c->yaw = yaw;
    c->zoom = c->distance = s->third_dist_default;
}

void osk_camera_basis(const OskCamera *c, f32 forward[3], f32 right[3], f32 up[3]) {
    f32 sy = sinf(c->yaw), cy = cosf(c->yaw), sp = sinf(c->pitch), cp = cosf(c->pitch);
    f32 f[3] = { sy * cp, cy * cp, sp };
    f32 r[3] = { cy, -sy, 0 }, u[3];
    gm_cross(u, r, f);
    if (c->roll != 0.f) {
        const f32 cr = cosf(c->roll), sr = sinf(c->roll);
        for (int k = 0; k < 3; k++) {
            const f32 x = r[k], z = u[k];
            r[k] = x * cr - z * sr;
            u[k] = z * cr + x * sr;
        }
    }
    if (forward) gm_copy(forward, f);
    if (right) gm_copy(right, r);
    if (up) gm_copy(up, u);
}

static f32 look_curve(const OskGameSettings *s, f32 v) {
    f32 a = fabsf(v);
    if (!(a > s->stick_deadzone)) return 0;
    a = gm_minf((a - s->stick_deadzone) / (1.0f - s->stick_deadzone), 1.0f);
    a = powf(a, s->look_response);
    return v < 0 ? -a : a;
}

void osk_camera_look(OskCamera *c, const OskInput *in, f32 dt) {
    const OskGameSettings *s = c->settings;
    if (!in) return;
    f32 x = look_curve(s, in->rx);
    f32 y = look_curve(s, s->stick_y_down_positive ? -in->ry : in->ry);
    if (s->invert_y) y = -y;
    c->yaw += x * s->look_speed_x * dt;
    c->yaw -= floorf((c->yaw + GM_PI) / (2 * GM_PI)) * (2 * GM_PI);
    c->pitch = gm_clampf(c->pitch + y * s->look_speed_y * dt, -s->pitch_limit, s->pitch_limit);

    if (c->mode == OSK_CAMERA_FREE) return;
    if (in->pressed & s->btn_view) {
        c->mode = c->mode == OSK_CAMERA_FIRST ? OSK_CAMERA_THIRD : OSK_CAMERA_FIRST;
        c->distance = 0; /* ease out from the head */
    }
    if (c->mode == OSK_CAMERA_THIRD) {
        if (in->buttons & s->btn_zoom_in) c->zoom -= s->zoom_speed * dt;
        if (in->buttons & s->btn_zoom_out) c->zoom += s->zoom_speed * dt;
        c->zoom = gm_clampf(c->zoom, s->third_dist_min, s->third_dist_max);
    }
}

/* Fraction of `motion` a camera-sized sphere centred on `from` can travel. */
static f32 sphere_cast(const OskCollisionWorld *w, f32 radius, const f32 from[3], const f32 motion[3]) {
    if (!w) return 1.0f;
    OskCapsule cap = { radius, 2 * radius };
    f32 feet[3] = { from[0], from[1], from[2] - radius };
    OskSweepHit h;
    return osk_collision_sweep_capsule(w, &cap, feet, motion, 0.5f, &h) ? h.t : 1.0f;
}

void osk_camera_update(OskCamera *c, const OskPlayer *player, const OskCollisionWorld *w, f32 dt) {
    const OskGameSettings *s = c->settings;
    if (c->mode == OSK_CAMERA_FREE) return;

    f32 feet[3];
    osk_player_render_pos(player, feet);
    /* smooth the vertical jumps of stair steps; follow directly when airborne or teleported */
    if (!c->has_smooth || !player->grounded || fabsf(feet[2] - c->smooth_z) > 2 * s->step_height) {
        c->smooth_z = feet[2];
        c->has_smooth = 1;
    } else {
        c->smooth_z += (feet[2] - c->smooth_z) * (1.0f - expf(-s->step_smooth_rate * dt));
    }
    f32 pivot[3] = { feet[0], feet[1], c->smooth_z + osk_player_eye_height(player) };

    if (c->mode == OSK_CAMERA_FIRST) {
        gm_copy(c->pos, pivot);
        return;
    }

    f32 fwd[3], right[3], up[3];
    osk_camera_basis(c, fwd, right, up);
    f32 off[3];
    gm_scale(off, right, s->shoulder_x);
    off[2] += s->shoulder_z;
    f32 shoulder[3];
    gm_madd(shoulder, pivot, off, sphere_cast(w, s->camera_radius, pivot, off));

    f32 back[3];
    gm_scale(back, fwd, -c->zoom);
    f32 allowed = c->zoom * sphere_cast(w, s->camera_radius, shoulder, back);
    if (allowed < c->distance) c->distance = allowed; /* pull in at once, never show through walls */
    else c->distance += (allowed - c->distance) * (1.0f - expf(-s->camera_ease_out * dt));
    gm_madd(c->pos, shoulder, fwd, -c->distance);
}

void osk_camera_free_move(OskCamera *c, const OskInput *in, f32 dt) {
    const OskGameSettings *s = c->settings;
    if (c->mode != OSK_CAMERA_FREE || !in) return;
    f32 x = look_curve(s, in->lx);
    f32 y = look_curve(s, s->stick_y_down_positive ? -in->ly : in->ly);
    f32 z = ((in->buttons & s->btn_free_up) ? 1.0f : 0) - ((in->buttons & s->btn_free_down) ? 1.0f : 0);
    f32 step = s->free_speed * ((in->buttons & s->btn_free_fast) ? s->free_fast_mult : 1.0f) * dt;
    f32 fwd[3], right[3];
    osk_camera_basis(c, fwd, right, NULL);
    gm_madd(c->pos, c->pos, fwd, y * step);
    gm_madd(c->pos, c->pos, right, x * step);
    c->pos[2] += z * step;
}

void osk_camera_frame_view(const OskCamera *c, OskFrameView *v) {
    const OskGameSettings *s = c->settings;
    f32 f[3], r[3], u[3];
    osk_camera_basis(c, f, r, u);

    const f32 view[16] = {
        r[0],  r[1],  r[2],  -gm_dot(r, c->pos),
        u[0],  u[1],  u[2],  -gm_dot(u, c->pos),
        -f[0], -f[1], -f[2], gm_dot(f, c->pos),
        0,     0,     0,     1,
    };
    /* the FOV setting is horizontal at 4:3; wider screens keep the vertical FOV (Hor+) */
    f32 tan_y = tanf(s->fov_4_3 * 0.5f) * 0.75f;
    f32 tan_x = tan_y * s->aspect;
    f32 n = s->z_near, far = s->z_far;
    f32 a, b;
    if (c->depth_zero_to_one) {
        a = far / (n - far);
        b = n * far / (n - far);
    } else {
        a = (far + n) / (n - far);
        b = 2 * far * n / (n - far);
    }
    const f32 proj[16] = {
        1.0f / tan_x, 0,            0,  0,
        0,            1.0f / tan_y, 0,  0,
        0,            0,            a,  b,
        0,            0,            -1, 0,
    };
    memcpy(v->view, view, sizeof(view));
    memcpy(v->proj, proj, sizeof(proj));
    gm_mat4_mul(v->view_proj, proj, view);
    gm_copy(v->cam_pos, c->pos);
    v->fov_y = 2.0f * atanf(tan_y);
    v->z_near = n;
    v->z_far = far;
}

int osk_camera_activate_ray(const OskCamera *c, const OskPlayer *p, const OskCollisionWorld *w, OskRayHit *hit) {
    f32 fwd[3], eye[3];
    osk_camera_basis(c, fwd, NULL, NULL);
    f32 reach = c->settings->activate_length;
    gm_copy(eye, p->pos);
    eye[2] += osk_player_eye_height(p);
    if (c->mode == OSK_CAMERA_THIRD) {
        /* aim along the crosshair: start where the view ray passes the player's head */
        f32 rel[3];
        gm_sub(rel, eye, c->pos);
        f32 along = gm_maxf(0, gm_dot(rel, fwd));
        gm_madd(eye, c->pos, fwd, along);
    }
    return osk_collision_raycast(w, eye, fwd, reach, hit);
}
