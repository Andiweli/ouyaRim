#include "game_test.h"

/* NDC of a world point; returns clip w. */
static f32 project(const OskFrameView *v, f32 x, f32 y, f32 z, f32 ndc[3]) {
    f32 c[4];
    for (int i = 0; i < 4; i++)
        c[i] = v->view_proj[i * 4] * x + v->view_proj[i * 4 + 1] * y + v->view_proj[i * 4 + 2] * z +
               v->view_proj[i * 4 + 3];
    for (int i = 0; i < 3; i++) ndc[i] = c[i] / c[3];
    return c[3];
}

int main(void) {
    OskGameSettings s;
    osk_game_settings_defaults(&s);
    OskCamera c;
    osk_camera_init(&c, &s, 0);
    c.pos[0] = 100;
    c.pos[1] = 200;
    c.pos[2] = 300;
    OskFrameView v;
    memset(&v, 0, sizeof(v));
    v.fog_near = 123;
    osk_camera_frame_view(&c, &v);
    CHECK(v.fog_near == 123); /* lighting/fog untouched */

    f32 n[3];
    CHECK_NEAR(project(&v, 100, 1200, 300, n), 1000, 0.01); /* clip w = view distance */
    CHECK_NEAR(n[0], 0, 1e-5);
    CHECK_NEAR(n[1], 0, 1e-5);
    project(&v, 100, 200 + s.z_near, 300, n);
    CHECK_NEAR(n[2], -1, 1e-4);
    project(&v, 100, 200 + s.z_far, 300, n);
    CHECK_NEAR(n[2], 1, 1e-4);

    /* frustum edges: 65 degrees horizontal at 4:3, widened to 960x544 */
    f32 ty = tanf(65.0f * 3.14159265f / 360.0f) * 0.75f, tx = ty * 960.0f / 544.0f;
    project(&v, 100 + 1000 * tx, 1200, 300, n);
    CHECK_NEAR(n[0], 1, 1e-4);
    project(&v, 100, 1200, 300 + 1000 * ty, n);
    CHECK_NEAR(n[1], 1, 1e-4);
    CHECK_NEAR(v.fov_y, 2 * atan(ty), 1e-5);

    /* yaw +90: +X is ahead, -Y is to the right; pitch up raises the view */
    c.yaw = 1.57079633f;
    osk_camera_frame_view(&c, &v);
    project(&v, 600, 200, 300, n);
    CHECK_NEAR(n[0], 0, 1e-5);
    project(&v, 600, 150, 300, n);
    CHECK(n[0] > 0);
    c.pitch = 0.5f;
    osk_camera_frame_view(&c, &v);
    CHECK_NEAR(project(&v, 100 + 500 * cosf(0.5f), 200, 300 + 500 * sinf(0.5f), n), 500, 0.01);
    CHECK_NEAR(n[1], 0, 1e-4);

    c.depth_zero_to_one = 1;
    c.pitch = 0;
    c.yaw = 0;
    osk_camera_frame_view(&c, &v);
    project(&v, 100, 200 + s.z_near, 300, n);
    CHECK_NEAR(n[2], 0, 1e-4);

    /* first person sits at the eye; third person behind and over the right shoulder */
    OskCollisionWorld *w = test_world();
    test_floor(w, -3000, -3000, 3000, 3000, 0);
    const f32 start[3] = { 0, 0, 0.5f };
    OskPlayer p;
    osk_player_init(&p, &s, start, 0);
    test_run(&p, NULL, 10, 1.0f / 60, w);
    osk_camera_init(&c, &s, 0);
    osk_camera_update(&c, &p, w, 1.0f / 30);
    CHECK_NEAR(c.pos[2], p.pos[2] + s.eye_height, 0.1);

    c.mode = OSK_CAMERA_THIRD;
    for (int i = 0; i < 120; i++) osk_camera_update(&c, &p, w, 1.0f / 30);
    CHECK_NEAR(c.pos[0], s.shoulder_x, 0.1);
    CHECK_NEAR(c.pos[1], -s.third_dist_default, 0.1);
    CHECK_NEAR(c.pos[2], p.pos[2] + s.eye_height + s.shoulder_z, 0.1);

    /* a wall behind pulls the camera in immediately; it eases back out */
    u32 wall = test_wall_y(w, -100, -500, 500, 0, 500);
    osk_camera_update(&c, &p, w, 1.0f / 30);
    CHECK(c.pos[1] > -100 + s.camera_radius - 1 && c.pos[1] < -70);
    osk_collision_remove_instance(w, wall);
    osk_camera_update(&c, &p, w, 1.0f / 30);
    CHECK(c.pos[1] > -120);
    for (int i = 0; i < 150; i++) osk_camera_update(&c, &p, w, 1.0f / 30);
    CHECK_NEAR(c.pos[1], -s.third_dist_default, 1);

    /* right stick: up raises the pitch (SceCtrl: negative ry), inversion flips it, pitch clamps */
    OskInput in;
    memset(&in, 0, sizeof(in));
    in.ry = -1;
    in.rx = 1;
    osk_camera_init(&c, &s, 0);
    osk_camera_look(&c, &in, 0.1f);
    CHECK_NEAR(c.pitch, s.look_speed_y * 0.1f, 1e-4);
    CHECK_NEAR(c.yaw, s.look_speed_x * 0.1f, 1e-4);
    for (int i = 0; i < 100; i++) osk_camera_look(&c, &in, 0.1f);
    CHECK_NEAR(c.pitch, s.pitch_limit, 1e-5);
    CHECK(c.yaw >= -3.1416f && c.yaw <= 3.1416f);
    s.invert_y = 1;
    c.pitch = 0;
    osk_camera_look(&c, &in, 0.1f);
    CHECK(c.pitch < 0);
    s.invert_y = 0;
    in.rx = in.ry = 0.1f; /* inside the deadzone */
    f32 yaw = c.yaw, pitch = c.pitch;
    osk_camera_look(&c, &in, 0.1f);
    CHECK(c.yaw == yaw && c.pitch == pitch);

    /* free camera flies along the view direction */
    osk_camera_init(&c, &s, 0);
    c.mode = OSK_CAMERA_FREE;
    memset(&in, 0, sizeof(in));
    in.ly = -1;
    osk_camera_free_move(&c, &in, 0.5f);
    CHECK_NEAR(c.pos[1], s.free_speed * 0.5f, 0.1);
    osk_camera_update(&c, &p, w, 0.5f); /* does not snap back to the player */
    CHECK_NEAR(c.pos[1], s.free_speed * 0.5f, 0.1);

    /* activation ray reports the owner within reach only */
    osk_camera_init(&c, &s, 0);
    osk_camera_update(&c, &p, w, 1.0f / 30);
    OskRayHit hit;
    CHECK(!osk_camera_activate_ray(&c, &p, w, &hit));
    test_wall_y(w, 150, -50, 50, 0, 200);
    CHECK(osk_camera_activate_ray(&c, &p, w, &hit) && hit.owner == 200);
    CHECK_NEAR(hit.distance, 150, 0.1);

    /* 3rd-person activate ray must NOT originate inside a wall to the player's right */
    OskCollisionWorld *rw = test_world();
    test_floor(rw, -500, -500, 500, 500, 0);
    /* wall along x = 10 separating player (x=0) from right shoulder offset (x=30) */
    f32 wa[3] = { 10, -200, 0 }, wb[3] = { 10, 200, 0 }, wc[3] = { 10, 200, 300 }, wd[3] = { 10, -200, 300 };
    test_quad(rw, wa, wb, wc, wd, 55);
    /* target object behind the wall at x = 30, y = 100 */
    test_wall_y(rw, 100, 15, 50, 0, 200);
    osk_camera_init(&c, &s, 0);
    c.mode = OSK_CAMERA_THIRD;
    c.pos[0] = 30; c.pos[1] = -150; c.pos[2] = p.pos[2] + s.eye_height;
    /* with wall between camera/shoulder and player, start clamps to player's side (x < 10), so it does NOT hit target behind x=10 */
    CHECK(!osk_camera_activate_ray(&c, &p, rw, &hit) || hit.owner != 200);

    /* separate 1st-person FOV and Eagle Eye fov_mult */
    s.fov_1st_4_3 = 80.0f * 3.14159265f / 180.0f;
    osk_camera_init(&c, &s, 0);
    c.mode = OSK_CAMERA_FIRST;
    osk_camera_frame_view(&c, &v);
    f32 fov_1st = v.fov_y;
    c.mode = OSK_CAMERA_THIRD;
    osk_camera_frame_view(&c, &v);
    CHECK(fov_1st > v.fov_y + 0.1f);
    c.fov_mult = 0.55f;
    osk_camera_frame_view(&c, &v);
    CHECK(v.fov_y < fov_1st * 0.7f);
    s.fov_1st_4_3 = 0.f;

    /* idle vanity orbit camera activates after vanity_delay and cancels on input */
    s.vanity_delay = 2.0f;
    osk_camera_init(&c, &s, 0);
    c.mode = OSK_CAMERA_FIRST;
    osk_camera_vanity_tick(&c, NULL, 1.5f);
    CHECK(!c.vanity_active && c.mode == OSK_CAMERA_FIRST);
    osk_camera_vanity_tick(&c, NULL, 1.0f);
    CHECK(c.vanity_active && c.mode == OSK_CAMERA_THIRD && c.vanity_yaw > 0.f);
    OskInput wake;
    memset(&wake, 0, sizeof wake);
    wake.pressed = 0x4000;
    osk_camera_vanity_tick(&c, &wake, 0.016f);
    CHECK(!c.vanity_active && c.mode == OSK_CAMERA_FIRST && c.vanity_yaw == 0.f);

    /* vanity orbit must NEVER corrupt OSK_CAMERA_FREE (character creator camera) and vanity_reset clears it cleanly */
    osk_camera_vanity_tick(&c, NULL, 3.0f);
    CHECK(c.vanity_active && c.vanity_yaw > 0.f);
    c.mode = OSK_CAMERA_FREE;
    c.yaw = 0.f;
    c.pitch = 0.f;
    f32 free_fwd[3];
    osk_camera_basis(&c, free_fwd, NULL, NULL);
    CHECK_NEAR(free_fwd[0], 0.f, 1e-4);
    CHECK_NEAR(free_fwd[1], 1.f, 1e-4);
    c.mode = OSK_CAMERA_THIRD;
    osk_camera_vanity_reset(&c, 1);
    CHECK(!c.vanity_active && c.mode == OSK_CAMERA_FIRST && c.vanity_yaw == 0.f && c.idle_t == 0.f);

    /* Close-proximity 3rd-person actor fade (fActorFadeOutLimit = 30, sitting = 45) */
    {
        OskCollisionWorld *fw = test_world();
        test_floor(fw, -500, -500, 500, 500, 0);
        OskCamera fc;
        osk_camera_init(&fc, &s, 0);
        fc.mode = OSK_CAMERA_THIRD;
        for (int i = 0; i < 60; i++) osk_camera_update(&fc, &p, fw, 1.0f / 30);
        CHECK_NEAR(fc.actor_fade, 1.0f, 1e-4); /* open space: fully opaque */

        /* Wall at y = -58 pulls camera to ~43.5 u (between 30 and 60) -> partial standing fade */
        u32 wmid = test_wall_y(fw, -58, -500, 500, 0, 500);
        osk_camera_update(&fc, &p, fw, 1.0f / 30);
        CHECK(fc.actor_fade > 0.05f && fc.actor_fade < 0.95f);

        /* Sitting uses 45 u limit -> at ~43.5 u it fades completely to 0 */
        fc.sitting = 1;
        osk_camera_update(&fc, &p, fw, 1.0f / 30);
        CHECK_NEAR(fc.actor_fade, 0.0f, 1e-4);
        fc.sitting = 0;
        osk_collision_remove_instance(fw, wmid);

        /* Wall right behind player (y = -25) pulls camera <= 30 u -> standing fades to 0 */
        test_wall_y(fw, -25, -500, 500, 0, 500);
        osk_camera_update(&fc, &p, fw, 1.0f / 30);
        CHECK_NEAR(fc.actor_fade, 0.0f, 1e-4);

        /* First person & free camera always keep actor_fade == 1.0 */
        fc.mode = OSK_CAMERA_FIRST;
        osk_camera_update(&fc, &p, fw, 1.0f / 30);
        CHECK_NEAR(fc.actor_fade, 1.0f, 1e-4);
    }
    TEST_REPORT();
}
