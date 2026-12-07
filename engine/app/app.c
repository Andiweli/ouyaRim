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

/* ------------------------------------------------------------------ init */
OskResult osk_app_init(const OskAppConfig *cfg) {
    memset(&A, 0, sizeof A);
    A.cfg = *cfg;

    osk_mem_set_budget(OSK_MEM_TEMP, 4u << 20);
    size_t frame_bytes = 2u << 20;
    A.frame_mem = malloc(frame_bytes * 2);
    osk_frame_init(A.frame_mem, frame_bytes * 2);
    size_t prof_bytes = 270u * 4096u;
    A.prof_mem = malloc(prof_bytes);
    osk_prof_init(A.prof_mem, prof_bytes);

    mount("world_tamriel.osk");
    mount("meshes.osk");
    mount("textures.osk");

    OskStreamConfig sc;
    osk_stream_default_config(&sc);
    if (osk_stream_init(&sc) != OSK_OK) return OSK_ERR_GENERIC;

    OskResConfig rc;
    osk_res_default_config(&rc);
    rc.gpu = cfg->gpu;
    rc.budget[OSK_RES_MESH] = cfg->budget_mesh_mb << 20;
    rc.budget[OSK_RES_TEXTURE] = cfg->budget_texture_mb << 20;
    rc.budget[OSK_RES_TERRAIN] = cfg->budget_terrain_mb << 20;
    if (osk_res_init(&rc) != OSK_OK) return OSK_ERR_GENERIC;

    OskWorldConfig wc;
    osk_world_default_config(&wc);
    wc.detail_radius = cfg->detail_radius;
    wc.terrain_radius = cfg->terrain_radius;
    if (osk_world_init(&wc) != OSK_OK) return OSK_ERR_GENERIC;
    if (osk_world_open(osk_synth_key(OSK_ASSET_WORLD, cfg->world_form_id, 0, 0)) != OSK_OK) {
        OSK_LOGE("app: world %08x not found", (unsigned)cfg->world_form_id);
        return OSK_ERR_NOT_FOUND;
    }

    OskCollisionConfig cc = {.max_cells = 16, .max_instances = 4096, .max_bucket_nodes = 16384};
    size_t col_bytes = osk_collision_world_size(&cc);
    A.col_mem = malloc(col_bytes);
    A.col = osk_collision_world_init(A.col_mem, col_bytes, &cc);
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
    fill_lighting(&F->view);
    F->view.time_seconds += dt;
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
             "world upd %u us  build %u us  colcells %u",
             A.frame.view.cam_pos[0], A.frame.view.cam_pos[1], A.frame.view.cam_pos[2],
             (int)floorf(A.frame.view.cam_pos[0] / OSK_CELL_SIZE), (int)floorf(A.frame.view.cam_pos[1] / OSK_CELL_SIZE),
             A.camera.mode == OSK_CAMERA_FREE ? "free" : (A.camera.mode == OSK_CAMERA_THIRD ? "3rd" : "1st"),
             (double)fs.avg_ms, (double)fs.p99_ms, (double)fs.low1_fps, w->cells_detail_ready, w->cells_active,
             w->refs_visible, w->refs_tested, w->draws, w->draws_terrain, w->draws_lod,
             r ? (unsigned)(r->type[OSK_RES_MESH].resident_bytes >> 10) : 0u,
             r ? (unsigned)(r->type[OSK_RES_TEXTURE].resident_bytes >> 10) : 0u,
             r ? (unsigned)(r->type[OSK_RES_TERRAIN].resident_bytes >> 10) : 0u, r ? r->pending : 0u,
             r ? r->in_flight : 0u, w->update_us, w->build_us, A.frame.collision_cells);
    return A.hud;
}

void osk_app_shutdown(void) {
    osk_world_shutdown();
    osk_res_shutdown();
    osk_stream_shutdown();
    osk_pak_unmount_all();
    for (u32 i = 0; i < COL_SLOTS; i++) free(A.col_slots[i].buf);
    free(A.col_mem);
    free(A.prof_mem);
    osk_frame_shutdown();
    free(A.frame_mem);
}
