/* T-PARTICLES: NIF particle systems at runtime (osk/particles.h OSPS table from particles.osk).
 *
 * Owner: T-PARTICLES (engine/fx). Producer of translucent draw items; consumer of the world's ready cells.
 *
 *   candidates  every ref of a ready cell whose base form id is in the OSPS base table (cell READY event; removed on
 *               UNLOADING). Particle-only NIFs (fxsmokechimney*) are marker refs without a mesh, so the base table,
 *               not the mesh, is the link.
 *   activation  every `scan_frames` frames the nearest enabled candidates within `radius` (+ the set's bounds) get
 *               emitter slots (at most `max_emitters`, at most `activate_per_frame` new ones per frame, each prewarmed
 *               so smoke columns do not start empty); slots of candidates that left the radius, unloaded or were
 *               disabled are freed.
 *   simulation  fixed pools: `max_emitters` slots x `max_per_emitter` particles (48 B each) + the same count of 32 B
 *               draw instances, allocated once at init (no per-frame heap use). Rules: osk/particles.h. Birth rate x
 *               BSPSysLOD scale (lod distances = fractions of `lod_distance`) x `birth_scale`; a global live cap
 *               (`max_particles`) stops births. Emitters run on osk_jobs_par_for workers when `par_min` or more are
 *               active.
 *   drawing     instances are camera-facing quads expanded in the vertex program (particle_v, renderer layout
 *               GFX_VL_PARTICLE). Emitters are batched per (material, 1024-unit depth band): one OskDrawItem per batch,
 *               translucent pass, back-to-front key; alpha-blended batches are sorted back to front per particle,
 *               additive ones are not. Material meshes (one synthetic OSK_SYNTH_PARTICLE quad per OSPS material,
 *               osk_res_mesh_from_memory: textures + palette resolve like any mesh) are created on first use and
 *               released 300 frames after their last use.
 *   fill budget est. pixels = sum over drawn particles of the projected quad area (clipped to the screen, a particle's
 *               half size capped at `max_px` pixels, twice that for additive ones). One decision per material, the
 *               cheapest first; additive ones (fire) share 4 x the budget and are never left out;
 *               an additive material that does not fit is drawn with its quads shrunk to the remaining budget (half size x
 *               sqrt(room / cost), 0.45 at least); a blended one (smoke, mist) with fewer particles, each more opaque
 *               (share = room / cost; left out under 3 %). Costs and shares are smoothed over half a second, so neither
 *               flickers. Additive emitters ignore `birth_scale`.
 * Main thread only (the cell event, frame and stats calls).
 */
#ifndef OSK_FX_PARTICLES_H
#define OSK_FX_PARTICLES_H

#include <osk/types.h>

#include "common/draw.h"
#include "world/world.h"

typedef struct OskParticlesConfig {
    u32 max_emitters;        /* active emitter slots (64) */
    u32 max_per_emitter;     /* particles per emitter (64, <= 256) */
    u32 max_particles;       /* live particles over all emitters (2048) */
    u32 max_effects;         /* > 0: gameplay effects and what only a clip starts (a word wall's streams) do not count there, they
                              * have so many of their own; for a small max_particles, which mist and dust would keep full */
    u32 max_candidates;      /* refs with particles in the loaded cells (2048) */
    f32 radius;              /* activation distance from the camera to the set bounds, units (4096) */
    f32 lod_distance;        /* BSPSysLODModifier distances are fractions of this (20000) [INF] */
    f32 birth_scale;         /* quality multiplier of every birth rate (1) */
    f32 fill_budget_px;      /* estimated blended pixels per frame (0 = no cap) */
    f32 max_px;              /* projected half size cap per particle, pixels (96: a 192 x 192 quad) */
    f32 viewport_h;          /* pixels (544) */
    u32 scan_frames;         /* activation scan period (4) */
    u32 activate_per_frame;  /* new emitters per frame (6) */
    f32 prewarm_s;           /* maximum prewarm on activation, seconds (3) */
    u32 par_min;             /* active emitters needed to use job workers (12; 0 = never) */
} OskParticlesConfig;

typedef struct OskParticlesStats {
    u32 enabled;             /* 0 when off (particles.txt 0 or no particles.osk) */
    u32 sets, emitters_total;/* OSPS table */
    u32 candidates;          /* refs with particles in the loaded cells */
    u32 active;              /* emitter slots in use */
    u32 visible;             /* active emitters inside the frustum */
    u32 live;                /* live particles */
    u32 drawn;               /* particles drawn */
    u32 draws;               /* draw items (batches) */
    u32 dropped_budget;      /* batches dropped by the fill budget this frame */
    u32 shrunk;              /* batches drawn with smaller quads to fit the fill budget this frame */
    u32 meshes;              /* material meshes alive */
    u32 births, deaths;      /* this frame */
    f32 est_px;              /* estimated fill of the drawn batches, pixels */
    f32 budget_px;           /* the fill budget of this frame (fx/ptc_budget.h; 0 = no cap) */
    u32 sim_us, build_us;    /* this frame: simulation, batching + draw items */
    u32 activations;         /* total */
    u32 par;                 /* 1 = this frame's simulation ran on job workers */
} OskParticlesStats;

void osk_particles_default_config(OskParticlesConfig *cfg);
/* Whether a candidate ref is enabled (scanned every `scan_frames`); default osk_world_ref_enabled (enable parents,
 * disabled flags). NULL restores the default. Tests and scripted enable systems can replace it. */
typedef int (*OskParticlesEnableFn)(u32 cell_id, u32 ref_index);
void osk_particles_set_enable_query(OskParticlesEnableFn fn);
/* Which clip the model of a placed ref is in: its name (low word of osk_path_key) and the seconds since it began. 0 = nothing
 * plays its clips; name OSK_PSYS_CLIP_REST = none yet. */
typedef int (*OskParticlesClipFn)(u32 ref, u32 base, u32 *name, f32 *seconds);
void osk_particles_set_clip_query(OskParticlesClipFn fn);
/* Optional interior room/portal visibility test (osk_world_room_visible_sphere); NULL = no room culling. */
typedef int (*OskParticlesRoomFn)(const f32 pos[3], f32 radius);
void osk_particles_set_room_test(OskParticlesRoomFn fn);
/* payload = the OSPS entry (osk/particles.h); the module keeps the pointer (caller keeps it alive until shutdown).
 * Returns OSK_ERR_FORMAT for a bad payload, OSK_ERR_NOMEM when the pools cannot be allocated. */
OskResult osk_particles_init(const OskParticlesConfig *cfg, const void *payload, u32 size);
void osk_particles_shutdown(void);
/* 0 = no simulation, no draws, every emitter slot freed (A/B switch); 1 = on. */
void osk_particles_set_enabled(int on);
int osk_particles_enabled(void);
/* 1 = of what is placed in the world only flames, candles and magic are left: no sparks, smoke, steam, spray, blown snow
 * or dust. Spells and whatever else the game itself starts stay as they are. */
void osk_particles_flames_only(int on);
/* Changes the quality knobs (radius, birth_scale, fill_budget_px, max_px, max_particles <= the init value, ...).
 * Pool sizes (max_emitters, max_per_emitter, max_candidates) keep their init values. */
void osk_particles_set_config(const OskParticlesConfig *cfg);
/* The fill budget alone (fx/ptc_budget.h, once a frame before osk_particles_frame); 0 = no cap. */
void osk_particles_set_fill_budget(f32 px);
/* What gameplay effects may fill (estimated pixels), between the two bounds; the app moves it with the GPU's headroom. */
#define OSK_FX_BUDGET 1200000.f
#define OSK_FX_BUDGET_LEAST 450000.f
void osk_particles_set_fx_budget(f32 px);
f32 osk_particles_fx_px(void); /* what they wanted to fill these last few frames */
void osk_particles_veil_late(s32 us); /* how late the last frame came: sheets of fog and snow before the camera get fewer (< 0: not known) */
void osk_particles_set_fx_share(f32 k); /* 0..1 of what gameplay effects may fill (osk_body_emit_room) */
/* Forward of the world cell listener (OSK_WORLD_CELL_READY / OSK_WORLD_CELL_UNLOADING). */
void osk_particles_cell_event(int event, const OskWorldCell *cell);
/* Simulates `dt` seconds and appends the frame's draw items to `out`. Returns the number of items added. */
u32 osk_particles_frame(f32 dt, const OskFrameView *view, OskDrawList *out);
void osk_particles_idle(void); /* T-RTIDLE: after osk_render_sync, once a frame (no-op without a render thread) */
const OskParticlesStats *osk_particles_stats(void);
/* Debug: one log line per active emitter slot (ref form id, OSPS emitter index = order in particles_dump.txt, distance,
 * live / drawn particles, estimated fill). */
void osk_particles_log_slots(void);

/* issue #4: effects started by gameplay: the particle systems of one NIF (a set of the OSPS table; osk-particles converts
 * the spell, impact, breath and blood models the game spawns) at a transform the caller may move every frame. The
 * effect's emitters start at once (one-shot bursts included, no prewarm); if the slots are full, the least seen ambient
 * emitters give theirs up. duration > 0: births stop after that many seconds; <= 0: until osk_particles_fx_stop. Live
 * particles always finish their life (they are in world space). Returns 0 when the model has no particles, the module is
 * off, or there is no room. Main thread. */
typedef u32 OskFxId;
OskFxId osk_particles_fx_start(u64 mesh_key, const f32 world[12], f32 duration);
void osk_particles_fx_move(OskFxId id, const f32 world[12]);
void osk_particles_fx_stop(OskFxId id);
/* It hangs before the camera (the game's fog, dust and leaves there): it takes no room from the others, and of more than fits
 * some are drawn, each as thick as those it stands for. Right after osk_particles_fx_start. */
void osk_particles_fx_veil(OskFxId id);
/* Which sequence of its model it is in, by name (OskPsysClip.name), and for how many seconds. */
void osk_particles_fx_clip(OskFxId id, u32 clip, f32 seconds);
int osk_particles_fx_has_clip(u64 mesh_key, u32 clip); /* one of its emitters does something in that sequence */
f32 osk_particles_fx_clip_takes(u64 mesh_key, u32 clip); /* ... and for how many seconds, < 0: none does */
/* The loose balls of a model that carry some of its emitters (OSK_PSYS_BALL): their number (at most max are written). */
typedef struct OskFxBall {
    u32 number;
    f32 at[3], radius, mass, friction, restitution, lin_damp, ang_damp; /* at: in the model */
} OskFxBall;
u32 osk_particles_fx_balls(u64 mesh_key, OskFxBall *out, u32 max);
void osk_particles_fx_ball(OskFxId id, u32 number, const f32 off[3]); /* it is that far from where the model has it (world) */
int osk_particles_fx_alive(OskFxId id); /* until its last particle is gone */
f32 osk_particles_fx_lasts(u64 mesh_key); /* seconds its sequence SpecialIdle_AreaEffect (an explosion's) takes, 0 = none */
int osk_particles_fx_has(u64 mesh_key);  /* the table has particles for this model */

/* A second set of emitters for the one model a menu shows (OSK_PSYS_MENU_KEY_PATH): its own table and small pools. */
OskResult osk_particles_menu_init(const void *payload, u32 size);
void osk_particles_menu_shutdown(void);
/* Simulates and appends as osk_particles_frame does, for the model mesh_key standing at `world` (3x4); another key starts
 * it anew, 0 or a model without particles draws nothing. prewarm_s: how long it has been running when it starts; alpha: 1,
 * less to thin it. */
u32 osk_particles_menu_frame(u64 mesh_key, const f32 world[12], f32 prewarm_s, f32 alpha, f32 dt, const OskFrameView *view, OskDrawList *out);

/* Validates an OSPS payload (osk/particles.h). Returns NULL when valid, else a static reason. Also used by tests. */
const char *osk_particles_validate(const void *payload, u32 size);

#endif
