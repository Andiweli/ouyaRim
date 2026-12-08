/* Integration layer, see app.h. Owner: lead. */
#include "app/app.h"

#include <osk/hash.h>
#include <osk/world.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "asset/pak.h"
#include "asset/resource.h"
#include "asset/stream.h"
#include "core/frame.h"
#include "core/log.h"
#include "core/mem.h"
#include "core/profile.h"
#include "actor/actor.h"
#include "audio/audio.h"
#include "audio/soundscape.h"
#include "env/env.h"
#include "game/camera.h"
#include "game/collision.h"
#include "game/player.h"
#include "game/settings.h"
#include "world/world.h"

/* Collision terrain is streamed by the app for the 3x3 cells around the player (the renderer's
 * terrain lives in GPU memory). Fixed slots, no per-frame allocation. */
#define COL_RADIUS 1
#define COL_SLOTS ((2 * COL_RADIUS + 1) * (2 * COL_RADIUS + 1) + 4)
#define COL_PAYLOAD_MAX (64 * 1024)

typedef struct ColSlot {
    s32 gx, gy;
    u8 state; /* 0 free, 1 loading, 2 added, 3 missing */
    u8 *buf;
    OskStreamId req;
} ColSlot;

static struct {
    OskAppConfig cfg;
    OskGameSettings settings;
    OskPlayer player;
    OskCamera camera;
    OskCollisionWorld *col;
    void *col_mem;
    ColSlot col_slots[COL_SLOTS];
    void *frame_mem;
    void *prof_mem;
    OskAppFrame frame;
    int snap_pending;
    f32 last_cam[3];
    int have_last_cam;
    char hud[768];
    u32 frame_index;
    OskEnv env;
    OskEnvState env_state;
    void *env_payload;
    int env_ok;
    int audio_ok;
} A;

void osk_app_default_config(OskAppConfig *cfg) {
    memset(cfg, 0, sizeof *cfg);
    cfg->data_root = "";
    cfg->world_form_id = 0x3C;
    /* Riverwood, by the bridge (B2: map marker grid (5,-11) at 21941,-44792). */
    cfg->spawn[0] = 21600.f;
    cfg->spawn[1] = -45600.f;
    cfg->spawn[2] = -1e10f;
    cfg->spawn_heading = 0.35f;
    cfg->detail_radius = 2;
    cfg->terrain_radius = 4;
    cfg->budget_mesh_mb = 48;
    cfg->budget_texture_mb = 64;
    cfg->budget_terrain_mb = 6;
    cfg->max_draws = 8192;
    cfg->start_hour = 12.f;
    cfg->timescale = 20.f;
}

static void mount(const char *name) {
    char path[512];
    snprintf(path, sizeof path, "%s%s", A.cfg.data_root, name);
    if (osk_pak_mount(path)) OSK_LOGI("app: mounted %s", path);
    else OSK_LOGW("app: missing pak %s", path);
}

/* ------------------------------------------------------------------ collision terrain streaming */
static u64 terrain_key(s32 gx, s32 gy) {
    return osk_synth_key(OSK_ASSET_TERRAIN, A.cfg.world_form_id, (u32)gx, (u32)gy);
}

static void col_done(void *user, OskStreamId id, OskResult r, void *dst, u32 size) {
    ColSlot *s = (ColSlot *)user;
    (void)id;
    if (r != OSK_OK || s->state != 1) { s->state = r == OSK_OK ? s->state : 3; return; }
    if (osk_collision_add_terrain(A.col, dst, size) == OSK_OK) s->state = 2;
    else s->state = 3;
}

static void col_update(const f32 pos[3], int sync) {
    s32 pgx = (s32)floorf(pos[0] / OSK_CELL_SIZE), pgy = (s32)floorf(pos[1] / OSK_CELL_SIZE);
    /* evict slots out of range (hysteresis +1) */
    for (u32 i = 0; i < COL_SLOTS; i++) {
        ColSlot *s = &A.col_slots[i];
        if (s->state == 0 || s->state == 1) continue;
        if (abs(s->gx - pgx) > COL_RADIUS + 1 || abs(s->gy - pgy) > COL_RADIUS + 1) {
            if (s->state == 2) osk_collision_remove_cell(A.col, s->gx, s->gy);
            s->state = 0;
        }
    }
    for (s32 dy = -COL_RADIUS; dy <= COL_RADIUS; dy++) {
        for (s32 dx = -COL_RADIUS; dx <= COL_RADIUS; dx++) {
            s32 gx = pgx + dx, gy = pgy + dy;
            int have = 0;
            ColSlot *free_slot = NULL;
            for (u32 i = 0; i < COL_SLOTS; i++) {
                ColSlot *s = &A.col_slots[i];
                if (s->state != 0 && s->gx == gx && s->gy == gy) { have = 1; break; }
                if (s->state == 0 && !free_slot) free_slot = s;
            }
            if (have || !free_slot) continue;
            u64 key = terrain_key(gx, gy);
            OskPak *pak = NULL;
            const OskPakEntry *e = osk_assets_find(key, &pak);
            free_slot->gx = gx;
            free_slot->gy = gy;
            if (!e || e->size > COL_PAYLOAD_MAX) { free_slot->state = 3; continue; }
            free_slot->state = 1;
            if (sync) {
                s64 n = osk_pak_read_sync(pak, e, 0, free_slot->buf, e->size);
                col_done(free_slot, 0, n == (s64)e->size ? OSK_OK : OSK_ERR_IO, free_slot->buf, e->size);
            } else {
                free_slot->req = osk_stream_request(key, free_slot->buf, e->size, 0x7fffff00u, col_done, free_slot);
                if (!free_slot->req) free_slot->state = 0; /* pool full: retry next frame */
            }
        }
    }
}

static int snap_to_ground(f32 pos[3]) {
    f32 z, n[3];
    if (!osk_collision_terrain_height(A.col, pos[0], pos[1], &z, n)) return 0;
    pos[2] = z + 2.f;
    return 1;
}

/* ------------------------------------------------------------------ environment */
static void env_init_from_pak(void) {
    OskPak *pak = NULL;
    const OskPakEntry *e = osk_assets_find(osk_path_key(OSK_ENV_KEY_PATH), &pak);
    if (!e) { OSK_LOGW("app: env.osk missing, placeholder lighting"); return; }
    A.env_payload = malloc(e->size); /* malloc is >= 8-byte aligned (env requirement) */
    if (!A.env_payload) return;
    osk_mem_track(OSK_MEM_WORLD, (ptrdiff_t)e->size);
    if (osk_pak_read_sync(pak, e, 0, A.env_payload, e->size) != (s64)e->size ||
        osk_env_init(&A.env, A.env_payload, e->size) != OSK_OK) {
        OSK_LOGW("app: env payload invalid, placeholder lighting");
        return;
    }
    osk_env_set_time(&A.env, A.cfg.start_hour, 0);
    osk_env_set_timescale(&A.env, A.cfg.timescale);
    osk_env_set_position(&A.env, A.cfg.spawn[0], A.cfg.spawn[1]);
    if (osk_env_set_exterior(&A.env, A.cfg.world_form_id) != OSK_OK) {
        OSK_LOGW("app: env has no climate for world %08x", (unsigned)A.cfg.world_form_id);
        return;
    }
    osk_env_evaluate(&A.env, &A.env_state);
    A.env_ok = 1;
    OSK_LOGI("app: env ok (%u bytes), weather %08x hour %.1f", (unsigned)e->size,
             (unsigned)A.env_state.weather_form_id, (double)A.env_state.hour);
}

void osk_app_set_time(f32 hour) {
    if (A.env_ok) osk_env_set_time(&A.env, hour, A.env_state.day);
}

void osk_app_force_weather(u32 id) {
    if (!A.env_ok) return;
    if (id) osk_env_force_weather(&A.env, id, 0);
    else osk_env_release_weather(&A.env);
}

/* ------------------------------------------------------------------ audio */
static void audio_init(void) {
    if (osk_audio_init(NULL) != OSK_OK) { OSK_LOGW("app: audio init failed"); return; }
    static const char *packs[] = {"sounds.osk", "music.osk", "voices.osk"};
    int mounted = 0;
    for (u32 i = 0; i < 3; i++) {
        char path[512];
        snprintf(path, sizeof path, "%s%s", A.cfg.data_root, packs[i]);
        mounted += osk_audio_mount(path) == OSK_OK;
    }
    A.audio_ok = 1;
    OSK_LOGI("app: audio ok, %d/3 packs", mounted);
}

/* Listener + soundscape (engine/audio/soundscape.h). */
static void audio_frame(const OskFrameView *v, f32 hour) {
    if (!A.audio_ok) return;
    OskAudioListener l;
    f32 right[3];
    memcpy(l.pos, v->cam_pos, sizeof l.pos);
    osk_camera_basis(&A.camera, l.forward, right, l.up);
    osk_audio_update(&l);
    OskSoundscapeInput si = {.data_root = A.cfg.data_root, .dt = A.frame.dt, .listener = &l,
                             .world_form_id = A.cfg.world_form_id, .env = A.env_ok ? &A.env_state : NULL,
                             .hour = hour, .player_active = A.camera.mode != OSK_CAMERA_FREE,
                             .grounded = A.player.grounded, .sneaking = A.player.sneaking,
                             .sprinting = A.player.sprinting};
    memcpy(si.player_pos, A.player.pos, sizeof si.player_pos);
    memcpy(si.player_vel, A.player.vel, sizeof si.player_vel);
    osk_soundscape_update(&si); /* music, region/weather ambience, emitters, footsteps */
}

/* ------------------------------------------------------------------ actors (F3, engine/actor) */
/* F == NULL: init (load time). Otherwise update + append skinned draw items to F->draws. */
static void actors_frame(OskAppFrame *F, f32 dt) {
    if (!F) {
        OskActorConfig ac;
        osk_actors_default_config(&ac);
        ac.data_root = A.cfg.data_root;
        ac.world_form_id = A.cfg.world_form_id;
        osk_actors_init(&ac);
        return;
    }
    OSK_ZONE_BEGIN("actors");
    osk_actors_update(&F->view, A.camera.mode == OSK_CAMERA_FREE ? NULL : A.player.pos, A.col, dt);
    osk_actors_build_draws(&F->view, &F->draws);
    OSK_ZONE_END();
}

/* ------------------------------------------------------------------ init */
OskResult osk_app_init(const OskAppConfig *cfg) {
    memset(&A, 0, sizeof A);
    A.cfg = *cfg;

    osk_mem_set_budget(OSK_MEM_TEMP, 4u << 20);
    size_t frame_bytes = 2u << 20;
    A.frame_mem = malloc(frame_bytes * 2);
    size_t prof_bytes = 270u * 4096u;
    A.prof_mem = malloc(prof_bytes);
    if (!A.frame_mem || !A.prof_mem) { OSK_LOGE("app: heap exhausted at init"); return OSK_ERR_NOMEM; }
    osk_frame_init(A.frame_mem, frame_bytes * 2);
    osk_prof_init(A.prof_mem, prof_bytes);

    mount("world_tamriel.osk");
    mount("meshes.osk");
    mount("textures.osk");
    mount("env.osk");

    OskStreamConfig sc;
    osk_stream_default_config(&sc);
    OskResult r;
    if ((r = osk_stream_init(&sc)) != OSK_OK) { OSK_LOGE("app: stream init failed (%d)", (int)r); return r; }

    OskResConfig rc;
    osk_res_default_config(&rc);
    rc.gpu = cfg->gpu;
    rc.budget[OSK_RES_MESH] = cfg->budget_mesh_mb << 20;
    rc.budget[OSK_RES_TEXTURE] = cfg->budget_texture_mb << 20;
    rc.budget[OSK_RES_TERRAIN] = cfg->budget_terrain_mb << 20;
    if ((r = osk_res_init(&rc)) != OSK_OK) { OSK_LOGE("app: residency init failed (%d)", (int)r); return r; }

    OskWorldConfig wc;
    osk_world_default_config(&wc);
    wc.detail_radius = cfg->detail_radius;
    wc.terrain_radius = cfg->terrain_radius;
    if ((r = osk_world_init(&wc)) != OSK_OK) { OSK_LOGE("app: world init failed (%d)", (int)r); return r; }
    if ((r = osk_world_open(osk_synth_key(OSK_ASSET_WORLD, cfg->world_form_id, 0, 0))) != OSK_OK) {
        OSK_LOGE("app: world %08x open failed (%d)", (unsigned)cfg->world_form_id, (int)r);
        return r;
    }

    env_init_from_pak();
    if (!cfg->no_audio) audio_init();

    OskCollisionConfig cc = {.max_cells = 16, .max_instances = 4096, .max_bucket_nodes = 16384};
    size_t col_bytes = osk_collision_world_size(&cc);
    A.col_mem = malloc(col_bytes);
    A.col = A.col_mem ? osk_collision_world_init(A.col_mem, col_bytes, &cc) : NULL;
    if (!A.col) { OSK_LOGE("app: collision world alloc failed (%u bytes)", (unsigned)col_bytes); return OSK_ERR_NOMEM; }
    osk_collision_set_exterior(A.col, 1);
    osk_mem_track(OSK_MEM_PHYSICS, (ptrdiff_t)col_bytes);
    for (u32 i = 0; i < COL_SLOTS; i++) A.col_slots[i].buf = (u8 *)malloc(COL_PAYLOAD_MAX);
    osk_mem_track(OSK_MEM_PHYSICS, (ptrdiff_t)(COL_SLOTS * COL_PAYLOAD_MAX));

    osk_game_settings_defaults(&A.settings);
    A.settings.stick_y_down_positive = 0; /* platform input: +y = up */

    f32 spawn[3] = {cfg->spawn[0], cfg->spawn[1], cfg->spawn[2]};
    col_update(spawn, 1); /* load time: synchronous reads allowed */
    if (spawn[2] <= -1e9f && !snap_to_ground(spawn)) spawn[2] = 0.f;
    osk_player_init(&A.player, &A.settings, spawn, cfg->spawn_heading);
    osk_camera_init(&A.camera, &A.settings, cfg->spawn_heading);
    A.camera.depth_zero_to_one = 1; /* D3D-style clip z in [0,w]: shader fog depends on it (E), gfx viewport maps it (A) */
    if (cfg->free_camera) {
        A.camera.mode = OSK_CAMERA_FREE;
        A.camera.pos[0] = spawn[0];
        A.camera.pos[1] = spawn[1];
        A.camera.pos[2] = spawn[2] + 600.f;
    }
    OSK_LOGI("app: spawn %.0f %.0f %.0f", spawn[0], spawn[1], spawn[2]);
    actors_frame(NULL, 0.f); /* F3: actors init */
    return OSK_OK;
}

void osk_app_teleport(const f32 pos[3], f32 heading) {
    f32 p[3] = {pos[0], pos[1], pos[2]};
    A.snap_pending = p[2] <= -1e9f;
    if (A.snap_pending) p[2] = 0.f;
    osk_player_place(&A.player, p, heading);
    A.camera.yaw = heading;
}

void osk_app_set_free_camera(int on) {
    if (on && A.camera.mode != OSK_CAMERA_FREE) {
        A.camera.mode = OSK_CAMERA_FREE;
    } else if (!on && A.camera.mode == OSK_CAMERA_FREE) {
        A.camera.mode = OSK_CAMERA_FIRST;
    }
}

/* Placeholder clear-day lighting until engine/env (Agent W) provides weather/time of day. */
static void fill_lighting(OskFrameView *v) {
    const f32 sun[3] = {0.35f, 0.25f, 0.90f};
    f32 l = sqrtf(sun[0] * sun[0] + sun[1] * sun[1] + sun[2] * sun[2]);
    for (int i = 0; i < 3; i++) v->sun_dir[i] = sun[i] / l;
    v->sun_color[0] = 1.00f; v->sun_color[1] = 0.94f; v->sun_color[2] = 0.82f;
    v->ambient_color[0] = 0.40f; v->ambient_color[1] = 0.43f; v->ambient_color[2] = 0.50f;
    v->fog_color[0] = 0.62f; v->fog_color[1] = 0.70f; v->fog_color[2] = 0.80f;
    v->fog_near = 4000.f;
    v->fog_far = OSK_CELL_SIZE * (f32)(A.cfg.terrain_radius + 1) * 1.5f;
    v->time_of_day = 12.f;
}

/* ------------------------------------------------------------------ frame */
const OskAppFrame *osk_app_frame(const OskInput *in, f32 dt) {
    if (dt > 0.1f) dt = 0.1f;
    if (dt < 0.f) dt = 0.f;
    OskAppFrame *F = &A.frame;
    F->dt = dt;
    osk_frame_next();

    OSK_ZONE_BEGIN("stream");
    osk_stream_pump(1500);
    OSK_ZONE_END();

    OSK_ZONE_BEGIN("game");
    osk_camera_look(&A.camera, in, dt);
    if (A.camera.mode != OSK_CAMERA_FREE) {
        col_update(A.player.pos, 0);
        if (A.snap_pending && snap_to_ground(A.player.pos)) {
            osk_player_place(&A.player, A.player.pos, A.player.heading);
            A.snap_pending = 0;
        }
        A.player.view_yaw = A.camera.yaw;
        osk_player_update(&A.player, in, dt, A.col);
        osk_camera_update(&A.camera, &A.player, A.col, dt);
    } else {
        osk_camera_free_move(&A.camera, in, dt);
    }
    osk_camera_frame_view(&A.camera, &F->view);
    if (A.env_ok) {
        OSK_ZONE_BEGIN("env");
        osk_env_set_position(&A.env, F->view.cam_pos[0], F->view.cam_pos[1]);
        osk_env_update(&A.env, dt, &A.env_state);
        osk_env_apply_frame_view(&A.env_state, &F->view);
        OSK_ZONE_END();
        F->env_active = 1;
        F->weather_form_id = A.env_state.weather_form_id;
        F->hour = A.env_state.hour;
    } else {
        fill_lighting(&F->view);
        F->view.time_seconds += dt;
        F->hour = 12.f;
    }
    OSK_ZONE_END();

    OSK_ZONE_BEGIN("residency");
    osk_res_update();
    OSK_ZONE_END();

    OSK_ZONE_BEGIN("world");
    f32 vel[3] = {0, 0, 0};
    if (A.have_last_cam && dt > 0.f)
        for (int i = 0; i < 3; i++) vel[i] = (F->view.cam_pos[i] - A.last_cam[i]) / dt;
    memcpy(A.last_cam, F->view.cam_pos, sizeof A.last_cam);
    A.have_last_cam = 1;
    osk_world_update(F->view.cam_pos, vel);
    F->draws.items = (OskDrawItem *)osk_frame_alloc(sizeof(OskDrawItem) * A.cfg.max_draws, 16);
    F->draws.capacity = F->draws.items ? A.cfg.max_draws : 0;
    F->draws.count = 0;
    osk_world_build_draws(&F->view, &F->draws);
    OSK_ZONE_END();

    actors_frame(F, dt); /* F3: living NPCs (update + skinned draws) */

    OSK_ZONE_BEGIN("audio");
    audio_frame(&F->view, F->hour);
    OSK_ZONE_END();

    memcpy(F->player_pos, A.player.pos, sizeof F->player_pos);
    u32 cc = 0;
    for (u32 i = 0; i < COL_SLOTS; i++) cc += A.col_slots[i].state == 2;
    F->collision_cells = cc;
    A.frame_index++;
    return F;
}

const char *osk_app_hud_text(void) {
    const OskWorldStats *w = osk_world_stats();
    OskFrameStats fs;
    osk_prof_get_stats(&fs);
    const OskResStats *r = w->res;
    snprintf(A.hud, sizeof A.hud,
             "pos %.0f %.0f %.0f  cell %d,%d  %s\n"
             "frame avg %.2f ms  p99 %.2f ms  1%%low %.1f fps\n"
             "cells %u/%u ready  refs vis %u/%u  draws %u (terr %u lod %u)\n"
             "res mesh %u KB  tex %u KB  terr %u KB  pending %u inflight %u\n"
             "world upd %u us  build %u us  colcells %u\n"
             "time %05.2f  weather %08x%s",
             A.frame.view.cam_pos[0], A.frame.view.cam_pos[1], A.frame.view.cam_pos[2],
             (int)floorf(A.frame.view.cam_pos[0] / OSK_CELL_SIZE), (int)floorf(A.frame.view.cam_pos[1] / OSK_CELL_SIZE),
             A.camera.mode == OSK_CAMERA_FREE ? "free" : (A.camera.mode == OSK_CAMERA_THIRD ? "3rd" : "1st"),
             (double)fs.avg_ms, (double)fs.p99_ms, (double)fs.low1_fps, w->cells_detail_ready, w->cells_active,
             w->refs_visible, w->refs_tested, w->draws, w->draws_terrain, w->draws_lod,
             r ? (unsigned)(r->type[OSK_RES_MESH].resident_bytes >> 10) : 0u,
             r ? (unsigned)(r->type[OSK_RES_TEXTURE].resident_bytes >> 10) : 0u,
             r ? (unsigned)(r->type[OSK_RES_TERRAIN].resident_bytes >> 10) : 0u, r ? r->pending : 0u,
             r ? r->in_flight : 0u, w->update_us, w->build_us, A.frame.collision_cells,
             (double)A.frame.hour, (unsigned)A.frame.weather_form_id, A.env_ok ? "" : " (no env)");
    return A.hud;
}

void osk_app_shutdown(void) {
    osk_actors_shutdown();
    if (A.audio_ok) osk_audio_shutdown();
    osk_world_shutdown();
    osk_res_shutdown();
    osk_stream_shutdown();
    osk_pak_unmount_all();
    for (u32 i = 0; i < COL_SLOTS; i++) free(A.col_slots[i].buf);
    free(A.col_mem);
    free(A.prof_mem);
    free(A.env_payload);
    osk_frame_shutdown();
    free(A.frame_mem);
}
