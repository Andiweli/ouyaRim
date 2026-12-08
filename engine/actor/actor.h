/* engine/actor: living NPCs (Agent F3). Spawns actors placed by ACHR records in the loaded exterior cells,
 * binds skeleton (anims.osk OSKS) + skinned meshes (actors*.osk, OSK_VF_SKINNED), animates idle/walk with
 * engine/anim, runs a minimal behaviour (idle, wander on collision ground, face the player) and emits skinned
 * OskDrawItems (.bones = per-submesh palette in frame memory).
 *
 * Data (see shared/include/osk/actors.h): records.osk tables 'ACHR', 'NPCA', 'ACTC'(world). Everything the
 * runtime needs to pick meshes is resolved offline into 'NPCA'.
 *
 * Frame usage (main thread):
 *     osk_actors_update(&view, player_feet, collision, dt);   // spawn/despawn, behaviour, animation (jobs)
 *     osk_actors_build_draws(&view, &draws);                  // append skinned draw items
 * Animation + palette work is split into jobs (core/jobs.h); with no job workers it runs inline.
 * Memory: fixed pool allocated at init (OSK_MEM_ACTORS); per-frame palettes/world matrices from the frame
 * allocator; no heap traffic in the frame loop. */
#ifndef OSK_ACTOR_H
#define OSK_ACTOR_H

#include "common/draw.h"

#ifdef __cplusplus
extern "C" {
#endif

struct OskCollisionWorld;

typedef struct OskActorConfig {
    const char *data_root;   /* directory with records.osk, anims.osk, actors.osk, actors_npc.osk ("" = cwd) */
    u32 world_form_id;       /* exterior worldspace (0x3C Tamriel) */
    u32 max_actors;          /* pool size (default 24, max 64) */
    f32 spawn_radius;        /* spawn when closer than this to the camera (default 6000) */
    f32 despawn_radius;      /* despawn beyond (default 7000) */
    f32 lod_dist[3];         /* animation update every 1/2/4 frames below these distances, else every 8 (1024/2048/4096) */
    f32 face_player_radius;  /* turn towards the player when closer (default 300) */
    f32 wander_radius;       /* max distance from the placement (default 384) */
    u32 jobs_per_update;     /* animation job batches (default 4; 0 = run on the calling thread) */
    int mount_paks;          /* 1 (default): mount records/anims/actors paks from data_root */
} OskActorConfig;

typedef struct OskActorStats {
    u32 placements_world;    /* ACHR rows indexed for the world */
    u32 active;              /* spawned actors */
    u32 visible;
    u32 animated;            /* actors whose pose was evaluated this frame */
    u32 skipped_lod;         /* visible actors that reused last pose (distance rate) */
    u32 skipped_offscreen;
    u32 meshes_resident, meshes_pending;
    u32 meshes_failed;       /* missing or not skinned (shields/weapons are static NIFs: not drawn yet) */
    u32 draws;               /* skinned draw items emitted last build */
    u32 palette_bones;       /* palette matrices written this frame */
    u32 skin_cache_used;
    u32 spawn_rejected_no_skeleton; /* placements whose skeleton has no OSKS/clips in anims.osk */
    u32 update_us;           /* osk_actors_update wall time (HOST or target) */
    u32 anim_us;             /* sum of job times (pose + matrices + palettes) */
    f32 anim_ns_per_actor;   /* anim_us / animated, smoothed */
    u32 build_us;
} OskActorStats;

void osk_actors_default_config(OskActorConfig *cfg);
/* Load-time: mounts paks (optional), reads the actor tables and the animation sets synchronously. Returns OSK_OK
 * even when data is missing (the module then stays empty and logs once). */
OskResult osk_actors_init(const OskActorConfig *cfg);
void osk_actors_shutdown(void);
/* view: this frame's camera (frustum + position). player: feet position (NULL = camera). col: may be NULL
 * (actors then keep their placement height and do not wander). */
void osk_actors_update(const OskFrameView *view, const f32 player[3], const struct OskCollisionWorld *col, f32 dt);
/* Appends skinned draw items (pass/material from the residency manager). Returns items added. */
u32 osk_actors_build_draws(const OskFrameView *view, OskDrawList *out);
const OskActorStats *osk_actors_stats(void);

/* Debug / tests: actor i (0..max_actors-1) state. Returns 0 when the slot is free. model points at the actor's
 * model-space bone matrices (3x4, bone_count of its skeleton). */
typedef struct OskActorInfo {
    u32 ref_id, npc_id;
    f32 pos[3], heading, scale;
    u32 mode;                /* 0 idle, 1 walk, 2 face player */
    u32 bone_count, mesh_count, meshes_ready, meshes_failed;
    const f32 *model;
} OskActorInfo;
int osk_actors_debug_info(u32 i, OskActorInfo *out);

#ifdef __cplusplus
}
#endif

#endif
