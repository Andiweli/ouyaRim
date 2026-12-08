/* Integration layer, see app.h. Owner: lead. */
#include "app/app.h"

#include <osk/collision.h>
#include <osk/hash.h>
#include <osk/records.h>
#include <osk/records_quest.h>
#include <osk/world.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "asset/pak.h"
#include "asset/resource.h"
#include "asset/stream.h"
#include "core/frame.h"
#include "core/heap.h"
#include "core/log.h"
#include "core/mem.h"
#include "core/profile.h"
#include "actor/actor.h"
#include "audio/audio.h"
#include "audio/soundscape.h"
#include "dialogue/dialogue.h"
#include "env/env.h"
#include "game/camera.h"
#include "game/collision.h"
#include "game/player.h"
#include "game/settings.h"
#include "grass/grass.h"
#include "platform/file.h"
#include "platform/thread.h"
#include "quest/quest.h"
#include "save/save.h"
#include "world/world.h"

/* Collision terrain is streamed by the app for the 3x3 cells around the player (the renderer's
 * terrain lives in GPU memory). Fixed slots, no per-frame allocation. */
#define COL_RADIUS 1
#define COL_SLOTS ((2 * COL_RADIUS + 1) * (2 * COL_RADIUS + 1) + 4)
#define COL_PAYLOAD_MAX (64 * 1024)

typedef struct ColSlot {
    s32 gx, gy;
    u8 state; /* 0 free, 1 loading, 2 added, 3 missing, 4 loading but stale (location changed) */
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
    char hud[1280];
    u32 frame_index;
    OskEnv env;
    OskEnvState env_state;
    void *env_payload;
    int env_ok;
    int audio_ok;
    u64 sky_key[2];
    OskResTexture sky_res[2];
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
    cfg->budget_collision_mb = 6;
}

static void mount(const char *name) {
    char path[512];
    snprintf(path, sizeof path, "%s%s", A.cfg.data_root, name);
    if (osk_pak_mount(path)) OSK_LOGI("app: mounted %s", path);
    else OSK_LOGW("app: missing pak %s", path);
}

/* ------------------------------------------------------------------ collision terrain streaming */
static u64 terrain_key(s32 gx, s32 gy) {
    u32 tw = osk_world_terrain_world();
    return osk_synth_key(OSK_ASSET_TERRAIN, tw ? tw : A.cfg.world_form_id, (u32)gx, (u32)gy);
}

static void col_done(void *user, OskStreamId id, OskResult r, void *dst, u32 size) {
    ColSlot *s = (ColSlot *)user;
    (void)id;
    if (s->state == 4) { s->state = 0; return; } /* location changed while reading: drop */
    if (r != OSK_OK || s->state != 1) { s->state = r == OSK_OK ? s->state : 3; return; }
    if (osk_collision_add_terrain(A.col, dst, size) == OSK_OK) s->state = 2;
    else s->state = 3;
}

static void col_update(const f32 pos[3], int sync) {
    s32 pgx = (s32)floorf(pos[0] / OSK_CELL_SIZE), pgy = (s32)floorf(pos[1] / OSK_CELL_SIZE);
    /* evict slots out of range (hysteresis +1) */
    for (u32 i = 0; i < COL_SLOTS; i++) {
        ColSlot *s = &A.col_slots[i];
        if (s->state == 0 || s->state == 1 || s->state == 4) continue;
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
                if (s->state != 0 && s->state != 4 && s->gx == gx && s->gy == gy) { have = 1; break; }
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

/* Location change: forget every collision terrain cell (in-flight reads are dropped on completion). */
static void col_reset_terrain(void) {
    for (u32 i = 0; i < COL_SLOTS; i++) {
        ColSlot *s = &A.col_slots[i];
        if (s->state == 2) osk_collision_remove_cell(A.col, s->gx, s->gy);
        if (s->state == 1) s->state = 4;
        else if (s->state != 4) s->state = 0;
    }
}

/* ------------------------------------------------------------------ static collision (R1)
 * Havok-converted OSKH payloads (collision.osk, osk/collision.h) for the references of loaded cells.
 * One payload per base mesh key, shared by every ref and cell using it (refcount), read once with the
 * stream IO thread into a fixed heap (budget_collision_mb), evicted LRU when unreferenced. A cell becomes
 * "collision-active" when it is within SCOL_RADIUS cells of the player (interiors: always); its instances
 * are added in one pass once every mesh it uses is resolved (ready or known to have no collision), with
 * the same 3x4 world matrix as rendering, group = world cell id, owner = (cell id << 16) | ref index. */
#define SCOL_TABLE 4096u /* open addressing, power of two */
#define SCOL_CELLS 96
#define SCOL_RADIUS 1
#define SCOL_MAX_INFLIGHT 8
#define SCOL_PRIORITY 0x7fffff00u

enum { SC_EMPTY = 0, SC_IDLE, SC_WAIT, SC_LOADING, SC_READY, SC_NONE, SC_BAD };

typedef struct SColMesh {
    u64 key;   /* render mesh key */
    u8 *buf;
    u32 size;
    u32 lru;
    OskStreamId req;
    u16 refs;
    u8 state;
} SColMesh;

typedef struct SColCell {
    u32 id;    /* world cell id, 0 = free slot */
    const OskWorldCell *c;
    u8 active; /* meshes acquired */
    u8 added;  /* instances in the collision world */
    u32 instances;
} SColCell;

static struct {
    OskHeap *heap;
    void *heap_mem;
    size_t heap_bytes;
    SColMesh mesh[SCOL_TABLE];
    u32 used, waiting, inflight, clock;
    SColCell cell[SCOL_CELLS];
    u32 instances, add_failures, budget_stalls, bad_payloads, evictions;
    int dirty;
} SC;

static u32 scol_hash(u64 k) { return (u32)(k ^ (k >> 29) ^ (k >> 47)) & (SCOL_TABLE - 1); }

static SColMesh *scol_find(u64 key, int insert) {
    u32 h = scol_hash(key);
    for (u32 i = 0; i < SCOL_TABLE; i++, h = (h + 1) & (SCOL_TABLE - 1)) {
        SColMesh *m = &SC.mesh[h];
        if (m->state == SC_EMPTY) {
            if (!insert || SC.used >= SCOL_TABLE * 7 / 8) return NULL;
            memset(m, 0, sizeof *m);
            m->key = key;
            m->state = SC_IDLE;
            SC.used++;
            return m;
        }
        if (m->key == key) return m;
    }
    return NULL;
}

/* Validates the part chain once (offsets, magic, counts) so queries never read out of bounds. */
static int scol_payload_ok(const u8 *p, u32 size) {
    u32 off = 0;
    for (u32 guard = 0; guard < 64; guard++) {
        if ((off & 3u) || (u64)off + sizeof(OskColShape) > size) return 0;
        const OskColShape *s = (const OskColShape *)(p + off);
        u32 rem = size - off;
        if (s->magic != OSK_COLSHAPE_MAGIC || !s->tri_count || !s->node_count) return 0;
        if ((u64)s->node_offset + (u64)s->node_count * sizeof(OskColNode) > rem ||
            (u64)s->vert_offset + (u64)s->vert_count * 12u > rem || (u64)s->index_offset + (u64)s->tri_count * 6u > rem ||
            (s->node_offset & 3u) || (s->vert_offset & 3u) || (s->index_offset & 1u))
            return 0;
        if (!s->ext_offset) return 1;
        if ((s->ext_offset & 3u) || (u64)s->ext_offset + sizeof(OskColShapeExt) > rem) return 0;
        const OskColShapeExt *x = (const OskColShapeExt *)(p + off + s->ext_offset);
        if (x->magic != OSK_COLEXT_MAGIC || !x->next_part_offset) return 1;
        off += x->next_part_offset;
    }
    return 0;
}

static void scol_done(void *user, OskStreamId id, OskResult r, void *dst, u32 size) {
    SColMesh *m = (SColMesh *)user;
    (void)id;
    (void)dst;
    SC.inflight--;
    m->req = 0;
    if (r != OSK_OK || !scol_payload_ok(m->buf, size)) {
        if (r == OSK_OK) {
            SC.bad_payloads++;
            OSK_LOGW("app: bad collision payload for mesh %016llx", (unsigned long long)m->key);
        }
        osk_heap_free(SC.heap, m->buf);
        osk_mem_track(OSK_MEM_PHYSICS, -(ptrdiff_t)m->size);
        m->buf = NULL;
        m->state = SC_BAD;
    } else {
        m->state = SC_READY;
    }
    SC.dirty = 1;
}

static void scol_acquire(u64 key) {
    SColMesh *m = scol_find(key, 1);
    if (!m) return; /* table full: this mesh simply has no collision (logged by stats) */
    m->refs++;
    if (m->state == SC_IDLE) {
        m->state = osk_assets_find(osk_collision_key(key), NULL) ? SC_WAIT : SC_NONE;
        SC.waiting += m->state == SC_WAIT;
    }
}

static void scol_release(u64 key) {
    SColMesh *m = scol_find(key, 0);
    if (!m || !m->refs) return;
    m->refs--;
    m->lru = ++SC.clock;
}

static int scol_evict_one(void) {
    SColMesh *best = NULL;
    for (u32 i = 0; i < SCOL_TABLE; i++) {
        SColMesh *m = &SC.mesh[i];
        if (m->state == SC_READY && !m->refs && (!best || m->lru < best->lru)) best = m;
    }
    if (!best) return 0;
    osk_heap_free(SC.heap, best->buf);
    osk_mem_track(OSK_MEM_PHYSICS, -(ptrdiff_t)best->size);
    best->buf = NULL;
    best->state = SC_IDLE;
    SC.evictions++;
    return 1;
}

static void scol_pump(void) {
    if (!SC.waiting) return;
    for (u32 i = 0; i < SCOL_TABLE && SC.inflight < SCOL_MAX_INFLIGHT; i++) {
        SColMesh *m = &SC.mesh[i];
        if (m->state != SC_WAIT) continue;
        if (!m->refs) { /* nobody wants it any more */
            m->state = SC_IDLE;
            SC.waiting--;
            continue;
        }
        OskPak *pak = NULL;
        const OskPakEntry *e = osk_assets_find(osk_collision_key(m->key), &pak);
        if (!e || e->type != OSK_ASSET_COLLISION || e->size < sizeof(OskColShape)) {
            m->state = SC_NONE;
            SC.waiting--;
            continue;
        }
        u8 *buf;
        while (!(buf = (u8 *)osk_heap_alloc(SC.heap, e->size, 16)) && scol_evict_one()) {}
        if (!buf) {
            SC.budget_stalls++;
            return; /* budget exhausted by referenced payloads: retry when something is released */
        }
        OskStreamId id = osk_stream_request_entry(pak, e, 0, buf, e->size, SCOL_PRIORITY, scol_done, m);
        if (!id) {
            osk_heap_free(SC.heap, buf);
            return; /* request pool full: retry next frame */
        }
        osk_mem_track(OSK_MEM_PHYSICS, (ptrdiff_t)e->size);
        m->buf = buf;
        m->size = e->size;
        m->req = id;
        m->state = SC_LOADING;
        SC.waiting--;
        SC.inflight++;
    }
}

static int scol_ref_collides(const OskWorldCell *c, const OskCellRef *r) {
    return r->mesh_index < c->mesh_count && !(r->flags & (OSK_REFF_MARKER | OSK_REFF_DISABLED)) &&
           c->mesh_keys[r->mesh_index] != 0;
}

static void scol_cell_activate(SColCell *cc) {
    const OskWorldCell *c = cc->c;
    for (u32 m = 0; m < c->mesh_count; m++)
        if (c->mesh_keys[m]) scol_acquire(c->mesh_keys[m]);
    cc->active = 1;
    cc->added = 0;
}

static void scol_cell_deactivate(SColCell *cc) {
    const OskWorldCell *c = cc->c;
    if (cc->added) {
        osk_collision_remove_group(A.col, cc->id);
        SC.instances -= cc->instances;
    }
    for (u32 m = 0; m < c->mesh_count; m++)
        if (c->mesh_keys[m]) scol_release(c->mesh_keys[m]);
    cc->active = cc->added = 0;
    cc->instances = 0;
}

/* Adds every instance of the cell once all of its meshes are resolved. Returns 1 when added. */
static int scol_cell_try_add(SColCell *cc) {
    const OskWorldCell *c = cc->c;
    for (u32 m = 0; m < c->mesh_count; m++) {
        if (!c->mesh_keys[m]) continue;
        const SColMesh *sm = scol_find(c->mesh_keys[m], 0);
        if (sm && (sm->state == SC_WAIT || sm->state == SC_LOADING)) return 0;
    }
    u32 n = 0;
    for (u32 i = 0; i < c->ref_count && i < 0x10000u; i++) {
        const OskCellRef *r = &c->refs[i];
        if (!scol_ref_collides(c, r)) continue;
        const SColMesh *sm = scol_find(c->mesh_keys[r->mesh_index], 0);
        if (!sm || sm->state != SC_READY) continue;
        const u8 *part = sm->buf;
        for (u32 guard = 0; guard < 64; guard++) {
            const OskColShape *shape = (const OskColShape *)part;
            if (osk_collision_add_instance(A.col, shape, r->world, cc->id, (cc->id << 16) | i)) n++;
            else SC.add_failures++;
            const OskColShapeExt *x = shape->ext_offset ? (const OskColShapeExt *)(part + shape->ext_offset) : NULL;
            if (!x || x->magic != OSK_COLEXT_MAGIC || !x->next_part_offset) break;
            part += x->next_part_offset;
        }
    }
    cc->instances = n;
    cc->added = 1;
    SC.instances += n;
    return 1;
}

static void scol_listener(void *user, int event, const OskWorldCell *c) {
    (void)user;
    if (event == OSK_WORLD_CELL_READY) {
        for (u32 i = 0; i < SCOL_CELLS; i++) {
            if (SC.cell[i].id) continue;
            memset(&SC.cell[i], 0, sizeof SC.cell[i]);
            SC.cell[i].id = c->id;
            SC.cell[i].c = c;
            SC.dirty = 1;
            return;
        }
        OSK_LOGW("app: static collision cell table full, cell %08x has no collision", (unsigned)c->form_id);
    } else if (event == OSK_WORLD_CELL_UNLOADING) {
        for (u32 i = 0; i < SCOL_CELLS; i++) {
            SColCell *cc = &SC.cell[i];
            if (cc->id != c->id) continue;
            if (cc->active) scol_cell_deactivate(cc);
            cc->id = 0;
            cc->c = NULL;
            return;
        }
    }
}

/* World cell listener (one per world): static collision + soundscape interior attach/detach. */
static void app_cell_listener(void *user, int event, const OskWorldCell *c) {
    scol_listener(user, event, c);
    if (c->interior) {
        if (event == OSK_WORLD_CELL_READY) osk_soundscape_on_cell_attached(c->form_id);
        else if (event == OSK_WORLD_CELL_UNLOADING) osk_soundscape_on_cell_detached(c->form_id);
    }
}

static void scol_update(const f32 pos[3]) {
    int interior = osk_world_mode() == 2;
    s32 pgx = (s32)floorf(pos[0] / OSK_CELL_SIZE), pgy = (s32)floorf(pos[1] / OSK_CELL_SIZE);
    int changed = 0;
    for (u32 i = 0; i < SCOL_CELLS; i++) {
        SColCell *cc = &SC.cell[i];
        if (!cc->id) continue;
        s32 d = interior ? 0 : abs(cc->c->grid_x - pgx);
        if (!interior && abs(cc->c->grid_y - pgy) > d) d = abs(cc->c->grid_y - pgy);
        if (!cc->active && d <= SCOL_RADIUS) {
            scol_cell_activate(cc);
            changed = 1;
        } else if (cc->active && d > SCOL_RADIUS + 1) {
            scol_cell_deactivate(cc);
        }
    }
    scol_pump();
    if (SC.dirty || changed) {
        SC.dirty = 0;
        for (u32 i = 0; i < SCOL_CELLS; i++)
            if (SC.cell[i].id && SC.cell[i].active && !SC.cell[i].added) scol_cell_try_add(&SC.cell[i]);
    }
}

static u32 scol_pending_cells(void) {
    u32 n = 0;
    for (u32 i = 0; i < SCOL_CELLS; i++) n += SC.cell[i].id && SC.cell[i].active && !SC.cell[i].added;
    return n;
}

static OskResult scol_init(u32 budget_mb) {
    memset(&SC, 0, sizeof SC);
    SC.heap_bytes = (size_t)(budget_mb ? budget_mb : 6) << 20;
    SC.heap_mem = malloc(SC.heap_bytes);
    SC.heap = SC.heap_mem ? osk_heap_create(SC.heap_mem, SC.heap_bytes) : NULL;
    if (!SC.heap) return OSK_ERR_NOMEM;
    osk_world_set_cell_listener(app_cell_listener, NULL);
    return OSK_OK;
}

static void scol_shutdown(void) {
    osk_world_set_cell_listener(NULL, NULL);
    free(SC.heap_mem); /* outstanding reads were drained by osk_world_close / stream shutdown */
    SC.heap_mem = NULL;
    SC.heap = NULL;
}

/* ------------------------------------------------------------------ doors & location changes (R1)
 * CROSS on a door with an OSKX OskDoorLink within fActivatePickLength: fade out, switch exterior/interior
 * (osk_world_open / osk_world_open_interior), place the player at the XTEL marker, then hold the player in
 * a loading state until the destination cell, its collision terrain and its static collision are in
 * place (bounded by DOOR_LOAD_TIMEOUT), and fade back in. No blocking reads except the world index
 * (osk_world_open) and draining in-flight cell reads at the switch, both inside the black screen. */
#define DOOR_FADE_S 0.3f
#define DOOR_LOAD_TIMEOUT_S 20.f

typedef struct Travel {
    u32 world;          /* destination world (exterior) */
    u32 interior_cell;  /* destination interior, 0 = exterior */
    f32 pos[3];
    f32 heading;
} Travel;

static struct {
    int phase;
    f32 t;
    Travel dest;
    u32 target_ref, target_dest;
    const OskDoorLink *target;
    u32 cur_world;      /* current/last exterior world */
    int interior;
    u32 interior_cell;
    int env_interior;   /* env drives interior lighting (env.osk has the cell) */
    u64 load_start_us;
    u32 last_load_ms;
    u32 done;
    f32 fade;
} DR;

/* U1 pause/save hooks (implemented in the pause / save / load section at the end of the file). */
static void save_after_switch(void);
static const OskInput *pause_filter(const OskInput *in, f32 *dt);
static int app_paused(void);
static void save_reset(void);

static void col_reset_terrain(void);

static void door_find_target(const OskFrameView *v) {
    DR.target = NULL;
    DR.target_ref = DR.target_dest = 0;
    if (A.camera.mode == OSK_CAMERA_FREE) return;
    f32 fwd[3], eye[3];
    osk_camera_basis(&A.camera, fwd, NULL, NULL);
    memcpy(eye, A.player.pos, sizeof eye);
    eye[2] += osk_player_eye_height(&A.player);
    if (A.camera.mode == OSK_CAMERA_THIRD) { /* start where the view ray passes the head (as camera.c) */
        f32 rel[3] = {eye[0] - v->cam_pos[0], eye[1] - v->cam_pos[1], eye[2] - v->cam_pos[2]};
        f32 along = rel[0] * fwd[0] + rel[1] * fwd[1] + rel[2] * fwd[2];
        if (along < 0) along = 0;
        for (int i = 0; i < 3; i++) eye[i] = v->cam_pos[i] + fwd[i] * along;
    }
    f32 reach = A.settings.activate_length;
    OskRayHit hit;
    int got = osk_collision_raycast(A.col, eye, fwd, reach + 64.f, &hit);
    /* exact: the ray hits the door's own (baked ANIMSTATIC) collision */
    if (got && hit.owner != OSK_COL_OWNER_NONE && hit.distance <= reach) {
        const OskDoorLink *l = osk_world_door_for_ref(hit.owner >> 16, hit.owner & 0xFFFFu);
        if (l) {
            DR.target = l;
            DR.target_ref = l->ref_form_id;
            DR.target_dest = l->dest_cell_form_id;
            return;
        }
    }
    /* fallback: door reference sphere along the ray (doors without collision), unless a wall is closer */
    const OskCellRef *ref = NULL;
    f32 t = 0;
    const OskDoorLink *l = osk_world_pick_door(eye, fwd, reach, &ref, NULL, &t);
    if (!l) return;
    f32 rad = ref->sphere[3] < 192.f ? ref->sphere[3] : 192.f;
    if (got && hit.distance < t - rad) return;
    DR.target = l;
    DR.target_ref = l->ref_form_id;
    DR.target_dest = l->dest_cell_form_id;
}

static int door_dest_exists(const Travel *d) {
    if (d->interior_cell) return osk_assets_find(osk_synth_key(OSK_ASSET_CELL, 0, d->interior_cell, 0), NULL) != NULL;
    return osk_assets_find(osk_synth_key(OSK_ASSET_WORLD, d->world, 0, 0), NULL) != NULL;
}

static void env_enter(void) {
    DR.env_interior = 0;
    if (!A.env_ok) return;
    if (DR.interior) {
        DR.env_interior = osk_env_set_interior(&A.env, DR.interior_cell) == OSK_OK;
        if (!DR.env_interior) OSK_LOGW("app: env has no interior %08x, using the cell's OSKX lighting", (unsigned)DR.interior_cell);
    } else if (osk_env_set_exterior(&A.env, DR.cur_world) != OSK_OK) {
        osk_env_set_exterior(&A.env, A.cfg.world_form_id);
    }
}

/* Performs the switch (screen is black). Returns 0 if the destination is not converted. */
static int travel_switch(const Travel *d) {
    if (!door_dest_exists(d)) {
        OSK_LOGW("app: destination %s %08x not in the mounted paks", d->interior_cell ? "interior" : "world",
                 (unsigned)(d->interior_cell ? d->interior_cell : d->world));
        return 0;
    }
    OskResult r;
    if (d->interior_cell) {
        r = osk_world_open_interior(d->interior_cell);
        col_reset_terrain();
        osk_collision_set_exterior(A.col, 0);
        DR.interior = 1;
        DR.interior_cell = d->interior_cell;
    } else {
        r = OSK_OK;
        if (DR.interior || d->world != osk_world_current_form())
            r = osk_world_open(osk_synth_key(OSK_ASSET_WORLD, d->world, 0, 0));
        col_reset_terrain();
        osk_collision_set_exterior(A.col, 1);
        DR.interior = 0;
        DR.interior_cell = 0;
        DR.cur_world = d->world;
    }
    if (r != OSK_OK) OSK_LOGE("app: location switch failed (%d)", (int)r);
    env_enter();
    osk_player_place(&A.player, d->pos, d->heading);
    A.camera.yaw = d->heading;
    A.camera.pitch = 0;
    A.camera.has_smooth = 0;
    A.snap_pending = 0;
    A.have_last_cam = 0;
    OSK_LOGI("app: entered %s %08x at %.0f %.0f %.0f", DR.interior ? "interior" : "world",
             (unsigned)(DR.interior ? DR.interior_cell : DR.cur_world), (double)d->pos[0], (double)d->pos[1],
             (double)d->pos[2]);
    save_after_switch(); /* U1: restore saved env/camera after env_enter re-rolled the weather */
    return 1;
}

static void travel_begin(const Travel *d) {
    DR.dest = *d;
    DR.phase = OSK_APP_TRANSITION_FADE_OUT;
    DR.t = 0;
}

int osk_app_activate(void) {
    if (DR.phase != OSK_APP_TRANSITION_NONE || !DR.target) return 0;
    const OskDoorLink *l = DR.target;
    Travel d;
    memset(&d, 0, sizeof d);
    d.interior_cell = (l->flags & OSK_DOORLINK_DEST_INTERIOR) ? l->dest_cell_form_id : 0;
    d.world = d.interior_cell ? DR.cur_world : l->dest_world_form_id;
    memcpy(d.pos, l->dest_pos, sizeof d.pos);
    d.heading = l->dest_rot[2];
    OSK_LOGI("app: door %08x -> %s cell %08x (dest door %08x)", (unsigned)l->ref_form_id,
             d.interior_cell ? "interior" : "exterior", (unsigned)l->dest_cell_form_id, (unsigned)l->dest_door_form_id);
    travel_begin(&d);
    return 1;
}

OskResult osk_app_travel(u32 world_form_id, u32 interior_cell, const f32 pos[3], f32 heading) {
    Travel d;
    memset(&d, 0, sizeof d);
    d.world = world_form_id ? world_form_id : DR.cur_world;
    d.interior_cell = interior_cell;
    memcpy(d.pos, pos, sizeof d.pos);
    d.heading = heading;
    if (!door_dest_exists(&d)) return OSK_ERR_NOT_FOUND;
    travel_begin(&d);
    return OSK_OK;
}

static int arrival_ready(void) {
    if (!osk_world_ready_at(A.player.pos)) return 0;
    if (!DR.interior && osk_collision_is_blocked_unloaded(A.col, A.player.pos[0], A.player.pos[1])) return 0;
    return scol_pending_cells() == 0 && SC.waiting == 0 && SC.inflight == 0;
}

/* Advances the transition state machine. Returns 1 while the player must stay frozen. */
static int door_update(const OskInput *in, f32 dt) {
    switch (DR.phase) {
    case OSK_APP_TRANSITION_NONE:
        if (in && (in->pressed & OSK_BTN_CROSS)) osk_app_activate();
        DR.fade = 0;
        return DR.phase != OSK_APP_TRANSITION_NONE;
    case OSK_APP_TRANSITION_FADE_OUT:
        DR.t += dt;
        DR.fade = DR.t / DOOR_FADE_S;
        if (DR.t >= DOOR_FADE_S) {
            DR.fade = 1;
            if (travel_switch(&DR.dest)) {
                DR.phase = OSK_APP_TRANSITION_LOADING;
                DR.load_start_us = osk_time_us();
            } else {
                DR.phase = OSK_APP_TRANSITION_FADE_IN;
            }
            DR.t = 0;
        }
        return 1;
    case OSK_APP_TRANSITION_LOADING: /* completion is checked by door_loading_check() after streaming */
        DR.t += dt;
        DR.fade = 1;
        return 1;
    case OSK_APP_TRANSITION_FADE_IN:
    default:
        DR.t += dt;
        DR.fade = 1.f - DR.t / DOOR_FADE_S;
        if (DR.t >= DOOR_FADE_S) {
            DR.fade = 0;
            DR.phase = OSK_APP_TRANSITION_NONE;
        }
        return DR.phase != OSK_APP_TRANSITION_NONE;
    }
}

/* Called after collision/world streaming for the frame: ends the loading phase once the arrival is solid. */
static void door_loading_check(void) {
    if (DR.phase == OSK_APP_TRANSITION_LOADING) {
        int timeout = (osk_time_us() - DR.load_start_us) > (u64)(DOOR_LOAD_TIMEOUT_S * 1e6f); /* wall clock */
        if (arrival_ready() || timeout) {
            DR.last_load_ms = (u32)((osk_time_us() - DR.load_start_us) / 1000u);
            if (timeout) OSK_LOGW("app: arrival not fully loaded after %.0f s", (double)DOOR_LOAD_TIMEOUT_S);
            OSK_LOGI("app: arrival ready in %u ms (static collision %u instances)", (unsigned)DR.last_load_ms,
                     (unsigned)SC.instances);
            DR.done++;
            DR.phase = OSK_APP_TRANSITION_FADE_IN;
            DR.t = 0;
        }
    }
}

/* ------------------------------------------------------------------ interior lighting & point lights (R1) */
static f32 c255(u8 v) { return (f32)v / 255.f; }

/* Fallback when env.osk lacks the interior: the cell's resolved XCLL/LGTM lighting (OSKX, else the OSKC
 * header colours). Flat fields only (env_valid = 0); the renderer derives the rest. */
static void fill_interior_lighting(OskFrameView *v) {
    const OskWorldCell *cells[1];
    v->env_valid = 0;
    if (!osk_world_ready_cells(cells, 1)) {
        for (int i = 0; i < 3; i++) v->ambient_color[i] = 0.2f, v->sun_color[i] = 0.f, v->fog_color[i] = 0.f;
        v->sun_dir[0] = 0, v->sun_dir[1] = 0, v->sun_dir[2] = 1;
        v->fog_near = 0, v->fog_far = 1e6f;
        return;
    }
    const OskCellHeader *h = cells[0]->hdr;
    const OskCellLighting *L = cells[0]->ext ? &cells[0]->ext->lighting : NULL;
    const u8 *amb = L ? L->ambient : h->ambient, *dir = L ? L->directional : h->directional;
    const u8 *ffar = L ? L->fog_far_color : h->fog_far_color, *fnear = L ? L->fog_near_color : h->fog_near_color;
    for (int i = 0; i < 3; i++) {
        v->ambient_color[i] = c255(amb[i]);
        v->sun_color[i] = c255(dir[i]);
        v->fog_color[i] = c255(ffar[i]);
        v->fog_near_color[i] = c255(fnear[i]);
    }
    f32 az = L ? L->directional_rot[0] : 0.f, el = L ? L->directional_rot[1] : 0.7f;
    v->sun_dir[0] = cosf(el) * sinf(az);
    v->sun_dir[1] = cosf(el) * cosf(az);
    v->sun_dir[2] = sinf(el);
    v->fog_near = L ? L->fog_near : h->fog_near;
    v->fog_far = L ? L->fog_far : h->fog_far;
    if (!(v->fog_far > v->fog_near)) v->fog_far = v->fog_near + 100000.f;
    v->fog_power = L && L->fog_power > 0 ? L->fog_power : 1.f;
    v->fog_max = L && L->fog_max > 0 ? L->fog_max : 1.f;
}

static void fill_point_lights(OskFrameView *v) {
    v->point_light_count = osk_world_pick_lights(v->cam_pos, 1024.f, v->point_lights, 4);
}

/* Darkens everything the renderer lights or tints (fade to black for location changes). */
static void apply_fade(OskFrameView *v, f32 fade) {
    if (fade <= 0.f) return;
    f32 k = fade >= 1.f ? 0.f : 1.f - fade;
    for (int i = 0; i < 3; i++) {
        v->sun_color[i] *= k;
        v->ambient_color[i] *= k;
        v->fog_color[i] *= k;
        v->fog_near_color[i] *= k;
        v->sun_disc[i] *= k;
        for (int j = 0; j < 4; j++) {
            v->ambient_matrix[i][j] *= k;
            v->grade[i][j] *= k;
            v->sky_color[i][j] *= k;
        }
    }
    for (int c = 0; c < 2; c++)
        for (int i = 0; i < 3; i++) v->cloud_color[c][i] *= k;
    for (u32 l = 0; l < v->point_light_count; l++)
        for (int i = 4; i < 7; i++) v->point_lights[l][i] *= k;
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

/* ------------------------------------------------------------------ sky cloud textures (E3 request) */
/* Keeps the current weather's two most opaque cloud layers resident and reports their GPU handles; the Vita main
 * forwards them to osk_gfx_set_sky_textures (osk-sim has no renderer). */
static void sky_textures_frame(OskAppFrame *F) {
    for (u32 k = 0; k < 2; k++) {
        u64 key = (A.env_ok && !F->interior && k < A.env_state.cloud_count) ? A.env_state.clouds[k].texture_key : 0;
        if (key != A.sky_key[k]) {
            if (A.sky_res[k]) osk_res_release(A.sky_res[k]);
            A.sky_res[k] = key ? osk_res_texture_acquire(key, 1e6f) : 0;
            A.sky_key[k] = key;
        }
        F->sky_tex[k] = A.sky_res[k] ? osk_res_texture_gpu(A.sky_res[k]) : 0;
        if (A.sky_res[k]) osk_res_touch(A.sky_res[k], 1e6f);
    }
}

/* ------------------------------------------------------------------ audio */
static void audio_init(void) {
    if (osk_audio_init(NULL) != OSK_OK) { OSK_LOGW("app: audio init failed"); return; }
    /* voices_generic.osk (H3): slice voice lines not in voices.osk; soundscape.osk is mounted by the soundscape (5/8) */
    static const char *packs[] = {"sounds.osk", "music.osk", "voices.osk", "voices_generic.osk"};
    int mounted = 0;
    for (u32 i = 0; i < 4; i++) {
        char path[512];
        snprintf(path, sizeof path, "%s%s", A.cfg.data_root, packs[i]);
        mounted += osk_audio_mount(path) == OSK_OK;
    }
    A.audio_ok = 1;
    OSK_LOGI("app: audio ok, %d/4 packs", mounted);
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
                             .world_form_id = DR.cur_world, .env = A.env_ok ? &A.env_state : NULL,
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
    if (A.env_ok) osk_actors_set_game_time(A.env_state.hour, A.env_state.day); /* F4: day of week for schedules */
    osk_actors_update(&F->view, A.camera.mode == OSK_CAMERA_FREE ? NULL : A.player.pos, A.col, dt);
    osk_actors_build_draws(&F->view, &F->draws);
    OSK_ZONE_END();
}

/* ------------------------------------------------------------------ door autoscript (R1, debug)
 * Opt-in, for emulator/device runs without a controller: if <data_root>autodoor.txt exists it holds
 * "riverwood|whiterun [enter_after_s] [exit_after_s]". The player spawns on that door's exterior marker facing
 * the door (Sleeping Giant Inn 0x133C6 / Breezehome 0x165A8), activates it after enter_after_s seconds of
 * free play, turns around inside after exit_after_s and activates the exit door. Read once at init. */
static struct {
    int on, stage;
    f32 t, enter_s, exit_s, sweep;
    u32 done_seen;
} AS;

static void autoscript_load(OskAppConfig *cfg) {
    char path[512], buf[128];
    OskFile f;
    memset(&AS, 0, sizeof AS);
    snprintf(path, sizeof path, "%sautodoor.txt", cfg->data_root);
    if (osk_file_open(&f, path) != OSK_OK) return;
    s64 n = osk_file_read_at(&f, 0, buf, sizeof buf - 1);
    osk_file_close(&f);
    if (n <= 0) return;
    buf[n] = 0;
    char which[32] = "riverwood";
    float a = 3.f, b = 6.f;
    sscanf(buf, "%31s %f %f", which, &a, &b);
    AS.enter_s = a;
    AS.exit_s = b;
    AS.on = 1;
    if (!strcmp(which, "whiterun")) { /* Breezehome door 0x1A6F9, exterior marker */
        cfg->world_form_id = 0x1A26F;
        cfg->spawn[0] = 21895.f, cfg->spawn[1] = -7884.f, cfg->spawn[2] = -3511.f;
        cfg->spawn_heading = -0.30f + 3.14159265f;
    } else { /* Riverwood: Sleeping Giant Inn door 0x13424, exterior marker */
        cfg->world_form_id = 0x3C;
        cfg->spawn[0] = 23260.f, cfg->spawn[1] = -44476.f, cfg->spawn[2] = -8.f;
        cfg->spawn_heading = -0.84f + 3.14159265f;
    }
    cfg->free_camera = 0;
    OSK_LOGI("autodoor: %s, enter after %.1f s, exit after %.1f s", which, (double)a, (double)b);
}

static void autoscript_frame(f32 dt) {
    if (!AS.on || DR.phase != OSK_APP_TRANSITION_NONE) return;
    AS.t += dt;
    switch (AS.stage) {
    case 0: /* outside, facing the door */
        if (AS.t >= AS.enter_s && osk_app_activate()) {
            OSK_LOGI("autodoor: entering");
            AS.done_seen = DR.done;
            AS.stage = 1;
        }
        break;
    case 1: /* inside: wait, then turn around and look for the exit door */
        if (DR.done == AS.done_seen) break;
        if (AS.t < AS.exit_s) break;
        A.camera.yaw += 3.14159265f;
        A.player.heading = A.camera.yaw;
        AS.stage = 2;
        AS.sweep = 0;
        break;
    case 2:
        if (DR.target && DR.interior) {
            OSK_LOGI("autodoor: leaving through %08x", (unsigned)DR.target_ref);
            osk_app_activate();
            AS.stage = 3;
        } else if ((AS.sweep += dt) > 0.25f) {
            AS.sweep = 0;
            A.camera.yaw += 0.2f;
        }
        break;
    default: break;
    }
    if (AS.stage == 1 && DR.done == AS.done_seen) AS.t = 0; /* count exit time from arrival */
}

/* ------------------------------------------------------------------ quests (Q1) + dialogue (Q2) */
/* The single integration point of engine/quest + engine/dialogue: init (records.osk + scripts.osk, start-game quests,
 * dialogue tables) when dt < 0, otherwise one frame of scripts under the 1.5 ms budget, then dialogue: CROSS with no
 * door targeted talks to the actor in front of the camera (within 200 units, 25 degrees); while talking the D-pad
 * picks a topic, CROSS confirms / skips a line, CIRCLE leaves. Missing paks only disable quests/dialogue. */
static int dialogue_actor_pos(void *user, u32 ref, f32 pos[3]) {
    (void)user;
    OskActorInfo ai;
    for (u32 i = 0; i < 64; i++)
        if (osk_actors_debug_info(i, &ai) && ai.ref_id == ref) { memcpy(pos, ai.pos, 12); return 1; }
    return 0;
}
static int app_ref_state(void *user, u32 form) { /* W2: quest-disabled refs hide in the world */
    (void)user;
    const OskQuestSys *qs = osk_quest_app_sys();
    return qs && osk_quest_ref_disabled(qs, form) ? 1 : -1;
}
static u32 dialogue_traits_npc(void *user, u32 ref) { (void)user; return osk_actors_traits_npc(ref); } /* H3 voice type */
static void quest_step(f32 dt, const OskInput *in) {
    if (dt < 0.f) {
        OskQuestAppConfig qc;
        osk_quest_app_default_config(&qc);
        qc.data_root = A.cfg.data_root;
        qc.world_form_id = A.cfg.world_form_id;
        qc.detail_radius = A.cfg.detail_radius;
        qc.timescale = A.cfg.timescale;
        if (osk_quest_init(&qc) != OSK_OK) { OSK_LOGW("app: quests disabled"); return; }
        osk_world_set_ref_state_fn(app_ref_state, NULL);
        OskDialogueConfig dc;
        osk_dialogue_default_config(&dc);
        dc.actor_position = dialogue_actor_pos;
        dc.actor_traits_npc = dialogue_traits_npc;
        if (osk_dialogue_init(osk_quest_app_sys(), &dc) != OSK_OK) OSK_LOGW("app: dialogue disabled");
        return;
    }
    OSK_ZONE_BEGIN("quest");
    osk_quest_update(dt, A.player.pos, 1500);
    OSK_ZONE_END();
    OskDialogueInput di;
    memset(&di, 0, sizeof di);
    u32 pr = in ? in->pressed : 0;
    di.up = (pr & OSK_BTN_UP) != 0;
    di.down = (pr & OSK_BTN_DOWN) != 0;
    di.confirm = (pr & OSK_BTN_CROSS) != 0;
    di.cancel = (pr & OSK_BTN_CIRCLE) != 0;
    if (!osk_dialogue_active() && (pr & OSK_BTN_CROSS) && !DR.target && DR.phase == OSK_APP_TRANSITION_NONE) {
        f32 fwd[3], eye[3];
        osk_camera_basis(&A.camera, fwd, NULL, NULL);
        memcpy(eye, A.player.pos, sizeof eye);
        u32 best = 0;
        f32 best_d = 200.f;
        OskActorInfo ai;
        for (u32 i = 0; i < 64; i++) {
            if (!osk_actors_debug_info(i, &ai)) continue;
            f32 d[3] = {ai.pos[0] - eye[0], ai.pos[1] - eye[1], 0.f};
            f32 len = sqrtf(d[0] * d[0] + d[1] * d[1]);
            f32 fl = sqrtf(fwd[0] * fwd[0] + fwd[1] * fwd[1]);
            if (len > best_d || len < 1.f || fl < 1e-3f) continue;
            if ((d[0] * fwd[0] + d[1] * fwd[1]) / (len * fl) < 0.906f) continue; /* cos 25 deg */
            best = ai.ref_id;
            best_d = len;
        }
        if (best && osk_dialogue_begin(best)) OSK_LOGI("app: talking to %08x", (unsigned)best);
        di.confirm = 0;
    }
    osk_dialogue_update(dt, &di);
}

/* ------------------------------------------------------------------ init */
OskResult osk_app_init(const OskAppConfig *cfg) {
    memset(&A, 0, sizeof A);
    save_reset(); /* U1 */
    A.cfg = *cfg;
    autoscript_load(&A.cfg);
    cfg = &A.cfg;

    osk_mem_set_budget(OSK_MEM_TEMP, 4u << 20);
    size_t frame_bytes = 2u << 20;
    A.frame_mem = malloc(frame_bytes * 2);
    size_t prof_bytes = 270u * 4096u;
    A.prof_mem = malloc(prof_bytes);
    if (!A.frame_mem || !A.prof_mem) { OSK_LOGE("app: heap exhausted at init"); return OSK_ERR_NOMEM; }
    osk_frame_init(A.frame_mem, frame_bytes * 2);
    osk_prof_init(A.prof_mem, prof_bytes);

    mount("world_tamriel.osk");
    { /* O1: optional static-batch overlay (osk-batch --overlay, osk/world.h v1.4): batched cells + batch meshes, mounted
       * after the world pak so its cells win. Absent = unbatched rendering. */
        char path[512];
        snprintf(path, sizeof path, "%sworld_tamriel_batched.osk", A.cfg.data_root);
        OskFile probe;
        if (osk_file_open(&probe, path) == OSK_OK) { /* probe first: absence is normal, keep the log clean */
            osk_file_close(&probe);
            if (osk_pak_mount(path)) OSK_LOGI("app: mounted %s (static batches)", path);
        }
    }
    mount("world_whiterun.osk"); /* WhiterunWorld (city interior worldspace) */
    mount("interiors.osk");      /* interior OSKC + OSKX */
    mount("meshes.osk");
    mount("textures.osk");
    mount("env.osk");
    mount("collision.osk");      /* OSKH static collision (B4) */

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
    wc.gpu = cfg->gpu; /* W2: tree LOD billboards + water planes (synthetic meshes) */
    if ((r = osk_world_init(&wc)) != OSK_OK) { OSK_LOGE("app: world init failed (%d)", (int)r); return r; }
    if ((r = osk_world_open(osk_synth_key(OSK_ASSET_WORLD, cfg->world_form_id, 0, 0))) != OSK_OK) {
        OSK_LOGE("app: world %08x open failed (%d)", (unsigned)cfg->world_form_id, (int)r);
        return r;
    }

    OskGrassConfig grc; /* W2: procedural grass (OSKG) */
    osk_grass_default_config(&grc);
    grc.gpu = cfg->gpu;
    if (osk_grass_init(&grc) != OSK_OK) OSK_LOGW("app: grass disabled (no memory)");

    env_init_from_pak();
    if (!cfg->no_audio) audio_init();

    OskCollisionConfig cc = {.max_cells = 16, .max_instances = 8192, .max_bucket_nodes = 32768};
    size_t col_bytes = osk_collision_world_size(&cc);
    A.col_mem = malloc(col_bytes);
    A.col = A.col_mem ? osk_collision_world_init(A.col_mem, col_bytes, &cc) : NULL;
    if (!A.col) { OSK_LOGE("app: collision world alloc failed (%u bytes)", (unsigned)col_bytes); return OSK_ERR_NOMEM; }
    osk_collision_set_exterior(A.col, 1);
    osk_mem_track(OSK_MEM_PHYSICS, (ptrdiff_t)col_bytes);
    for (u32 i = 0; i < COL_SLOTS; i++) A.col_slots[i].buf = (u8 *)malloc(COL_PAYLOAD_MAX);
    osk_mem_track(OSK_MEM_PHYSICS, (ptrdiff_t)(COL_SLOTS * COL_PAYLOAD_MAX));
    if ((r = scol_init(cfg->budget_collision_mb)) != OSK_OK) { OSK_LOGE("app: static collision heap alloc failed"); return r; }
    memset(&DR, 0, sizeof DR);
    DR.cur_world = cfg->world_form_id;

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
    quest_step(-1.f, NULL);  /* Q1: quests init (+ Q2 dialogue) */
    if (!cfg->free_camera) { /* hold the player until the spawn cell's static collision is in place */
        DR.phase = OSK_APP_TRANSITION_LOADING;
        DR.load_start_us = osk_time_us();
    }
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

/* W2 capture mode: fixed free camera (eye position, radians as osk-view: yaw 0 = north, clockwise). */
void osk_app_set_camera(const f32 pos[3], f32 yaw, f32 pitch) {
    A.camera.mode = OSK_CAMERA_FREE;
    memcpy(A.camera.pos, pos, sizeof A.camera.pos);
    A.camera.yaw = yaw;
    A.camera.pitch = pitch;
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
    in = pause_filter(in, &dt); /* U1: paused = no input, simulation dt 0 (rendering continues) */
    OskAppFrame *F = &A.frame;
    F->dt = dt;
    osk_frame_next();

    OSK_ZONE_BEGIN("stream");
    osk_stream_pump(1500);
    OSK_ZONE_END();

    OSK_ZONE_BEGIN("game");
    int frozen = door_update(in, dt);
    osk_camera_look(&A.camera, frozen ? NULL : in, dt);
    if (A.camera.mode != OSK_CAMERA_FREE) {
        if (!DR.interior) col_update(A.player.pos, 0);
        scol_update(A.player.pos);
        if (A.snap_pending && snap_to_ground(A.player.pos)) {
            osk_player_place(&A.player, A.player.pos, A.player.heading);
            A.snap_pending = 0;
        }
        A.player.view_yaw = A.camera.yaw;
        if (!frozen) osk_player_update(&A.player, in, dt, A.col);
        osk_camera_update(&A.camera, &A.player, A.col, dt);
    } else {
        scol_update(A.camera.pos);
        osk_camera_free_move(&A.camera, in, dt);
    }
    osk_camera_frame_view(&A.camera, &F->view);
    door_loading_check();
    if (DR.phase == OSK_APP_TRANSITION_NONE) door_find_target(&F->view);
    else DR.target = NULL, DR.target_ref = DR.target_dest = 0;
    autoscript_frame(dt);
    if (DR.interior && !DR.env_interior) {
        fill_interior_lighting(&F->view);
        F->view.time_seconds += dt;
        F->env_active = 0;
        F->hour = A.env_ok ? A.env_state.hour : 12.f;
        if (A.env_ok) osk_env_update(&A.env, dt, &A.env_state); /* keep the clock running */
    } else if (A.env_ok) {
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
    if (DR.interior) F->view.interior = 1;
    else if (!A.env_ok) F->view.interior = 0;
    fill_point_lights(&F->view);
    apply_fade(&F->view, DR.fade);
    OSK_ZONE_END();

    OSK_ZONE_BEGIN("residency");
    sky_textures_frame(F);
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
    OSK_ZONE_BEGIN("grass");
    osk_grass_frame(&F->view, &F->draws, osk_world_mode() == 1 ? osk_world_current_form() : 0);
    OSK_ZONE_END();

    actors_frame(F, dt); /* F3: living NPCs (update + skinned draws) */

    OSK_ZONE_BEGIN("audio");
    audio_frame(&F->view, F->hour);
    OSK_ZONE_END();
    if (!app_paused()) quest_step(dt, in);

    memcpy(F->player_pos, A.player.pos, sizeof F->player_pos);
    u32 cc = 0;
    for (u32 i = 0; i < COL_SLOTS; i++) cc += A.col_slots[i].state == 2;
    F->collision_cells = cc;
    F->interior = (u32)DR.interior;
    F->location_form = DR.interior ? DR.interior_cell : DR.cur_world;
    F->door_target = DR.target_ref;
    F->door_dest_cell = DR.target_dest;
    F->transition = (u32)DR.phase;
    F->fade = DR.fade;
    F->transitions_done = DR.done;
    F->last_load_ms = DR.last_load_ms;
    F->static_instances = SC.instances;
    F->static_cells_pending = scol_pending_cells();
    A.frame_index++;
    return F;
}

const char *osk_app_hud_text(void) {
    const OskWorldStats *w = osk_world_stats();
    OskFrameStats fs;
    osk_prof_get_stats(&fs);
    const OskResStats *r = w->res;
    char door_hud[64];
    if (DR.phase == OSK_APP_TRANSITION_LOADING) snprintf(door_hud, sizeof door_hud, "LOADING...");
    else if (DR.target_ref) snprintf(door_hud, sizeof door_hud, "X: open door -> %08x", (unsigned)DR.target_dest);
    else door_hud[0] = 0;
    snprintf(A.hud, sizeof A.hud,
             "pos %.0f %.0f %.0f  cell %d,%d  %s\n"
             "frame avg %.2f ms  p99 %.2f ms  1%%low %.1f fps\n"
             "cells %u/%u ready  refs vis %u/%u  draws %u (terr %u lod %u)\n"
             "res mesh %u KB  tex %u KB  terr %u KB  pending %u inflight %u\n"
             "world upd %u us  build %u us  colcells %u\n"
             "trees %u blk %u inst (-%u cells)  water %u  ep-hidden %u  grass %u inst %u tris %u chunks (%u far, -%u) build max %u us\n"
             "time %05.2f  weather %08x%s\n"
             "%s %08x  static col %u inst (%u pend)  plights %u  rooms %u/%u (-%u refs)  %s\n%s",
             A.frame.view.cam_pos[0], A.frame.view.cam_pos[1], A.frame.view.cam_pos[2],
             (int)floorf(A.frame.view.cam_pos[0] / OSK_CELL_SIZE), (int)floorf(A.frame.view.cam_pos[1] / OSK_CELL_SIZE),
             A.camera.mode == OSK_CAMERA_FREE ? "free" : (A.camera.mode == OSK_CAMERA_THIRD ? "3rd" : "1st"),
             (double)fs.avg_ms, (double)fs.p99_ms, (double)fs.low1_fps, w->cells_detail_ready, w->cells_active,
             w->refs_visible, w->refs_tested, w->draws, w->draws_terrain, w->draws_lod,
             r ? (unsigned)(r->type[OSK_RES_MESH].resident_bytes >> 10) : 0u,
             r ? (unsigned)(r->type[OSK_RES_TEXTURE].resident_bytes >> 10) : 0u,
             r ? (unsigned)(r->type[OSK_RES_TERRAIN].resident_bytes >> 10) : 0u, r ? r->pending : 0u,
             r ? r->in_flight : 0u, w->update_us, w->build_us, A.frame.collision_cells,
             w->tree_blocks - w->tree_blocks_culled, w->tree_instances, w->tree_cells_hidden, w->water_draws,
             w->refs_hidden_enable, osk_grass_stats()->instances_drawn, osk_grass_stats()->tris_drawn,
             osk_grass_stats()->chunks_drawn, osk_grass_stats()->chunks_far, osk_grass_stats()->chunks_over_budget, osk_grass_stats()->max_build_us,
             (double)A.frame.hour, (unsigned)A.frame.weather_form_id, A.env_ok ? "" : " (no env)",
             DR.interior ? "interior" : "world", (unsigned)A.frame.location_form, (unsigned)A.frame.static_instances,
             (unsigned)A.frame.static_cells_pending, (unsigned)A.frame.view.point_light_count, w->rooms_visible,
             w->rooms_total, w->refs_culled_room, door_hud, osk_quest_hud_text());
    return A.hud;
}

void osk_app_shutdown(void) {
    for (u32 k = 0; k < 2; k++)
        if (A.sky_res[k]) osk_res_release(A.sky_res[k]), A.sky_res[k] = 0;
    osk_actors_shutdown();
    if (A.audio_ok) osk_audio_shutdown();
    osk_dialogue_shutdown();
    osk_quest_shutdown();
    osk_grass_shutdown();
    osk_world_shutdown(); /* fires UNLOADING for every cell: static collision released */
    for (u32 spin = 0; SC.inflight && spin < 20000; spin++) { /* drain collision reads into the heap */
        osk_stream_pump(1000);
        if (SC.inflight) osk_thread_sleep_us(100);
    }
    scol_shutdown();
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

/* ------------------------------------------------------------------ pause / save / load (U1)
 * Pause: osk_app_frame keeps streaming, visibility and rendering inputs alive but feeds no input and a zero
 * simulation dt (player, camera, env clock, weather, actors, door fades) and skips the quest/script step.
 * Save: PLYR + LOCN + ENVT + QUST chunks (engine/save format) plus caller chunks (UI map discoveries).
 * Load: validates the whole image first, applies quest state, then travels to the saved location through the
 * normal loading state (fade, stream, place); env clock/weather selection and camera pitch are restored right
 * after the location switch (env_enter re-rolls the weather). Actors are not persisted (engine/actor has no
 * state API yet: they respawn from the cell data). */
typedef struct SavePlayer {
    f32 pos[3];
    f32 heading;
    f32 cam_yaw, cam_pitch, cam_zoom;
    u32 cam_mode;           /* OskCameraMode */
    f32 free_pos[3];        /* free camera position (cam_mode == FREE) */
    u32 sneaking;
} SavePlayer;

typedef struct SaveLocation {
    u32 world;              /* current/last exterior world */
    u32 interior_cell;      /* 0 = exterior */
} SaveLocation;

typedef struct SaveEnv {
    double hour;
    u32 day;
    f32 timescale;
    u64 seed;
    s64 slot;
    u32 weather, prev_weather; /* form ids (0 = none) */
    f32 transition;
    u32 forced;
    f32 cloud_speed_scale;
    f32 scroll[32][2];
} SaveEnv;

static struct {
    int paused;
    u64 play_us;
    int pending_env, pending_cam;
    SaveEnv env;
    f32 cam_pitch;
} SV;

static void save_reset(void) { memset(&SV, 0, sizeof SV); }
static int app_paused(void) { return SV.paused; }

static const OskInput *pause_filter(const OskInput *in, f32 *dt) {
    static const OskInput none = {0, 0, 0.f, 0.f, 0.f, 0.f};
    if (!SV.paused) {
        SV.play_us += (u64)(*dt * 1e6f);
        return in;
    }
    *dt = 0.f;
    return &none;
}

void osk_app_pause(int paused) { SV.paused = paused != 0; }
int osk_app_is_paused(void) { return SV.paused; }
u64 osk_app_playtime_ms(void) { return SV.play_us / 1000u; }

void osk_app_apply_options(const OskAppOptions *o) {
    if (A.env_ok && o->timescale >= 0.f) osk_env_set_timescale(&A.env, o->timescale);
    A.settings.invert_y = o->invert_y ? 1 : 0;
    if (A.audio_ok) osk_audio_set_category_volume(OSK_SCAT_MUSIC, o->music_volume < 0.f ? 0.f : o->music_volume);
}

static u32 env_weather_form(u32 index) {
    if (!A.env_ok || index >= A.env.hdr->weathers.count) return 0;
    return ((const OskEnvWeather *)(A.env.base + A.env.hdr->weathers.offset))[index].form_id;
}

static int env_weather_index(u32 form, u32 *out) {
    const OskEnvWeather *w = form ? osk_env_find_weather(&A.env, form) : NULL;
    if (!w) return 0;
    *out = (u32)(w - (const OskEnvWeather *)(A.env.base + A.env.hdr->weathers.offset));
    return 1;
}

u32 osk_app_save_state(void *buf, u32 cap, const OskSaveMeta *meta_in, OskAppSaveExtraFn extra, void *user) {
    u64 t0 = osk_time_us();
    OskSaveWriter w;
    osk_save_writer_init(&w, buf, cap);
    /* mid-door: save the destination (the switch has not happened yet) or the arrival */
    int to_dest = DR.phase == OSK_APP_TRANSITION_FADE_OUT;
    SavePlayer p;
    memset(&p, 0, sizeof p);
    memcpy(p.pos, to_dest ? DR.dest.pos : A.player.pos, sizeof p.pos);
    p.heading = to_dest ? DR.dest.heading : A.player.heading;
    p.cam_yaw = to_dest ? DR.dest.heading : A.camera.yaw;
    p.cam_pitch = to_dest ? 0.f : A.camera.pitch;
    p.cam_zoom = A.camera.zoom;
    p.cam_mode = (u32)A.camera.mode;
    memcpy(p.free_pos, A.camera.pos, sizeof p.free_pos);
    p.sneaking = A.player.sneaking;
    osk_save_put(&w, OSK_SAVE_CHUNK_PLAYER, 1, &p, sizeof p);
    SaveLocation l;
    memset(&l, 0, sizeof l);
    l.world = to_dest ? DR.dest.world : DR.cur_world;
    l.interior_cell = to_dest ? DR.dest.interior_cell : (DR.interior ? DR.interior_cell : 0);
    osk_save_put(&w, OSK_SAVE_CHUNK_LOCATION, 1, &l, sizeof l);
    if (A.env_ok) {
        SaveEnv e;
        memset(&e, 0, sizeof e);
        e.hour = A.env.hour;
        e.day = A.env.day;
        e.timescale = A.env.timescale;
        e.seed = A.env.seed;
        e.slot = A.env.slot;
        e.weather = env_weather_form(A.env.current);
        e.prev_weather = env_weather_form(A.env.previous);
        e.transition = A.env.transition;
        e.forced = (u32)A.env.forced;
        e.cloud_speed_scale = A.env.cloud_speed_scale;
        memcpy(e.scroll, A.env.scroll, sizeof e.scroll);
        osk_save_put(&w, OSK_SAVE_CHUNK_ENV, 1, &e, sizeof e);
    }
    OskQuestSys *qs = osk_quest_app_sys();
    if (qs) {
        u32 room = 0;
        u8 *dst = osk_save_begin(&w, OSK_SAVE_CHUNK_QUEST, 1, &room);
        u32 n = dst ? osk_quest_save(qs, dst, room) : 0;
        if (!n) OSK_LOGE("app: quest state does not fit the save buffer (%u bytes left)", (unsigned)room);
        osk_save_end(&w, n);
        if (!n) w.overflow = 1;
    }
    if (extra) extra(user, &w);
    OskSaveMeta m;
    memset(&m, 0, sizeof m);
    if (meta_in) m = *meta_in;
    m.playtime_ms = osk_app_playtime_ms();
    m.world_form = l.world;
    m.interior_cell = l.interior_cell;
    memcpy(m.pos, p.pos, sizeof m.pos);
    m.game_hour = A.env_ok ? (f32)A.env.hour : A.frame.hour;
    m.game_day = A.env_ok ? A.env.day : 0;
    u32 size = osk_save_finish(&w, &m);
    OSK_LOGI("app: save state %u bytes (%u chunks) in %u us%s", (unsigned)size, (unsigned)w.chunks,
             (unsigned)(osk_time_us() - t0), size ? "" : " - BUFFER TOO SMALL");
    return size;
}

/* Interim workaround (interface request to Q1): osk_quest_load only re-applies the globals that differed from the
 * record when the save was made, so globals changed after the save would survive a load. Reset every global to its
 * GLOB record value first (records.osk 'GLOB' table, 8 KB, read once). */
static void save_reset_globals(OskQuestSys *qs) {
    static void *glob;
    static u32 glob_size;
    if (!glob) {
        OskPak *pak = NULL;
        const OskPakEntry *e = osk_assets_find(osk_synth_key(OSK_ASSET_RECORDS, OSK_REC_KIND_TABLE, OSK_FOURCC('G', 'L', 'O', 'B'), 0), &pak);
        if (!e || e->size < sizeof(OskRecTableHeader) || !(glob = malloc(e->size))) return;
        if (osk_pak_read_sync(pak, e, 0, glob, e->size) != (s64)e->size) { free(glob); glob = NULL; return; }
        glob_size = e->size;
    }
    const OskRecTableHeader *h = (const OskRecTableHeader *)glob;
    if (h->magic != OSK_RECORDS_MAGIC || h->row_size < sizeof(OskRecGlob) ||
        (u64)h->keys_offset + h->count * 4ull > glob_size || (u64)h->rows_offset + (u64)h->count * h->row_size > glob_size)
        return;
    const u32 *keys = (const u32 *)((const u8 *)glob + h->keys_offset);
    for (u32 i = 0; i < h->count; i++) {
        const OskRecGlob *g = (const OskRecGlob *)((const u8 *)glob + h->rows_offset + (size_t)i * h->row_size);
        if (osk_quest_global(qs, keys[i]) != g->value) osk_quest_set_global(qs, keys[i], g->value);
    }
}

OskResult osk_app_load_state(const void *data, u32 size) {
    u64 t0 = osk_time_us();
    OskSaveImage img;
    OskResult r = osk_save_parse(data, size, &img);
    if (r != OSK_OK) { OSK_LOGW("app: save rejected (%d)", (int)r); return r; }
    u32 psz = 0, lsz = 0, esz = 0, qsz = 0;
    const SavePlayer *pp = (const SavePlayer *)osk_save_find(&img, OSK_SAVE_CHUNK_PLAYER, &psz, NULL);
    const SaveLocation *lp = (const SaveLocation *)osk_save_find(&img, OSK_SAVE_CHUNK_LOCATION, &lsz, NULL);
    const SaveEnv *ep = (const SaveEnv *)osk_save_find(&img, OSK_SAVE_CHUNK_ENV, &esz, NULL);
    const void *qp = osk_save_find(&img, OSK_SAVE_CHUNK_QUEST, &qsz, NULL);
    if (!pp || psz < sizeof(SavePlayer) || !lp || lsz < sizeof(SaveLocation)) return OSK_ERR_FORMAT;
    SavePlayer p;
    SaveLocation l;
    memcpy(&p, pp, sizeof p); /* chunk payloads are only 4-byte aligned */
    memcpy(&l, lp, sizeof l);
    Travel d;
    memset(&d, 0, sizeof d);
    d.world = l.world ? l.world : A.cfg.world_form_id;
    d.interior_cell = l.interior_cell;
    memcpy(d.pos, p.pos, sizeof d.pos);
    d.heading = p.heading;
    if (!door_dest_exists(&d)) {
        OSK_LOGW("app: saved location %08x/%08x is not in the mounted paks", (unsigned)l.world, (unsigned)l.interior_cell);
        return OSK_ERR_NOT_FOUND;
    }
    OskQuestSys *qs = osk_quest_app_sys();
    if (qs && qp) save_reset_globals(qs);
    if (qs && qp && osk_quest_load(qs, qp, qsz) != OSK_OK) {
        OSK_LOGW("app: quest state in the save is invalid; quests keep their current state");
        r = OSK_ERR_FORMAT;
    }
    SV.pending_env = 0;
    if (A.env_ok && ep && esz >= sizeof(SaveEnv)) {
        memcpy(&SV.env, ep, sizeof SV.env);
        SV.pending_env = 1;
    }
    SV.pending_cam = 1;
    SV.cam_pitch = p.cam_pitch;
    SV.play_us = img.hdr->playtime_ms * 1000u;
    A.camera.zoom = p.cam_zoom;
    A.player.sneaking = (u8)(p.sneaking != 0);
    if (p.cam_mode == OSK_CAMERA_FREE) {
        A.camera.mode = OSK_CAMERA_FREE;
        memcpy(A.camera.pos, p.free_pos, sizeof A.camera.pos);
    } else {
        A.camera.mode = p.cam_mode == OSK_CAMERA_THIRD ? OSK_CAMERA_THIRD : OSK_CAMERA_FIRST;
    }
    if (d.interior_cell) DR.cur_world = d.world; /* exterior world to return to (travel_switch keeps it for interiors) */
    travel_begin(&d);
    DR.t = DOOR_FADE_S; /* the menu already covered the screen: switch on the next frame */
    OSK_LOGI("app: loading save (%u bytes) -> %s %08x at %.0f %.0f %.0f, parse+apply %u us", (unsigned)size,
             d.interior_cell ? "interior" : "world", (unsigned)(d.interior_cell ? d.interior_cell : d.world),
             (double)d.pos[0], (double)d.pos[1], (double)d.pos[2], (unsigned)(osk_time_us() - t0));
    return r == OSK_ERR_FORMAT ? OSK_ERR_FORMAT : OSK_OK;
}

static void save_after_switch(void) {
    if (SV.pending_env && A.env_ok) {
        const SaveEnv *e = &SV.env;
        u32 cur = 0, prev = 0;
        A.env.hour = e->hour >= 0.0 && e->hour < 24.0 ? e->hour : 12.0;
        A.env.day = e->day;
        A.env.timescale = e->timescale;
        A.env.seed = e->seed;
        if (env_weather_index(e->weather, &cur)) {
            if (!env_weather_index(e->prev_weather, &prev)) prev = cur;
            A.env.current = cur;
            A.env.previous = prev;
            A.env.transition = e->transition;
            A.env.slot = e->slot;
            A.env.forced = (int)e->forced;
        } /* else: weather not in this env.osk -> keep the fresh roll for the saved hour */
        A.env.cloud_speed_scale = e->cloud_speed_scale;
        memcpy(A.env.scroll, e->scroll, sizeof A.env.scroll);
        osk_env_evaluate(&A.env, &A.env_state);
    }
    if (SV.pending_cam) A.camera.pitch = SV.cam_pitch;
    SV.pending_env = SV.pending_cam = 0;
}
