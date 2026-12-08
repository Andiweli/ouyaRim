/* engine/actor: see actor.h. Owner: Agent F3. */
#include "actor/actor.h"

#include <osk/actors.h>
#include <osk/hash.h>
#include <osk/mesh.h>
#include <osk/skin.h>
#include <osk/world.h>

#include <math.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "anim/anim.h"
#include "asset/pak.h"
#include "asset/resource.h"
#include "asset/stream.h"
#include "core/frame.h"
#include "core/heap.h"
#include "core/jobs.h"
#include "core/log.h"
#include "core/mem.h"
#include "core/profile.h"
#include "game/collision.h"

#define MAX_ACTORS 64
#define MAX_SETS 8
#define MAX_MESHES 8          /* skinned meshes per actor */
#define MAX_BONES 128         /* skeleton bones per actor (humans 99) */
#define MAX_JOBS 8
#define SKIN_SLOTS 192
#define SKIN_HEAP_BYTES (1024u * 1024u)
#define SPAWN_CANDIDATES 128

/* ------------------------------------------------------------------ animation sets (per skeleton) */
typedef struct AnimSetDesc {
    const char *skeleton;
    const char *idle[3];
    const char *walk[3];
} AnimSetDesc;

/* Clip choice per skeleton. First key present in the mounted paks wins. */
static const AnimSetDesc kSetDescs[] = {
    {"meshes/actors/character/character assets/skeleton.hkx",
     {"meshes/actors/character/animations/male/mt_idle.hkx", "meshes/actors/character/animations/mt_idle.hkx", NULL},
     {"meshes/actors/character/animations/male/mt_walkforward.hkx", "meshes/actors/character/animations/mt_walkforward.hkx", NULL}},
    {"meshes/actors/character/character assets female/skeleton_female.hkx",
     {"meshes/actors/character/animations/female/mt_idle.hkx", "meshes/actors/character/animations/mt_idle.hkx", NULL},
     {"meshes/actors/character/animations/female/mt_walkforward.hkx", "meshes/actors/character/animations/mt_walkforward.hkx", NULL}},
    {"meshes/actors/canine/character assets wolf/skeleton.hkx",
     {"meshes/actors/canine/animations/wolf/mt_idle.hkx", "meshes/actors/canine/animations/mt_idle_wolf.hkx",
      "meshes/actors/canine/animations/mt_idle.hkx"},
     {"meshes/actors/canine/animations/wolf/walkforward.hkx", "meshes/actors/canine/animations/walkforward_wolf.hkx",
      "meshes/actors/canine/animations/walkforward.hkx"}},
    {"meshes/actors/draugr/character assets/skeleton.hkx",
     {"meshes/actors/draugr/animations/mt_idle.hkx", NULL, NULL},
     {"meshes/actors/draugr/animations/mt_walkforward.hkx", "meshes/actors/draugr/animations/walkforward.hkx", NULL}},
};

typedef struct AnimSet {
    u64 skel_key;
    int ok;
    OskAnimSkeleton skel;
    OskAnimClip idle, walk;
    int have_walk;
    void *mem[3];
} AnimSet;

/* ------------------------------------------------------------------ skin cache (CPU side of a skinned mesh) */
enum { SKIN_FREE = 0, SKIN_HDR, SKIN_DATA, SKIN_READY, SKIN_FAILED, SKIN_RETRY };

typedef struct SkinSlot {
    u64 key;
    u8 set;
    u8 state;
    u16 submesh_count;
    u32 refs;
    u32 entries;              /* palette_index_count */
    u32 skin_off, skin_size;
    OskMeshHeader hdr;        /* header read target */
    u8 *raw;                  /* skin section read target (freed once parsed) */
    OskSkinSubmesh *subs;     /* [submesh_count] */
    u16 *entry_skel;          /* [entries] skeleton bone per palette entry */
    OskAnimMat34 *entry_inv;  /* [entries] inverse bind per palette entry */
    u32 unmapped;             /* mesh bones whose name is not in the skeleton (bound to root) */
} SkinSlot;

/* ------------------------------------------------------------------ actors */
enum { MODE_IDLE = 0, MODE_WALK = 1, MODE_FACE = 2 };

typedef struct Actor {
    u32 ref_id, npc_id;
    u8 active, set, mode, on_terrain;
    u8 visible, anim_due, model_valid, mesh_count;
    f32 pos[3], home[3], heading, scale, radius;
    f32 target[2], timer, walk_w, dist;
    f32 t_idle, t_walk;
    u32 rng;
    u32 last_anim_frame;
    OskResMesh res[MAX_MESHES];
    s16 skin[MAX_MESHES];
    OskAnimMat34 *pal[MAX_MESHES]; /* this frame's palettes (frame memory), NULL = not drawn */
    OskAnimMat34 *model;           /* MAX_BONES persistent model matrices */
} Actor;

typedef struct JobBatch {
    u32 first, count;
    OskAnimPose *pa, *pb;
    u64 us;
    u32 animated, bones;
} JobBatch;

static struct {
    int ok;
    OskActorConfig cfg;
    void *achr, *npca, *actc;
    u32 achr_size, npca_size, actc_size;
    AnimSet sets[MAX_SETS];
    u32 set_count;
    SkinSlot skins[SKIN_SLOTS];
    void *heap_mem;
    OskHeap *heap;
    Actor actors[MAX_ACTORS];
    OskAnimMat34 *model_mem;
    OskAnimPose *poses;
    JobBatch batches[MAX_JOBS];
    u32 frame;
    OskActorStats stats;
    size_t tracked;
} G;

/* ------------------------------------------------------------------ helpers */
static u64 rtab(u32 fourcc) { return osk_synth_key(OSK_ASSET_RECORDS, OSK_REC_KIND_TABLE, fourcc, 0); }

static void *load_payload(u64 key, u32 *size_out) {
    OskPak *pak = NULL;
    const OskPakEntry *e = osk_assets_find(key, &pak);
    if (!e) return NULL;
    void *p = malloc(e->size + 16);
    if (!p) return NULL;
    if (osk_pak_read_sync(pak, e, 0, p, e->size) != (s64)e->size) { free(p); return NULL; }
    G.tracked += e->size;
    if (size_out) *size_out = e->size;
    return p;
}

static u32 rng_next(u32 *s) {
    u32 x = *s;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    *s = x ? x : 0x9E3779B9u;
    return *s;
}
static f32 rng_f(u32 *s) { return (f32)(rng_next(s) >> 8) * (1.0f / 16777216.0f); }

static f32 wrap_pi(f32 a) {
    while (a > 3.14159265f) a -= 6.28318531f;
    while (a < -3.14159265f) a += 6.28318531f;
    return a;
}

static const OskRecActorRef *achr_row(u32 id) { return G.achr ? (const OskRecActorRef *)osk_rec_find(G.achr, id) : NULL; }
static const OskRecNpcLook *look_row(u32 id) { return G.npca ? (const OskRecNpcLook *)osk_rec_find(G.npca, id) : NULL; }

static const OskAnimClip *clip_try(const char *const *names, void **mem, OskAnimClip *out, const OskAnimSkeleton *s) {
    for (int i = 0; i < 3 && names[i]; i++) {
        u32 size = 0;
        void *p = load_payload(osk_path_key(names[i]), &size);
        if (!p) continue;
        if (osk_anim_clip_bind(out, p, size) == OSK_OK && osk_anim_clip_matches(out, s)) { *mem = p; return out; }
        free(p);
    }
    return NULL;
}

/* Returns the set index for a skeleton .hkx key, loading it on first use (init only). -1 = unavailable. */
static int set_for(u64 skel_key, int load) {
    for (u32 i = 0; i < G.set_count; i++)
        if (G.sets[i].skel_key == skel_key) return G.sets[i].ok ? (int)i : -1;
    const AnimSetDesc *d = NULL;
    for (u32 i = 0; i < sizeof kSetDescs / sizeof kSetDescs[0]; i++)
        if (osk_path_key(kSetDescs[i].skeleton) == skel_key) d = &kSetDescs[i];
    if (!d || !load || G.set_count >= MAX_SETS) return -1; /* no clip table for this skeleton (creatures, beast races) */
    AnimSet *S = &G.sets[G.set_count++];
    memset(S, 0, sizeof *S);
    S->skel_key = skel_key;
    u32 size = 0;
    S->mem[0] = load_payload(skel_key, &size);
    if (!S->mem[0] || osk_anim_skeleton_bind(&S->skel, S->mem[0], size) != OSK_OK || S->skel.bone_count > MAX_BONES) {
        OSK_LOGW("actor: skeleton %s missing/invalid in anims.osk", d->skeleton);
        return -1;
    }
    if (!clip_try(d->idle, &S->mem[1], &S->idle, &S->skel)) {
        OSK_LOGW("actor: no idle clip for %s", d->skeleton);
        return -1;
    }
    S->have_walk = clip_try(d->walk, &S->mem[2], &S->walk, &S->skel) != NULL;
    S->ok = 1;
    OSK_LOGI("actor: anim set %s (%u bones, idle %.2fs, walk %s)", d->skeleton, S->skel.bone_count, (double)S->idle.duration,
             S->have_walk ? "yes" : "no");
    return (int)(S - G.sets);
}

/* ------------------------------------------------------------------ skin cache */
static void skin_parse(SkinSlot *s) {
    const u8 *raw = s->raw;
    u32 base = s->skin_off, n = s->skin_size;
    const OskSkinHeader *sh = (const OskSkinHeader *)raw;
    AnimSet *S = &G.sets[s->set];
    if (sh->magic != OSK_SKIN_MAGIC || sh->submesh_count != s->hdr.submesh_count ||
        sh->bone_name_offset < base || sh->inv_bind_offset < base || sh->palette_offset < base ||
        sh->palette_index_offset < base || sh->palette_index_offset - base + 2u * sh->palette_index_count > n ||
        sh->palette_offset - base + 12u * sh->submesh_count > n || sh->inv_bind_offset - base + 48u * sh->bone_count > n ||
        sh->bone_name_offset - base + 4u * sh->bone_count > n) {
        s->state = SKIN_FAILED;
        return;
    }
    s->submesh_count = sh->submesh_count;
    s->entries = sh->palette_index_count;
    s->subs = (OskSkinSubmesh *)osk_heap_alloc(G.heap, sizeof(OskSkinSubmesh) * s->submesh_count, 4);
    s->entry_skel = (u16 *)osk_heap_alloc(G.heap, 2u * s->entries + 2, 4);
    s->entry_inv = (OskAnimMat34 *)osk_heap_alloc(G.heap, sizeof(OskAnimMat34) * s->entries + 4, 16);
    if (!s->subs || !s->entry_skel || !s->entry_inv) { s->state = SKIN_FAILED; return; }
    memcpy(s->subs, raw + (sh->palette_offset - base), sizeof(OskSkinSubmesh) * s->submesh_count);
    const u16 *mesh_bone = (const u16 *)(raw + (sh->palette_index_offset - base));
    const u32 *name_off = (const u32 *)(raw + (sh->bone_name_offset - base));
    const f32 *inv = (const f32 *)(raw + (sh->inv_bind_offset - base));
    u16 root = S->skel.hdr->root_bone < S->skel.bone_count ? S->skel.hdr->root_bone : 0;
    s->unmapped = 0;
    for (u32 j = 0; j < s->entries; j++) {
        u32 b = mesh_bone[j];
        u16 skel = root;
        if (b < sh->bone_count && name_off[b] >= base && name_off[b] - base < n) {
            const char *nm = (const char *)(raw + (name_off[b] - base));
            int k = osk_anim_skeleton_find(&S->skel, osk_anim_name_hash(nm));
            if (k >= 0) skel = (u16)k;
            else s->unmapped++;
        }
        s->entry_skel[j] = skel;
        memcpy(s->entry_inv[j], b < sh->bone_count ? inv + b * 12 : inv, sizeof(OskAnimMat34));
    }
    osk_heap_free(G.heap, s->raw);
    s->raw = NULL;
    s->state = SKIN_READY;
}

static void skin_data_done(void *user, OskStreamId id, OskResult r, void *dst, u32 size) {
    SkinSlot *s = (SkinSlot *)user;
    (void)id; (void)dst; (void)size;
    if (s->state != SKIN_DATA) return;
    if (r != OSK_OK) { s->state = SKIN_FAILED; return; }
    skin_parse(s);
}

static void skin_hdr_done(void *user, OskStreamId id, OskResult r, void *dst, u32 size) {
    SkinSlot *s = (SkinSlot *)user;
    (void)id; (void)dst; (void)size;
    if (s->state != SKIN_HDR) return;
    const OskPakEntry *e = osk_assets_find(s->key, NULL);
    if (r != OSK_OK || !e || s->hdr.magic != OSK_MESH_MAGIC || !(s->hdr.flags & OSK_MESH_F_SKINNED) ||
        s->hdr.vertex_format != OSK_VF_SKINNED || s->hdr.reserved[0] == 0 || s->hdr.reserved[0] >= e->size) {
        s->state = SKIN_FAILED;
        return;
    }
    s->skin_off = s->hdr.reserved[0];
    s->skin_size = e->size - s->skin_off;
    s->raw = (u8 *)osk_heap_alloc(G.heap, s->skin_size, 16);
    if (!s->raw) { s->state = SKIN_FAILED; return; }
    s->state = SKIN_DATA;
    if (!osk_stream_request_range(s->key, s->skin_off, s->raw, s->skin_size, 0x7ffffe00u, skin_data_done, s)) {
        osk_heap_free(G.heap, s->raw);
        s->raw = NULL;
        s->state = SKIN_RETRY; /* stream pool full: re-issued by skin_pump */
    }
}

static void skin_issue_hdr(SkinSlot *s) {
    s->state = SKIN_HDR;
    memset(&s->hdr, 0, sizeof s->hdr);
    if (!osk_stream_request_range(s->key, 0, &s->hdr, sizeof s->hdr, 0x7ffffe00u, skin_hdr_done, s)) s->state = SKIN_RETRY;
}

static s16 skin_acquire(u64 key, u8 set) {
    s16 free_i = -1;
    for (u32 i = 0; i < SKIN_SLOTS; i++) {
        SkinSlot *s = &G.skins[i];
        if (s->state != SKIN_FREE && s->key == key && s->set == set) { s->refs++; return (s16)i; }
        if (s->state == SKIN_FREE && free_i < 0) free_i = (s16)i;
    }
    if (free_i < 0) {  /* evict an unreferenced slot */
        for (u32 i = 0; i < SKIN_SLOTS && free_i < 0; i++) {
            SkinSlot *s = &G.skins[i];
            if (s->refs == 0 && (s->state == SKIN_READY || s->state == SKIN_FAILED)) {
                if (s->subs) osk_heap_free(G.heap, s->subs);
                if (s->entry_skel) osk_heap_free(G.heap, s->entry_skel);
                if (s->entry_inv) osk_heap_free(G.heap, s->entry_inv);
                memset(s, 0, sizeof *s);
                free_i = (s16)i;
            }
        }
    }
    if (free_i < 0) return -1;
    SkinSlot *s = &G.skins[free_i];
    memset(s, 0, sizeof *s);
    s->key = key;
    s->set = set;
    s->refs = 1;
    if (!osk_assets_find(key, NULL)) { s->state = SKIN_FAILED; return free_i; }
    skin_issue_hdr(s);
    return free_i;
}

static void skin_pump(void) {  /* re-issue requests refused by a full stream pool */
    for (u32 i = 0; i < SKIN_SLOTS; i++) {
        SkinSlot *s = &G.skins[i];
        if (s->state == SKIN_RETRY) skin_issue_hdr(s);
    }
}

/* ------------------------------------------------------------------ spawn / despawn */
static f32 ground_z(const OskCollisionWorld *col, f32 x, f32 y, f32 z_hint, int *ok) {
    *ok = 0;
    if (!col) return z_hint;
    f32 z, n[3];
    if (osk_collision_terrain_height(col, x, y, &z, n)) { *ok = 1; return z; }
    return z_hint;
}

static void actor_release(Actor *a) {
    for (u32 m = 0; m < a->mesh_count; m++) {
        if (a->res[m]) osk_res_release(a->res[m]);
        if (a->skin[m] >= 0 && G.skins[a->skin[m]].refs) G.skins[a->skin[m]].refs--;
    }
    OskAnimMat34 *model = a->model;
    memset(a, 0, sizeof *a);
    a->model = model;
}

static int actor_spawn(Actor *a, u32 ref_id, const OskRecActorRef *r, const OskRecNpcLook *L, int set,
                       const OskCollisionWorld *col) {
    OskAnimMat34 *model = a->model;
    memset(a, 0, sizeof *a);
    a->model = model;
    a->ref_id = ref_id;
    a->npc_id = r->npc;
    a->set = (u8)set;
    memcpy(a->pos, r->pos, sizeof a->pos);
    memcpy(a->home, r->pos, sizeof a->home);
    a->heading = r->rot[2];
    a->scale = r->scale * (L->height > 0.f ? L->height : 1.f);
    a->radius = 100.f * a->scale;
    a->rng = ref_id * 2654435761u + 1u;
    a->timer = 1.f + 4.f * rng_f(&a->rng);
    a->t_idle = rng_f(&a->rng) * G.sets[set].idle.duration;
    int ok = 0;
    f32 gz = ground_z(col, a->pos[0], a->pos[1], a->pos[2], &ok);
    a->on_terrain = ok && fabsf(gz - a->pos[2]) < 24.f;
    if (a->on_terrain) a->pos[2] = gz;
    const u32 *ml = osk_rec_list(G.npca, L->meshes, 4);
    u32 n = L->meshes.count < MAX_MESHES ? L->meshes.count : MAX_MESHES;
    for (u32 i = 0; i < n; i++) {
        u64 key = (u64)ml[i * 4] | ((u64)ml[i * 4 + 1] << 32);
        a->res[a->mesh_count] = osk_res_mesh_acquire(key, 1.0f);
        a->skin[a->mesh_count] = skin_acquire(key, (u8)set);
        a->mesh_count++;
    }
    a->active = 1;
    return 1;
}

static int is_spawned(u32 ref_id) {
    for (u32 i = 0; i < G.cfg.max_actors; i++)
        if (G.actors[i].active && G.actors[i].ref_id == ref_id) return 1;
    return 0;
}

typedef struct Cand { u32 id; f32 d2; } Cand;

static void spawn_update(const f32 cam[3], const OskCollisionWorld *col) {
    f32 sr2 = G.cfg.spawn_radius * G.cfg.spawn_radius, dr2 = G.cfg.despawn_radius * G.cfg.despawn_radius;
    for (u32 i = 0; i < G.cfg.max_actors; i++) {
        Actor *a = &G.actors[i];
        if (!a->active) continue;
        f32 dx = a->pos[0] - cam[0], dy = a->pos[1] - cam[1];
        if (dx * dx + dy * dy > dr2) actor_release(a);
    }
    if (!G.actc) return;
    Cand cand[SPAWN_CANDIDATES];
    u32 nc = 0;
    s32 R = (s32)ceilf(G.cfg.spawn_radius / OSK_CELL_SIZE);
    s32 cgx = (s32)floorf(cam[0] / OSK_CELL_SIZE), cgy = (s32)floorf(cam[1] / OSK_CELL_SIZE);
    for (s32 gy = cgy - R; gy <= cgy + R; gy++) {
        for (s32 gx = cgx - R; gx <= cgx + R; gx++) {
            const OskRecList *l = (const OskRecList *)osk_rec_find(G.actc, osk_rec_grid_key(gx, gy));
            if (!l) continue;
            const u32 *ids = osk_rec_list(G.actc, *l, 1);
            for (u32 k = 0; k < l->count; k++) {
                const OskRecActorRef *r = achr_row(ids[k]);
                if (!r || !(r->flags & OSK_ACTOR_F_DEFAULT_ENABLED) || !(r->flags & OSK_ACTOR_F_HAS_LOOK)) continue;
                f32 dx = r->pos[0] - cam[0], dy = r->pos[1] - cam[1], d2 = dx * dx + dy * dy;
                if (d2 > sr2 || is_spawned(ids[k])) continue;
                if (nc < SPAWN_CANDIDATES) { cand[nc].id = ids[k]; cand[nc].d2 = d2; nc++; }
            }
        }
    }
    /* nearest first (insertion sort, nc small) */
    for (u32 i = 1; i < nc; i++) {
        Cand c = cand[i];
        u32 j = i;
        while (j > 0 && cand[j - 1].d2 > c.d2) { cand[j] = cand[j - 1]; j--; }
        cand[j] = c;
    }
    u32 spawned = 0;
    for (u32 i = 0; i < nc && spawned < 4; i++) { /* at most 4 spawns per frame (mesh acquire + skin reads) */
        const OskRecActorRef *r = achr_row(cand[i].id);
        const OskRecNpcLook *L = look_row(r->npc);
        if (!L) continue;
        int set = set_for(L->skeleton_hkx_key, 0);
        if (set < 0) continue;
        Actor *slot = NULL;
        for (u32 k = 0; k < G.cfg.max_actors && !slot; k++)
            if (!G.actors[k].active) slot = &G.actors[k];
        if (!slot) { /* pool full: replace the farthest actor if clearly farther */
            f32 worst = 0.f;
            for (u32 k = 0; k < G.cfg.max_actors; k++) {
                Actor *a = &G.actors[k];
                f32 dx = a->pos[0] - cam[0], dy = a->pos[1] - cam[1], d2 = dx * dx + dy * dy;
                if (d2 > worst) { worst = d2; slot = a; }
            }
            if (!slot || sqrtf(worst) < sqrtf(cand[i].d2) + 512.f) break;
            actor_release(slot);
        }
        actor_spawn(slot, cand[i].id, r, L, set, col);
        spawned++;
    }
}

/* ------------------------------------------------------------------ behaviour */
static void behave(Actor *a, const f32 player[3], const OskCollisionWorld *col, f32 dt) {
    const AnimSet *S = &G.sets[a->set];
    f32 px = player[0] - a->pos[0], py = player[1] - a->pos[1];
    f32 pd = sqrtf(px * px + py * py);
    if (pd < G.cfg.face_player_radius && fabsf(player[2] - a->pos[2]) < 256.f) a->mode = MODE_FACE;
    f32 want_w = 0.f;
    switch (a->mode) {
    case MODE_IDLE:
        a->timer -= dt;
        if (a->timer <= 0.f) {
            if (!a->on_terrain || !col || !S->have_walk || G.cfg.wander_radius <= 0.f) { a->timer = 5.f; break; }
            f32 ang = rng_f(&a->rng) * 6.2831853f, rad = (0.3f + 0.7f * rng_f(&a->rng)) * G.cfg.wander_radius;
            f32 tx = a->home[0] + sinf(ang) * rad, ty = a->home[1] + cosf(ang) * rad;
            f32 dir[3] = {tx - a->pos[0], ty - a->pos[1], 0.f};
            f32 len = sqrtf(dir[0] * dir[0] + dir[1] * dir[1]);
            f32 o[3] = {a->pos[0], a->pos[1], a->pos[2] + 48.f * a->scale};
            OskRayHit hit;
            int ok = 0;
            f32 tz = ground_z(col, tx, ty, a->pos[2], &ok);
            if (len < 32.f || !ok || fabsf(tz - a->pos[2]) > len * 0.6f ||
                osk_collision_raycast(col, o, dir, len + 32.f, &hit)) {
                a->timer = 0.5f + rng_f(&a->rng); /* blocked or steep: try another target soon */
                break;
            }
            a->target[0] = tx;
            a->target[1] = ty;
            a->mode = MODE_WALK;
        }
        break;
    case MODE_WALK: {
        f32 dx = a->target[0] - a->pos[0], dy = a->target[1] - a->pos[1];
        f32 d = sqrtf(dx * dx + dy * dy);
        if (d < 24.f) { a->mode = MODE_IDLE; a->timer = 3.f + 6.f * rng_f(&a->rng); break; }
        f32 dh = wrap_pi(atan2f(dx, dy) - a->heading), turn = 2.5f * dt;
        a->heading = wrap_pi(a->heading + (dh > turn ? turn : dh < -turn ? -turn : dh));
        want_w = fabsf(dh) < 1.2f ? 1.f : 0.3f;
        break;
    }
    case MODE_FACE: {
        f32 dh = wrap_pi(atan2f(px, py) - a->heading), turn = 3.0f * dt;
        a->heading = wrap_pi(a->heading + (dh > turn ? turn : dh < -turn ? -turn : dh));
        if (pd > G.cfg.face_player_radius * 1.3f) { a->mode = MODE_IDLE; a->timer = 2.f + 3.f * rng_f(&a->rng); }
        break;
    }
    }
    f32 k = dt * 4.f;
    a->walk_w += (want_w - a->walk_w) * (k > 1.f ? 1.f : k);
    if (a->walk_w < 0.01f && want_w == 0.f) a->walk_w = 0.f;
    /* clocks + root motion */
    a->t_idle = osk_anim_time(&S->idle, a->t_idle + dt, 1);
    if (S->have_walk && a->walk_w > 0.f) {
        f32 dpos[3] = {0, 0, 0}, dyaw = 0.f;
        osk_anim_root_motion(&S->walk, &S->skel, a->t_walk, dt, 1, dpos, &dyaw);
        f32 fwd = dpos[1];
        if (fabsf(fwd) < 1e-4f) fwd = 80.f * dt; /* clip without root motion: Skyrim walk speed */
        fwd *= a->walk_w * a->scale;
        a->t_walk = osk_anim_time(&S->walk, a->t_walk + dt, 1);
        f32 sx = sinf(a->heading), cy = cosf(a->heading);
        f32 nx = a->pos[0] + sx * fwd, ny = a->pos[1] + cy * fwd;
        OskRayHit hit;
        f32 o[3] = {a->pos[0], a->pos[1], a->pos[2] + 40.f * a->scale}, dir[3] = {sx, cy, 0.f};
        int ok = 0;
        f32 gz = ground_z(col, nx, ny, a->pos[2], &ok);
        if (!ok || (col && osk_collision_raycast(col, o, dir, fwd + 24.f, &hit))) {
            a->mode = MODE_IDLE; /* obstacle or unloaded terrain ahead */
            a->timer = 1.f + 2.f * rng_f(&a->rng);
            a->walk_w = 0.f;
        } else {
            a->pos[0] = nx;
            a->pos[1] = ny;
            a->pos[2] = gz;
        }
    }
}

/* ------------------------------------------------------------------ visibility */
static int sphere_visible(const OskFrameView *v, const f32 c[3], f32 r) {
    const f32 *m = v->view_proj;
    f32 cx = m[0] * c[0] + m[1] * c[1] + m[2] * c[2] + m[3];
    f32 cy = m[4] * c[0] + m[5] * c[1] + m[6] * c[2] + m[7];
    f32 cz = m[8] * c[0] + m[9] * c[1] + m[10] * c[2] + m[11];
    f32 cw = m[12] * c[0] + m[13] * c[1] + m[14] * c[2] + m[15];
    /* plane distances scaled by the row norms (conservative: |row| bound) */
    f32 nl = sqrtf((m[12] + m[0]) * (m[12] + m[0]) + (m[13] + m[1]) * (m[13] + m[1]) + (m[14] + m[2]) * (m[14] + m[2]));
    f32 nr = sqrtf((m[12] - m[0]) * (m[12] - m[0]) + (m[13] - m[1]) * (m[13] - m[1]) + (m[14] - m[2]) * (m[14] - m[2]));
    f32 nb = sqrtf((m[12] + m[4]) * (m[12] + m[4]) + (m[13] + m[5]) * (m[13] + m[5]) + (m[14] + m[6]) * (m[14] + m[6]));
    f32 nt = sqrtf((m[12] - m[4]) * (m[12] - m[4]) + (m[13] - m[5]) * (m[13] - m[5]) + (m[14] - m[6]) * (m[14] - m[6]));
    f32 nn = sqrtf(m[8] * m[8] + m[9] * m[9] + m[10] * m[10]);
    if (cw + cx < -r * nl || cw - cx < -r * nr || cw + cy < -r * nb || cw - cy < -r * nt) return 0;
    if (cz < -r * (nn > 0.f ? nn : 1.f) - 1.f) return 0; /* behind the near plane (z in [0,w]) */
    return 1;
}

/* ------------------------------------------------------------------ animation jobs */
static void anim_job(void *arg) {
    JobBatch *b = (JobBatch *)arg;
    u64 t0 = osk_time_us();
    b->animated = b->bones = 0;
    for (u32 i = b->first; i < b->first + b->count; i++) {
        Actor *a = &G.actors[i];
        if (!a->active) continue;
        const AnimSet *S = &G.sets[a->set];
        if (a->anim_due) {
            osk_anim_pose_bind(&S->skel, b->pa);
            osk_anim_sample(&S->idle, a->t_idle, b->pa);
            if (S->have_walk && a->walk_w > 0.f) {
                osk_anim_pose_bind(&S->skel, b->pb);
                osk_anim_sample(&S->walk, a->t_walk, b->pb);
                osk_anim_blend(b->pa, b->pa, b->pb, a->walk_w, S->skel.bone_count);
            }
            osk_anim_model_matrices(&S->skel, b->pa, a->model);
            a->model_valid = 1;
            b->animated++;
        }
        if (!a->visible || !a->model_valid) continue;
        for (u32 m = 0; m < a->mesh_count; m++) {
            if (!a->pal[m]) continue;
            const SkinSlot *s = &G.skins[a->skin[m]];
            osk_anim_skin_matrices((const OskAnimMat34 *)a->model, s->entry_skel, (const OskAnimMat34 *)s->entry_inv,
                                   s->entries, a->pal[m]);
            b->bones += s->entries;
        }
    }
    b->us = osk_time_us() - t0;
}

/* ------------------------------------------------------------------ API */
void osk_actors_default_config(OskActorConfig *cfg) {
    memset(cfg, 0, sizeof *cfg);
    cfg->data_root = "";
    cfg->world_form_id = 0x3C;
    cfg->max_actors = 24;
    cfg->spawn_radius = 6000.f;
    cfg->despawn_radius = 7000.f;
    cfg->lod_dist[0] = 1024.f;
    cfg->lod_dist[1] = 2048.f;
    cfg->lod_dist[2] = 4096.f;
    cfg->face_player_radius = 300.f;
    cfg->wander_radius = 384.f;
    cfg->jobs_per_update = 4;
    cfg->mount_paks = 1;
}

static void mount_if(const char *name, u64 probe_key) {
    if (probe_key && osk_assets_find(probe_key, NULL)) return;
    char path[512];
    snprintf(path, sizeof path, "%s%s", G.cfg.data_root ? G.cfg.data_root : "", name);
    if (osk_pak_mount(path)) OSK_LOGI("actor: mounted %s", path);
    else OSK_LOGW("actor: missing pak %s", path);
}

OskResult osk_actors_init(const OskActorConfig *cfg) {
    memset(&G, 0, sizeof G);
    G.cfg = *cfg;
    if (G.cfg.max_actors == 0 || G.cfg.max_actors > MAX_ACTORS) G.cfg.max_actors = G.cfg.max_actors ? MAX_ACTORS : 24;
    if (G.cfg.jobs_per_update > MAX_JOBS) G.cfg.jobs_per_update = MAX_JOBS;
    if (cfg->mount_paks) {
        /* actor_records.osk (F3 tables only) overrides/extends records.osk */
        mount_if("records.osk", rtab(OSK_FOURCC('A', 'C', 'H', 'R')));
        mount_if("actor_records.osk", rtab(OSK_FOURCC('A', 'C', 'H', 'R')));
        mount_if("anims.osk", osk_path_key(kSetDescs[0].skeleton));
        mount_if("actors.osk", 0);
        mount_if("actors_npc.osk", 0);
    }
    G.achr = load_payload(rtab(OSK_FOURCC('A', 'C', 'H', 'R')), &G.achr_size);
    G.npca = load_payload(rtab(OSK_FOURCC('N', 'P', 'C', 'A')), &G.npca_size);
    G.actc = load_payload(osk_synth_key(OSK_ASSET_RECORDS, OSK_ACTOR_KIND_CELLS, cfg->world_form_id, 0), &G.actc_size);
    if (!G.achr || !G.npca || !G.actc) {
        OSK_LOGW("actor: actor tables missing (ACHR %p NPCA %p ACTC %p): no actors", G.achr, G.npca, G.actc);
        return OSK_OK;
    }
    G.heap_mem = malloc(SKIN_HEAP_BYTES);
    G.model_mem = (OskAnimMat34 *)malloc(sizeof(OskAnimMat34) * MAX_BONES * G.cfg.max_actors + 16);
    G.poses = (OskAnimPose *)malloc(sizeof(OskAnimPose) * 2 * MAX_JOBS + 16);
    if (!G.heap_mem || !G.model_mem || !G.poses) { OSK_LOGE("actor: out of memory"); return OSK_ERR_NOMEM; }
    G.heap = osk_heap_create(G.heap_mem, SKIN_HEAP_BYTES);
    G.tracked += SKIN_HEAP_BYTES + sizeof(OskAnimMat34) * MAX_BONES * G.cfg.max_actors + sizeof(OskAnimPose) * 2 * MAX_JOBS;
    for (u32 i = 0; i < G.cfg.max_actors; i++) G.actors[i].model = G.model_mem + (size_t)i * MAX_BONES;
    for (u32 j = 0; j < MAX_JOBS; j++) { G.batches[j].pa = &G.poses[2 * j]; G.batches[j].pb = &G.poses[2 * j + 1]; }
    /* index this world's placements, load the animation sets they need */
    const OskRecTableHeader *ch = (const OskRecTableHeader *)G.actc;
    const OskRecList *rows = (const OskRecList *)((const u8 *)G.actc + ch->rows_offset);
    for (u32 c = 0; c < ch->count; c++) {
        const u32 *ids = osk_rec_list(G.actc, rows[c], 1);
        for (u32 k = 0; k < rows[c].count; k++) {
            const OskRecActorRef *r = achr_row(ids[k]);
            if (!r) continue;
            G.stats.placements_world++;
            const OskRecNpcLook *L = (r->flags & OSK_ACTOR_F_HAS_LOOK) ? look_row(r->npc) : NULL;
            if (!L || set_for(L->skeleton_hkx_key, 1) < 0) G.stats.spawn_rejected_no_skeleton++;
        }
    }
    osk_mem_track(OSK_MEM_ACTORS, (ptrdiff_t)G.tracked);
    G.ok = 1;
    OSK_LOGI("actor: %u placements in world %08x, %u anim sets, %u without skeleton/clips, %u KB", G.stats.placements_world,
             (unsigned)cfg->world_form_id, G.set_count, G.stats.spawn_rejected_no_skeleton, (unsigned)(G.tracked >> 10));
    return OSK_OK;
}

void osk_actors_shutdown(void) {
    if (G.ok) {
        for (u32 i = 0; i < G.cfg.max_actors; i++)
            if (G.actors[i].active) actor_release(&G.actors[i]);
    }
    for (u32 i = 0; i < G.set_count; i++)
        for (int k = 0; k < 3; k++) free(G.sets[i].mem[k]);
    free(G.achr); free(G.npca); free(G.actc);
    free(G.heap_mem); free(G.model_mem); free(G.poses);
    if (G.tracked) osk_mem_track(OSK_MEM_ACTORS, -(ptrdiff_t)G.tracked);
    memset(&G, 0, sizeof G);
}

void osk_actors_update(const OskFrameView *v, const f32 player_in[3], const OskCollisionWorld *col, f32 dt) {
    if (!G.ok) return;
    u64 t0 = osk_time_us();
    G.frame++;
    const f32 *cam = v->cam_pos;
    const f32 *player = player_in ? player_in : cam;
    skin_pump();
    spawn_update(cam, col);
    OskActorStats *st = &G.stats;
    st->active = st->visible = st->skipped_lod = st->skipped_offscreen = 0;
    st->meshes_resident = st->meshes_pending = st->meshes_failed = 0;
    for (u32 i = 0; i < G.cfg.max_actors; i++) {
        Actor *a = &G.actors[i];
        if (!a->active) continue;
        st->active++;
        behave(a, player, col, dt);
        f32 dx = a->pos[0] - cam[0], dy = a->pos[1] - cam[1], dz = a->pos[2] - cam[2];
        a->dist = sqrtf(dx * dx + dy * dy + dz * dz);
        f32 c[3] = {a->pos[0], a->pos[1], a->pos[2] + 0.6f * a->radius};
        a->visible = (u8)sphere_visible(v, c, a->radius);
        u32 interval = a->dist < G.cfg.lod_dist[0] ? 1u : a->dist < G.cfg.lod_dist[1] ? 2u : a->dist < G.cfg.lod_dist[2] ? 4u : 8u;
        a->anim_due = 0;
        if (a->visible) {
            /* stagger by slot so equal-rate actors spread over frames */
            if (!a->model_valid || ((G.frame + i) % interval) == 0) {
                a->anim_due = 1;
                a->last_anim_frame = G.frame;
            } else {
                st->skipped_lod++;
            }
            st->visible++;
        } else {
            st->skipped_offscreen++;
        }
        /* residency + palette memory for this frame */
        f32 prio = osk_res_priority(a->dist, a->radius, 427.f, 2.f);
        for (u32 m = 0; m < a->mesh_count; m++) {
            a->pal[m] = NULL;
            if (a->res[m]) osk_res_touch(a->res[m], prio);
            int ready = a->res[m] && osk_res_mesh_gpu(a->res[m]) && a->skin[m] >= 0 && G.skins[a->skin[m]].state == SKIN_READY;
            int failed = !a->res[m] || osk_res_state(a->res[m]) == OSK_RES_FAILED || a->skin[m] < 0 ||
                         G.skins[a->skin[m]].state == SKIN_FAILED; /* e.g. shields/weapons: static, not skinned */
            if (ready) st->meshes_resident++;
            else if (failed) st->meshes_failed++;
            else st->meshes_pending++;
            if (ready && a->visible) {
                const SkinSlot *s = &G.skins[a->skin[m]];
                a->pal[m] = (OskAnimMat34 *)osk_frame_alloc(sizeof(OskAnimMat34) * (s->entries ? s->entries : 1), 16);
            }
        }
    }
    /* animation + palettes: jobs over contiguous slot ranges */
    u32 nj = G.cfg.jobs_per_update ? G.cfg.jobs_per_update : 1;
    u32 per = (G.cfg.max_actors + nj - 1) / nj;
    OskJobCounter counter;
    atomic_init(&counter.pending, 0);
    for (u32 j = 0; j < nj; j++) {
        G.batches[j].first = j * per;
        G.batches[j].count = j * per >= G.cfg.max_actors ? 0 : (j * per + per > G.cfg.max_actors ? G.cfg.max_actors - j * per : per);
        if (G.cfg.jobs_per_update) osk_jobs_submit(anim_job, &G.batches[j], &counter);
        else anim_job(&G.batches[j]);
    }
    if (G.cfg.jobs_per_update) osk_jobs_wait(&counter);
    u64 anim = 0;
    st->animated = st->palette_bones = 0;
    for (u32 j = 0; j < nj; j++) { anim += G.batches[j].us; st->animated += G.batches[j].animated; st->palette_bones += G.batches[j].bones; }
    st->anim_us = (u32)anim;
    if (st->animated) {
        f32 ns = (f32)anim * 1000.f / (f32)st->animated;
        st->anim_ns_per_actor = st->anim_ns_per_actor > 0.f ? st->anim_ns_per_actor * 0.9f + ns * 0.1f : ns;
    }
    u32 used = 0;
    for (u32 i = 0; i < SKIN_SLOTS; i++) used += G.skins[i].state != SKIN_FREE;
    st->skin_cache_used = used;
    st->update_us = (u32)(osk_time_us() - t0);
    if (G.frame % 600 == 1)
        OSK_LOGI("actor: frame %u active %u visible %u animated %u meshes %u ready %u pending %u failed, update %u us anim %u us "
                 "(%.0f ns/actor)", G.frame, st->active, st->visible, st->animated, st->meshes_resident, st->meshes_pending,
                 st->meshes_failed, st->update_us, st->anim_us, (double)st->anim_ns_per_actor);
}

u32 osk_actors_build_draws(const OskFrameView *v, OskDrawList *out) {
    if (!G.ok || !out) return 0;
    u64 t0 = osk_time_us();
    u32 start = out->count;
    f32 range = v->z_far > v->z_near ? v->z_far - v->z_near : 1.f;
    for (u32 i = 0; i < G.cfg.max_actors; i++) {
        Actor *a = &G.actors[i];
        if (!a->active || !a->visible || !a->model_valid) continue;
        f32 *w = NULL;
        for (u32 m = 0; m < a->mesh_count; m++) {
            if (!a->pal[m]) continue;
            const OskResSubmeshInfo *subs = NULL;
            u32 n = 0;
            OskGpuMesh g = osk_res_mesh_draw_info(a->res[m], &subs, &n, NULL);
            if (!g) continue;
            if (!w) {
                w = (f32 *)osk_frame_alloc(12 * sizeof(f32), 16);
                if (!w) return out->count - start;
                f32 c = cosf(a->heading) * a->scale, s = sinf(a->heading) * a->scale;
                w[0] = c;  w[1] = s; w[2] = 0;  w[3] = a->pos[0];
                w[4] = -s; w[5] = c; w[6] = 0;  w[7] = a->pos[1];
                w[8] = 0;  w[9] = 0; w[10] = a->scale; w[11] = a->pos[2];
            }
            const SkinSlot *sk = &G.skins[a->skin[m]];
            f32 t = (a->dist - v->z_near) / range;
            t = t < 0 ? 0 : t > 1 ? 1 : t;
            u32 d = (u32)(t * 16777215.0f);
            for (u32 k = 0; k < n; k++) {
                u32 sm = subs[k].submesh;
                if (sm >= sk->submesh_count || sk->subs[sm].palette_count == 0) continue;
                if (out->count >= out->capacity) return out->count - start;
                OskDrawItem *it = &out->items[out->count++];
                u32 pass = subs[k].pass, dd = pass == OSK_PASS_TRANSLUCENT ? 0xFFFFFFu - d : d;
                u32 shader = pass == OSK_PASS_TRANSLUCENT ? 0 : subs[k].shader;
                u32 mat = pass == OSK_PASS_TRANSLUCENT ? 0 : subs[k].material_sort;
                it->sort_key = ((u64)(pass & 0xFu) << OSK_SORT_PASS_SHIFT) | ((u64)(shader & 0x3Fu) << OSK_SORT_SHADER_SHIFT) |
                               ((u64)(mat & 0x3FFFFFFFu) << OSK_SORT_MATERIAL_SHIFT) | (u64)dd;
                it->mesh = g;
                it->submesh = (u16)sm;
                it->pass = (u8)pass;
                it->lod = 0;
                it->world = w;
                it->bones = (const f32 *)a->pal[m][sk->subs[sm].palette_first];
            }
        }
    }
    G.stats.draws = out->count - start;
    G.stats.build_us = (u32)(osk_time_us() - t0);
    return G.stats.draws;
}

const OskActorStats *osk_actors_stats(void) { return &G.stats; }

int osk_actors_debug_info(u32 i, OskActorInfo *o) {
    if (!G.ok || i >= G.cfg.max_actors || !G.actors[i].active) return 0;
    const Actor *a = &G.actors[i];
    memset(o, 0, sizeof *o);
    o->ref_id = a->ref_id;
    o->npc_id = a->npc_id;
    memcpy(o->pos, a->pos, sizeof o->pos);
    o->heading = a->heading;
    o->scale = a->scale;
    o->mode = a->mode;
    o->bone_count = G.sets[a->set].skel.bone_count;
    o->mesh_count = a->mesh_count;
    for (u32 m = 0; m < a->mesh_count; m++) {
        o->meshes_ready += a->res[m] && osk_res_mesh_gpu(a->res[m]) && a->skin[m] >= 0 && G.skins[a->skin[m]].state == SKIN_READY;
        o->meshes_failed += !a->res[m] || osk_res_state(a->res[m]) == OSK_RES_FAILED || a->skin[m] < 0 ||
                            G.skins[a->skin[m]].state == SKIN_FAILED;
    }
    o->model = a->model_valid ? (const f32 *)a->model : NULL;
    return 1;
}
