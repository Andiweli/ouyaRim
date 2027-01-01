/* The map screen's picture of a worldspace: the distant terrain and mountains at one level each, under the cloud bank
 * (osk/worldmap.h). The world need not be open. */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include <osk/hash.h>
#include <osk/worldmap.h>

#include "asset/pak.h"
#include "world/cull.h"
#include "world/world.h"
#include "world/world_landscape.h"

#define MAX_BLOCKS 160
#define KEEP_FRAMES 300 /* mountains out of view */
#define SOON (OSK_RES_PRIORITY_MENU * 0.5f) /* what the view may turn to, and the clouds */
#define SMALL_FRAMES 30 /* after this, also with textures at their smallest size */
#define LOAD_FRAMES 180 /* shown after this even if something is still loading */

typedef struct Block {
    OskResMesh mesh, plain; /* plain: the ordinary distant ground, while the map's own cannot be read */
    u64 key, plain_key;
    s32 gx, gy;
    u8 level, kind;
    u32 seen;
    f32 world[12];
} Block;

static struct {
    u32 world, n, frame, shown, own_land, whole;
    Block b[MAX_BLOCKS];
    OskResMesh clouds;
    f32 identity[12];
} P;

static void open_world(u32 world) {
    const OskWorldLodEntry *e;
    const u32 n = osk_world_lod_blocks(world, &e);
    P.world = world;
    P.identity[0] = P.identity[5] = P.identity[10] = 1.f;
    char name[64];
    const int other = world != 0x3Cu;
    if (other) snprintf(name, sizeof name, OSK_MAP_OTHER_CLOUDS, (unsigned)world);
    else snprintf(name, sizeof name, "%s", OSK_MAP_CLOUDS);
    if (osk_assets_find(osk_path_key(name), NULL)) P.clouds = osk_res_mesh_acquire(osk_path_key(name), SOON);
    for (u32 i = 0; i < n && P.n < MAX_BLOCKS; i++) {
        if (!(e[i].kind == 0 && e[i].level == OSK_MAP_TERRAIN_LEVEL) && !(e[i].kind == 1 && e[i].level == OSK_MAP_OBJECT_LEVEL)) continue;
        Block *b = &P.b[P.n++];
        b->key = e[i].mesh_key;
        b->gx = e[i].grid_x, b->gy = e[i].grid_y;
        b->level = e[i].level, b->kind = e[i].kind;
        memcpy(b->world, P.identity, sizeof b->world);
        if (b->kind == 0) { /* terrain is relative to its corner */
            b->world[3] = (f32)b->gx * OSK_CELL_SIZE;
            b->world[7] = (f32)b->gy * OSK_CELL_SIZE;
            if (other) snprintf(name, sizeof name, OSK_MAP_OTHER_LAND, (unsigned)world, (int)b->gx, (int)b->gy);
            else snprintf(name, sizeof name, OSK_MAP_LAND, (int)b->gx, (int)b->gy);
            const u64 key = osk_path_key(name);
            if (osk_assets_find(key, NULL)) b->plain_key = b->key, b->key = key, P.own_land = 1;
        }
    }
}

void osk_world_map_close(void) {
    for (u32 i = 0; i < P.n; i++) {
        if (P.b[i].mesh) osk_res_release(P.b[i].mesh);
        if (P.b[i].plain) osk_res_release(P.b[i].plain);
    }
    if (P.clouds) osk_res_release(P.clouds);
    memset(&P, 0, sizeof P);
}

int osk_world_map_draw(u32 world, OskFrameView *v, OskDrawList *out) {
    if (P.world != world) {
        osk_world_map_close();
        open_world(world);
    }
    OskFrustum fr;
    osk_frustum_from_matrix(&fr, v->view_proj);
    int ready = P.n > 0, some = ready;
    P.frame++;
    v->world_map = P.own_land ? 2 : 1;
    for (u32 i = 0; i < P.n; i++) {
        Block *b = &P.b[i];
        const f32 size = (f32)b->level * OSK_CELL_SIZE;
        f32 mn[3] = {(f32)b->gx * OSK_CELL_SIZE, (f32)b->gy * OSK_CELL_SIZE, -16000.f};
        f32 mx[3] = {mn[0] + size, mn[1] + size, 42000.f}, bmn[3], bmx[3];
        if (b->mesh && osk_res_mesh_bounds(b->mesh, bmn, bmx) && bmn[0] <= bmx[0])
            for (u32 k = 0; k < 3; k++) mn[k] = bmn[k] + b->world[k * 4 + 3], mx[k] = bmx[k] + b->world[k * 4 + 3];
        const int in = osk_frustum_aabb(&fr, mn, mx) != OSK_CULL_OUT;
        if (in) b->seen = P.frame;
        if (!b->mesh && (in || b->kind == 0)) b->mesh = osk_res_mesh_acquire(b->key, in ? OSK_RES_PRIORITY_MENU : SOON);
        else if (b->mesh && b->kind == 1 && P.frame - b->seen > KEEP_FRAMES) osk_res_release(b->mesh), b->mesh = 0;
        if (!b->mesh) continue;
        osk_res_touch(b->mesh, in ? OSK_RES_PRIORITY_MENU : SOON);
        if (!in) continue;
        const f32 dx = (mn[0] + mx[0]) * 0.5f - v->cam_pos[0], dy = (mn[1] + mx[1]) * 0.5f - v->cam_pos[1];
        const int lost = osk_res_state(b->mesh) == OSK_RES_FAILED;
        if (lost && b->plain_key && !b->plain) b->plain = osk_res_mesh_acquire(b->plain_key, OSK_RES_PRIORITY_MENU);
        if (b->plain && !osk_res_mesh_gpu(b->mesh)) {
            osk_res_touch(b->plain, OSK_RES_PRIORITY_MENU);
            v->world_map = 1; /* (its textures are the game's: darkened as out there) */
            w_emit_lod(out, b->plain, b->world, sqrtf(dx * dx + dy * dy), v, b->level);
        }
        w_emit_lod(out, b->mesh, b->world, sqrtf(dx * dx + dy * dy), v, b->level);
        const u32 there = lost ? OSK_RES_DRAW_FULL : osk_res_draw_state(b->mesh);
        if (there < OSK_RES_DRAW_FULL) ready = 0;
        if (there < OSK_RES_DRAW_LOW_MIP) some = 0;
    }
    if (P.clouds) {
        osk_res_touch(P.clouds, SOON);
        w_emit_lod(out, P.clouds, P.identity, 0.f, v, OSK_MAP_TERRAIN_LEVEL);
    }
    if (ready || (some && P.frame > SMALL_FRAMES) || P.frame > LOAD_FRAMES) P.shown = 1;
    P.whole = (u32)ready;
    return P.shown;
}

int osk_world_map_whole(void) { return P.whole != 0; }
