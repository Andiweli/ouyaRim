# Interface contracts (v1, mesh v1.9, skin v1.3, world/landscape v1.4)

Contract files (change only via the lead; bump the version noted here):
- `shared/include/osk/{types,hash,pak,mesh,texture,world}.h` — on-disk formats, v1.
- `engine/common/{gpu_api,draw}.h` — runtime asset↔gfx and world↔gfx contracts, v1.
- `tools/common/pak_writer.h` — the only OSKP writer.

If you need a contract change: implement against the current contract, write the proposed change in
your final report under "Interface change requests", and (if it blocks you) add it behind a clearly
named new field/flag rather than changing existing layouts.

## Conventions
- Include root `engine/`: `#include "core/arena.h"`, `#include "common/draw.h"`, `#include <osk/mesh.h>`.
- Public symbols prefixed `osk_<module>_`; types `Osk<Name>`. No globals exported without the prefix.
- Errors: return `OskResult` (negative = failure) or 0 handles; log with `OSK_LOGE` once at the failure site.
- Ownership: the allocator that allocates frees. Cross-module references are handles or keys, never
  owning pointers. Frame-lifetime data comes from the frame allocator.
- Threads: only `engine/platform` creates threads; everything in gfx and the `OskGpuApi` is main-thread.
- Coordinates: Skyrim units, Z up, right-handed. Matrices row-major acting on column vectors.
- Asset keys: `osk_path_key()` for source paths (lowercase, '/', no `data/`), `osk_synth_key()` for
  generated assets (see world.h for cell/terrain/world key recipes).

## Module APIs (names fixed now so parallel work links; owners fill in details)

### core (owner C) — `engine/core/`
- `log.h`: `osk_log(int level, const char *fmt, ...)`, `OSK_LOGI/OSK_LOGW/OSK_LOGE`, `OSK_ASSERT(c)`.
  Vita sink `ux0:data/opensk/log.txt` (buffered, flushed each second and on fatal) + stdout; host stdout.
- `mem.h`: `OskMemTag` {CORE, RENDER, GEOMETRY, TEXTURE, ANIM, AUDIO, WORLD, ACTORS, PHYSICS, SCRIPT,
  STREAM, TEMP, COUNT}; `osk_mem_set_budget(tag, bytes)`, `osk_mem_track(tag, delta)`,
  `osk_mem_used(tag)`, `osk_mem_report()`.
- `arena.h`: `OskArena`, `osk_arena_init(a, mem, size)`, `osk_arena_alloc(a, size, align)`,
  `osk_arena_mark/rewind/reset`. `frame.h`: double-buffered frame allocator `osk_frame_alloc(size, align)`,
  `osk_frame_next()`.
- `pool.h` (fixed-size blocks), `handle.h` (`OskHandle` = index:20 | gen:12, `OskHandlePool`),
  `heap.h` (TLSF-style general heap on a provided block: `osk_heap_create/alloc/free/stats`).
- `jobs.h`: `osk_jobs_init(workers)`, `osk_jobs_submit(fn, arg, OskJobCounter*)`, `osk_jobs_wait(counter)`.
- `profile.h`: `osk_time_us()`, `OSK_ZONE_BEGIN(name)/OSK_ZONE_END()`, `osk_prof_frame_begin/end()`,
  `osk_prof_counter(name, value)`, hitch detection, `osk_prof_export_csv(path)`, `osk_prof_last_frame_ms()`,
  `osk_prof_last_cpu_ms()` (T-P2: begin..end of the last frame; includes any wait inside that span).
- `math.h`: `OskVec3/OskVec4/OskMat4` + NEON paths (`mat4_mul`, `transform_points`, `sphere_vs_frustum_x4`).

### platform (owner C) — `engine/platform/` (+ `vita/`, `host/`)
- `platform.h`: `osk_platform_init()`, `osk_platform_shutdown()`, `osk_platform_set_clocks(cpu, gpu, bus)`,
  `osk_data_root()` (Vita `ux0:data/opensk/`, host `$OSK_DATA` or `./data/`).
- `input.h`: `OskInput { u32 buttons, pressed; f32 lx, ly, rx, ry; }`, `osk_input_poll(OskInput*)`.
- `file.h`: `osk_file_open/size/read_at/close` (sync, used only on IO threads), `OskFile`.
- `thread.h`: `osk_thread_create(name, fn, arg, priority, core_mask, stack)`, mutex/semaphore/event wrappers,
  atomics via C11 `<stdatomic.h>`.
- `vmem.h`: `osk_vmem_alloc(OskVmemType {MAIN_CACHED, MAIN_UNCACHED_GPU, CDRAM, PHYCONT}, size, &block)`,
  `osk_vmem_free`. (GPU mapping with `sceGxmMapMemory` is done by gfx.)

### asset (owner D) — `engine/asset/`
- `pak.h`: `osk_pak_mount(path) -> OskPak*`, `osk_pak_find(pak, key) -> const OskPakEntry*`, multi-pak
  lookup `osk_assets_find(key, &pak)`.
- `stream.h`: IO thread + priority queue: `osk_stream_request(key, dst, size, priority, cb, user)`,
  `osk_stream_pump(u32 budget_us)` runs completions on the main thread.
- `resource.h`: residency manager over `OskGpuApi`: `osk_res_mesh_acquire(key, priority) -> OskResMesh`,
  `osk_res_mesh_gpu(handle) -> OskGpuMesh` (0 while loading), `osk_res_release`, budgets per tag,
  LRU eviction, texture dependency resolution, placeholder textures. `OskResStats.gpu_alloc_failures` (T-P2, appended):
  running total of renderer `*_alloc` calls that returned NULL although the residency budget allowed the load (GPU
  pool exhausted/fragmented; also counted in the per-update `budget_stalls`; the load is retried).

### world (owner D) — `engine/world/`
- `world.h`: `osk_world_open(world_key)`, `osk_world_update(cam_pos, cam_vel)` (grid streaming,
  prefetch), `osk_world_build_draws(const OskFrameView*, OskDrawList*)` (visibility + LOD + sort keys),
  `osk_world_stats()`. Interiors: `osk_world_open_interior(cell_form_id)`.

### game (owner F) — `engine/game/`
- `player.h`: `osk_player_update(OskPlayer*, const OskInput*, f32 dt, const OskCollisionWorld*)`.
- `camera.h`: first/third person camera → `OskFrameView` (fov, near/far).
- `collision.h`: heightfield + static triangle mesh collision, capsule sweep / ground probe.
- `entity.h`: SoA entity storage keyed by `OskHandle`, form ids preserved.

### gfx (owner A) — `engine/gfx/` (Vita only)
- `gfx.h`: `osk_gfx_init(const OskGfxConfig*)`, `osk_gfx_shutdown()`, `osk_gfx_gpu_api() -> const OskGpuApi*`,
  `osk_gfx_begin_frame()`, `osk_gfx_submit(const OskFrameView*, OskDrawList*)` (sorts + draws),
  `osk_gfx_debug_text(x, y, rgba, fmt, ...)`, `osk_gfx_end_frame()` (display queue swap),
  `osk_gfx_stats() -> const OskRenderStats*`.
- Programs come from GXP blobs produced by `engine/shaders` (embedded in the ELF via an
  `osk_shader_blob(name, &size)` table generated by the shaders build; owner E).

### shaders (owner E) — `engine/shaders/`
- Cg sources + CMake rule compiling them offline with `scripts/psp2cgc.sh` into GXP, embedded as
  `osk_shaders.c` (generated) exposing `const void *osk_shader_blob(const char *name, u32 *size)`.
- Shader ABI header `engine/shaders/shader_abi.h`: attribute names per OskVertexFormat
  (`aPos`, `aNormal`, `aUV`, `aColor`, `aTangent`, `aWeights`), uniform names (`uMVP`, `uWorld`,
  `uPosScale`, `uPosBias`, `uSunDir`, `uSunColor`, `uAmbient`, `uFogColor`, `uFogParams`, `uAlphaRef`...).

## Format notes discovered during implementation
(Agents append verified facts here, e.g. exact GXM swizzled mip layout, NIF quirks, Euler convention.)

- **Winding (verified 2026-12-08 on real data):** converted NIF meshes (43048/43117 sampled tris) and terrain
  (512/512) wind COUNTER-CLOCKWISE around outward normals (right-handed, Z up). One cull mode for all
  opaque geometry: cull clockwise-in-NDC back faces (account for GXM's window-space Y flip). Two-sided
  materials (OSK_MAT_TWO_SIDED) disable culling.
- **REFR rotation (B2, verified vs terrain alignment of 390 road pieces):** R = Rx(-rx)·Ry(-ry)·Rz(-rz);
  OskCellRef.world = [scale·R | pos]. Details in tools/oskc/world_FORMAT_NOTES.md.
- **Riverwood** grid (5,-11) (cells x 3..6, y -13..-9); **Whiterun** city is worldspace WhiterunWorld
  (cells x 4..7, y -3..0); default converted region Tamriel x 0..11, y -13..0.
- **GXM swizzled texture layout (B1, ported from vitaGL and unit-tested against a literal port of its loop;
  Vita3K/hardware confirmation pending from Agent A):** UBC levels are swizzled as (w/4)x(h/4) grids of 8/16-byte
  block "texels". Element (x,y) in a POT w x h grid: m = min(w,h), k = log2 m,
  index = ((major >> k) << 2k) | morton(x mod m, y mod m), major = coordinate along the longer side,
  **y bits -> even bit positions, x bits -> odd**. Mips: largest first, tightly packed, no alignment; level i is
  max(1, ceil(w_i/4)) x max(1, ceil(h_i/4)) blocks, each level swizzled on its own grid, so the tail from level k
  is byte-identical to a texture converted with base k. NPOT: LINEAR, one level. Host decoder: tools/oskview/tex_decode.h.
- **Contracts v1.1 (2026-12-08):** OSK_MAT_MODEL_SPACE_NORMALS, OskMaterial.clamp_mode (OSK_CLAMP_S/T bits, 0 = wrap),
  OSK_SUBMESH_BILLBOARD, OSK_REFF_SPHERE_ESTIMATED, LOD kind semantics (.btr local to block SW corner, .bto world space,
  2 = .btt reserved), OskCellLight.color[3] = LIGH flags low byte. Layout sizes unchanged.
- **Core/platform (C, merged):** jobs API is declared in core/jobs.h but implemented in platform (link osk_platform).
  Input stick **+y = up**. `osk_frame_init` before `osk_frame_alloc`; profiler zones main-thread only, history
  memory via `osk_prof_init(mem,size)` (~270 B/frame). OSK_VMEM_PHYCONT is uncached. newlib heap is capped by a weak
  `_newlib_heap_size_user` = 16 MiB (override in the app if needed). Depth: osk_mat4_perspective is GL-style -w..w;
  gfx must pick one convention (A) and the app converts.
- **Interiors / doors / records (B3, proposed formats in docs/records/):** interior OSKC + per-cell side table OSKX
  (key `osk_synth_key(OSK_ASSET_RECORDS, 'CEXT', lo32(cell_key), hi32(cell_key))`, flag OSK_CELLF_HAS_EXT = bit 15):
  resolved XCLL/LGTM lighting, OskDoorLink (XTEL), full LIGH data, rooms/portals. XCLL and LGTM DATA share one 92-byte
  layout; exterior door destinations live in persistent world cells, so the destination grid = grid of the XTEL position.
  records.osk = OSKR tables keyed `osk_synth_key(OSK_ASSET_RECORDS, 'RTAB', fourcc, 0)`, sorted u32 key column + rows.
  WhiterunWorld uses Tamriel's LAND/LOD (PNAM 0x7F); OskWorldHeader.reserved[0..2] = parent, PNAM, LOD world.
- **Actors (F3, contract osk/actors.h v1):** ACHR placements, NPCA resolved appearance (mesh key list), ACTC per-cell
  actor index (exterior key kind OSK_REC_KEY_GRID = 2 via osk_rec_grid_key, interiors by cell id). Skinned FaceGen
  meshes: header bounds are not world-meaningful; actor module culls with its own sphere.
- **Soundscape (H2, contract osk/soundscape.h v1):** OSSC table in soundscape.osk (music types/tracks, regions, weather
  sounds, cells, emitters, footsteps by havok material CRC).
- **Contracts v1.3 (B5, 2026-12-08; mesh.h + skin.h, reserved fields only, layout sizes unchanged):**
  OskMaterial flags `OSK_MAT_REFRACTION` (17, refraction-only: SKIP without a distortion pass; env_scale = strength),
  `OSK_MAT_EFFECT_FALLOFF` (18, specular[0..3] = start/stop cosine, start/stop opacity), `OSK_MAT_SOFT_EFFECT` (19,
  param_h[0] = soft depth), `OSK_MAT_EFFECT_LIT` (20, effect_lighting 0..255), `OSK_MAT_PALETTE_COLOR/ALPHA` (21/22,
  palette key in env_mask_key), `OSK_MAT_SOFT_LIGHT/RIM_LIGHT` (23/24, param_h[0]/[1] = LightingEffect1/2, always
  stored for lit materials), `OSK_MAT_SHADER_ANIM` (25). Fields (from `reserved_b[3]`/`reserved`): `effect_lighting`,
  `sky_object`, `sky_layer`, `u16 param_h[2]` (half floats). OskSubmesh flags `OSK_SUBMESH_ANIMATED` (1),
  `OSK_SUBMESH_SKIN_BAKED` (2); `OSK_SUBMESH_BILLBOARD` is now actually set. Converter drops `EditorMarker*` shapes and
  NiPSysMeshEmitter source shapes; meshes left empty are listed in `meshes_nonrender.txt` and osk-world flags refs to
  them OSK_REFF_MARKER. LOD (.btr/.bto) normal maps are kept as model-space (STATIC format, no tangents). OskSkinHeader
  `reserved[0..2]` -> `skel_bone_offset` (u16 OSKS bone per mesh bone, 0xFFFF = absent), `skeleton_key_lo/hi`.
  Details, sky asset keys and runtime requests: tools/oskc/B5_FORMAT_NOTES.md.
- **World runtime (R1, 2026-12-08):** world.h exposes loaded-cell access with OSKX door links/lights/rooms, door picking
  (fActivatePickLength), light picking (4 per frame -> OskFrameView.point_lights), room/portal culling, and a cell
  listener (attach/detach callbacks; app forwards interiors to the soundscape — world has no audio dependency). A cell
  counts as loaded only when its OSKX has arrived. OskRayHit/OskSweepHit carry the hit part (`shape`) and triangle
  (`tri`). App: OskAppFrame location/door/transition/fade/static-collision fields, osk_app_activate(), osk_app_travel().
  Static collision: per-mesh OSKH payloads refcounted in a 6 MB heap, 3x3 cells (whole interior). OskFrameView.interior
  = 1 disables the sky pass (env sets it from sky_visible; app sets it on the XCLL fallback path).
- **Contracts v1.4 (B6, 2026-12-08; world.h reserved fields only + new osk/landscape.h, layout sizes asserted):**
  `OskWorldLodEntry.kind` 2 = tree LOD: `mesh_key` is the key of an **OSKB** tree-billboard block
  (`osk_treelod_key(lod_world, level, x, y)`, pak type OSK_ASSET_WORLD, in the world pak; runtimes drawing only kinds 0/1
  ignore it). `OSK_REFF_ENABLE_PARENT` (bit 9) + per-cell `OskCellEnableParent[]` table (XESP parent form id, opposite /
  pop-in flags, parent index if in the same cell) at `OskCellHeader.enable_parent_count/offset`; `OskCellHeader.water_form_id`
  (XCWT, else WRLD NAM2) names the cell's WATR in the **OSKQ** water table (`osk_water_table_key(world)`, interiors world 0:
  colours, fog above/under, fresnel, reflectivity, specular, noise layers + texture keys, WRLD default/LOD water ids).
  **OSKG** grass description (`osk_grass_table_key(world)`): GRAS types (mesh key, density, slopes, water rule, ranges,
  flags), LTEX grass sets and per-cell `set[quadrant][layer slot]` + seed, expanded procedurally near the camera (no
  per-blade instances; algorithm in landscape.h, reference implementation osk-view `--grass`). Measured facts (.btt/.lst
  layout, positions = TREE REFR positions, the .btt rotation float is NOT the ref rotation, WATR DNAM offsets, grass cost)
  and runtime requests: tools/oskc/B6_FORMAT_NOTES.md.
- **Contract v1.4 addition (O1, 2026-12-08; world.h end block, no layout change):** static batches. OskCellRef flag
  OSK_REFF_BATCHED (bit 10); OskCellHeader.reserved (word 38) = payload offset of an OskCellBatchTable ('OSBT', count,
  u16 ref list offset/count) followed by OskCellBatch[] (96 B: mesh_key, lod_key, 3x4 world, sphere, lod_distance, ref
  range), appended at the end of exterior OSKC payloads by `osk-batch`. Batch meshes are ordinary OSKM with synthetic
  keys (osk::batch::batch_mesh_key). Only rendering is batched; runtimes fall back to the refs when a batch mesh is
  missing. Delivered as an overlay pak (world_tamriel_batched.osk, optional mount after world_tamriel.osk).
- **Records v1.4 addition (Q2, 2026-12-08; PROPOSED, new header shared/include/osk/records_dialogue.h):** tables
  'CNDP' (OskRecCond 32 B, condition lists = OskRecCondRef first/count), 'QCND' (per-quest dialogue/event conditions,
  OskRecQuestAliasCond with fill hints, log/target condition blocks), 'DIAL', 'INFO' (responses, voice key, TCLT choices),
  'SCEN' (phases, actions), 'SMND' (SMQN/SMBN/SMEN nodes), 'VTYP', and the 'STRD' string pool. Same RTAB layout as the
  other record tables. New runtime module engine/dialogue (osk_dialogue_*). quest.h gained osk_quest_cond_eval,
  osk_quest_story_event, osk_quest_scene_*, a `scene_line` hook and the `osk_quest_sys_set_player_location` setter.
  Details: docs/quest/README.md (Q2 section).
- **Landscape runtime (W2, 2026-12-08; engine APIs only, no contract change):** world.h: `OskWorldConfig.gpu`
  (synthetic meshes; NULL disables tree LOD + water planes), `tree_lod_enabled`, `tree_lod_cells` (16), `water_enabled`,
  `landscape_heap_bytes`; stats `refs_hidden_enable`, `tree_*`, `water_draws`; `osk_world_set_ref_state_fn(fn, user)`
  (fn(form) -> 1 disabled / 0 enabled / -1 unknown; Q3: 1 and 0 both override the initial state and enable parents; evaluated
  for PERSISTENT and ENABLE_PARENT refs, every 30 frames),
  `osk_world_ref_enabled(cell_id, ref_index)`, `osk_world_water_table()` (OSKQ, read at open). Enable parents: child
  hidden = parent hidden XOR OPPOSITE, parent looked up in its own cell, then across ready cells by form id, then the
  callback, then its own DISABLED flag. New module engine/grass (`osk_grass_init/frame/stats/shutdown`, budgets in
  OskGrassConfig: radius 1280, fade_band 256, far_density 0.35 beyond density_lod_distance 384, max_chunks 16,
  max_tris_drawn 12000 nearest-first). gfx.h:
  `osk_gfx_set_water_types(table)` (call per frame or after world open; rebuilds live water material blocks).
  Synthetic OSKM convention (engine/world/synth_mesh.h): kind in `OskMeshHeader.reserved[1]` (1 tree LOD -> treelod_v,
  2 water plane, 3 grass -> grass_v); any OSK_MAT_WATER material now uses water_v/water_f with its OSKQ type (synthetic
  planes: env_mask_key = WATR form id; converted .btr water: the world's LOD water, then default water).
  app.h: `osk_app_set_camera(pos, yaw, pitch)` (free camera). Vita capture mode: ux0:data/opensk/capture.txt =
  "x y z yaw_deg pitch_deg hour weather_hex" (osk-view `--pos/--yaw/--pitch/--hour/--weather`), HUD off, logs
  "capture: settled at frame N". Details: docs/visual/W2_REPORT.md.
- **Audio clip duration + voice life cycle, slice voices (H3, 2026-12-08; engine API only, no format change):**
  `engine/audio/audio.h`: `f32 osk_audio_clip_duration(u64 key)` = num_frames / sample_rate of the payload's OskSoundHeader
  (no decode, loops not expanded; < 0 if the key is in no mounted pack). Answered from the resident cache, else one
  synchronous 48-byte pread of the header, cached in a 128-entry table (cleared on every mount; reads counted in
  `OskAudioStats.clip_header_reads`). Game thread. `int osk_audio_voice_state(OskVoice)` -> `OSK_VOICE_NONE` (handle 0) /
  `PENDING` (accepted, data not arrived) / `PLAYING` (mixer started it; set by the mixer via `start_gen[]`) / `DONE` (played
  out, stopped, stolen, load failed, or slot reused). engine/dialogue times each response by its clip
  (`clip + OskDialogueConfig.voice_pad_seconds`, default 0.3 s), starts the clock when the voice is PLAYING (waits at most 1 s
  for data), never ends a line while its voice is audible, and falls back to the text estimate without a clip; scene lines
  (`scene_line` hook) return the summed clip lengths. View fields `line_seconds`, `line_timed_by_clip`, `voice_state`; stats
  `timed_by_clip/timed_by_text/voices_started`. Log lines `dialogue: voice start <path> (<s>) at (x y z) -> queued|...` and
  `dialogue: voice playing after N ms`.
  Voice type of a speaker: `OskDialogueConfig.actor_traits_npc` (app: `osk_actors_traits_npc(ref)` = ACHR.npc -> NPCA.traits_npc,
  new in engine/actor) -> NPC_ VTCK, else the quest system's REFL walk (which returns 0 for levelled/LVLN-templated actors such
  as Whiterun guards). `osk_dialogue_voice_type(ref)` exposes it.
  **voices_generic.osk** (OSK_ASSET_SOUND, same IMA ADPCM 22.05 kHz mono as voices.osk, no lip payloads): every voice line the
  slice's actors can speak that voices.osk lacks, chosen from the records v1.4 tables by `osk-audio --slice-voices`
  (tools/oskc/voice_select.h: slice actors from ACHR regions + Riverwood/Whiterun LCTN trees, voice type via NPCA traits,
  speaker-static CTDA filter incl. fixed quest aliases and scene speakers). Mounted by the app after voices.osk (5 of 8 audio
  pak slots with soundscape.osk). Built by build_data.sh stage 8 (`OSK_SKIP_VOICES_GENERIC=1`, budget
  `OSK_VOICES_GENERIC_BUDGET_MB`, default 900).
- **Routes + tools (T-P2, 2026-12-08):** route files gained `interior CELL` (play inside an interior via
  `osk_app_travel`; first waypoint Z = floor; the next exterior route travels back out and snaps to the ground),
  `lookahead N` (walk carrot, default 80, was a fixed 200) and `stuck S` (walk: end the route when the player gains
  < 32 units in S seconds, default 3; summary `tracking.blocked {x, y, segment, t_s}`). Settle waits for
  transition NONE + `static_cells_pending == 0` (up to 30 s past warm-up). `has_feature("interior")` = 1. CSV/JSON
  counters added: `gpu_alloc_failures` (also summed into `alloc_failures`), `ub_binds`, `sort_us`, `draw_us`
  (OskGfxExtraStats, Vita). Host `cpu_ms` = `osk_prof_last_cpu_ms()` (was the sum of five zones, missing actors/quest).
  `osk-records` exits 3 without writing if records.osk or actor_records.osk would lose an existing entry/table kind
  (`--no-keep-existing`, or a converter that no longer produces a table); `--allow-drop` overrides
  (tools/oskc/records_guard.h).
- **Quest/world integration (Q3, 2026-12-08; engine APIs + one save-blob section, no records change):**
  `engine/quest/quest.h`: `osk_quest_ref_enable_state(qs, ref)` -> `OSK_QREF_DEFAULT` (-1, follow the placement) /
  `OSK_QREF_ENABLED` (0) / `OSK_QREF_DISABLED` (1), enable-parent chains included; `osk_quest_ref_moved(qs, ref, pos, rot,
  world, cell)` (MoveTo/SetPosition/PlaceAtMe); `OskQuestWorldFns {ref_position, actor_traits_npc, user}` +
  `osk_quest_sys_set_world_fns` (live positions for markers; traits NPC_ for GetIsVoiceType/GetIsRace/GetIsSex);
  `osk_quest_actor_killed(qs, victim, killer)` (dead flag, GetDeadCount, OnDeath to the ref and its aliases, 'KILL' story
  event R1 killer / R2 victim / L1 location); `osk_quest_sys_sync_clock(qs, &game_days)` (writes GameHour, GameDaysPassed,
  GameDay/Month/Year from the GLOB record date; returns 1 with the new time when scripts wrote GameHour/GameDaysPassed)
  and `osk_quest_game_days`; `osk_quest_objective_text(qs, quest, obj, buf, cap)` (<Alias=...> substituted);
  `OskQuestTarget` + `osk_quest_objective_targets` / `osk_quest_active_targets` (HUD quest first, `active` flag,
  `approx` = location marker, `in_player_space`); `osk_quest_q3_stats`; app singleton `osk_quest_set_player_space(world,
  interior_cell)`. `osk_quest_load` now resets the VM and globals before restoring.
  `engine/script/script_vm.h`: `osk_script_reset(vm)` (drops instances, threads, events, timers; keeps classes, natives,
  clock); stats `stacks_restored`, `stacks_dropped_on_load`. Save blob: 'STK2' section (restorable threads: state, wait
  left, pending value, frames by class + function index/name + pc/base + instance, registers) replaces 'STAK' (still read
  and skipped); documented in shared/include/osk/script.h. Threads whose class/function no longer matches are dropped
  (counted).
  `engine/dialogue/dialogue.h`: `OskDialogueConfig.scene_hearing_radius` (1500), `osk_dialogue_set_listener(pos, world,
  cell)` (call per frame; init clears it; unset = every scene line is heard), stats `scene_heard/scene_unheard`.
  `engine/actor/actor.h` (A1-owned, additive): `OskActorRefState {enable, moved, pos, heading, world, cell}` +
  `osk_actors_set_ref_state_fn(fn, user)`.
  `engine/audio/soundscape.h`: `osk_soundscape_cell_location(world, gx, gy, interior_cell)` (LCTN from OSSC).
  `engine/ui`: the journal reads `osk_quest_tables(qs)->qust` + `osk_quest_objective_text`; no QUST/STRP copy.
  Details: docs/quest/README.md (Q3 section).
- **Actors API + save chunks (T-A1-ACT, 2026-12-08, additive):**
  - `engine/actor/actor.h` adds:
    - `osk_actors_pick(origin, dir, range, flags, OskActorPick*)`: ray against pose-fitted vertical capsules.
      `OSK_ACTOR_PICK_CONE` adds a 25° cone and `OSK_ACTOR_PICK_DEAD` includes corpses. The app's talk prompt uses an
      eye-height ray plus the cone, range 200.
    - `osk_actors_get`, `osk_actors_list` and `osk_actors_position` (`OskActorState`: pos, heading, scale, capsule,
      world/cell, loaded/dead/combat/talking), plus `osk_actors_is_dead`.
    - `osk_actors_set_talking(ref, listener)` and `osk_actors_talking()`: the speaker stops its package, faces the
      listener and turns its head.
    - `osk_actors_armor(ref, &rating, &pieces, &shield)`: outfit armour from the ARMA→ARMO map. The app feeds it to combatant
      `def.armor_rating`.
    - `osk_actors_save_bound`, `osk_actors_save` and `osk_actors_load`.
    - `OskActorStats` gains `furn_clip_sets/furn_clip_bytes/mem_bytes/armor_map/talking`.
  - `engine/save/save.h`:
    - `OSK_SAVE_CHUNK_ACTORS 'ACTR'` v1 (dead refs and positions).
    - `OSK_SAVE_CHUNK_COMBAT 'CMBT'` v1 (`SaveCombat` + raw `OskCombatant`).
    - Layouts are in docs/save/SAVE_FORMAT.md; a save without ACTR revives everyone.
  - `engine/game/collision.h`: `osk_collision_revision(w)`, which changes on any terrain or instance add/remove.
  - `OskPlayer` gains `blk_*` fields for the blocked-move cache. They are internal; `osk_player_place` clears them.
  - New pak **actors_npc_tex.osk** (OSK_ASSET_TEXTURE, NPC and FaceGen textures), mounted by the actor module after
    actors_npc.osk. Built by `scripts/build_actor_tex.sh` (build_data.sh stage 4b).
- **Items / inventory (T-I1, 2026-12-08, additive):**
  - New module `engine/inventory/inventory.h` (`osk_inventory`, deps core/asset/world/game). Pure C; fixed static
    storage of about 202 KB, no per-frame allocation. It covers:
    - Item db: `osk_items_init` (16 OSKR tables: WEAP/ARMO/AMMO/MISC/KEYM/BOOK/ALCH/INGR/SLGM/CONT/LVLI/OTFT/NPC_/STRP
      plus ARMA/ASTR from actor_records.osk), `osk_items_kind`, `osk_items_get` (`OskItemInfo`, 512-entry cache),
      `osk_items_armor_model(armo, first_person)` (ARMA path key, `_1` weight variant, `1stperson` prefix),
      `osk_item_effect_av` (restore MGEFs only).
    - Inventories: `OskInvStack {form, count, flags EQUIPPED/QUEST/STOLEN, kind}`, `OskInventory` with
      `osk_inv_add/remove/count/find/weight/list(category)/transfer`.
    - Player: `osk_inv_player()` (256 stacks), `osk_inv_player_reset()` (G1 iron set + sword + shield, equipped),
      `osk_inv_equip(form, on)` (slot rules; bows/staves/crossbows → `OSK_ERR_UNSUPPORTED`), `osk_inv_equip_stats`,
      `osk_inv_equip_revision`, `osk_inv_use` (potions/food/ingredients), `osk_inv_effects_tick`.
    - Loot: `osk_loot_seed(ref)`, `osk_loot_resolve_lvli/container/npc` (deterministic per seed), and the
      container store `osk_loot_open(ref, base, kind)` / `osk_loot_touch`.
    - Levelled lists are never items (issue #29): `osk_inv_add` of an LVLI adds what it gives at `osk_loot_level()`;
      `osk_items_is_list(form)` tells; `OskQuestItemFns.roll(user, list, count, form, n, cap)` does it for quests (-1 = not a
      list); `osk_loot_unlist()` mends the bags, containers and dropped piles of older saves. `osk_rec_lookup_row` zeroes `out`
      when it finds nothing.
    - World items: `osk_witems_cell_event` (index of the loaded cells), `osk_witems_pick(eye, dir, reach,
      occluder)`, `osk_witems_take`, the taken set (`osk_witems_is_taken/set_taken/revision`), dropped piles
      (`osk_witems_drop`, `osk_witems_dropped`) and `osk_witems_set_player`.
    - Save blobs: `osk_inv_save/load`, `osk_witems_save/load`, `osk_loot_save/load`.
  - `engine/world/world.h`: `OskWorldRefCandidateFn` + `osk_world_set_ref_candidate_fn(fn, user)` (refs for which the
    ref-state callback is consulted besides persistent / enable-parent refs; evaluated once per ref on cell READY;
    returns `OSK_WORLD_CAND_ITEM` (item fade range), `OSK_WORLD_CAND_REF` (the ref's own fade range) or 0) and
    `osk_world_ref_state_changed()` (re-evaluate masks on the next update). Semantics of existing calls unchanged.
  - `engine/quest/quest.h`:
    - `OskQuestItemFns {count, add, user}` + `osk_quest_sys_set_item_fns(qs, fns)`: AddItem/RemoveItem/GetItemCount and
      the GetItemCount/GetGold conditions go to the app's inventory for the player. Other containers, and returns < 0,
      fall back to the KV_ITEM store. RemoveItem honours akOtherContainer.
    - `osk_quest_item_acquired(qs, item, count, owner, container, acquire_type)` fires the 'AIPL' story event.
  - `engine/game/player_body.h`: `OskBodyEquip` + `osk_body_set_equipment(&e)` (3rd/1st-person skinned mesh keys,
    weapon/shield keys; meshes kept by key, loads only new ones).
  - `engine/game/rec_lookup.c`: 'ASTR' (string pool) opens without a key column, like 'STRP'.
  - `engine/save/save.h`: `OSK_SAVE_CHUNK_INVENTORY 'INVT'`, `OSK_SAVE_CHUNK_WORLD_ITEMS 'WITM'` and
    `OSK_SAVE_CHUNK_LOOT 'LOOT'` (layouts in docs/save/SAVE_FORMAT.md).
  - `engine/app/app.h`:
    - `OskAppLootRequest {ref, base, kind, owned, name, auto_close_s}` + `osk_app_take_loot_request`: CROSS on a
      container or corpse; the glue opens the UI.
    - `osk_app_item_acquired(form, count, container, stolen)`.
    - `OskAppItemInfo` + `osk_app_item_info()` (target, prompt, timings).
    - `osk_app_items_autoloot(on)`.
  - `engine/ui/ui.h`:
    - Screens `OSK_UI_INVENTORY` and `OSK_UI_CONTAINER` (added before `OSK_UI_SCREEN_COUNT`). Pause menu entry
      INVENTORY at index 4; JOURNAL, MAP, SETTINGS and QUIT each move down one.
    - `osk_ui_open_inventory()`, `osk_ui_open_container(ref, base, kind, owned, name, auto_close_s)`,
      `OskUiItemListener` + `osk_ui_set_item_listener`, `osk_ui_inventory_stats`.
  - Details: docs/inventory/README.md.
- **Streaming texture readiness (T-S1, 2026-12-08, additive; new contract shared/include/osk/textail.h v1):**
  - `osk/pak.h`: `OSK_ASSET_TEXTAIL = 13`.
  - `osk/textail.h` (OSTT v1): mip-tail sidecar, one pak entry with key `osk_synth_key(OSK_ASSET_TEXTAIL,0,0,0)`
    in `textures_tail.osk`.
    - Layout: 64 B header, then `OskTexTailEntry[entry_count]` (48 B each, sorted by key), then the tail data.
    - Each entry holds a texture's levels `first_mip..` (largest level <= `max_dim`, default 16), copied
      byte-for-byte from the end of the source payload, padded to 16 B.
    - Stale check: an entry is used only when `src_offset`/`src_size` match the entry the runtime finds with
      `osk_assets_find`. A rebuilt texture pak without a rebuilt sidecar degrades to the read path; it never shows
      wrong pixels.
    - `OSK_TEXTAIL_F_CHAIN_OK`: the standard level sizes match the payload, so partial reads (levels k..) are valid.
    - Excluded: cube maps and `OSK_TEXCLASS_LOD`. A 16x16 LOD/billboard atlas loses its alpha cut-outs and draws
      solid quads.
    - Built by `osk-textail` (tools/oskc/main_textail.cpp) from actors_static_tex, actors_npc_tex and textures
      (first pak wins). It is not yet a build_data.sh stage: re-run it after any texture pak is republished.
  - `engine/asset/resource.h`:
    - `OskResConfig` appended `draw_gate`, `tail_upgrade_priority`, `tex_dim_per_priority`, `stale_decay_frames`.
    - `OskResStats` appended `gate_waiting`, `tail_entries`, `tail_bytes`, `tail_hits`, `tail_stale`,
      `tex_downgrades`, `requests_issued`.
    - `OSK_RES_DRAW_*` + `osk_res_draw_state(h)`, `osk_res_load_tails()`.
    - Behaviour change: with `draw_gate` (default 1), `osk_res_mesh_gpu`, `osk_res_terrain_gpu` and
      `osk_res_mesh_draw_info` return 0 until every texture dep is resident (a tail counts) or failed.
  - Legacy switch for A/B runs: env `OSK_RES_LEGACY=1` (host) or `ux0:data/opensk/res_legacy.txt` (Vita) sets
    `draw_gate=0`, `stale_decay_frames=0`.
  - `engine/asset/stream.h`: `OskStreamConfig.sim_fixed_us`, `sim_us_per_kib` (storage model; the IO thread pads
    each read to the modelled time).
    - Host: env `OSK_STREAM_SIM="card"` (= 3300,82) or `"fixed,per_kib"`.
    - Vita/Vita3K: `ux0:data/opensk/stream_sim.txt` ("3300 82").
    - Default 0 = off.
  - `engine/world/world.h`:
    - `OskWorldConfig` appended `fade_frames` (8), `fade_max_radius` (160), `fade_grace_frames` (30): vertex
      scale-in about the sphere centre, no alpha.
    - `OskWorldStats` appended `refs_placeholder`, `refs_wait_tex`, `refs_low_mip`, `refs_fading`,
      `scene_complete`, `incomplete_ms/frames`, `last_complete_ms/frames`, `complete_events`, `appear_*`,
      `appear_hist[7]`, `appear_big_*`.
  - Route CSV (appended columns): `refs_placeholder`, `refs_wait_tex`, `refs_low_mip`, `refs_fading`,
    `scene_complete`, `incomplete_ms`, `gate_waiting`, `res_requests`, `tail_hits`, `tex_upgrades`, `tex_downgrades`.
    The summary JSON gained `readiness` and `appear` blocks.
  - `engine/app/app.c`: mounts `textures_tail.osk` after `textures.osk` when present (optional).
- **Records v1.5 + magic runtime (T-M1, 2026-12-08, additive; details docs/magic/README.md):**
  - New header `shared/include/osk/records_magic.h`, with layout sizes asserted. It adds nine RTAB tables to records.osk,
    each with the same layout as the other record tables (sorted u32 form keys, rows, u32 lists, 'STRP' strings):
    - 'SPEL' (`OskRecSpel` 64 B: SPIT cost/type/cast/delivery/charge, ETYP, MDOB, effects list {mgef, magnitude, area,
      duration}, `cond_mask` = effects with CTDA conditions);
    - 'MGEF' (`OskRecMgef` 160 B: DATA flags/base cost/assoc/skill/resist AV/archetype/AVs/projectile/explosion/
      cast+delivery/taper/lights/art, SNDD six sound slots, `conditions` = CTDA count);
    - 'ENCH' 44 B, 'SHOU' 52 B (three words, spells and recovery times), 'WOOP' 8 B, 'PROJ' 72 B, 'LIGH' 64 B,
      'ARTO' 16 B, 'EXPL' 64 B.
    - Written by `osk-records` (tools/oskc/magic_records.cpp); `osk-records dump --table SPEL|MGEF|...` prints them.
    - Live records.osk: 91 tables (SPEL 827, MGEF 957, ENCH 604, SHOU 75, WOOP 81, PROJ 134, LIGH 435, ARTO 201,
      EXPL 143).
  - New module **engine/magic** (`osk_magic`, pure C, no allocation, no actor/gfx/audio dependency):
    - `magic.h` holds the GMSTs, formulas (`osk_magic_effect_cost/skill_cost/resist_mult`) and the runtime
      `OskMagic`. Its API is `osk_magic_init/equip/set_shout/set_targets/update/cancel/apply_spell/lights/
      light_remaining/restore_light`; hooks `OskMagicHooks` {target, hit, raycast, sound, sound_stop}; save blob
      `OskMagicSave` + `osk_magic_save_fill/parse/apply`.
    - `magic_data.h` (`osk_magic_data_open`, `osk_magic_load_spell/load_shout/resist_from_spells/load_light`) resolves
      spells from records.osk.
    - `magic_fx.h` (`osk_magic_fx_init/update/build_draws/stats`) holds the glow-disc visuals: runtime OSKM meshes
      created through `OskGpuApi`, EFFECT material, additive, translucent pass.
  - `engine/actor/actor.h`: `osk_actors_knockback(ref, vel[2], time)`, a ground slide that decays linearly and stops at
    walls and ledges. It also moves corpses.
  - `engine/game/player_body.h`:
    - `osk_body_set_magic_hands(left, right)` hides the drawn weapon (right) or the shield (left) of a spell hand.
    - `osk_body_hand_pos(hand, out)` returns the world position of the SHIELD/WEAPON bone of the drawn rig.
  - `engine/save/save.h`: `OSK_SAVE_CHUNK_MAGIC 'MAGC'` v1 (layout in docs/save/SAVE_FORMAT.md).
  - `engine/app/app.h`: `osk_app_magic_menu()` (toggle) and `osk_app_magic_menu_open()`; main_vita opens the menu on
    SELECT + SQUARE (a SELECT hold alone stays I1's inventory) and closes it on SELECT.
  - The glue lives in the new `engine/app/app_magic.{h,c}`, compiled into osk / osk-sim and into the two app tests
    that build app.c (tests/app.cmake, tests/save.cmake).
  - Input: spell hands take R/L away from attack/block, and SQUARE becomes tap = draw, hold = shout. The new capture
    trigger `automagic.txt` needs autocombat.txt; on host, use `OSK_AUTOMAGIC`.
- **Hitch attribution + interior matrix (T-P3, 2026-12-08; additive, no format change):**
  - `engine/core/log.h`: `osk_log_set_async(on)` — log file writes go to a writer thread (two 16 KB buffers; a busy
    writer defers a soft flush, errors and `osk_log_flush` still write/drain synchronously). `OskLogStats {flushes,
    handoffs, blocking_flushes, max_blocking_us, blocking_us}` + `osk_log_stats()`. main_vita enables it unless
    `ux0:data/opensk/log_sync` exists (A/B); host stays synchronous.
  - `engine/core/os.h`: `osk_os_thread_start(name, fn, arg)` (detached helper thread; Vita 16 KB stack) and
    `osk_os_sleep_us(us)`.
  - `engine/platform/file.h`: `osk_file_mark_game_thread()` + `OskFileSyncStats {reads, opens, max_us, bytes, us}` /
    `osk_file_game_thread_stats()` — `osk_file_open` / `osk_file_read_at` calls made on the marked thread are timed
    and counted (route.c marks the game thread at route init). Other threads pay one thread-id compare.
  - `engine/gfx/gfx.h` `OskGfxExtraStats` appended (per frame unless noted): `wait_begin_us` (begin_frame waits,
    incl. a timing sample's drain), `wait_end_us` (EndScene → display queue), `stall_us` / `stall_chunks` (32-draw
    chunks of the draw loop that took > 1 ms = sceGxm blocked on a full ring), `stall_gpu_done` (stalled chunks during
    which a GPU frame completed), `max_chunk_us`, `gpu_busy_at_submit`, `programs_created` / `program_us`
    (cumulative lazy shader-patcher program creation). New debug flag `OSK_GFX_DBG_NO_POINT_LIGHTS` (1 << 21).
  - Route GPU timing samples (`gfx_gpu_timing`) now drain the display queue first (clean, like the matrix); file
    `ux0:data/opensk/gfx_gpu_timing_raw` restores the run-1/2 method.
  - `engine/game/rec_lookup.h`: `OskRecLookup` gained `res`, `res_off`, `res_size`, `keys_shared`. Opened tables are
    held in RAM (shared, refcounted): whole payload when <= `OSK_REC_RESIDENT_FULL_KB` (512), else rows only for keyed
    tables <= `OSK_REC_RESIDENT_ROWS_KB` (1280; NPC_). `osk_rec_lookup_resident_bytes()`. STRP stays on the card.
    Semantics unchanged; reads that hit RAM do no IO.
  - `engine/inventory/item_db.c`: `osk_items_kind` for ALCH reads only the row (no name / effects).
  - `engine/actor/actor.c`: furniture clips load through `osk_stream` (async); a furniture use waits (state
    "loading") until its 3 clips arrive.
  - Route CSV (appended columns): `actors_ms`, `combat_ms`, `items_ms`, `grass_ms`, `quest_ms`, `untracked_ms`
    (frame_sim minus all zones), `gpu_sampled`, `gfx_wait_ms`, `gxm_stall_ms`, `gxm_stall_chunks`, `stall_gpu_done`,
    `max_chunk_us`, `gpu_busy_at_submit`, `programs_created`, `program_ms`, `sync_io`, `sync_io_kb`, `sync_io_ms`,
    `log_block_ms`. Summary JSON gained `hitch_attribution {window_unsampled, hitch_classes, zones, sync_io_total,
    programs_created}`.
  - gpu_matrix.txt: `pose … [WEATHER] [cell=CELL]` (interior pose, cell-local eye; travels in/out), up to 10 poses;
    default pose 5 `riverwood_inn`; variants `no_point_lights`, `no_point_lights_unlit`, `flat_no_blend`; meta JSON
    poses gained `cell`.
- **Mesh contract v1.5 + vertex-cost interfaces (T-E6, 2026-12-08; additive, OSK_MESH_VERSION unchanged):**
  - `shared/include/osk/mesh.h`: `OSK_MESH_F_LODS` (header flag 0x0002, statics only) and `header.reserved[0]` = byte
    offset (16-aligned) of an `OskMeshLodTable {magic 'OSKD', u16 level_count (1..OSK_MESH_MAX_LODS = 2),
    u16 submesh_count, f32 error[2], u32 reserved[2]}` (24 B), followed by `OskMeshLodRange {u32 index_first,
    u32 index_count}[level][submesh]`.
    - LOD indices sit after the base indices in the same 16-bit index block and are submesh-local like the base ones.
    - `header.index_count` stays the base count, so readers that ignore the flag draw full detail (old engines load
      the new pak unchanged).
    - An empty range means the submesh vanishes at that level.
    - `error[l]` is the object-space geometric error (units) of level l + 1, non-decreasing. It includes vertex
      normal/colour deviation (meshopt_simplifyWithAttributes, weight 0.1 × mesh extent).
    - Translucent submeshes (alpha blend / effect / water) repeat their base indices at every level.
    - Skinned meshes keep using reserved[0] for the skin block and never carry LODs.
  - Converter (osk-mesh) defaults:
    - Exact weld (meshopt_generateVertexRemap over all 16 attribute floats), then optimizeVertexCache, then
      optimizeVertexFetch.
    - The overdraw pass is dropped: TBDR HSR, and it cost cache efficiency.
    - LODs are 2 levels (ratio 0.5 / 0.2, error cap 2% / 6% of the largest AABB extent, min 64 tris, a level must
      remove >= 15%). They are simplified jointly across submeshes, so seams are kept and there are 0 cross-submesh
      triangles, and every level is vertex-cache ordered.
    - Flags: `--no-lod`, `--lod-levels N`, `--lod-normal-weight W`, `--no-weld`, `--overdraw`.
  - `engine/gfx/gfx_meshlod.h` (header-only, shared by gfx_submit.c, osk-sim's mock submit and osk-view):
    - `osk_meshlod_k` (projection factor: distance to the bounding sphere's surface, largest column scale).
    - `osk_meshlod_select[_cached]`: finest level with projected error < threshold. Hysteresis: coarsen below
      thr × 0.75, stay while < thr; state is keyed by (world matrix pointer, mesh), 4096-entry direct-mapped.
    - `osk_meshlod_table` (validated against the payload size), `osk_meshlod_ranges`.
  - `engine/gfx/gfx.h`:
    - `osk_gfx_set_mesh_lod(f32 px)`: default 2.0 px since T-LOD2 (was 1.0), 0 = off. Vita `gfx_mesh_lod_px` = tenths of a pixel.
    - Diag files `ux0:data/opensk/gfx_mesh_lod_px` (tenths of a pixel) and `gfx_mesh_lod_off`.
    - Debug flags `OSK_GFX_DBG_PL_FRAMEWIDE` (1<<22), `OSK_GFX_DBG_TERRAIN_ROWMAJOR` (1<<23),
      `OSK_GFX_DBG_MESH_LOD_OFF` (1<<24); bit 21 is T-P3's `OSK_GFX_DBG_NO_POINT_LIGHTS`. Each E6 flag restores the
      pre-E6 behaviour; matching gpu_matrix variants
      `pl_framewide`, `terrain_rowmajor`, `mesh_lod_off`.
    - `OskGfxExtraStats` adds `pl_draws`, `mesh_lod_draws[2]`, `mesh_lod_tris_saved`.
  - Renderer behaviour:
    - Point-light program variants are now chosen per draw: only draws whose world bounding sphere touches a frame
      light sphere use them, and the attenuation is exactly 0 outside the radius.
    - The terrain index buffer is drawn in 4-quad column bands (ACMR 1.06 → 0.66).
  - `engine/app/app.h`: `OskAppConfig.lod_switch_cells[3]` (0 = world default {5,8,32} since the 2026-12-08 HARDWARE A/B; was {8,16,32}).
    - osk-sim reads `OSK_LOD_SWITCH="a b c"`; Vita reads `ux0:data/opensk/lod_switch_cells.txt`.
    - Coarser values exposed LOD-block artifacts in T-E6; root cause fixed in T-L1 (below), any value is now safe.
  - osk-sim:
    - `--pose X Y Z YAW PITCH HOUR WEATHER` (gpu_matrix poses).
    - `OSK_VCACHE_STATS=out.json` [`OSK_VCACHE_SKIP`, `OSK_VCACHE_LOD`, `OSK_VCACHE_LOD_PERSUB`]: post-transform
      cache, VS program, distance/px and LOD simulation (bench/vcache/vcache_report.py).
    - `OSK_MESH_LOD_PX` (mock LOD threshold).
    - "HOST mock submit route avg" line for route runs.
  - Tools:
    - `osk-vcache [--names f] [--top N] [--json f] pak...`: per-pak ACMR/ATVR under FIFO 16/24/32 and LRU 16/32.
    - `osk-view --mesh-lod-px N`.
  - Route CSV appended columns: `pl_draws`, `mesh_lod_draws`, `mesh_lod_tris_saved` (Vita gfx).
- **T-L1 distant LOD selection (engine/world, branch t3/fix-distant-lod-selection):**
  - Draw items of LOD blocks now always carry a world matrix (`OskDrawItem.world != NULL`, `lod` = level): identity
    rotation, translation = (grid_x, grid_y) * OSK_CELL_SIZE for kind 0 (.btr, block-local vertices per osk/world.h),
    0 for kind 1 (.bto). Before, every .btr block was drawn at the world origin.
  - `engine/world/lod_select.h` (new, header-only): `OskLodSelect` + `osk_lod_select_block()` is the quadtree world.c
    runs. Rules: split below `lod_switch_cells`, **always split blocks above L4 that overlap the loaded-cell rect**
    (terrain/detail keep regions + prediction), never split when a terrain child is missing (no holes). One quadtree for
    .btr and .bto (matched levels).
  - `lod_block_covered`: blocks of every level are tested (loop clipped to the grid); terrain blocks reaching outside
    the converted grid are never treated as fully replaced (they were hidden: holes in all L4/L8 terrain LOD outside
    the region).
  - LOD frustum culling uses the union of the footprint box and the mesh AABB (`osk_res_mesh_bounds()`, new in
    engine/asset/resource.h: object-space AABB from the mesh header, 0 until the metadata is parsed).
  - `OskWorldConfig.lod_radius_cells` (default 0 = roots are the L32 blocks over the converted grid, unchanged);
    > 0 = every L32 block closer than that (LOD beyond the grid). `OskAppConfig.lod_radius_cells`; the override takes an
    optional 4th value (`OSK_LOD_SWITCH="a b c r"`, `lod_switch_cells.txt`).
- **No game-thread file reads after init (T-P4, 2026-12-08; additive engine APIs, no format change):**
  - `engine/script/script_vm.h` — async class loading (optional, off by default):
    - `OskScriptConfig.class_request(user, class_name_id, key)` starts a background load and returns 0 (pending)
      or 1 (resident now); `OskScriptConfig.max_deferred` (default 128).
    - `osk_script_set_async_classes(vm, on)` / `osk_script_flush_deferred(vm)`.
    - While on, an engine call (attach, event, fragment) whose classes are not resident is queued per object, in
      order. The queue runs at the start of `osk_script_run` once the classes arrive. A stack that reaches a
      missing class (cast, call, property, static) waits in state WAIT_CLASS and re-runs the instruction.
    - `osk_script_run_fragment` may return `OSK_SCRIPT_STACK_DEFERRED`. A full queue runs the call synchronously.
    - `osk_script_save` flushes the queue first, so STK2 is unchanged. `osk_script_load` runs synchronously.
    - `OskScriptStats` adds `classes_pending`, `class_requests`, `class_suspends`, `stacks_class_wait`,
      `deferred_now`, `deferred_peak`, `deferred_total`, `deferred_forced_sync`.
  - `engine/quest/quest.h`:
    - quest_app streams `.pex` classes through `osk_stream` and turns async classes on after quest init.
    - `osk_quest_class_load_stats(&requests, &sync_loads, &sync_after_init)`.
  - `engine/asset/stream.h`:
    - `osk_stream_initialized()`.
    - `OskStreamStats.last_pump_max_cb_us` / `max_cb_us` (slowest single completion callback),
      `last_pump_lock_us` / `max_lock_us` (longest queue-lock wait) and `slow_events`.
    - `OSK_STREAM_SLOW_US` (3 ms): a callback or lock wait that long logs `stream: slow callback|lock wait N us (cb ADDR
      ref ADDR, size, result)`, first 64. Symbolise: addr − ref + ELF address of `osk_stream_pump`.
    - Route CSV appended columns `stream_max_cb_us`, `stream_lock_us`.
    - Host only: `OSK_STREAM_PROFILE=1` dumps the per-callback count/total/max at shutdown.
  - Grass (`engine/grass/grass.h`):
    - The table and meshes for a world load asynchronously; grass draws nothing until they arrive.
    - Requests use the grass tier (0x30000100): below cells, above textures.
    - Grass is parked (chunks freed, table kept) while in an interior.
  - World and nav:
    - `osk_world_open`: worldspace indexes stay resident once read (at most 16; Tamriel 15 KB, WhiterunWorld 10 KB).
    - `cell_ready` prefetches the index of each door destination world through `osk_stream`.
    - A world change during play (back from an interior, a door into another worldspace) does no read. A teleport to
      a world never seen through a door still reads once, and that read is counted.
    - The "opened" log line ends with `index resident|read, N prefetched`.
    - The landscape water table is streamed.
    - `osk_nav_set_location` for an interior streams its cell. Tests pump `osk_nav_update` until `cells_pending == 0`.
  - `engine/audio/soundscape.h`: `osk_soundscape_preload(data_root)`. app.c `audio_init` calls it, so the first
    `osk_soundscape_*` call does no IO.
  - `engine/game/rec_lookup.h`: `osk_rec_lookup_list_range(lk, list, eu, cap, &off, &bytes)` returns 1 (resident),
    0 (needs a read, range returned) or -1. app_magic streams NPC_ spell lists that are not resident; resist values
    count once the list arrives.
  - Route summary `hitch_attribution.sync_io_route` counts game-thread sync calls since route start, including
    settle/travel frames that are not CSV rows. The route log line ends with `sync_io route N`.
  - Host `OSK_SYNC_IO_TRACE=1` prints a backtrace for each counted game-thread open/read.
  - Vita gfx: `gfx_programs_init` prewarms the 51 (vs, fs, layout, blend) programs seen on HARDWARE routes
    (`k_prewarm` in gfx_program.c; log line `programs: N of 51 prewarmed`). They are not counted in
    `programs_created`.
  - ctest `sync_io_real`: walk, flythrough and interior with `OSK_STREAM_SIM=card`. It fails if `sync_io_route` or
    `sync_io_total` != 0. It skips without data and takes about 40 s.
  - `test_app_world` asserts 0 game-thread sync file calls across door trips (exterior → interior → exterior).
- **Streaming IO: access-order paks + read coalescing (T-R2, 2026-12-08, additive; no on-disk format change):**
  - **OSKP layout:** payload order inside a pak is now a converter choice. `osk-pakorder` writes world first-use order,
    and the TOC stays sorted by key. Readers must never assume payloads are in key or conversion order.
    - textures_tail.osk records source offsets: rebuild it whenever textures.osk is re-laid out (relayout_paks.sh
      does).
    - build_data.sh stage 10 re-lays out world_tamriel / world_whiterun / interiors / meshes / textures / collision
      (`OSK_SKIP_RELAYOUT=1` skips it).
  - `engine/asset/stream.h`:
    - New `OskStreamConfig` fields:
      - `coalesce_gap`, `coalesce_max`, `coalesce_max_members`: defaults 64 KiB, 512 KiB, 32; gap 0 = off.
      - `cost_fixed_us`, `cost_rand_us`, `cost_us_per_kib`: the benefit test (3300, 900, 85).
      - `sim_seq_us`, `sim_rand_us`: sequential-aware storage model.
    - New `OskStreamStats` fields: `reads_total`, `coalesced_reads`, `coalesced_members`, `device_bytes_total`,
      `gap_bytes_total`, `seq_reads`. `bytes_total` still counts requested bytes.
    - `in_flight` can now exceed 1: it counts the members of a coalesced read.
    - **Semantics:**
      - The highest-priority queued request still starts first.
      - Lower-priority neighbours may complete with it. Their callbacks pump in priority order.
      - A coalesced read that fails fails all its members (OSK_ERR_IO).
      - Cancel semantics are unchanged; an in-flight member gets OSK_STREAM_CANCELLED.
    - **Switches:**
      - Host env: `OSK_STREAM_COALESCE="gap_kib,max_kib"` ("0" = off), `OSK_STREAM_SIM=cardseq` or 4 numbers,
        `OSK_STREAM_TRACE=file` (per-request CSV at shutdown; `scripts/stream_trace.py`).
      - Vita: `ux0:data/opensk/stream_coalesce.txt` ("gap_kib [max_kib]", "0" = off), `stream_sim.txt` takes up to
        4 numbers.
    - The HOST storage model is now a deadline clock: sleep overshoot no longer accumulates per read.
  - `engine/asset/resource.c`: measurement knob `OSK_RES_IN_FLIGHT` / `ux0:data/opensk/res_in_flight.txt` (default 16
    unchanged).
  - `engine/world/world.h` `OskWorldStats`:
    - `cell_settle_events`, `cell_settle_ms_sum`, `cell_settle_ms_max`, `cell_unload_unsettled`,
      `cell_settle_ring[32]`.
    - Settle = OSKC request → every acquired mesh of the cell drawable (or failed).
  - Route summary.json gains a `stream_io` block (reads, coalesced_reads, coalesced_members, seq_reads, device_kb,
    gap_kb, io_busy_ms) and a `cell_settle` block (cells, avg, p50, p90, max ms, unloaded_unsettled). Both cover the
    route window.
  - `scripts/vita_auto.sh --pak NAME` (repeatable) always uploads that pak. `--paks` compares sizes only, and
    re-laid-out paks often keep their size.
- **Pop-in latency attribution + visible-first streaming (T-P5, 2026-12-08, additive; no format change):**
  - `engine/asset/stream.h`: `osk_stream_callback_times(&t_request, &t_start, &t_done)`. Inside a completion callback
    it returns the request's issue time and the device read start/end (`oskshim_time_us`; the HOST storage model is
    included). Outside a callback all three are 0.
  - `engine/asset/resource.h`:
    - `OskResTimeline` + `osk_res_timeline(h, &tl)`: per-slot stamps `want`, `issue`, `io_start`, `io_done`, `cb`,
      `ready`. Each is the low 32 bits of the clock with bit 0 set, and 0 means not reached; differences are wrap-safe
      up to ~71 min. Costs 24 B per slot (192 KB at 8192 slots), allocated in `osk_res_init`; without it, no
      timelines.
    - `OskResConfig.visible_boost` (default 64; 1 = off): weight in the issue order and the stream priority of a read
      that makes an on-screen object drawable. "On screen" = `osk_res_touch` in the current or previous update; an
      acquire alone does not count. Prefetch keeps weight 1 and texture upgrades 0.25.
    - `OskResConfig.max_upgrades_in_flight` (default 4; 0 = no cap): texture upgrade reads outstanding at once.
    - `OskResStats`: `creates`, `create_us_total`, `create_us_max` (renderer create cost in completion callbacks) and
      `upgrades_in_flight`.
    - Legacy mode (`OSK_RES_LEGACY` / `res_legacy.txt`) also sets boost 1 and no upgrade cap.
    - A/B knob "boost [upgrade_cap [max_issue_per_update]]": host `OSK_RES_P5="64 4 8"`, Vita
      `ux0:data/opensk/res_p5.txt`. Pre-T-P5 order = `"1 0"`.
  - `engine/world/world.h`:
    - `OskWorldConfig.fade_unseen` (default 0): the T-S1 scale-in now runs only for refs that would pop. That means a
      ref seen while its mesh loaded, or a ref whose cell became ready since the last build while the cell's box was
      in view. 1 restores the old behaviour (every ref the first time its mesh is drawable in view). Switch: host
      `OSK_WORLD_FADE_UNSEEN=1`, Vita `ux0:data/opensk/fade_unseen.txt` (exists = 1).
    - `OskWorldStats` gains (all totals since init):
      - `appear_ph` / `appear_ph_big` (`OskWorldAppearPhases`): each appear event is split into `OSK_AP_RES_QUEUE`,
        `IO_QUEUE`, `IO_READ`, `PUMP`, `GATE`, `DRAW`. Boundaries are clamped to first-visible, so the phases sum to
        visible → drawn. The struct also has events, frames, total, max per phase, dominant phase counts, a ms
        histogram, request lead time and `at_cell_ready` / `cell_pre_us`.
      - `cell_late_events`, `cell_late_us_sum`, `cell_late_us_max`: a wanted detail cell whose box was in view before
        it was ready.
      - `fade_starts`, `fade_skipped_unseen`.
  - Route summary.json:
    - `appear` is unchanged (totals since init, comparable with older runs).
    - New `appear_route`: the same counters over the route window.
    - New `appear_phases`: route window, with `all` and `big_ge8px` (avg ms per phase, share, dominant, histogram,
      lead, `at_cell_ready`, `cell_pre_avg_ms`, faded), `cells_late`, `creates` and `scale_in` (starts,
      skipped_unseen).
  - HOST trace: `OSK_APPEAR_TRACE=file` writes one CSV line per appear event at `osk_world_shutdown`. It has the
    visible/drawn times, the resource timeline, cell visible/ready times, mesh key, px, radius and distance.
- **Occlusion culling of exterior static refs (T-O1 occlusion, 2026-12-08, additive, opt-in; new contract
  shared/include/osk/occluder.h OSKO v1):**
  - `osk/pak.h`: `OSK_ASSET_OCCLUDER = 14`.
  - `osk/occluder.h` (OSKO v1): one pak entry with key `osk_synth_key(OSK_ASSET_OCCLUDER,0,0,0)` in `occluders.osk`.
    - Layout:
      - 64 B header;
      - `OskOccluderCell[]` (24 B, sorted by cell form id; `cell_src_size` + `ref_count` = stale check against
        the cell's OSKC payload);
      - `OskOccluderBox[]` (80 B);
      - `OskOccluderContrib[]` (8 B).
    - Box: object-space box of frame ref `ref_index`, keep-out box, camera z slab (`cam_z_max` 3.4e38 = none),
      inset, and contributor refs, each with the largest LOD world error it may be drawn at.
    - Runtime rules (all must hold, otherwise the box is skipped):
      - the frame ref is drawn at full scale this frame;
      - the camera's object-space z is inside the slab and the camera is outside the keep-out box;
      - every contributor is drawn at full scale with LOD error ≤ its bound, or is outside the frustum.
    - Stale cells are ignored, never misused.
    - Built by `osk-occluders` (tools/oskc/main_occluders.cpp; `--world --meshes --data --out [--cells x0,y0,x1,y1]`).
      It is not a build_data.sh stage.
  - `engine/world/occlusion.h`: pure CPU inner-conservative box raster + OBB test (`osk_occ_*`), resolution
    128×72 by default.
  - `engine/world/world.h`:
    - `OskWorldConfig` appended `occlusion_enabled` (world default 1, only effective with a table mounted),
      `occlusion_measure`, `occlusion_lod_px`, `occlusion_width/height`.
    - `OskWorldStats` appended `occ_boxes_considered/used`, `occ_refs_tested/culled`, `occ_draws_culled`, `occ_us`,
      `occ_table_cells/boxes`, `occ_stale_cells`, `occ_reject[9]`.
    - `osk_world_set_occlusion(int)` (runtime switch); `osk_world_occ_debug()` (measure-mode culls, HOST oracle).
  - `engine/app/app.h`: `OskAppConfig.occlusion_on` (default 0: occluders.osk is not mounted), `occlusion_measure`,
    `occlusion_lod_px`.
    - Switches: osk-sim `OSK_OCCLUSION=1`; Vita `ux0:data/opensk/occlusion.txt`.
    - HOST oracle: `OSK_OCC_ORACLE=N` (implies on + measure), with `OSK_OCC_VERBOSE`, `OSK_OCC_DUMP=dir`,
      `OSK_OCC_REF_SRC`, `OSK_OCC_CREDIT`, `OSK_OCC_PLANAR_MIN`.
  - gpu_matrix variant `occlusion_off` (a no-op unless the run enables occlusion).
  - Route CSV columns `occ_refs_culled`, `occ_draws_culled`, `occ_boxes`, `occ_us`.

- **Drawn scene independent of camera history (T-W3, 2026-12-08, additive):** `engine/world/world.h`
  `OskWorldConfig.draw_keep_ring` (default 0): exterior cells kept only by `hysteresis` (outside the wanted detail
  squares of the camera and the prediction) stay resident but are not drawn and do not hide object LOD blocks; their
  terrain still draws. A cell drawn again after a gap scales in (T-S1/T-P5 fade). 1 = pre-T-W3 (draw every ready
  cell). Switch: host `OSK_WORLD_DRAW_KEEP_RING=1`, Vita `ux0:data/opensk/draw_keep_ring.txt`. `OskWorldStats` gains
  `cells_ring_hidden` (last build_draws).
- **Per-mesh LOD threshold default 2.0 px (T-LOD2, 2026-12-08):** `osk_gfx_set_mesh_lod` / Vita `gfx_mesh_lod_px`
  default 20 (tenths); osk-sim mock and `OskWorldConfig.occlusion_lod_px` follow.
- **Per-draw vertex block for static programs (T-V3, 2026-12-08; shader ABI change inside engine/gfx + engine/shaders,
  no data format change):**
  - `engine/shaders/shader_abi.h`:
    - The static vertex programs `lit_v`, `lod_v`, `foliage_v`, `litnm_v`, `terrain_v` and `lodmsn_v` declare
      `uniform float4 uDraw[OSK_D_COUNT]` (8 rows, 128 B). `litnm_spec_v` declares `uDraw[OSK_D_COUNT_EYE]` (9 rows,
      144 B). They no longer read `uModel`.
    - Row layout: `OSK_D_CLIP` 0..3 = rows of `viewProj(camera-relative) × [R·diag(S) | T − cam + R·B]`, so clip =
      dot(row, float4(q, 1)) straight from the s16 position `q`. Then `OSK_D_SUN` 4 = Rᵀ·sun / |R| (w = 0),
      `OSK_D_AMB` 5..7 = (Rᵀ·row.xyz / |R|, row.w), and `OSK_D_EYE` 8 = Rᵀ(cam − T) / |R|² − B (spec only).
    - R is the 3×3 world rotation·scale, T its translation, S = `pos_scale`, and B = `model_bias` (or `pos_bias`).
    - Lighting runs in object space, which is exact for rotations and uniform scale; dot products are unchanged.
    - Other programs (effect, sky, water, grass, treelod, skinned, `*_pl*` point-light variants) keep `uModel[3]`.
    - A program declares `uModel` or `uDraw`, never both. gfx_program.c validates uDraw as exactly 32 or 36
      components.
    - `terrain_v` reads only the planar uv terms of the terrain material block (`EXTRA0.x/.w`, `EXTRA1.y/.w`).
    - The litnm programs no longer renormalise the normal and tangent (converter normals are unit length).
  - `engine/gfx/gfx_drawblock.h` (new, header-only):
    - `OskDrawBlockFrame`, built once per frame by `osk_drawblock_frame()`.
    - `osk_drawblock_build(out, nvec, frame, world, S, B)` uses NEON when `__ARM_NEON`; otherwise it calls
      `osk_drawblock_build_ref` (scalar).
    - `tests/gfx_test_drawblock.c` checks it against the old world-space path.
  - A/B switch to the pre-T-V3 programs:
    - The `*_legacy_v` twins in OSK_PROGRAM_LIST are byte-identical to the old programs and exist only for this A/B.
    - `engine/gfx/gfx.h` debug flag `OSK_GFX_DBG_VS_LEGACY` (1u << 25) swaps them in through the E5 program-twin
      mechanism (`gfx_dbg_legacy_vs`).
    - Vita file `ux0:data/opensk/gfx_vs_legacy` (any content, read at gfx init): the flag stays on for the whole run
      (`g_gfx.dbg_sticky`) and the twins are prewarmed.
    - gpu_matrix variant `vs_legacy`; gpu_matrix_report.py "saved" row.
    - osk-view `--vs-legacy` (CPU mirror of the old litnm normalisation).
  - Diag: the Vita log line `T-V3 per-draw block: X us per draw` (gfx_drawblock_selftime, logged at gfx init).
  - HOST only:
    - `vcs_draw(handle, kind, payload, it, mesh_lod)` in engine/app/host/vcache_stats.h now simulates the mesh-LOD
      index range that is drawn.
    - `OSK_VCACHE_SPLIT_SOFT=1` splits foliage_v into `:soft` / `:nosoft`.
- **LOD-block mesh levels + per-draw cost variants (T-D1-DRAWS, 2026-12-08; no pak format change):**
  - Converter: `osk-mesh --lod-blocks` also gives the .btr/.bto LOD-block meshes v1.5 per-mesh LOD levels
    (`OSK_MESH_F_LODS` + `OskMeshLodTable`, same as refs). Targets are 80% / 60% of the indices
    (`MeshOptions::lod_block_ratio`), with a ≥ 5% gain each (`lod_block_min_gain`). On .btr, `meshopt_SimplifyLockBorder`
    keeps block edges fixed.
  - Overlay pak `meshes_lodblk.osk` (built by `scripts/build_lodblk.sh`, never into ~/OpenSK-Vita-data):
    - It holds only the LOD-block meshes, under the same names as in meshes.osk.
    - `engine/app/app.c` mounts it after `meshes.osk` when the file exists, so its entries win (`osk_assets_find`
      searches the last mounted pak first). Without it nothing changes.
  - `engine/gfx/gfx.h` debug flags:
    - `OSK_GFX_DBG_DRAW_DUP` (1u << 26), `OSK_GFX_DBG_DRAW_SPLIT` (1u << 27), `OSK_GFX_DBG_DRAW_CPU_PAD` (1u << 28):
      per-draw cost probes (matrix variants `draw_dup`, `draw_split`, `draw_cpu_pad`). Extra draws count in
      `draw_calls`.
    - `OSK_GFX_DBG_LODBLK_LOD_OFF` (1u << 29): LOD blocks at level 0 (matrix variant `lodblk_lod_off`). Vita file
      `ux0:data/opensk/gfx_lodblk_off` (any content) keeps it on for the whole run; host osk-sim `OSK_LODBLK_OFF=1`.
  - `OskGfxExtraStats` adds `dbg_extra_draws`, `split_unique_verts`, `split_extra_verts` (one measured frame after
    DRAW_SPLIT turns on), `lodblk_lod_draws`, `lodblk_tris_saved`.
  - The GXM clear allocation grows from 32 to 48 bytes and holds 3 zero u16 indices (`g_gfx.zero_idx`, DRAW_DUP).
  - HOST only:
    - The osk-sim mock applies mesh LOD levels to LOD blocks too.
    - `OSK_MOCK_DRAW_DUMP=<csv>` writes the replayed draw list every 30th frame; `scripts/draw_dump_report.py`
      summarises it.
    - `osk-view --mesh-overlay PATH` adds an overlay mesh pak; `--lodblk-off` is the A/B switch.
- **Baked original HUD (T-HUD, 2026-12-09; new file format, no pak change):**
  - Format: `shared/include/osk/hud.h`, OSKU v1 `hud.osk`, one file loaded whole.
    - Images: RGBA8 art atlas + A8 glyph atlas.
    - Sprites: named sub-rects with screen positions, meter `fill_mode` + fill span, `aux` extras.
    - Fonts: per-size glyph tables, sorted by code.
    - Header: compass scroll rate and north offset.
  - Converter: `osk-hud bake <Skyrim Data> <out hud.osk> [atlas.png]` (tools/oskc/swf.* + main_hud.cpp). It parses
    `interface/exported/hudmenu.gfx` and the fontlib movies named by `interface/fontconfig.txt` (fonts_en.swf) from
    the user's Interface BSA, and rasterises the sprites at 0.75 (1280x720 stage → 960 px wide, centred vertically).
    - Positions replay `HUDMenu.InitExtensions`: `MovieClip.Lock` pins the locked clips to the safe rect. The safe
      rect is the visible stage inset by the TESV.exe defaults fSafeZoneX/Y = 15, so health is at B, magicka BL,
      stamina BR, compass and enemy at T, messages TL, location TR, subtitles B.
    - Unlocked clips (crosshair, activation prompt) keep the movie's authored position.
    - The compass strip scrolls linearly between the `Zero`/`ThreeSixty` frame positions (`SetCompassAngle`).
    - Markers use the `UpdateCompassMarkers` lerp; quest markers pin to the window edge.
    - The activation prompt follows `SetCrosshairTarget`: verb line, then name line, button box placed at line
      start − 103.
    - Meters store their own shrink mode, worked out from the full / half / emptiest frames.
  - Output goes to `~/OpenSK-Vita-data-hud/hud.osk` (≈1.3 MB; never commit it, it is derived from the user's
    data). On the Vita it lives at `ux0:data/opensk/hud.osk`. Without it, or with `ux0:data/opensk/hud_rect.txt`,
    the old rect HUD is drawn.
  - Runtime:
    - `osk_hud_set_art(file, size)` / `osk_hud_art()` / `osk_hud_text_width()` / `osk_hud_text()`.
    - `OskHudList` gains `quads[OSK_HUD_MAX_QUADS = 640]` (`OskHudQuad`: screen rect, uv, rgba, file image index),
      drawn before rects and texts.
    - `OskHudInput` gains `shout`/`has_shout` (blue glints while recharging), `location` (TR banner) and
      `subtitle`.
    - The objective is shown as a fading top-left message when it changes, not as a fixed line (as in the original).
  - Gfx:
    - `osk_gfx_ui_image(pixels, w, h, a8, bilinear)` copies an image to GPU memory once (main pool since T-VMEM,
      CDRAM if main is full) and returns an id 1..7. A8 uses
      `U8_R111`, i.e. white × coverage.
    - `osk_gfx_ui_quad(id, x, y, w, h, u0, v0, u1, v1, rgba)` queues a quad on the debug-text pass: same program, one
      draw per run of equal images, in call order.
  - Vita subtitles use `osk_hud_text` (original font, `text_subtitle` box) when the art is loaded.
  - HOST test: `test_hud_art` uses the real file when present and skips otherwise. With `OSK_HUD_PREVIEW=<ppm>` it
    writes a composite to scratch.

- 2026-12-09 actor grounding:
  - `ground_z` takes the first walkable surface (terrain or static collision) under a 32-unit step above the feet,
    terrain height as the fallback; standing actors re-probe once a second.
  - `OskActorStats` gains `ground_checked/ground_sunk/ground_floating/ground_sunk_max/ground_float_max` (audit every
    30 frames). HOST `osk-sim`: `OSK_GROUND_AUDIT=1` prints the totals at exit.

- **Frame-cost governor, sliced grass builds, GXM ring knobs (T-SPIKE, 2026-12-09; additive, no data format or shader
  change):**
  - `engine/gfx/gfx_governor.h` (new, header-only, shared by Vita gfx_submit.c and osk-sim's mock submit so HOST and
    Vita make the same decisions from the same draw list):
    - Cost model (HARDWARE fit, c79ae2a route GPU samples): `cost_ms = 7.2 + 8.54 µs × draws + 35.4 ns × tris`
      (`osk_gov_cost`).
    - Per frame: `osk_gov_begin(g, on)`, `osk_gov_add(g, eligible, r_px, tris)` per item (after the per-mesh LOD
      choice), `osk_gov_resolve(g)`, `osk_gov_scale(...)` per item (0 = drop, (0,1) = shrink about the bounding-sphere
      centre with `osk_gov_scale_world`, 1 = unchanged), `osk_gov_end(g)`. `osk_gov_lod_px(g, base)` multiplies the
      per-mesh LOD threshold.
    - Eligible: static full-detail meshes (no LOD blocks, no bones, no second vertex stream) in the opaque and
      alpha-test passes. `r_px` = bounding-sphere radius × `osk_meshlod_k`.
    - Policy: smallest radius threshold (0.25 px bins, [min_px, max_px]) whose removal brings the prediction to the
      budget; rises ≤ 0.5 px/frame, falls ≤ 0.05 px/frame and only when the LOD multiplier is back at 1; objects in
      [thr, 1.5 thr] shrink to zero at thr (no pop). Past max_px the per-mesh LOD multiplier rises 0.1/frame up to
      lod_max and falls 0.02/frame under budget × 0.95. min_px objects are always dropped while on.
    - Defaults (`osk_gov_defaults`): budget 34 ms, min_px 1, max_px 12, lod_max 4 (max_px 6 / lod_max 2 until the 2026-12-09 HARDWARE A/B; histogram covers 0–16 px).
    - `tests/gfx_test_governor.c` covers the policy.
  - `engine/gfx/gfx.h`:
    - `osk_gfx_set_governor(int on)`: 0 suspends, 1 resumes the file/default setting (gpu_matrix suspends it for the
      whole matrix and resumes it at the end, so matrix variants keep measuring the full scene).
    - `OSK_GFX_DBG_GOVERNOR` (1u << 30): governor on for that frame even when suspended (gpu_matrix variant
      `governor`).
    - `OskGfxExtraStats.gov` (`OskGovStats`: cull_px, lod_mult, pred_ms, kept_ms, draws, tris, eligible, culled_draws,
      culled_tris, scaled_draws) for the last submitted frame.
  - A/B: Vita `ux0:data/opensk/gfx_governor.txt` (read at the first submit): `0` = off for the whole run (pre-T-SPIKE
    renderer), or `budget_ms [max_px [lod_max [min_px]]]`. Log line `T-SPIKE frame-cost governor on (...)` / `off`.
    Host osk-sim `OSK_GOVERNOR` (unset = defaults, `0` = off, else the same fields); log `mock submit: frame-cost
    governor ...`.
  - Route CSV (additive columns): `gov_cull_px`, `gov_lod_mult`, `gov_culled_draws`, `gov_culled_tris`,
    `gov_scaled_draws`, `gov_pred_ms`, `gov_kept_ms`. Route summary: new `governor` block (frames_culling,
    culled_draws_avg, culled_tris_avg, scaled_draws_avg, cull_px_max, lod_mult_avg/max, pred_ms and kept_ms
    avg/p95/max/frames_over_34), written after `hitch_attribution`.
  - `engine/app/route.h`: `osk_route_set_host_submit(draws, tris, gov)` (osk-sim calls it after `mock_submit_frame`).
    HOST route `draw_calls` / `triangles` are now the mock submit's actual draws (after mesh LOD + governor) instead
    of the world draw list. `mock_submit_governor()` returns the mock's last `OskGovStats`.
  - Grass (`engine/grass/grass.h`): `OskGrassConfig.build_slice_us` (default 1500; 0 = whole chunk in one frame, the
    pre-T-SPIKE behaviour). A chunk's vertex generation resumes across frames within the slice; the payload is
    byte-identical (HOST `OSK_GRASS_HASH=1` logs an FNV hash per chunk). A chunk freed mid-build cancels its
    allocation. A/B: host `OSK_GRASS_SLICE_US`, Vita `ux0:data/opensk/grass_slice.txt` (µs). Stats:
    `last_build_us` / `max_build_us` (summed over the build's frames), `last_build_steps`, `max_step_us`,
    `max_begin_us`.
  - GXM rings (`engine/gfx/vita/gfx_gxm.c`, read at gfx init, KB): `ux0:data/opensk/gfx_vdm_ring_kb` (default SDK
    128), `gfx_vertex_ring_kb` (default 4096), `gfx_fragment_ring_kb` (default 1024). Log `diag: rings ...` when
    changed. Defaults unchanged.

- **Whole-game world data (T-WORLD, 2026-12-09; no on-disk format change, world/landscape stays v1.4):**
  - Every existing pak (the ~/OpenSK-Vita-data slice) still loads unchanged. The full set is a new folder,
    `~/OpenSK-Vita-data-full` (`scripts/build_data_full.sh`; it refuses to write into ~/OpenSK-Vita-data).
  - Size limits checked for the full set (largest pak textures.osk 745 MB, largest folder 4.06 GB):
    - `OskPakHeader.toc_offset/names_offset` and `OskPakEntry.offset` are u64.
    - Payload `size` is u32, so one payload is limited to 4 GB; the largest in the full set is 12 MB (a music track).
    - The PakWriter position is u64. Vita reads use `sceIoPread` (SceOff 64-bit) and `SceIoStat.st_size` (64-bit).
    - Nothing needs a version bump.
  - `osk-world` (tools/oskc/main_world.cpp) new options:
    - `--list-worlds`: every WRLD with its parent, use-parent flags, cell/ref counts and grid bounds.
    - `--whole`: the world's full XCLC bounds instead of `--x/--y`.
    - `--worlds A,B` / `--all-worlds` / `--exclude-worlds A,B`: several worldspaces into ONE pak. Indexes are keyed per
      world (`osk_synth_key`), so the runtime needs no change.
    - `--exclude-pak P` (repeatable): skip payloads whose key is already in P (child worlds reuse Tamriel's terrain).
    - Report/list names for several worlds use the `--out` stem: `worlds.osk` → `world_worlds_report.txt`,
      `worlds_meshes_needed.txt`.
  - World index rule: a .btr terrain LOD block whose diffuse `textures/terrain/<w>/<w>.L.X.Y.dds` is missing from the
    BSAs is no longer indexed. It is counted in the report ("terrain LOD blocks dropped: diffuse texture not in the
    archives"). Vanilla LE ships 191 such Markarth-area .btr files; before this rule they drew with the white
    fallback texture.
  - Engine (runtime structs, not on disk):
    - `OskWorldStats` gains `open_us, index_bytes, derived_bytes`, inserted before `res`/`stream`, so code that uses
      the struct needs a rebuild.
    - `osk_world_open` sorts the LOD index with a heap sort (was O(n²); 2,973 Tamriel LOD entries).
    - `OskResConfig.shared_mesh_texture` (default 1) and `OskResStats.budget_borrows`:
      - Mesh and texture share `budget[MESH] + budget[TEXTURE]`.
      - A type may go over its own budget by up to a quarter of the other type's budget, only while the sum fits.
      - Cached (unreferenced) items are evicted before borrowing.
      - Terrain keeps its own budget.
      - A/B: HOST `OSK_RES_SHARED=0`, Vita `ux0:data/opensk/res_shared_budget.txt` = `0`.
    - `osk_pak_mounted(i)`: the i-th mounted pak, or NULL; used by the osk-sim TOC summary.
    - `osk_res_drop_cached()` (returns the count; `OskResStats.cache_drops` is the running total) frees every
      unreferenced resident mesh, terrain and texture at once.
      - `OskWorldConfig.drop_cache_on_switch` (default 1, appended) calls it in `osk_world_open` once the old cells are
        released, when the world differs from the last exterior opened. Interiors and re-opening the same world keep
        the cache.
      - Reason: piecemeal LRU eviction after long-range travel fragments the CDRAM pool (EMULATOR, after three Tamriel
        teleports: 12.8 MB free, largest block 472 KB, 99 failed GPU allocations at WindhelmWorld; with the drop: 0).
      - A/B: host `OSK_WORLD_KEEP_CACHE=1`, Vita `ux0:data/opensk/world_keep_cache.txt` (exists = keep the cache).
    - `engine/app/app.c` mounts `world_whiterun.osk` and the new `worlds.osk` (all other worldspaces) when present.
  - Vita `ux0:data/opensk/data_root.txt` (main_vita.c): its first token is the pak folder, e.g.
    `ux0:data/opensk_full/`. App-level triggers (autodoor/autoloot/autocombat.txt) are read from that folder too.
    Routes, the GPU matrix, logs and the main_vita triggers stay in ux0:data/opensk.
  - Route files (route.c): `world HEX` (WRLD form id) starts the route in that exterior worldspace through
    `osk_app_travel`; `requires world` marks a route that needs this. gpu_matrix poses take `world=HEX`.
  - Routes for the whole map are in `bench/routes_full/`, selected with `OSK_ROUTES_DIR` in vita_auto.sh,
    stage_vita_hw.sh and bench_slice.sh (default `bench/routes`).
  - HOST only:
    - osk-sim `OSK_BUDGETS="mesh tex terrain"` (MB; e.g. the Vita's `31 52 5`).
    - At exit osk-sim prints a `T-WORLD summary:` line (world open, index size, peak residency, stall frames, borrows,
      first complete scene, longest incomplete streak, late cells, pak TOC size).
    - `scripts/world_full_sweep.sh` runs it at 21 locations.
- 2026-12-09 HUD location banner: `osk_quest_location_name(qs, lctn)` (LCTN FULL, "" if unnamed). The app passes the
  player's current location name as `OskHudInput.location` (top-right banner on each change to a named location, as
  HUDMenu `SetLocationName`); log line `location: <form> "<name>"`.
- 2026-12-09 HUD quest updates (HUDMenu QuestNotification, replaces the top-left objective message of T-HUD v1):
  - `osk_hud_quest_update(hud, quest_name, status, objectives, count)` queues a note (`OSK_HUD_NOTES` 4, up to 3
    objectives): title "STATUS: NAME" in 55-stage-px letters laid out like ShowQuestUpdate (one AnimatedLetter per
    24 fps frame, 65-frame fade in / hold / fade out), then the objective lines slide into ObjectiveLine positions
    one..three (24-frame slide + fade, hold to frame 115, 10-frame fade out).
  - hud.osk gains anchors `text_quest_letter`, `quest_origin`, `text_objective`, `text_sneak`, sprites `sneak_0..8`
    (eye closed .. open) and the $EverywhereMediumFont 24 size; glyph atlas 512x1024 (+256 KB), file 1.6 MB. Text
    anchor font sizes include the parent clips' scale (the quest letters are 55 px fields in a ~0.56 clip: 23 px; the
    letter spacing uses the unscaled widths, hence the original's wide spacing). Older hud.osk files still load (no quest
    anchors: no notes drawn).
  - App: the journal is diffed every 15 frames: "Started: <quest>" (GMST sHUDStarted) with the newly displayed
    objectives when a named quest gets its first displayed objective, objective-only notes for later objectives,
    "Completed: <quest>" (sHUDCompleted) on completion. Reset on save load. Log: `hud: quest update "..."`.
  - HOST debug: `OSK_QUEST_SET=<quest hex>:<stage>[,...]` (osk-sim) starts the quest and sets the stage at frame 120.
- 2026-12-09 HUD sneak eye (HUDMenu StealthMeterInstance): `engine/game/stealth.{h,c}` gives `osk_stealth_detection(in,
  observers, n)` 0..1 from the ESM stealth GMSTs (fSneakMaxDistance 2500 x fSneakExteriorDistanceMult 2.1, view cone
  vs heard-only fSneakSoundLosMult, light fSneakLightMult/ExteriorMult by daylight, movement still/walk/sprint,
  fSneakSkillMult, fSneakBaseValue; combat = 1) and `osk_stealth_label` (sSneakHidden < 0.4 <= sSneakCaution < 0.8 <=
  sSneakDetected). OskHudInput gains `sneaking`, `detection`, `sneak_label`; the eye uses sprites `sneak_0..8` and
  anchor `text_sneak` with the 5-frame FadeIn/FadeOut. The app smooths detection (rise 1.5/s, fall 0.5/s) over loaded,
  alive actors. Test `test_game_stealth`.
- **T-HUD2 HUD audit against hudmenu.gfx (2026-12-09; hud.osk format additions, old files still load):**
  - Format (`shared/include/osk/hud.h`, still OSKU v1):
    - `OskHudFile` gains `kern_off` / `kern_count`: a sorted `OskHudKern {font, left, right, adjust_q4}` table, i.e.
      the fonts' DefineFontAlignZones/kerning pairs scaled to each baked size (1/16 px).
    - Sprite `pad` becomes `flags` (`OSK_HUD_SPRITE_KERN`). On text anchors, `fill_x1` holds the field's HTML
      `letterSpacing` in screen px. Both are zero or NaN in older files, which then draw as before.
    - The image heights are rounded up to a multiple of 8 instead of a power of two (GXM linear textures). The art
      atlas is 1024x296 and the glyph atlas 512x696. The file is 1.6 MB, and both images together use 1532 KB, within
      the T-VMEM 1536 KB UI pool.
  - Converter (`osk-hud`):
    - `timeline <data> <movie> <export|id|instance.path>` dumps a clip's frames: labels, DoAction frames,
      per-frame alpha / matrix of its children. The timelines in `engine/hud/hud_art.c` come from this.
    - Text draws apply `letterSpacing`, kerning and `$KEY` translation (`interface/translate_english.txt`, UTF-16).
    - `QuestUpdateBaseInstance` moves with the compass `Lock("T")` as InitExtensions does. T-HUD left it at its
      authored y, which put quest titles and objectives 28 px too low.
    - New bakes:
      - `charge_l/_r_{full,empty}` (Left/RightHandChargeMeterInstance)
      - `flash_magicka` / `flash_stamina` (blink frames)
      - `shout_warning`
      - `arrow_icon` with `text_arrows`
      - `item_bar` with `text_iteminfo`
      - `text_message` (MessagesBlock.MessageText)
      - `level_{full,empty}`, `level_label`, `text_level` (LevelMeterBaseInstance)
      - `enemy_brackets_0..8` (name-width frames)
      - `marker_playerset`, `marker_loc_<type>`, `marker_unk_<type>` (all 152 compass marker frames)
      - the Medium 15 and Bold 24 sizes
  - Runtime (`engine/hud`):
    - `OskHudMarker` is `{bearing, kind, type, undiscovered, alpha}`. Kinds: `OSK_HUD_MARK_QUEST`, `ENEMY`, `DOOR`,
      `LOCATION` (type = marker frame − 4), `PLAYERSET`. Non-quest markers draw first. Markers clip to the compass
      mask; quest markers outside it pin to the edge, others hide (UpdateCompassMarkers).
    - New `OskHudInput` fields (zero = off):
      - one-shot events `flash_magicka`, `flash_stamina`, `shout_flash`
      - `charge_shown[2]`, `charge[2]`
      - `ammo_shown`, `ammo_name`, `ammo_count`
      - `item_info`, `item_weight`, `item_value`
    - Meters replay the 200-frame meter clips:
      - Alpha `f/39` over frames 0..39, then a hold until frame 199. RunMeterAnim (value changed) plays forward
        from the current frame.
      - FadeOutMeter jumps to `Pause` (39) and reverses. Stamina fades out once it reaches full again.
      - Meter.Update eases the fill +2 %/frame up and −3 %/frame down.
      - The magicka and stamina flashes use their 30-frame double-pulse tables; the shout warning uses its 26-frame
        table.
      - The enemy meter jumps to a new target's value and eases afterwards.
      - Enemy brackets follow the name width. Names wider than the field drop to the smaller baked size (textAutoSize
        "shrink").
    - `osk_hud_message(hud, text)` implements Messages.as: up to 4 shown, newest on top, 15-frame slide of
      2 stage px/frame, 80-frame MessageText (fade in 0..13, hold, fade out 73..79). The oldest fades once the queue
      is empty.
    - `osk_hud_skill_update(hud, title, level, start, end)` implements SKILL_LEVEL_UPDATE:
      - The title letters appear as for quests, with the LevelMeterBase 16-frame fade in.
      - The UniformTimeMeter fills from start to end in 48 steps of 30 ms.
      - When `end >= 1`, the "LEVEL UP" title follows and the level shows +1.
      - Otherwise the meter fades out over frames 17..32.
    - Arrow count: ArrowInfo, 300-frame clip, "name (count)". Sneak label: SneakTextHolder, 45 frames. Location
      banner: LocationNameBase, 170 frames. All three follow their clips.
    - `osk_hud_subtitle(list, text)` word-wraps into the `text_subtitle` box and grows upwards from its bottom edge
      (verticalAutoSize "bottom"). It returns the number of lines.
    - `osk_hud_list_cost(list, &draws, &quads, &fill_px)` gives the draw count (runs of equal images, as
      `osk_gfx_ui_quad` batches them, plus rects and texts) and the covered pixels.
  - Decisions (documented, not in the movie):
    - **Glyphs:** the activate prompt uses Skyrim's own PS3 art `btn_PS3_A` (cross) from the same movie. The Vita
      activates with CROSS, so PS-style glyphs; the PC/Xbox `btn_A` art is not used.
    - **No breath meter:** hudmenu.gfx has no breath/air clip. Underwater, the original drains the health bar
      (HealthMeter) and shows nothing else, so there is nothing to add.
    - **Crosshair** shows in both camera modes when the art is loaded (TESV shows it in 3rd person too).
    - **"Fed" meters** (when a bar fades in) are an inference: the engine's rule is in TESV.exe, not the movie. A bar is
      fed while it changes or is below full, so regeneration keeps it up, as in play. A full bar holds to frame 199
      and fades on the reverse, about 6.7 s plus a 1.6 s fade. Stamina fades as soon as it is full again
      (FadeOutStamina). Charge meters follow `charge_shown`. The rect
      HUD's `in_combat` hold is not used by the art path.
  - Providers (`engine/app`):
    - Magicka flash: a spell hand fizzles for lack of magicka (`OskMagicCaster.fizzled`).
    - Shout flash: a shout is pressed while recharging (a fizzle no hand made). `app_magic_hud_state()` reports both,
      plus the shout recharge for the shout meter.
    - Stamina flash: sprint is pressed with stamina < 1.
    - Right charge meter: the equipped weapon has a WEAP `EITM` while drawn. No charge model exists yet (no soul
      gems / charge use), so this minimal provider reports it full.
    - Item info: the prompt targets a world item; weight and value come from `osk_items_get`.
    - Pickup notices (`items_notice`) go to `osk_hud_message` instead of the prompt line.
    - No providers yet:
      - Arrows: bows and ammo cannot be equipped yet.
      - Skill-ups: no skill progression yet.
      - Location / undiscovered compass markers: no map-marker (XMRK) table in the paks.
      These elements are reachable through their API and `hud_demo.txt`.
    - The non-original spell-name lines and the shout rect bar of `app_magic_hud` are not drawn with the art.
  - Data / staging:
    - Vita `hud_art_load` reads `<pak folder>hud.osk` first (data_root.txt), then `ux0:data/opensk/hud.osk`. The log
      line gives the path and the kerning pair count.
    - Bake: `osk-hud bake <Skyrim Data> ~/OpenSK-Vita-data-hud2/hud.osk` (never commit it).
  - Capture aid: `hud_demo.txt` in the pak folder runs every element in a 24 s cycle over a black screen (`F->fade`
    1). The cycle starts with the location banner and three messages. The quest update follows at 1 s, then the
    flashes at 5/6/7 s, the skill increase at 11 s, the subtitle from 14 to 20 s and the level-up at 17 s. Events go
    to the log (`hud_demo: ...`); every 24 frames the log also gets the `hud:` cost line.
  - `scripts/vita3k_run.sh --temp-data SRC:DEST` copies one file into the shared `ux0:data/opensk/` for one run only
    (DEST must not exist), and removes it before the emulator lock is released.
  - Tests: `test_hud_art` (default file `~/OpenSK-Vita-data-hud2/hud.osk`) checks:
    - quest note y after the lock fix
    - charge meter corners
    - message position, count and expiry
    - skill note lifetime
    - subtitle wrap, centre and bottom
    - cost accounting
- 2026-12-09 external emittance (glitch: white dashes above Whiterun by day). Skyrim tints shapes flagged SLSF1
  External_Emittance (bit 29) by the REFR's XEMI target: a LIGH colour, or a REGN whose weather Sunlight row follows the
  time of day (WRLODWindowGlow01 -> FXLightRegionInvertWindowWhiterun: black by day, 178 at sunset, 255 at night).
  - Contract `shared/include/osk/emittance.h` (OSKE v1, optional `emittance.osk`, one entry `env/emittance.bin`):
    curves (4 time-of-day rgb keys) + refs sorted by form id. Built by `osk-emittance --data <Skyrim/Data>`, which keeps
    only refs whose base mesh has an External_Emittance shape (5213 refs, 160 curves on Skyrim LE + Update; 13 REGNs
    without weather data fall back to the FXLightRegionSunlight curve, kind REGION_FALLBACK, unverified assumption).
  - `OskDrawItem` gains `u8 tint[4]` (32 B on Vita, was 24): every producer zeroes it; `[3] != 0` = tinted. The world
    (`world_emit.c`: `osk_world_emit_set/update/lookup`) tints the draws of listed refs that are drawn individually
    (batched refs are counted in `OskWorldStats.emit_batched`, `draws_emit` per build). The app blends the curves with
    `osk_env_tod_weights` each frame. gfx (Vita `abi_draw`): a tinted draw binds a frame copy of its material block
    with EMIT rgb x tint. Mock dump column `tint`. HOST: `OSK_EMITTANCE=path` overrides `<data_root>/emittance.osk`.
  - Test `test_world_emit`.

- **Submit CPU cuts + static instancing (T-V3b / T-M2, 2026-12-09; additive, shader ABI unchanged for existing programs,
  no data format change):**
  - T-V3b submit path (`engine/gfx/vita/gfx_submit.c`), each part on its own bit of `g_gfx.v3b` (`GFX_V3B_*`,
    gfx_internal.h):
    - 1 `BUILDER`: `osk_drawblock_build` (gfx_drawblock.h) is a new NEON builder (frame light rows pre-transposed in
      `OskDrawBlockFrame.lk/lw`, column-wise clip / light, transposed stores; no NEON spills). The T-V3 builder stays as
      `osk_drawblock_build_v1` for the A/B. Same output within 2e-5 (tests/gfx_test_drawblock.c checks both against
      the scalar reference and that `nvec = 8` writes exactly 8 rows).
    - 2 `BLOCK_CACHE`: blocks are built once per (world, mesh, governor scale) run in the key-build pass (pass B) into
      cached memory (`s_blk`, up to 4,096 per frame); the draw loop copies the 128/144 B into the default uniform
      buffer. Items past the cap or without a block build at draw time as before.
    - 4 `PREFETCH`: PLD hints in pass A (item +8, mesh slot / world / LOD-cache slot +4, submesh +2) and the draw loop
      (item, submesh record, cached block of the draw 3 ahead). Pass A resolves each item's mesh / submesh once
      (`gfx_mesh_fast`, same checks as `gfx_handles_index`); later passes use the stored pointers.
    - 8 `LOD_CPU`: per-mesh LOD ranges are read from a CPU copy stored after the submesh records
      (`GfxMeshObj.lod_ranges`; the CDRAM original is `lod_ranges_gpu`).
    - Vita `ux0:data/opensk/gfx_v3b.txt` (read at gfx init; C integer, e.g. `0`, `0xF`): parts for the whole run,
      default all. Log `diag: T-V3b submit parts 0x..`.
    - `OSK_GFX_DBG_V3B_OFF` (1u << 31, the last free debug bit): all parts off for that frame (= the T-V3 submit path,
      and instancing, which needs the block cache). gpu_matrix variant `v3b_off`.
    - Selftime log at gfx init: `T-V3b per-draw block: build X us, cached-block copy Y us per draw (T-V3 Z us; run
      parts 0x..)`.
  - T-M2 static instancing:
    - Shaders: `inc_common.cg` macros `OSK_DRAW_PARAMS` / `OSK_DRAW_LOAD` replace the `uniform float4 uDraw[...]`
      parameter of the block programs. Without `OSK_INST` they expand to the same uniform, so every existing GXP is
      unchanged (byte-identical apart from the 4 header bytes at offset 16 that change with any edit of an included
      file). New twins `lit_inst_v`, `foliage_inst_v`, `lod_inst_v`, `litnm_inst_v`, `litnm_spec_inst_v`,
      `lodmsn_inst_v` (`#define OSK_INST 1` + the original) take the block rows as per-instance attributes `iD0..iD7`
      (`iD8` = eye for litnm_spec). Same USSE instruction count (±3), PA 16/20 → 48/56, SA 57–75 → 25–43.
    - gfx_program.c: attributes named `iD0..` map to F32×4 at 16 B × row on the stream after the layout's (stream 1
      for the static layouts), stride 16 × rows, `SCE_GXM_INDEX_SOURCE_INSTANCE_16BIT`. `GfxProgram.inst_rows`;
      `gfx_program_inst(idx)` returns the twin of a uDraw program (same fragment program / layout / blend; created on
      first use, prewarmed with every prewarmed original; log `programs: N of M prewarmed + K instanced twins`).
    - Submit: a candidate is an opaque or alpha-test item with a cached block, at most `inst_max_tris` triangles
      after its LOD level, no second vertex stream, no bones, a program with a twin (point-light variants have none)
      and no E5 program swap. Its key's low 24 bits (producer depth; opaque order is free on the TBDR) become
      mesh index (13) | submesh (8) | LOD level (3), so a group is adjacent after the sort. A run of ≥ 2 equal-key
      candidates of one (mesh, submesh, LOD) — at most 64 — is one `sceGxmDrawInstanced(TRIS, U16, ib, ic × r, ic)`
      with the blocks copied into the frame ring. When the ring would keep less than 128 KB free (text uses ~123 KB),
      the run draws item by item.
    - Switches: Vita `ux0:data/opensk/gfx_inst.txt` = max triangles per instance (`0` = off; default 256; read at
      gfx init, log `T-M2 instancing on (max 256 tris per instance)`); `osk_gfx_set_instancing(0/1)` suspends /
      resumes (gpu_matrix variant `inst_off`); osk-sim `OSK_INST` (same values, mock mirror in mock_submit.c).
      Not with the T-D1 per-draw cost variants (draw_dup / draw_split / draw_cpu_pad) or `gfx_sort_legacy`.
    - `draw_calls` counts an instanced draw once. The governor still predicts per item (it over-estimates frames
      with many instanced items, i.e. it may cull a little more than needed; no change to its decisions otherwise).
  - Stats / route CSV (additive): `OskGfxExtraStats.prep_us` (key-build passes inside `sort_us`), `blk_builds`,
    `inst_draws`, `inst_items`; route columns `sort_prep_us`, `blk_builds`, `inst_draws`, `inst_items` (HOST: mock
    estimates via `osk_route_set_host_blocks(blk_builds, inst_draws, inst_items)`).
  - HOST only: osk-sim `OSK_MOCK_DRAW_STATS=1` prints a `T-M2 draw structure` line at exit (block runs, unique refs,
    same-ref merge, instancing potential, state-free draws, ≤ 64-tri draws).
  - scripts/bench_slice.sh `--emu-file N=TEXT` (vita3k): stage `ux0:data/opensk/N` for the run, removed afterwards.

- **Character creation / race menu (T-CHARGEN, 2026-12-09; new data files, additive APIs, no change to existing pak
  formats):**
  - Data, never committed (derived from the user's Skyrim):
    - `osk-chargen [--data DIR] --out DIR [--no-textures]` writes `chargen.osk` + `chargen_tex.osk`
      (`osk-chargen dump` lists races, parts and presets).
    - `osk-hud bake-racemenu <Skyrim Data> <out racemenu.osk>` writes the menu art.
    - All three go into `ux0:data/opensk/`. Without chargen.osk the race menu requests are no-ops and the body stays
      the default Nord.
  - `shared/include/osk/chargen.h` (OSKG contract v1):
    - `osk_cg_index_key()`: OskCgIndex holding races, head parts, presets, colours, tint layers and labels.
    - `osk_cg_mesh_key(model_id)`: skinned OSKM.
    - `osk_cg_morph_key(model_id)`: OskCgMorphHeader, with deltas remapped to the OSKM vertices.
    - `osk_cg_tint_key(race, sex)`: per-vertex tint mask samples.
    - Race skins use their normal path keys.
    - Morph: `p = oskm_pos + Σ w·scale·delta[remap]`. Sources are the race morph (w = 1), two morphs per slider
      (`OSK_CG_SLIDER_MORPHS`) and the type morphs (NoseType/EyesType/LipType, 0 = base).
    - Sliders `OSK_CG_S_*` follow the GMST order sRSMSex..sRSMForeheadColor. Categories `OSK_CG_CAT_*` run from RACE
      to MOUTH.
    - The per-category slider grouping is reconstructed from the menu (not stored in the movie).
  - `engine/chargen/chargen.h`:
    - `OskCgLook {race form, female, v[OSK_CG_S_COUNT], name[32]}`. Values are a list index (types, parts, presets,
      colours) or −100..100 (morphs and tint strength).
    - Look API: `osk_cg_look_default/preset/set/valid`, `osk_cg_slider_info`, `osk_cg_slider_value_text`.
    - `osk_cg_build(look, &built)` reads the parts, morphs on the CPU, applies skin/hair colour and tint layers as
      vertex colour, patches TNAM textures, and uploads each mesh once with `osk_res_mesh_from_memory` under
      `osk_synth_key(MESH,'CGBL',serial,i)`. `OskCgBuilt` carries keys, source keys, biped slots and timings.
    - `osk_cg_built_release` frees the meshes.
    - Save chunk `OSK_CG_SAVE_CHUNK` ('CHGN', v1) = the raw OskCgLook (no chunk = default body).
  - `engine/asset/resource.h`: `osk_res_mesh_from_memory(key, payload, size, priority)` makes a resident mesh from
    an in-memory OSKM. It is never cached; the last release frees it at once.
  - `engine/game/player_body.h`:
    - `osk_body_alias_mesh(key, src_key)`: a synthetic mesh key reads its skin palette from `src_key`'s pak entry.
    - `OskBodyEquip` meshes go up to 16.
  - `engine/hud/hud_view.h`: `OskHudView` (`osk_hud_view_init(file, size, image_base)`, `_sprite`, `_sprite_at`,
    `_text_width`, `_text` with word wrap, `osk_hud_rect`). It draws any OSKU file into an OskHudList.
    hud_art.c is unchanged.
  - `engine/ui/racemenu.h`:
    - Lifecycle: `osk_racemenu_create/open(look, new_game)/update(input, dt)/build(list)/close`.
    - States: `OSK_RM_EDIT → CONFIRM → NAME → DONE`.
    - Controls:
      - L/R: category.
      - Up/Down: slider.
      - Left/Right: value, with auto-repeat.
      - Square/START: Done.
      - Circle: back to RACE.
      - Cross: confirm or key.
    - Look access: `osk_racemenu_take_dirty` (rebuild the look) and `osk_racemenu_look`.
    - Name entry: `osk_racemenu_take_ime_request` + `osk_racemenu_name_result` for a system IME, or
      `osk_racemenu_use_osk` for the built-in keyboard.
    - racemenu.osk sprite names: `rm_cat_*`, `rm_nar_*` / `rm_wide_*` lists, `rm_thumb`, `rm_bottom_bar`,
      `btn_PS3_*`, and `text_rm_*` anchors.
  - `engine/app/app.h`:
    - `osk_app_set_player_look(look|NULL)`, `osk_app_player_look`, `osk_app_player_look_meshes`,
      `osk_app_chargen_available`, `osk_app_refresh_body`.
    - `osk_app_race_menu_camera(on)`: free camera 70 units in front of the face. The player keeps simulating with
      no input.
    - Requests: `osk_app_request_race_menu(new_game)`, `osk_app_take_race_menu_request`,
      `osk_app_race_menu_closed`, `osk_app_race_menu_open`.
    - While the menu is open, worn head/hair/circlet armour is not drawn.
    - The UI action `OSK_UI_ACT_RACE_MENU` is Settings > CHARACTER. New Game resets the look and requests the menu.
    - **T-QUEST hook:** `Game.ShowRaceMenu` should call `osk_app_request_race_menu(1)`. The intro continues when the
      platform calls `osk_app_race_menu_closed()`; poll `osk_app_race_menu_open()`.
  - Vita triggers:
    - `ux0:data/opensk/autoracemenu.txt`: skip the title and run the scripted tour. Writes `rm_shot_NN.bmp`; when
      it finishes, writes `run_done.txt` (`racemenu 1`) and exits with autoexit.
    - `racemenu: frames ... avg/max ms, layout µs` every 60 frames, and `chargen: built ... read+morph/upload µs` per
      rebuild.
- **Quest AI packages, trigger volumes, vehicles, New Game (T-QUEST / T-NEWGAME, 2026-12-09; new data file
  quest_ai.osk, additive APIs, no change to existing paks):**
  - Data: `quest_ai.osk` (contract `shared/include/osk/records_ai.h`), built by
    `osk-questai --data <Skyrim Data> --out <data>/quest_ai.osk`.
    - Tables PKAI, AICN, QAPK, SCAP, NPKG, TRIG, DOOR, AREF, HRSE, QAFC.
    - Mounted from the data root by quest_app (optional: without it, packages and trigger volumes are off).
  - `engine/quest/quest.h`:
    - `OskQuestTables` gains `pkai, aicn, qapk, scap, npkg, trig, door, aref, hrse, qafc`.
    - `OskQuestHooks` gains:
      - `race_menu(user)` (Game.ShowRaceMenu; the game calls `osk_quest_race_menu_done`);
      - `player_controls(user, disabled_mask, ai_driven, camera)` (OSK_QCTL_*, camera 1 first / 2 third person);
      - `force_greet(user, actor, topic)` (installed by osk_dialogue_init).
    - Packages:
      - `osk_quest_ai_directives` / `osk_quest_ai_directive` (OskQuestAiDirective: kind GOTO/HOLD/FOLLOW/USE, proc,
        speed, done, goal, space, radius);
      - `osk_quest_ai_current_package`, `osk_quest_ai_evaluate`, `osk_quest_ai_update`, `osk_quest_ai_stats`.
    - Player:
      - `osk_quest_player_controls`, `osk_quest_player_ai_driven`;
      - `osk_quest_player_vehicle(qs, pos)`: the seat to place the player on every frame while riding;
      - `osk_quest_race_menu_open` / `_done`.
    - World events in:
      - `osk_quest_activate(qs, target, actor)`;
      - `osk_quest_actor_hit(qs, victim, aggressor, weapon)`;
      - `osk_quest_actor_combat_state(qs, actor, target, state)`;
      - `osk_quest_actor_hostile(qs, actor)`.
    - Navigation helpers (replay bot, HUD):
      - `osk_quest_door_route` / `_door_dest` / `_door_near`;
      - `osk_quest_triggers_at`;
      - `osk_quest_pending_stage_trigger`, `osk_quest_stage_trigger`;
      - `osk_quest_scene_player_goal`, `osk_quest_scene_waiting_stage`.
    - `osk_quest_location_name`.
    - Script natives added:
      - Actor.StartCombat / StopCombat / GetCombatTarget, Actor.SetVehicle, ObjectReference.TetherToHorse;
      - Enable/DisablePlayerControls, SetPlayerAIDriven, ForceFirst/ThirdPerson, Game.ShowRaceMenu;
      - EvaluatePackage, Package.GetOwningQuest, animation-event registration;
      - plus the existing Kill/OnDeath path.
  - Quest memory: the state block grows from 462 KB to 758 KB (96 tracked actors, flattened QAPK/QAFC, the HasRefType
    index 79 KB). Loaded quest data grows by 4.5 MB (quest_ai.osk).
  - `engine/actor/actor.h`:
    - `OskActorDirective {kind, speed, goal, radius}` and `osk_actors_set_directive(ref, d|NULL)`: walk a loaded actor
      to the goal on the navmesh, overriding its schedule. NULL returns it to the schedule.
    - A quest-moved position within 512 units of a directed actor is followed, not teleported.
    - `osk_actors_set_visitors(refs, n)`: quest-moved actors that may spawn in the current location.
    - `OskActorStats.quest_directed`.
  - `engine/app/app.h`:
    - `osk_app_new_game(intro)`: fresh quest + dialogue state; intro = 1 starts MQ101 at stage 0.
    - `OskAppRaceMenu` / `osk_app_race_menu()` / `osk_app_race_menu_accept()`: a placeholder used only without
      chargen data. With chargen data, Game.ShowRaceMenu calls `osk_app_request_race_menu(1)` and the intro continues
      when `osk_app_race_menu_open()` goes back to 0.
    - Quest-AI-tracked actors are quest-owned: `q3_ref_position` reports no live position for them.
    - The app's player combat reports OnHit / OnCombatStateChanged and honours StartCombat(player).
  - Platform:
    - Vita New Game → `osk_app_new_game(!riverwood_start.txt)`. With the intro, the race menu opens from MQ101, not at
      New Game. `ux0:data/opensk/intro.txt` boots into the intro, accepts the race menu after 5 s and logs `intro: frame
      N MQ101 stage S` every 600 frames. After the number of seconds in the file (default 600) it logs `intro: done` and
      writes run_done.txt (`intro 1`), so `vita_auto.sh --file intro.txt=600` finishes unattended.
    - osk-sim: `--new-game`, `--race-accept S`.
  - Tools:
    - `osk-quest-replay --then <quest>` chains quests.
    - Env `OSK_REPLAY_WATCH=<ref>`, `OSK_QG_TRACE`, `OSK_VEH_TRACE`, `OSK_FILL_TRACE` (alias fills over 3 ms).
    - `scripts/build_helgen_data.sh` builds the Tamriel y −25..0 region data dir with the existing converters.

- **Quest start slicing (T-QSPIKE, 2026-12-09; engine APIs only, no data or save-format change):**
  - `engine/quest/quest.h`:
    - `OskQuestConfig.start_slice_us` / `OskQuestAppConfig.start_slice_us`: wall-clock µs per update for story-manager
      and Quest.Start alias fills. 0 (the OskQuestConfig default) = synchronous, as before. quest_app uses 400
      (env `OSK_QUEST_START_SLICE`).
    - `osk_quest_sys_set_start_slice(qs, us)` (0 also finishes pending starts), `osk_quest_starts_pending(qs)`,
      `osk_quest_update_parts(qs, us[4])` (last update: scenes, starts, AI, scripts).
    - `osk_quest_story_event`: a started quest is RUNNING on return but may still be filling aliases; OnInit and the
      startup stage run when the fills finish. `osk_quest_start`, `osk_quest_set_stage`, `osk_quest_stop` and
      `osk_quest_save` finish a pending start first.
    - Stats: `OskQuestQ2Stats.starts_deferred`, `start_updates_max`, `start_us_max`, `start_run_us_max`;
      `OskQuestAiStats.trig_runs/_us_max/_us_sum`, `scan_runs/_us_max/_us_sum`.
  - Papyrus: `Quest.Start()` and `Keyword.SendStoryEventAndWait()` are latent while the start is pending (same result).
    `Quest.GetAlias()` and OnDeath to an alias finish a pending start first.
  - Trigger volumes are checked round-robin (each ref every 0.1 s); alias load events go out over 8 updates.
  - Tools: osk-quest-replay env `OSK_REPLAY_FRAMES=<file>` (per-frame µs, appended), `OSK_REPLAY_SLOW=<us>`;
    `OSK_FILL_TRACE=<us>` (threshold; empty = 3000 µs).

- **Natural quest progression (T-QUEST2, 2026-12-09; engine APIs + one additive script save section; no data change):**
  - `engine/quest/quest.h`:
    - `OskQuestWorldFns` gains two optional callbacks, appended after `user` (positional initialisers stay valid):
      - `path(user, ref, from, to, world, cell, pts, max)`: navmesh waypoints for a quest-AI logical walker; 0 = walk
        straight (as before). The app passes NULL: its actor module walks loaded actors on the navmesh.
      - `location(user, pos, world, cell)`: the LCTN at a position. GetInCurrentLoc, GetCurrentLocation and
        IsInLocation then follow NPCs that walked. The app uses the soundscape cell table (`q3_location`).
    - `osk_quest_wait(qs, hours)`: the player waits / sleeps; game-time timers fire at the next update.
      `osk_quest_next_game_timer_hours(qs, form)`: hours to the earliest pending game-time timer (form != 0: that
      quest and its aliases), < 0 = none.
    - `osk_quest_item_taken(qs, ref, base, count, container, acquire_type)`: the player took an item (world ref or
      container). Sends OnContainerChanged, OnItemRemoved and OnItemAdded (player aliases with an inventory event
      filter), then the AIPL story event; the caller moves the item. app.c's pick-up and transfer paths call it
      instead of `osk_quest_item_acquired`.
    - `osk_quest_player_changed_location` also sends Actor.OnLocationChange to the player's (alias) scripts, before
      the CLOC event.
    - `OskQuestTarget.door`: the target is in another space and `pos` is a door on the way (0 = none).
    - Stats: `OskQuestQ3Stats.items_taken`; `OskQuestAiStats.cell_load_refs` (refs of an entered interior sent
      OnCellLoad / OnLoad) and `path_queries`.
  - Quest runtime:
    - Entering an interior runs a time-sliced cell-load pass (1024 bindings / 6 events per update). Scripted refs in
      the cell get attached on demand, or OnCellLoad + OnLoad if already attached, plus OnCellAttach.
      `osk_quest_vm_attach_on_demand` sends OnCellLoad too (disabled refs included).
    - SetStage on a stopped run-once quest that already ran: the stage still happens (done bit, log flags, fragment)
      and the quest stays stopped. Before, it was dropped (MQ102 stage 10 sets MQ101 900 after MQ101 was shut down).
    - Conditions: GetIsEditorLocation / GetIsEditorLocAlias / HasSameEditorLocAsRefAlias use the REFL editor
      location. GetRelationshipRank with a null target means the player.
  - Papyrus natives bound:
    - ObjectReference.IsInLocation;
    - Add / Remove / RemoveAll InventoryEventFilter on ObjectReference and ReferenceAlias (a FormList filter is not
      resolved: any filter receives all items);
    - Actor.IsInCombat, GetCombatState, HasLOS (approximation: same space and within 4096 units, no geometry);
    - RegisterForSingleUpdateGameTime, RegisterForUpdateGameTime, UnregisterForUpdateGameTime (OnUpdateGameTime).
  - `engine/script/script_vm.h`:
    - `osk_script_set_game_hours` / `osk_script_game_hours` / `osk_script_next_game_timer(vm, form)`: the game clock
      for game-time timers. The quest system sets it every update and after a load.
    - `osk_script_instance_form(vm, inst, &class_name)`: debug helper (OSK_QUEST_TRACE logs `Quest.Stop on X by
      <script> on <form>`).
    - Save: game-time timers go to a new `TIMG` section (same entry layout as `TIMR`; remaining / interval in game
      hours). It is written only when such timers exist, so other saves keep the 3-section layout. Older builds
      reject a save that contains `TIMG` (unknown section → OSK_ERR_FORMAT).
    - STRCAT fix: both operands are read as string views before any allocation (the old code could read a freed
      string when the second operand's conversion grew the string store). Test: `script_vm_test` StrNums under GC.
  - Intro actor motion (engine/actor, engine/quest, app.c):
    - `osk_quest_rider_seat(qs, ref, pos, &heading)`: an NPC on a vehicle (Actor.SetVehicle) gets its seat position
      and heading, which follow the vehicle (rider heading at attach + vehicle turn).
    - `OskActorDirective.kind 2` = ride: the actor is placed at `goal` facing `heading` every frame, in the idle pose,
      with no path, wander, ground re-probe or face-the-player turn. New field `heading`, appended; producers
      memset the struct. app.c `qg_directives` uses it for cart riders. Before, they walked on the ground after the
      moving cart, re-planned every 128 units and snapped.
    - Quest walks (kind 1):
      - restart only beyond `radius + 64` (arrival tolerance 48 > minimum radius 32 caused a restart loop);
      - after 2 walks to the same goal that end short of it (partial navmesh path), the actor waits and is placed
        at the goal once it has been unseen for 1 s; never in view.
    - `OskActorStats.snaps_hidden` / `snaps_visible` (travel goals reached by teleport, unseen / seen), in the
      `actor: frame` log line with `quest walks`. Env `OSK_ACTOR_QTRACE` logs every 200th quest walk and, every 300
      frames, each rider's seat against the ground under it.
    - Seats (quest_ai.c `seat_rider`): a rider attached more than 400 units from its vehicle, or within 40 units of
      another rider of the same vehicle, takes the first free slot of a 7-slot cart layout (vehicle frame: x ±70,
      y -40 / -140 / -240, then 0 / -300), facing the centre line. A seat height outside -16..64 of the vehicle
      origin becomes 0. (MQ101 moves three prisoners of the second cart to Ralof's marker on the first cart; Skyrim
      seats them on the cart's furniture markers, which the engine does not have.)
    - Tethered carts (TetherToHorse): the cart's height is the height of the horse's own path (a ring of 48 points
      >= 16 units apart, per tether) at the cart's distance behind the horse, plus the tether's height offset. xy
      still follow the rotated tether offset. Before, the cart took the horse's height and sank 100–230 units on
      the Helgen downhill. Env `OSK_VEH_TRACE` logs SetVehicle calls and the resulting seat offsets.
    - Not done (world / renderer owner): a quest-moved non-actor ref (the cart, MoveTo props) is still drawn at its
      cell placement; `osk_quest_ref_moved` gives its logical transform.
  - `engine/dialogue`: a valid line in a quest's blocking branch (DLBR flag 0x2, start topic of subtype CUST)
    replaces the greeting when a conversation starts (`osk_dialogue_begin`: blocking → hello → idle).
  - Tools (HOST only):
    - `osk-quest-replay`: the bot uses setters (walks into triggers, activates, takes items, visits locations),
      chooses dialogue answers towards the next stage's setter INFOs, and waits game time. `--then` chains quests.
      `--setters list:<prefixes>` lists startable quests.
      Envs: `OSK_TALK_DEBUG`, `OSK_BOT_TRACE`, `OSK_LIST_DOORS`, `OSK_DUMP_BIND=<form>`, `OSK_QUEST_TRACE` (also
      quest stops).
    - `bench/script/navpath.c`: whole-data navmesh A* for the replay, with connected components labelled at init.
    - `bench/script/setters.c`: static SetStage setter index (cause, alias).
    - `bench/script/quest_census.py`: census of all startable quests → census.tsv + Markdown tables
      (`--lister` lets an older binary be measured on the same list).

- **Story-manager starts and FormLists (T-QUEST3, 2026-12-09; additive API + one new records table):**
  - `records.osk` gains table `'FLST'` (`OskRecFlst { OskRecList forms; }`, form ids resolved, keyed by FLST form id;
    `shared/include/osk/records_dialogue.h`). Older runtimes ignore it. Without it, list conditions are false and list
    inventory filters pass every item (the T-QUEST2 behaviour).
  - `OskQuestTables` gains `const void *flst` at the end; `quest_app.c` loads it.
  - `engine/audio/audio.h`: `f32 osk_audio_clip_duration_cached(u64 key)` is `osk_audio_clip_duration` without the
    header read (< 0 when the length is not known yet).
  - Behaviour changes:
    - GetEventData uses the Skyrim.esm member/test layout;
    - a story-manager quest node starts one quest per event unless it has "num quests to run";
    - fragments attach their form's VMAD properties.

- **Actor shading (T-CHARS, 2026-12-09; mesh v1.6 + actors NPCA look row v2, both additive, layouts unchanged):**
  - Mesh v1.6 (`shared/include/osk/mesh.h`, block "[v1.6] actor shading"):
    - New shader class `OSK_SHADER_FACEGEN = 9`: a type-4 FaceGen head WITH a facetint texture (texture set slot 6).
      `glow_key` = facetint, `env_key` = detail map (slot 3, 0 = none). Type 4 without a facetint keeps LIT / LIT_NM.
    - SKIN (type 5) and HAIR (type 6) store the NIF tint colour as bytes `min(round(c*128),255)` in
      `effect_lighting/sky_object/sky_layer` (r/g/b; range 0..1.99, FaceGen hair tints are 2 x HCLF / 255).
      0,0,0 = no tint (pre-v1.6 data). Read with `osk_material_tint()`.
    - Older engines meeting class 9 have no matching program; ship engine and paks together.
  - `OskRecNpcLook` (`shared/include/osk/actors.h`) grows 56 -> 64 B (`OSK_REC_NPC_LOOK_V1_SIZE` = 56): appended
    `skin_color[4]` (NPC_ QNAM x 255, [3] = 1 when present) and `hair_color[4]` (HCLF -> CLFM CNAM rgb, [3] = 1).
    Readers MUST step rows by the table's `row_size` (osk-package and engine already do) and use the new fields only when
    `row_size >= 64`.
  - `OskDrawItem.actor_tint[4]` (`engine/common/draw.h`, in tail padding, size unchanged): every producer zeroes it.
    `[3] == 0` = none; colour = rgb x [3] / 255 (actor.c: skin scale 1 from QNAM, hair scale 2 from HCLF; FaceGen
    looks keep their baked NIF hair tint). Only SKIN and HAIR subs of an actor's own meshes get it (not attachments).
    Independent of `OskDrawItem.tint` (external emittance), which is unchanged.
  - Shader ABI (`engine/shaders/shader_abi.h`, pairings listed there; gfx side `engine/gfx/gfx_actorshade.h`):
    - New programs `lit_skin_hair_v/_pl4_v`, `litnm_skin_msn_v/_pl2_v`, `litnm_skin_tint_v/_pl2_v`,
      `litnm_skin_msn_tint_v/_pl2_v`, `litnm_facegen_f/_pl2_f`, `litnm_tint_f/_pl2_f`.
    - Vertex uniform `uTint` (float4; rgb = per-actor colour, w = 1 valid, 0 = none) on the HAIR / SKIN-tint programs,
      written from `actor_tint` in the uModel path only (skinned draws).
    - Material block `OSK_M_EXTRA0`: HAIR = material tint rgb; FACEGEN = x 1 when a detail map is bound.
    - Samplers `uFaceTint` (TEXUNIT2) and `uDetail` (TEXUNIT3) on the FACEGEN fragment programs.
    - Selection (Vita `abi_pair`, skinned): FACEGEN+msn -> litnm_skin_msn_v + litnm_facegen_f; SKIN with a normal map ->
      litnm_skin(_msn)_tint_v + litnm_tint_f; HAIR with tint bytes and no normal map -> lit_skin_hair_v; any other
      model-space-normal (`_msn`) skinned material -> litnm_skin_msn_v (before: vertex-lit lit_skin_v).
  - Converter: `osk-mesh/osk-skin` parse every BSLightingShaderProperty type-specific trailing field (types 1, 5, 6, 7,
    11, 14, 16; `check_consumed` now verifies the shader block size); `MeshStats.facegen_materials`; `osk-nifdump` prints
    `tint`. `osk-records` reads NPC_ HCLF/QNAM and CLFM CNAM (`looks_skin_color`, `looks_hair_color`).
    `osk-skin` gives shapes without NIF vertex normals (FaceGen heads, bodies, hands: model-space normal maps) smooth
    area-weighted normals (`smooth_normals`, report `generated normals`) instead of (0,0,1); no format change.
  - Tests: `test_oskc_assets` (actor materials), `oskc_actor_test` (look row 64 B, colours, template inheritance),
    `test_gfx_actorshade` (material block, uTint, CPU reference of the three formulas).

- **Actor shading v1.8 (T-CHARS2, 2026-12-09; mesh v1.8, additive, OskMaterial layout unchanged):**
  - `shared/include/osk/mesh.h` v1.8, block "[v1.8] skin subsurface / specular + eyes":
    - `OSK_MAT_SUBSURFACE` (1u << 26) on SKIN / FACEGEN: `env_mask_key` = key of the derived texture path
      `"<_sk path>|<_s path>"` (either part may be empty). Built by osk-tex as RGBA8: rgb = `_sk` (black without one),
      a = `_s` red (0 = no specular without one), level 0 = the larger source size capped at 256, full mip chain.
      When NIF slot 7 is empty on an MSN+Specular skin, the converter uses the `_sk` sibling `<name>_s.dds` (the
      race skin TXST pairing); a sibling missing from the archives leaves the alpha at 0.
    - `OSK_SHADER_EYE = 10` (type 16 with SLSF1 Eye_Environment_Mapping and a slot-4 cube): `env_key` = cube,
      `env_mask_key` = env mask (slot 5, 0 = none), `env_scale` = eye cubemap scale. Older engines have no program
      for class 10: ship engine and paks together (like class 9).
    - `osk-mesh` / `osk-skin --no-subsurface` write pre-v1.8 materials.
  - Engine: `OskMaterialTextures.extra` (`engine/common/gpu_api.h`), resource.c `RES_MAT_DEPS` 4 -> 5 (`extra` =
    the derived texture, or the EYE mask). Every `OskMaterialTextures` initializer must zero the new field.
  - Shader ABI (`engine/shaders/shader_abi.h`): programs `litnm_skin_msn_ss_v/_pl2_v`, `litnm_skin_msn_tint_ss_v/_pl2_v`,
    `litnm_skin_tint_ss_v/_pl2_v`, `litnm_facegen_ss_f/_pl2_f`, `litnm_tint_ss_f/_pl2_f`, `litnm_skin_eye_v`,
    `litnm_eye_f`. Samplers: `uSubSpec` (TEXUNIT4 on FACEGEN, else 2), `uEnv` cube (TEXUNIT2) + `uEnvMask` (TEXUNIT3) on
    the eye fragment. EYE material block `OSK_M_EXTRA0` = (env scale, 1 if a mask is bound, 0, 0). PARAMS.z on the
    `_ss` vertex programs = soft-light wrap (LightingEffect1). gfx side: `engine/gfx/gfx_actorshade.h`
    (`osk_actorshade_subsurface`, `osk_actorshade_ref_soft` CPU reference, `g_gfx_actorshade_flags`).
  - Selection (Vita `abi_pair`, skinned, `OSK_MAT_SUBSURFACE` and `extra` bound): FACEGEN+msn -> `litnm_skin_msn_ss_v +
    litnm_facegen_ss_f`; SKIN -> `litnm_skin_(msn_)tint_ss_v + litnm_tint_ss_f`; EYE with the cube resident ->
    `litnm_skin_eye_v + litnm_eye_f` (else the litnm pair). Trigger files `ux0:data/opensk/gfx_skinss_off`,
    `gfx_eyeenv_off` select the T-CHARS programs for A/B runs.
  - Tests: `test_oskc_assets` (materials, sibling `_s`, derived texture composition through convert_dds),
    `test_gfx_actorshade` (gating, EYE block, soft-light reference values).

- **Material animation: effect / lighting shader controllers (T-FXANIM, 2026-12-09; OSKM contract v1.7, additive,
  old paks load unchanged):**
  - `shared/include/osk/mesh.h` v1.7:
    - `OskMeshHeader.flags & OSK_MESH_F_MATANIM` (0x0004) ⇒ `reserved[1]` = offset of an `OskMatAnimTable`
      (16 B), then `OskMatAnimMaterial[material_count]` (8 B), `OskMatAnimTrack[track_count]` (40 B),
      `OskMatAnimKey[key_count]` (16 B: time + value[3]).
    - One track = one controller: target (`OSK_MATANIM_*`: UV offset/scale U/V, emissive multiple, alpha, emissive
      colour, effect falloff start/stop/opacities, specular colour/strength, glossiness, alpha-test ref), cycle
      (loop / reverse / clamp), frequency, phase, start, stop, ≤ 32 piecewise-linear keys.
    - Evaluation rule and the block derivation are in the header comment. `OskMaterial` stays 112 B and keeps the
      rest state, so readers that ignore the flag draw exactly what they drew before.
    - Synthetic meshes keep their kind in `reserved[1]` with the flag clear: `osk_synth_kind()` now returns 0 when the
      flag is set (engine/world/synth_mesh.h).
  - Converter (`tools/oskc`):
    - `nif.cpp` parses BSEffectShaderPropertyFloat/ColorController, BSLightingShaderPropertyFloat/ColorController
      and BSNiAlphaPropertyTestRefController (`NifMaterial::anims`, `NifShaderAnim`): NiTimeController timing,
      controlled variable, NiFloatInterpolator → NiFloatData / NiPoint3Interpolator → NiPosData keys.
    - Manager-controlled controllers (NiBlend*Interpolator, flag 0x20) take the interpolator and the timing of the
      NiControllerSequence that binds them ("Idle" preferred).
    - `matanim.{h,cpp}`: variable → target map (nif.xml enums), resampling of linear / quadratic (Hermite: left key's
      2nd tangent, right key's 1st) / TBC / constant keys to ≤ 32 linear keys within 0.5 % of the curve's range;
      falloff angles converted from degrees to the cosines OskMaterial stores. Dropped (counted in meshes_report):
      refraction strength, env-map scale, constants equal to the rest value.
    - Materials are deduplicated on (OskMaterial, tracks). Animated UV scale disables the integer UV re-centring for
      that axis.
    - `osk-mesh --no-matanim` writes pre-v1.6 output. `osk-nifdump` prints every controller with its keys.
  - Runtime:
    - `engine/gfx/gfx_matanim.h` (header-only, shared by Vita, osk-sim and the test): `osk_matanim_table`,
      `osk_matanim_find`, `osk_matanim_time`, `osk_matanim_value`, `osk_matanim_eval(block, rest material, tracks, n,
      keys, clock)`.
    - Vita (`gfx_resource.c`): each animated submesh gets a slot (≤ 512; CPU copies of the rest material, rest block,
      tracks and keys). `GfxSubDraw.anim` (in former padding, struct size unchanged).
    - `gfx_submit.c abi_bind` binds `gfx_matanim_ub()`: a frame-ring copy of the block evaluated once per frame per
      slot at `OskFrameView.time_seconds`. External emittance tints that copy. Instanced runs share one mesh +
      submesh, so they share the block too.
    - `OskGfxExtraStats.matanim_evals` / `matanim_live`; stats2 log line `matanim N evals M live`; init log
      `T-FXANIM material animation block: X us ... per material per frame`.
    - A/B: `ux0:data/opensk/gfx_matanim_off` (Vita) / `OSK_MATANIM_OFF=1` (osk-sim) draws the rest state.
    - osk-sim mock submit: an animated draw binds its own block (material binds), `MockSubmitStats.matanim_evals /
      matanim_ns`, run summary line `T-FXANIM HOST material animation: ...`.
  - Data: rebuild meshes.osk with the current osk-mesh (the slice command takes about 1 s). Branch data:
    `~/OpenSK-Vita-data-fxanim/meshes.osk`.
  - Test: `test_oskc_matanim` (tests/matanim.cmake).

- **Sky cloud layers (T-SKY, 2026-12-09; additive: new optional pak, no existing payload changes, mesh contract stays
  v1.7):**
  - Contract `shared/include/osk/sky.h` (OSKY v1, optional `sky.osk`, one entry `sky/clouds.bin`, type RAW): the 29 cloud
    shapes of `meshes/sky/clouds.nif` (BSSkyShaderProperty, sky object type 3) as layers in scene-graph order. It holds
    OSK_VF_STATIC vertices (s16 position w = 0, f16 uv, vertex alpha in col.a), u16 indices relative to each layer, the
    shader-property uv offset/scale, and the solid angle per layer (plain and alpha-weighted, for cost estimates).
    `osk_sky_validate()` is inline in the header. Triangles with three zero-alpha vertices are dropped (6 of 1407).
  - Layer mapping: WTHR cloud layer i (env.h `OskEnvCloud.layer`, 00TX..L0TX) = cloud shape i. Evidence: in every
    Skyrim.esm weather, the layers that share one texture are exactly the shape groups
    0-2 `01_CDUpper_04` + `02_CDUpper_04_E/W`, 3-5 `03_CDUpper_01` + `04_*_E/W`, 6-7 `05/06_CDUpper_02`, and
    8-11 `07/08_CDDome_Horizon` + `09_CDTop`. Layers 15-18 are `12_CDHorizon_1..4`; they sample v quarters 0-0.25 ..
    0.75-1 of `skyrimcloudshorizon01`, a texture of 4 stacked strips, and 19-26 are their `13_*_E/W` side pieces.
    Layer 27 is `14_CDLower` (whole hemisphere), layer 28 is `15_CDFog` (the horizon band, enabled in most weathers).
    The converter's v1.3 `OskMaterial.sky_layer` numbering (cloud shape order) matches.
  - Converter `osk-sky [--data DIR] [--outdir DIR] [--env env.osk]` (`tools/oskc/sky_convert.{h,cpp}`, `main_sky.cpp`).
    It reads the Meshes BSA read-only and writes `sky.osk` + `sky_report.txt`. The report has a per-layer table and
    PREDICTED screen coverage per layer and per weather (960x544, FOV 65 at 4:3, pitch 0 / 20, 8 headings).
  - env runtime (`engine/env/env.h`): `OSK_ENV_MAX_CLOUDS` 8 -> 32, so every enabled layer of both weathers fits
    during a transition (Skyrim.esm: at most 13 per weather). `OskEnvCloudState.incoming` is new (1 = current weather,
    0 = outgoing). `osk_env_cloud_draw_order(state, out)` returns indices in Skyrim draw order: layer ascending, the
    outgoing entry first within a layer. `clouds[]` stays sorted most-opaque-first for the planar fallback.
  - `engine/common/draw.h`: `OskSkyCloudDraw {layer, texture, color[3], alpha, scroll[2]}`.
    `engine/gfx/gfx.h`: `osk_gfx_set_sky_cloud_mesh(payload, size)` (copies to CDRAM once; NULL removes it) and
    `osk_gfx_set_sky_clouds(layers, n)` (per frame). App: mounts `sky.osk` if present and exposes
    `osk_app_sky_cloud_mesh()`. `OskAppFrame.sky_clouds[32]/sky_cloud_count` is filled in draw order with resident
    textures (16-entry cache, released 600 frames after last use). `osk_app_force_weather_now()` switches weather
    without a transition; Vita capture mode (`capture.txt`) now uses it.
  - Renderer (`gfx_sky.c`, `gfx_submit.c draw_sky`): with the payload, the dome draws without clouds (`sky_v/sky_f`).
    Then each layer is one draw, `skylayer_v/skylayer_f` (new programs in shader_abi.h), alpha blended
    SRC_ALPHA/INV_SRC_ALPHA, far plane z = w, LESS_EQUAL, no depth write, two-sided. Per-layer material block from the
    frame ring:
    - EMIT = (G * PNAM colour, JNAM alpha * transition weight), where G is the colour grade's 3x3;
    - UV = (shape uv scale, shape uv offset + layer scroll);
    - EXTRA0 = (grade offset, 0).
    The fragment program is `tex * (EMIT.rgb, EMIT.a * vertex alpha) + EXTRA0` (2 USSE instructions, 1 texture read).
    That equals the affine grade exactly for grey texels and is a per-channel approximation for tinted ones. Clouds
    are not distance-fogged: in the data, the horizon fade comes from vertex alpha and the `15_CDFog` layer. Layers
    with alpha <= 1/255 or no resident texture are skipped. Without `sky.osk` (or with an invalid one) the old planar
    2-layer path (`skycloud_v/f`) is unchanged and still drawn.
  - Data: `osk-sky --outdir ~/OpenSK-Vita-data-sky` (35,360 B payload, 0.8 s with `--env`); stage
    `~/OpenSK-Vita-data-sky/sky.osk` to `ux0:data/opensk/sky.osk`. Cloud textures come from textures.osk
    (env_textures_needed.txt, already in the slice set).
  - Tests: `test_sky` (tests/sky.cmake, synthetic NIF geometry); env_test checks the draw order.

- **Scene lighting (T-LIGHT, 2026-12-09; runtime only, no format or shader ABI layout change):** see docs/env/LIGHTING.md.
  - `engine/env/env.h`: `OskEnvState.sun_color[3]` = `sunlight` × `image.sunlight_scale` (Skyrim's HDR DirLightColor);
    `OskEnvState.grade_tone` (tonemap ratio `(1 + pivot / white) / (1 + pivot)`, folded into `grade`); `grade_avg_luma`
    is now the calibrated pivot (exteriors `0.26 luma(ambient) + 0.33 luma(fog far)`, interiors
    `0.35 (luma(ambient) + 0.35 luma(sun_color))`). `OskEnv.legacy_lighting` + `osk_env_set_legacy_lighting(env, 1)` =
    pre-T-LIGHT model (sun unscaled, old pivot, no tonemap gain). `sunlight` keeps the raw record colour.
  - `osk_env_apply_frame_view`: `OskFrameView.sun_color` = `sun_color` (was `sunlight`), so **`OSK_F_SUN_COLOR` and the
    per-draw `GFX_UV_SUN_COLOR` may exceed 1** (1.73 / 1.59 / 1.43 at a SkyrimClear noon; ≤ 2.7 in principle). Every program already treats it as a
    half-precision HDR colour; the output clamp happens after the grade, as in Skyrim.
  - App: A/B trigger `<pak folder>light_off` (Vita; `ux0:data/opensk/` unless data_root.txt redirects), host env
    `OSK_LIGHT_OFF=1`. Boot log `app: T-LIGHT HDR sun scale + tonemap white + pivot on|OFF (light_off)`.
    `osk_app_force_weather_now(id)` (app.h) forces a weather without a transition.
  - Routes (`engine/app/route.c`, bench/routes/README.md): `weather 0x<id> instant` = switch at once (default keeps the
    transition from the previous weather).
  - osk-view: `--hdr` default (engine parity), `--no-hdr` = legacy; `--stats` adds `frame luma mean` (pre-clip),
    pixels > 1, and the luma of ambient / sun / fog far.
  - Tests: `env_test` `test_hdr_light` (scaled sun, pivot, tonemap gain, grade of grey, frame view, legacy A/B).

- **GPU memory budget (T-VMEM, 2026-12-09; runtime only, no data format change):** see BENCHMARK_RESULTS.md T-VMEM.
  - Pools (`engine/gfx/vita/gfx_internal.h`): `GFX_POOL_CDRAM = 0, GFX_POOL_MAIN = 1, GFX_POOL_CDRAM2 = 2`. CDRAM2 is
    a secondary CDRAM pool allocated at the end of `osk_gfx_init`, after every fixed allocation, from what the OS still
    has free: `min(free CDRAM - margin, 32 MB)`, 256 KB rounded, halved down to 2 MB on failure (PREDICTED ≈ 10 MB on
    hardware, 28 MB on Vita3K, which does not count the parameter buffer). Payload order is
    CDRAM → CDRAM2 → main; "prefer main" requests (UI images) are main → CDRAM.
    - Knobs (`ux0:data/opensk/`, exists = on): `gfx_cdram2_off` (no CDRAM2), `gfx_cdram2_margin_mb` (first number,
      MB of CDRAM left to the OS, default 4), `gfx_cdram2_budget` (count CDRAM2 in the residency budgets; default:
      not counted).
    - Log lines: `T-VMEM: OS free CDRAM … KB` (after sceGxmInitialize and after the pools), `pool osk_cdram2 …`,
      init `CDRAM %u + %u KB`, `budgets: pools … (CDRAM2 … headroom, not counted) … CDRAM2 shortfall …`, and the audit
      line `audit: T-VMEM CDRAM2 used/size KB, UI images KB (main), frame ring peak/size KB per frame, frame ring
      failures, OS free CDRAM after init KB`.
  - Budgets: `engine/gfx/gfx_alloc.h` `gfx_budgets_from_pools(pools_kb, held_kb, matpages_left_kb, cdram2_kb, &GfxBudgets)`
    (portable; used by `osk_gfx_suggest_budgets` and the osk-sim pool model). Reserve = material pages left +
    `GFX_BUDGET_SYNTH_KB` (4 MB) + pools/32 + `max(0, GFX_BUDGET_CDRAM2_MIN_KB (4 MB) - cdram2_kb)`. Terrain 5 MB,
    the rest 3:5 mesh : texture. CDRAM2 is not in `pools_kb` by default, so 80 + 32 MB gives **31 / 52 / 5 MB** with
    CDRAM2 ≥ 4 MB and **29 / 50 / 5 MB** without it.
  - `OskGfxAudit` (gfx.h) appended: `cdram2_kb, cdram2_used_kb, frame_ring_peak_kb, frame_ring_fail, ui_kb,
    os_free_cdram_kb`; the audit's CDRAM pool figures include CDRAM2. Frame ring peak/failure counters are kept in
    `gfx_frame_alloc`.
  - osk-sim GPU pool model (`engine/app/host/gpu_pools.{h,c}`, host only, off by default):
    - `OSK_GPU_POOLS="cdram_mb main_mb [cdram2_mb]"` turns it on. Payloads are placed with the renderer's GfxRange
      allocator (128 B), same pool order, frees deferred 2 frames; fixed allocations as the HARDWARE 334f6c3 init
      (gfx-held 14,510 KB). A failed placement returns NULL from the mock `*_alloc`, i.e. a GPU alloc failure.
    - `OSK_GPU_POOLS_UI_KB` (default 1536), `OSK_GPU_POOLS_UI_CDRAM=1` (pre-T-VMEM UI placement),
      `OSK_GPU_POOLS_MATPAGES_KB` (default 136), `OSK_GPU_POOLS_CDRAM2_BUDGET=1` (count CDRAM2 in the budgets).
    - Without `OSK_BUDGETS`, budgets come from the pools with `gfx_budgets_from_pools`.
    - Output: `T-VMEM pools:` lines (every 300 frames + summary at exit: peak per pool, per pool × kind peaks, placed
      in main, failures, largest failed size).
    - Mock fixes: payload handles reuse free slots (was an out-of-bounds write after 65,536 creates); `g_bytes` is a
      live count (deferred destroys).
  - `engine/app/route.h`: `osk_route_set_host_gpu_kb(kb)`: the host fills the `gpu_kb` route column from the pool
    model (0 = unchanged).
  - `scripts/stage_vita_vmem.sh build | manifest | usb /Volumes/<vita> | wifi-list` assembles and stages the merged
    data set `~/OpenSK-Vita-data-vita2` (MANIFEST.txt: changed / slice / extra per pak).

- **Alpha-tested fragment cost (T-ALPHA, 2026-12-09; additive: new optional pak `atsolid.osk`, new asset type 15, a
  runtime-only material hint bit; shader ABI unchanged for existing programs; every switch defaults to off):**
  - Contract `shared/include/osk/atsolid.h` (OSAS v1, optional `atsolid.osk`, one entry
    `osk_synth_key(OSK_ASSET_ATSOLID, 0, 0, 0)`, type `OSK_ASSET_ATSOLID = 15` in pak.h): per mesh key a 32-bit mask
    of alpha-tested materials whose alpha test can never fail (min texel alpha over each triangle's UV box +1 texel,
    every mip, times min vertex alpha x material alpha > alpha_ref + 2/255, for the full index range and every mesh-LOD
    range), plus the source pak entry offset/size (stale entries are ignored). Excluded: blend, effect, water, sky,
    refraction, decal, no-zwrite, SHADER_ANIM, skinned meshes, material index >= 32.
  - Builder: `osk-view --data DIR [--mesh-overlay meshes_lodblk.osk] --atsolid-scan OUT/atsolid.osk`
    (tools/oskview/atsolid_scan.inc, ~2-3 s for 7,902 meshes). The table must be built from the exact meshes.osk (+
    overlay) on the device. Branch data: `~/OpenSK-Vita-data-talpha/hw_vita2/atsolid.osk` (vita2 staging set: meshes.osk
    357,769,737 B + td1 meshes_lodblk.osk) and `~/OpenSK-Vita-data-talpha/base/atsolid.osk` (`~/OpenSK-Vita-data`,
    the Vita3K set): 286 meshes / 305 materials of 2,461 alpha-tested materials, 6,896 B.
    T-ACORE (2026-12-10): `scripts/relayout_paks.sh` rebuilds it (a relayout moves the offsets and makes every entry
    stale); the runtime logs `res: atsolid.osk does not match the mounted mesh paks` once.
  - `shared/include/osk/mesh.h`: `OSK_MAT_AT_SOLID = 1u << 27`, a RUNTIME HINT never stored by the converter. The
    residency layer (`engine/asset/resource.c`, `osk_res_load_atsolid()` at init; app.c mounts `atsolid.osk` when
    present) sets it on listed materials in the payload before `mesh_create`. The residency pass stays
    OSK_PASS_ALPHA_TEST. OskResStats: `at_solid_entries / _meshes / _materials / _stale`.
  - Renderer (`engine/gfx/vita`): `GfxSubDraw.program_solid / program_solid_pl` = 1 + the same material's program
    without the alpha test (e.g. `litnm_spec_v + litnm_spec_f`). 0 = none, because GfxSubDraw records from the other
    create paths (terrain, sky, ...) are zero-filled and program 0 is the clear program. `write_vertex_default` now
    checks `sceGxmReserveVertexDefaultUniformBuffer`: on failure it logs `draw: no vertex default uniform buffer for
    VS + FS` (up to 4 times) and skips the writes instead of writing through NULL. `osk_gfx_set_at_solid(mode)`, run default
    `ux0:data/opensk/gfx_at_solid.txt`:
    - `1` same image: the submesh moves to the opaque pass with its alpha-test vertex program + `lit_f` (the
      `gfx_program_at_split` colour twin);
    - `2` material program: opaque pass with `program_solid[_pl]` (normal / specular maps back, as in Skyrim).
  - Alpha-test depth pre-pass, `osk_gfx_set_at_prepass(0/1/2)`, `gfx_at_prepass.txt`: the alpha-test pass is drawn
    twice. Phase 1 uses the depth twin (same vertex program + new `at_depth_f`, `GFX_BLEND_DEPTH_ONLY` = colour mask
    NONE). Phase 2 uses the colour twin (`lit_f`) with `GFX_ST_DEPTH_EQUAL | NO_ZWRITE`. Mode 1 runs phase 1 after the
    opaque + terrain passes, mode 2 before all draws. Only `lit_at_f` programs with depth writes are split; the others
    draw normally in phase 2. An item is instanced in both phases or neither, and phase 2 reuses phase 1's instance
    blocks. The pre-pass is off in frames with program-swap / draw-dup debug flags.
  - Front-to-back bands for the alpha-test pass, `osk_gfx_set_at_order(0/1)`, `gfx_at_order.txt`: the key is
    `pass(4) | band(4) | program(7) | diffuse(13) | group(12) | depth(24)`, with 16 log2 distance bands from the
    producer's linear depth.
  - Normal-map program LOD, `osk_gfx_set_nm_lod(px)`, `gfx_nm_lod.txt` = N px: static normal-mapped draws whose
    projected sphere radius is below N px use the per-vertex lit twin (`gfx_program_nm_far`).
  - `osk_gfx_talpha_defaults()` restores the switch-file values. `GFX_MAX_PROGRAMS` is now 256 (twins).
  - Prewarm creates the split pairs and far twins (log `T-ALPHA depth/colour pairs`, `lit far twins`).
    OskGfxExtraStats gains `at_depth_draws, at_colour_draws, nm_far_draws, at_solid_draws`. Log lines at init:
    `T-ALPHA: alpha-test depth pre-pass ...` and `T-ALPHA: never-discarding alpha test drawn opaque ...`.
  - Fix: gpu_matrix skip variants (E5 `SKIP_*`, e.g. `discard_off`) used to still draw instanced items of the skipped
    category, because instanced runs bypassed the skip test. Programs with `dbg_skip & dbg` are now never
    instancing candidates. HARDWARE matrix rows from before this fix (217be1e) under-count those categories by their
    instanced share.
  - gpu_matrix variants (engine/app/vita/gpu_matrix.c `k_talpha`):
    - `at_solid_1`, `at_solid_2`;
    - `at_prepass` (late), `at_prepass_early`, `at_f2b`, `nm_lod_32`;
    - `talpha_all` (at_solid 2 + bands);
    - `talpha_off`.
    `scripts/gpu_matrix_report.py` prints them as "ms vs baseline".
  - HOST tools: `osk-view --talpha-stats [--at-order f2b] [--atsolid FILE]` prints per pose:
    - punch-through fragments vs scene depth and vs alpha-test-only depth, and the alpha pass rate, split into cutout
      and never-discards;
    - opaque pixels hidden behind solid alpha-test texels, by Vita program class;
    - visible pixels by class;
    - normal-mapped visible pixels by projected radius.
  - Test: `test_asset_atsolid` (tests/asset.cmake).
- **Quality profiles (T-M3, 2026-12-09; runtime only, no data format or shader ABI change):** `engine/app/quality.h/.c`.
  One struct, `OskQuality`, holds every frame-rate knob, and one call sets it from one text.
  - Profiles:

    | | m1 (default) | m2 | m3 |
    |---|---|---|---|
    | target | 30 fps, the renderer without a profile (main defaults) exactly | 40 fps (M2, p95 ≤ 25 ms) | 60 fps (M3, p95 ≤ 16.7 ms) |
    | pacing | vblank interval 2 | alternating 2 / 1 vblank waits | vblank interval 1 |
    | render size | 960x544 | 960x544 (was 720x408 until 2026-12-09) | 960x544 (was 640x368) — lower resolution is an A/B knob only (`res=`), not a profile default |
    | refs grid / terrain ring | 2 / 4 | 2 / 3 | 1 / 2 |
    | LOD switch (cells) / LOD radius | world default {5, 8, 32} / grid | {4, 8, 32} / grid | {2, 4, 12} / 16 cells |
    | tree LOD / size cull | 16 cells / 1 px | 16 / 1 | 12 / 2 px |
    | grass radius / tri cap | 1280 / 12000 | 1280 / 9000 | 896 / 6000 |
    | point lights | 4 | 4 | 2 |
    | per-mesh LOD / NM program LOD | 2 px / off | 3 px / 32 px | 4 px / 128 px |
    | T-ALPHA at_solid / at_order | 2 / 1 (main default) | 2 / 1 | 2 / 1 |
    | governor budget / base / max px / LOD x | 34 / 7.2 / 12 / 4 (main default) | 25 / 3.2 / 16 / 5 | 16.7 / 1.0 / 16 / 5 |
  - Selection: on the Vita, `ux0:data/opensk/quality.txt`; on the host (osk-sim), env `OSK_QUALITY`. The text is a
    profile name (`m1` / `m2` / `m3`, case-insensitive) optionally followed by `key=value` overrides, separated by
    whitespace, newlines or `;`. Example: `m3 res=720x408 pl=4`. Overrides append `+` to the name (`m3+`) in logs and
    summaries. Unknown names fall back to m1 with a warning. `osk_quality_parse` returns 0 in that case.
  - Keys:
    - `res=WxH` (snapped to 960x544 / 720x408 / 640x368);
    - pacing: `vblank=N`, `pacing=40|vblank`, `budget=MS`, `dt=S`;
    - world: `detail=N`, `terrain=N`, `lod=A,B,C[,R]`, `treelod=CELLS`, `minpx=PX`;
    - grass: `grass=RADIUS`, `grass_density=K`, `grass_tris=N`;
    - renderer: `pl=N` (≤ 4), `meshlod=PX`, `nmlod=PX`, `atsolid=0|1|2`, `atorder=0|1`;
    - governor: `gov=MS` (≤ 0 = off), `gov_base=MS`, `gov_px=PX` (≤ 16, the governor's bin ceiling), `gov_lod=X`.
  - Precedence: the existing per-knob switch files and env vars win over the profile. These are `lod_switch_cells.txt`
    / `OSK_LOD_SWITCH`, `gfx_mesh_lod_px` / `OSK_MESH_LOD_PX`, `gfx_nm_lod.txt`, `gfx_at_solid.txt`, `gfx_at_order.txt`
    and `gfx_governor.txt` / `OSK_GOVERNOR`. Next comes the profile, then the built-in defaults. So an A/B switch file
    still works on top of any profile. m1 sets every knob to the engine default (`test_app_quality` checks it against
    `osk_world_default_config` / `osk_grass_default_config` / `osk_gov_defaults`).
  - Consumers:
    - `osk_app_apply_quality(OskAppConfig*, const OskQuality*)` sets the detail / terrain radius and the LOD switch
      (only if nothing set it already) and `OskAppConfig.quality`. That gives tree LOD, size culling, grass and the
      point-light cap. `osk_app_quality()` returns the profile in use.
    - `OskGfxConfig` gains `render_w/h`, `pacing`, `mesh_lod_px`, `nm_lod_px`, `at_solid`, `at_order`,
      `gov_budget_ms` (0 = default 34, < 0 = off), `gov_base_ms`, `gov_max_px` and `gov_lod_max`. 0 = the engine default
      for every field, so a zeroed config is the renderer without a profile. `at_solid` / `at_order` hold mode + 1
      (0 = engine default: at_solid 2, bands on).
    - osk-sim: `mock_submit_set_quality(mesh_lod_px, gov_budget, gov_base, gov_max_px, gov_lod_max)`. The sim step
      becomes `frame_dt`, and realtime pacing becomes `1/frame_dt`.
    - Routes: `osk_route_set_quality(name, budget_ms, frame_dt)`.
  - Render size (Vita gfx):
    - One render target per size, created on first use. `osk_gfx_set_render_size(w, h)` switches from the next frame
      (`res_apply` before `sceGxmBeginScene` re-inits the colour / depth surfaces and the viewport).
    - The display callback passes width / height / pitch to `sceDisplaySetFrameBuf`, which accepts 960x544, 720x408
      and 640x368. The pitch is the 64-pixel-aligned stride (720 → 768), and the display scaler upscales.
    - UI and text keep 960x544 coordinates; they scale with the viewport.
    - The `gfx_bench` screenshot uses the front buffer's size and stride.
    - Other APIs: `osk_gfx_render_size(&w, &h)` and `osk_gfx_render_size_default()`.
  - Pacing:
    - `OSK_GFX_PACING_40` alternates `sceDisplayWaitSetFrameBufMulti(2)` / `(1)`: 3 vblanks per 2 frames, 40 fps on
      the 60 Hz panel, with no 40 Hz display mode needed. `osk_gfx_set_pacing()` switches it at runtime.
    - Judder trade-off: frames are on screen for 33.3 / 16.7 ms alternately, so motion steps are uneven. Each frame's
      content time matches its display time only if the simulation dt follows the same 2/1 pattern. With dt equal to
      the measured time, a late frame would double the error. So the Vita main feeds the simulation the mean of the
      last 2 frame times: the steady 25 ms step. Motion is therefore smooth in game time, and the residual judder is
      the panel's 33/17 ms hold pattern. It is visible on fast pans, as in any 40-on-60 mode.
    - The wait count comes from the gfx frame counter (odd frames 2, even frames 1), and there is no catch-up logic.
      A frame that misses its slot is shown 1 vblank later, and the 2/1 pattern continues from there. The route
      summary's `pair_*` fields measure this pacing.
    - vblank 0 (the matrix's clean timing) is unaffected.
  - Point-light cap: `osk_gfx_set_point_light_cap(n)`; the app passes at most `point_lights_max` lights anyway.
    `osk_gfx_quality_defaults()` restores the run defaults: render size, light cap, vblank interval and mesh LOD.
    gpu_matrix calls it for each variant and pose, and at the end.
  - Route summary: a new `"quality"` block with `profile`, `budget_ms`, `frame_dt`, `late_frames` / `late_pct`
    (frame > 1.25 × budget), `pair_p50_ms` / `pair_p95_ms` / `pair_late` (mean of 2 consecutive frames, for 40 fps
    alternation), and `gpu_samples`, `gpu_p50_ms`, `gpu_p95_ms`, `gpu_over_budget` (sampled GPU time vs the budget).
    Routes with the default 1/30 s fixed step use `frame_dt` instead, so each route covers the same seconds at every
    profile.
  - gpu_matrix variants (`k_quality`): `res_720`, `res_640`, `pl_cap_2`, `meshlod_3`, `meshlod_4`, `nm_lod_64`,
    `nm_lod_128`, `q_m2_gfx` (720x408 + meshlod 3 + nm 32) and `q_m3_gfx` (640x368 + pl 2 + meshlod 4 + nm 128); with
    T-ALPHA `nm_lod_32` that covers every renderer knob of the profiles. These are only the renderer half of each profile at the fixed matrix
    poses; the world-side knobs are measured by the routes.
  - Log line at start: `quality: profile m3 (quality.txt): vblank 1, budget 16.7 ms, ...` (every knob). gfx logs
    `render size WxH (stride S)`.
  - Test: `test_app_quality` (tests/app.cmake).
- **Game-thread CPU work on the job workers (T-CPU60, 2026-12-09; runtime only, no data format or shader ABI change).**
  - Job system (`core/jobs.h`, `platform/jobs.c`):
    - It is now started by both mains. Vita: `ux0:data/opensk/jobs.txt` = `<workers> [nopin]`, default `2`. HOST
      osk-sim: `OSK_JOBS=<n>`, default 2. `0` = everything on the game thread (the pre-T-CPU60 behaviour: before this
      task `osk_jobs_init` was never called, so actor animation "jobs" ran inline).
    - Workers are pinned to cores 1 / 2 (unchanged). With workers, the Vita game thread pins itself to core 0
      (`osk_thread_set_current_cores`, new in `platform/thread.h`), so it never shares a core with a worker. `nopin`
      leaves the game thread's affinity alone. Log: `T-CPU60: N job workers ...; game thread on core C, pinned to core 0`.
    - New parallel-for regions: `osk_jobs_par_begin(fn, ctx, count, grain, max_helpers)` / `osk_jobs_par_end()` /
      `osk_jobs_par_for(...)`. Game thread only, one region at a time. Chunks are claimed from one atomic counter; the
      caller runs chunks too; helpers that wake after the work is gone return without touching `ctx` (generation +
      closed flag + active count in one atomic word). One semaphore signal wakes all helpers. `osk_jobs_par_stats()`
      gives cumulative regions / chunks / helper chunks / caller wait.
    - `osk_jobs_wait` spins up to 2 ms of wall time before it sleeps. On the Vita any `sceKernelDelayThread` below
      ~100 us sleeps ~390 us (HARDWARE calibration run hw-20261208, `thr.delay_thread.*`), so the old "64 spins, then
      50 us" made each short wait ~0.4 ms.
  - Submit prep (`gfx_submit.c`, Vita): the per-item work of T-SPIKE passes A and B runs on the workers in 32-item
    chunks. Pass A covers mesh lookup, sphere k, NM LOD, governor radius, and a read-only guess of the per-mesh LOD level.
    Pass B covers governor scale, point-light reach, state key, block eligibility and the instancing candidate. The
    item-order parts stay on the game thread: the hysteresis-cache LOD select, governor histogram / resolve / counters,
    block-run numbering, instancing keys and compaction. Then the workers build the cached per-draw blocks while the
    game thread runs the radix sort and the terrain greedy order.
    - The outputs are bit-identical to the serial path: keys, order, LOD levels, scales, blocks, governor state and LOD
      cache.
    - Items whose program twins (instanced / at-split / NM-far) are not resolved yet are redone on the game thread,
      because program creation is game-thread only. `gfx_program_*_q(idx, lazy)` returns -2 when the twin is
      unresolved.
    - Frames with E5 / gpu_matrix debug variants (`g_gfx.dbg != 0`) take the serial path.
    - Switch `ux0:data/opensk/gfx_par_prep.txt`: `0` serial, `1` parallel (default; serial when there are no workers),
      `2` = every frame, run the serial prep on a snapshot first, then the parallel one, and compare digests + governor +
      LOD cache. Mismatches go to the log (`T-CPU60 check: ...`) and to route column `par_mismatch`; must stay 0.
    - `osk_gov_scale` is split into `osk_gov_scale_pure` + `osk_gov_count` (same results, `gfx_governor.h`).
  - Cached-block camera fix (`gfx_blk_fresh.txt`, default 1): the T-V3b cached per-draw blocks were built in pass B
    from `s_dbf`, which `drawblock_frame()` only refreshed after the sort. So all block-cached draws used the previous
    frame's view-projection / camera / sun, and lagged one frame behind actors, sky and the other non-cached draws while
    the camera moved. The frame block is now built before pass A. `0` restores the old order (A/B only). The lead's
    audit fix #1 on main fixed the same bug; the branch is rebased on it and keeps this one copy, so the switch also
    covers that fix.
  - Bind filter (`gfx_bind_filter.txt`, bit mask, default 1):
    - bit 1: `gfx_set_program` sets only the changed one of vertex / fragment program. The T-M2 instanced twins share
      the fragment program with their originals, so this is safe by construction.
    - bit 2: keep the frame / material uniform-buffer bindings across program changes. The frame block is bound once
      per submit, and the material block only when it changes. **Default off** until a HARDWARE image check (GXM
      binding persistence across `sceGxmSetVertexProgram` is not verifiable in Vita3K).
  - Actor animation batches (`actor.c`): split evenly over the slots that have work (animated or palette), not over
    slot ranges. The last batch runs on the game thread, and a frame with one batch of work submits no job.
    Per-actor results are unchanged.
  - Actor skin cache leak (lead audit): every skin load failure path dropped the raw skin block without freeing it, and
    eviction freed only the parsed tables. Fixed with `skin_fail()` + free `raw` on eviction.
  - Route CSV (additive): `jobs_workers`, `par_prep`, `par_mismatch`, `par_helper_chunks` and `par_wait_us` (per
    frame), and `actor_anim_us` / `actor_update_us`.
  - Pipelining: none. No added latency, and fixed-dt route playback is unchanged.
- **Object LOD hidden per cell (T-LODHOLE, 2026-12-09; runtime + shaders, no data format change).** See
  BENCHMARK_RESULTS.md T-LODHOLE.
  - Before: an object LOD block (kind 1, .bto) was hidden whole as soon as ONE of its cells was C_READY and drawn.
    An L4 block covers 4x4 cells, so the other cells were holes. A cell also counted as covering while its meshes were
    still streaming.
  - A cell now covers its LOD (`CellSlot.lod_cov`, `lod_cover_update()` before `lod_update()`) when:
    - it is C_READY and `cell_detail_drawn()` (T-W3: hysteresis ring cells are not drawn), and
    - its meshes are settled: every mesh and batch resource is drawable (T-R2 `osk_res_draw_state >= LOW_MIP`) or
      failed.
    Once true it stays true until the cell stops being drawn or unloads, so a later eviction never brings the LOD
    back while detail is up.
  - `lod_block_cover()` (world.c) replaces `lod_block_covered()`. It returns visible / hidden (every cell covers) /
    partial (some cells cover). Terrain blocks (kind 0) are unchanged. Tree LOD uses the same per-cell test
    (`w_cell_hides_lod()`, world_landscape.c).
  - Partial L4 object blocks are drawn with a per-cell cut. Partial L8+ blocks (rare: lod_select splits them near
    the camera) and submeshes without a cut twin (water) are drawn whole, so they double but never leave a hole.
  - `common/draw.h`:
    - New `OskLodCut` (32 B): `origin[2]` (block corner, world units), `inv_cell`, `cells` (4), `rows[4]` (bit x of
      `rows[y]` = cell (x, y) is covered, so the fragment is discarded).
    - `OskDrawItem.bones` is now `union { const f32 *bones; const OskLodCut *lod_cut; }`; the item stays 32 B. LOD
      items never have bones. A non-NULL `lod_cut` keeps the item out of instancing (the existing `!bones` tests) and
      out of the T-V3 block cache. World puts cut items in the ALPHA_TEST pass (pass + sort-key bits), after opaque
      and terrain, because a discard draw costs hidden-surface removal on the SGX.
  - Shader ABI (`shader_abi.h`):
    - `OSK_D_CUT` = 8: two uDraw rows (world xy -> block-local cell coordinates), `OSK_D_COUNT_CUT` = 10.
    - Fragment uniform `uCut` (float4 = rows 0..3) in the fragment default buffer.
    - New programs `lodmsn_cut_v` / `lodmsn_cut_f`, `lod_cut_v`, `lit_cut_f`, `lit_at_cut_f` (`OSK_LOD_CUT`).
      gfx_program.c maps the base pair to its cut twin (`gfx_program_cut[_q]`): lodmsn_v + lodmsn_f, lod_v + lit_f,
      lod_v + lit_at_f. The twins are prewarmed (log: `N T-LODHOLE cut twins`).
    - The fragment test `osk_lod_cut_hidden()` (inc_common.cg) runs after the texture reads, so they stay
      non-dependent. It has a C mirror, `osk_lodcut_hidden_ref()` in `gfx/gfx_drawblock.h`, checked by
      `test_gfx_lodcut` for all 65,536 masks.
  - Switch `OskWorldConfig.lod_cell_hide`: Vita `ux0:data/opensk/lod_cell_hide.txt` (first digit), HOST
    `OSK_LOD_CELL_HIDE`.
    - `1` (default): per cell, with the cut.
    - `0`: the pre-T-LODHOLE rule (any ready cell hides the whole block; tree LOD hidden by any C_READY cell).
    - `2`: per cell, but partial blocks are drawn whole. GPU A/B control for the discard cost.
  - Stats (`OskWorldStats`): `lod_partial`, `lod_cut_draws`, `lod_cells_covered`, `lod_cells_streaming`,
    `lod_hole_cells` (cells of hidden blocks with no detail drawn: >0 only in mode 0).
    `OskGfxExtraStats.lod_cut_draws` counts the cut draws the renderer actually submitted.
  - Route CSV (additive): `lod_hidden`, `lod_partial`, `lod_cut_draws`, `lod_cut_gfx` (renderer count; mock count
    on HOST), `lod_cut_tris` (HOST only), `lod_cells_covered`, `lod_cells_streaming`, `lod_hole_cells`.
- **NIF particle systems (T-PARTICLES, 2026-12-09; new optional pak, runtime module engine/fx, new vertex layout).**
  See BENCHMARK_RESULTS.md T-PARTICLES.
  - Data: `shared/include/osk/particles.h`, OSPS table v1. One OSK_ASSET_RAW entry, key `osk_path_key("fx/particles.bin")`,
    in `particles.osk` in the data root (optional). The table holds:
    - sets, sorted by mesh key;
    - bases, sorted by load-order-resolved form id;
    - 464 B emitters;
    - deduplicated `OskMaterial` (112 B);
    - mesh-emitter sample points;
    - unorm16 sub-texture rectangles.
    Its textures go in a separate texture pak, `particles_tex.osk` (osk-tex from `particles_textures_needed.txt`).
    The header comment of particles.h holds the simulation rules; [INF] marks the inferred ones.
  - Builder: `osk-particles --data <Skyrim/Data> --out <dir>/particles.osk [--plugins ...] [--mesh ...]
    [--only-meshes ...]`. It reads the ESMs and BSAs read-only and writes `particles_report.txt`, `particles_dump.txt`
    and `particles_textures_needed.txt`.
    - Bases are the link from refs to particle systems. Particle-only NIFs convert to marker refs with no mesh index.
    - BSValueNode add-ons spawn the ADDN record with DATA == Value at the node transform.
    - Not converted, counted in the report: spawn / collider / bomb modifiers, strips (drawn as plain particles),
      modifier-active controllers, and emitter speed / radius / life / gravity controllers (rest values).
  - Runtime: `engine/fx/particles.h`, module `osk_fx` (deps osk_core, osk_asset, osk_world), linked by osk / osk-sim and the
    app tests.
    - API: `osk_particles_init(cfg, payload, size)` / `shutdown` / `set_enabled` / `set_config`,
      `osk_particles_cell_event(event, cell)` (forwarded from the app's world cell listener), and
      `osk_particles_frame(dt, view, draws)` (after grass, before submit). Also `osk_particles_stats`,
      `osk_particles_log_slots` and `osk_particles_validate`.
    - Fixed pools are allocated at init: 64 slots × 64 particles × (48 + 32 B) = 320 KB, plus 2048 candidates. There is
      no per-frame heap use.
    - Simulation runs on `osk_jobs_par_for` with 12 or more active emitters.
  - Draw contract: `common/draw.h` gains `OskParticleDraw { const void *inst; u32 count; }` and the `OskDrawItem` union
    member `particles` (the item stays 32 B). A particle item has:
    - mesh = an `OSK_SYNTH_PARTICLE` (= 4, `world/synth_mesh.h`) synthetic OSKM: one quad per OSPS material, key
      `osk_synth_key(OSK_ASSET_MESH, 'PSYS', material, generation)`, created with `osk_res_mesh_from_memory`, so its
      textures and palette resolve through residency;
    - a NULL world matrix (camera-relative);
    - the translucent pass, with a back-to-front key per (material, 1024-unit depth band).
    The instance array is valid until the frame is submitted.
  - Instance (32 B): `f32 pos[3], half` (world position, quad half size), `u8 col[4]` (rgba, unorm), `s16 rot[2]`
    (cos/sin, snorm) and `u16 uv[4]` (u0 v0 u1 v1, unorm).
  - Renderer (gfx/vita):
    - Layout `GFX_VL_PARTICLE` = 11 (`GFX_VL_COUNT` 12):
      - stream 0: S16 corners, stride 20;
      - stream 1: the instances, stride 32, `SCE_GXM_INDEX_SOURCE_INSTANCE_16BIT`.
    - `material_program` / `palette_program` pick `particle_v` with the material's effect fragment program
      (effect_f / effect_pal_f; blend from the material).
    - `abi_draw` copies the instances into the frame ring and issues one `sceGxmDrawInstanced` per item.
    - `OskGfxExtraStats` gains `particle_draws`, `particles_drawn` and `particle_ring_fail`.
  - Shader ABI: `OSK_F_CAM_RIGHT` = 35 and `OSK_F_CAM_UP` = 36 (uFrame rows: view matrix rows 0 / 1). `particle_v.cg`
    is new (44 USSE instructions): the corner is rotated by `iRot`, scaled by the half size and expanded along camera
    right / up, the UV is lerped inside `iUV` and then goes through the material UV transform, with effect_v-compatible
    outputs.
  - Quality keys (`quality.c`, profiles m1 / m2 / m3): `ptc_max` (2048 / 1536 / 1024), `ptc_emitters` (64 / 48 / 32),
    `ptc_radius` (4096 / 3584 / 3072), `ptc_px` (fill budget 120000 / 80000 / 50000 px) and `ptc_birth`
    (1 / 0.85 / 0.7).
  - Switch `particles.txt` in the data root (Vita default `ux0:data/opensk/`; HOST env `OSK_PARTICLES` wins):
    - `0` = off;
    - `1` = on (the default when `particles.osk` is mounted);
    - a number > 1 = the fill budget in pixels.
    HOST `OSK_PARTICLES_PAK=<dir>/particles.osk` mounts a pak (and the `particles_tex.osk` next to it) from another
    folder.
  - GPU matrix variant `particles_off` (positive = what the particle systems cost at the pose). Capture mode:
    `capture.txt` takes optional `cell=CELL` / `world=WRLD` tokens and travels there first.
  - Route CSV (additive): `particles_ms`, `ptc_emitters`, `ptc_visible`, `ptc_live`, `ptc_drawn`, `ptc_draws` and
    `ptc_est_px`, plus the Vita renderer counts `ptc_gfx_draws` (instanced draws submitted) and `ptc_ring_fail`.

- **Object LOD index ranges (T-LODRANGE, mesh contract v1.9, 2026-12-09).** Extends v1.5/v1.7 without changing
  `OskMeshHeader`, `OskSubmesh`, `OskMeshLodTable`, vertex/index layouts, material animation, or `OSK_MESH_VERSION`.
  - `OSK_MESH_F_LODCELLS` (0x0008) marks L4 `.bto` meshes. Header `reserved[0]` points to `OskMeshLodTable` as in
    v1.5; its `reserved[0]` points to an aligned `OskMeshCellRange[1 + level_count][submesh_count]` array. Each
    record is 17 absolute index offsets (68 B), monotone and multiples of 3. Endpoints match the existing base or
    simplified submesh range exactly; equal offsets describe empty cells. Cell `y*4+x` is row-major, SW first.
  - A base-only mesh has this table with `level_count=0` and `OSK_MESH_F_LODS` clear. Otherwise the v1.5 levels,
    error bounds and LOD selection are unchanged. Old readers ignore the flag and draw the complete index lists;
    old paks have no flag and new readers retain the fragment cut. `osk_mesh_cell_table` (new shared header
    `osk/mesh_cells.h`) validates every range/level against payload size, parent ranges and alignment. A bad or
    absent table falls back to the cut. Independent of `reserved[1]` material animation.
  - Converter: after simplification, assign each final **quantized** triangle to its world-xy centroid cell,
    using the `.bto` filename's block origin, clamped at footprint edges. Cache-optimize each cell independently.
    This preserves every oriented triangle and the existing simplification topology/material seams/error bounds.
    Straddling triangles follow their centroid; there is no clipping or duplication. `--no-lod-cell-ranges` writes
    legacy output for converter cost comparisons. New reports include cell mesh count and table bytes.
  - Resource metadata caches table validity (`osk_res_mesh_has_lod_cells`). World puts the covered-cell mask in
    `OskDrawItem.lod_cell_mask` (new u16, zero normally), keeping one compact command per submesh. Such commands
    use their normal pass/program and have no `bones`/`lod_cut`. Vita submit selects the per-mesh LOD first, then
    coalesces uncovered index runs and emits them with the normal program. At most 8 nonempty runs per submesh
    (16 cells), also merging across empty cells; no expanded world draw-list allocation. Instancing is disabled
    for these commands. Cached draw blocks are shared across their ranges. Table data is copied to the existing
    CPU submesh arena, freed with the mesh; index data remains in the original GPU payload.
  - `OskDrawItem` is now **40 B on Vita** (was 32). All producers explicitly clear the new mask. No GPU ABI or
    shader changes. Governor fixed-triangle accounting uses the selected level's uncovered triangles.
  - Switch `lod_cell_hide.txt` / `OSK_LOD_CELL_HIDE`: 0 legacy hide-whole, 1 ranges with old-pak cut fallback
    (default), 2 partial blocks drawn whole, **3 force the legacy cut on the same new pak**.
  - Object handoff: drawable+drawn coverage starts a **1.2 simulation-second** timer per cell; the object segment
    remains until it expires. Leaving the drawn/ready state resets it. Sticky drawable coverage is unchanged.
    Tree coverage and terrain replacement retain their earlier gates. `OskWorldConfig.lod_object_delay`, HOST
    `OSK_LOD_OBJECT_DELAY`, Vita `ux0:data/opensk/lod_object_delay.txt` (float seconds); 0 restores immediate
    handoff. App calls `osk_world_set_frame_dt(dt)` before update; standalone callers default to 1/30 s, zero dt
    pauses the clock. No wall-clock dependency, so fixed-dt routes remain deterministic across quality profiles.
  - `OskGfxExtraStats`, `GfxExtraStats`, HOST `MockSubmitStats`, route CSV: `lod_range_draws` (actual nonempty
    emitted index ranges), `lod_range_tris_skipped` (covered triangles of the selected mesh LOD omitted). Existing
    HOST `lod_cut_draws/lod_cut_tris` remain. Mock submit, item triangle queries and optional vcache analysis apply
    the same ranges; the latter restarts its cache per actual draw.
  - Data recipe: `scripts/build_lodranges.sh NEW_DIR` refuses an existing destination, rebuilds only
    `meshes_lodblk.osk` from the source data's LOD lists (retaining the mixed overlay's BTR entries/LODs), and
    symlinks unchanged paks. `OSK_DATA_IN` selects slice/full. Do not run `build_data.sh` into these symlink-backed
    directories. `scripts/check_lodranges.py PAK --against LEGACY_PAK` checks encoded ownership and exact triangle
    permutations without writing assets. See BENCHMARK_RESULTS T-LODRANGE for evidence and lead commands.

- **Original menus (T-MENUS, 2026-12-09; additive OSKU v1 use, no existing ABI change).**
  - `osk-hud bake-menus <Skyrim Data> <out menus.osk> [atlas.png]` uses the same SWF reader, vector rasterizer,
    font resolver and OSKU writer as the HUD. `osk-hud actions <Data> <movie>` inspects AS2 constants and function
    bodies offline; no ActionScript runs on Vita.
  - `menus.osk` has two images (RGBA art + A8 glyphs), uploaded once. `engine/ui/menu_art.h` exposes
    `osk_ui_set_art(bytes,size)` (caller owns bytes) and `osk_ui_build_art(list,context)` (1 = baked screen,
    0 = existing rect UI). Missing, invalid and unsupported screen art retains the previous presentation.
  - Title sprites: `title_logo`, `title_arrow`; `text_title_0..10` are the movie's MainList entries, with slot 5
    selected. Their original positions, scales, alignments and letter spacing are baked, including the InitExtensions
    MenuHolder BR lock and Logo BL lock / -80 stage-pixel y adjustment. Menu actions and input
    selection remain owned by ui.c. `hud_view` now consumes the existing OSKU kerning table and letter spacing.
  - Vita lookup: `<pak folder>/menus.osk` (the folder selected by data_root.txt), then
    `ux0:data/opensk/menus.osk`. Optional `ux0:data/opensk/menus_demo.txt` forces title for captures even if a
    shared autostart.txt exists. Only add that file for a test; remove it afterwards.
  - Personal-use generated data: `~/OpenSK-Vita-data-menus/`; captures: `~/OpenSK-Vita-shots/menus/`.
    Neither the baked assets nor captures belong in git.

- **T-MENUS system tab continuation (2026-12-09).** `bake-menus` also bakes quest_journal.gfx's settled
  QuestJournalFader (frame 19), SystemFader (frame 8), panel entries, divider, bottom bar, checkboxes and steppers.
  The original centred category list stays at selected Entry6; its neighbours scroll around it. Existing nine
  pause actions, quick/manual saves, overwrite confirmation, load validation and settings events are unchanged.
  Per-field font families match the movies (Everywhere / Medium / Bold). Save status uses ErrorText.
  `menus_demo.txt` accepts `system`, `save`, `load`, `settings`, or `tour` (cycles those four every eight wall seconds);
  other content shows title. It suppresses route, intro and capture input for an isolated art check. Only add it
  for a test, then remove it. New bake: `~/OpenSK-Vita-data-menus2/menus.osk` (2,642,560 bytes at this step).

- **T-MENUS tween + skills continuation (2026-12-09; additive UI enum/action and optional art).**
  - SELECT tap opens `OSK_UI_TWEEN` on release; D-pad up/left/right/down highlights Skills/Magic/Items/Map,
    CROSS opens it. CIRCLE/SELECT/START resumes. START in game still opens `OSK_UI_PAUSE` (the system tab).
    SELECT+L toggles free camera; SELECT hold (0.35 s) inventory, SELECT+SQUARE magic, SELECT+START HUD and
    L/R+START quick save/load remain. See CONTROLS.md. `ui/menu_input` arbitrates shortcuts on every frame,
    consumes menu-close releases, and suppresses the inventory hold after a combo. Held combo buttons cannot
    also block/descend/shout. No bindings depend on OSKU art being present.
  - Items uses the existing inventory state, with CIRCLE returning to the tween. Map uses the existing records-backed
    marker map, with CIRCLE returning to the tween. Magic emits `OSK_UI_ACT_MAGIC`; Vita glue opens the existing
    live-world magic menu (existing equip/cast/close behaviour). Skills is `OSK_UI_SKILLS`: 18 static level-15 entries
    and empty tracks. Combat/magic own partial private skill values, but no public complete player-skill/XP API
    exists; do not treat this list as live character statistics. No perk/constellation/XP backend was added.
  - Bake: tweenmenu.swf expanded pose frame 10 (frame 11 already closes), Selections frames 1..4 for the authored
    selection spikes/arrows, original label transforms/letter spacing and bottom-bar B lock. Original empty level
    meter art is reused in the static Skills list, inside the system frame. The tween's level/XP display is omitted
    until that data exists. No OSKU format change. `osk_hud_view_text_font` adds explicitly named positioned text.
  - `menus_demo.txt`: `tween`, `skills`, or `tween-tour` additionally supported (neutral tween / skills / Items highlight /
    existing map, eight wall seconds each). Final personal-use data: `~/OpenSK-Vita-data-menus3/menus.osk` (3,678,720 bytes).
    All menus_demo modes write run_done.txt after 32 s following initialization and honor autoexit.txt;
    vita_auto.sh accepts this self-ending trigger with --no-routes --no-matrix.

## Frame pacing and drawing thread (2026-12-10)
- **What is hidden (T-CORE3; `core3.txt` "0" = no test, "2" = on core 2, "7" = on cores 0 to 2; no file = automatic).** `osk_world_set_occ_async(cores)`
  runs the occ_neon test on a thread of its own (`world/occ_async.h`): on the 4th core when a plugin opens it (`osk_core3_probe()` starts a test thread
  there; without a plugin the kernel refuses), else in what the game leaves of the three ordinary ones. Each `osk_world_build_draws` copies its drawable
  refs and distant blocks, the thread tests them, and the next build skips what it found hidden: things, people, squares of grass
  (`osk_grass_set_occ_test`). The game thread never waits. An answer holds while the camera is within 12 units of where the test looked from (one
  predicted step ahead) and 3 builds, also while it turns; objects that reached past the screen edge count as hidden only while it does not turn.
  Needs `occmesh.osk` in the data root. Log: `T-CORE3`.
- **What hides** is a simple shape of each static mesh, a little inside it (`asset/mesh_occluder.h`), else the 435 of occmesh.osk.
  `osk_res_set_occluders(cores)` makes them on a thread below all others ("osk_shapes"): the IO thread only takes the triangles out
  (`osk_mesh_occluder_read`, 0.2 ms), `osk_res_update` hands the finished ones to their meshes. Until then a mesh hides nothing.
- **Render thread (T-RT, default on; `render_thread.txt` "0" = off).** `osk_gfx_rt_kick(view, list)` draws the list on core 1
  while the game builds the next frame. The list lives in frame memory (valid for one more `osk_frame_next`). Anything a draw
  item points to (`world`, `bones`, `lod_cut`, `particles`) must stay unchanged until the *next* kick: use `osk_frame_alloc`,
  or a pool with two halves, or call `osk_render_sync()` (core/frame.h) before rewriting it. Check: `gfx_par_prep.txt` 2 must log 0 mismatches.
- **`flips_missed`** (OskGfxExtraStats, route CSV): vblanks that showed an old frame. The measure for 60 fps.
- **`gov_auto.txt` "N LATE"** (default off): the governor's budget follows the display timing, up to N model ms (1 = 36);
  a frame arriving more than LATE ms after the vblank cuts detail. CSV: `flip_late_us`, `gov_budget_ms`.

## Projected snow (T-SNOW, 2026-12-10; additive)
- **Contract `shared/include/osk/snow.h`** (OSKN v1, optional `snow.osk`, one entry `env/snow.bin`): ramps (angle + material) and
  STATs sorted by form id. Built by `osk-snow --data <Skyrim/Data> --out snow.osk`. Form ids only, so a pak rebuild does not stale it.
- **World:** `osk_world_snow_set / _count / _lookup / _ramps` (world_snow.c). `OskDrawItem` gains `u8 snow` in padding (0 = none,
  else ramp index + 1); every producer must zero it.
- **Renderer:** `osk_gfx_set_snow(ramps, count)` (NULL = off; the Vita main calls it after `osk_app_init`). A draw with `snow` uses its
  program's twin (`gfx_program_snow`): row 8 of `uDraw` is then `OSK_D_SNOW`, not the eye, so snow twins have no specular. The
  point-light twins read `uSnow` instead. A program without a twin (glow, blended, effect, foliage) draws without snow.
- **Switches:** `snow.txt` "0" = off (pak folder, then ux0:data/opensk); HOST `OSK_SNOW`, `OSK_SNOW_PAK`; osk-view `--no-snow`; matrix `snow_off`.
- Tests: `test_world_snow`.

## Distant snow and light (T-LODSNOW, T-LODLIGHT, 2026-12-10; additive)
- **Contract `shared/include/osk/lodsnow.h`** (OSLS v1, optional `lodsnow.osk`, one entry `env/lodsnow.bin`): per .bto mesh the runs of
  vertices which belong to the game's snow shapes. Built by `osk-lodsnow --list <mesh paths> --pak meshes.osk --pak meshes_lodblk.osk
  --out lodsnow.osk`. It names payloads: rebuild it when the mesh paks are reconverted (a stale entry is ignored, logged once).
- **Residency:** `osk_res_load_lodsnow(mode)` after `osk_res_init`; `lod_snow_patch` edits a listed mesh's payload on arrival (material
  flags, `specular` = snow colour, vertex colour alpha = snow mark). Runtime-only flag `OSK_MAT_LOD_SNOW`. Stats
  `OskResStats.lod_snow_meshes / lodsnow_vertices / lod_snow_stale`.
- **Renderer:** class LOD + `OSK_MAT_LOD_SNOW` -> `lodsnowpx_v/f` (normal map kept) or `lodsnow_v` + `lit_f`; inst and cut twins.
- **Light:** `OskFrameView.tree_lod_light` (env.c) -> `uFrame[GRADE + 2].rgb`; `.w` = terrain LOD albedo scale; `uFrame[CAM_POS].w` =
  terrain LOD ambient slope.
- **Switches:** `lod_snow.txt` 0 off, 1 right normals only, 2 + snow per vertex, 3 (default) snow per pixel (pak folder, then
  ux0:data/opensk; HOST `OSK_LOD_SNOW`, `OSK_LOD_SNOW_PAK`). `lod_light.txt` 0 off, 1 terrain, 2 trees, 3 (default) both.
- Tests: `test_asset_lodsnow`.

## Reduced-detail levels of skinned meshes (T-ACTORLOD, 2026-12-10; additive, default off)
- **Contract `shared/include/osk/actorlod.h`** (OSAL v1, asset type 18, optional pak `actorlod.osk`): one entry per skinned mesh, key
  `osk_actorlod_key(mesh key)`. An entry = `OskActorLodHeader` (48 B), `OskMeshLodTable`, `ranges[level][submesh]`, u16 indices into
  the mesh's own vertices. Range `index_first` bit 31 (`OSK_ACTORLOD_BASE`) = in the mesh's own index array. An empty range draws
  nothing (mouth interior, or a piece drawn by an earlier submesh with the same material and palette), so all submeshes of a mesh
  must be drawn at the same level. Staleness is judged by mesh size + content fingerprint: a pak relayout does not stale it.
- **Builder:** `osk-actorlod --out actorlod.osk [--error L1,L2] [--report csv] pak...` (skinned-mesh paks in mount order: actors,
  actors_npc, actors_npc_fix, actors_chars4, player_skin; ~3 s). Rebuild it after any of them changes; stale entries are ignored.
- **Residency:** `osk_res_set_actor_lod_pak(pak)` (NULL = off). A mesh with an entry gets a larger allocation and a second async read
  behind the first; `osk_actorlod_attach` checks it, rebases its ranges and sets the runtime-only header flag
  `OSK_MESH_F_ACTORLOD` (reserved[1] = table offset; `osk_synth_kind` ignores it). Any failure = full detail. Stats
  `OskResStats.actor_lod_meshes / _bytes / _rejected`. The bytes count against the mesh budget.
- **Renderer:** `osk_meshlod_table` returns the attached table for a skinned mesh; `osk_gfx_set_actor_lod(px)` sets the threshold (0 =
  off). Selection = `osk_meshlod_select` without history (actor matrices are new every frame), in the parallel prep; the governor's
  LOD multiplier does not apply. A draw at level >= 1 takes the GPU-skinned program even with cpu_skin on.
- **Switches:** `actor_lod.txt` (pak folder, then ux0:data/opensk) = threshold in px, 0 / no file = off: nothing is mounted and no
  allocation grows. HOST `OSK_ACTOR_LOD`, `OSK_ACTOR_LOD_PAK`. gpu_matrix `actor_lod_off`, `actor_lod_3`.
- Tests: `test_asset_actorlod`.

## Billboard nodes, gameplay effects, dragon perches (issue #4, 2026-12-17; additive)
- **Contract `shared/include/osk/mesh.h` [v1.10]:** header flag `OSK_MESH_F_BILLBOARDS` (0x0010). The payload ends with an
  `OskMeshBillboardFooter` (16 B, magic 'OSKN', offset, count) that points at `OskMeshBillboard[count]` (40 B each: submesh, mode
  FACE / UP, the NIF mode, pivot, facing axis, up axis, all in mesh space). `osk_mesh_billboards()` validates and returns the table.
  Every listed submesh also has `OSK_SUBMESH_BILLBOARD`. The version is unchanged: old readers ignore the flag and the bytes.
- **Builder:** osk-mesh keeps NiBillboardNode shapes in batches of their own, one per node (`MeshStats.billboard_submeshes`). The
  facing axis is the node's thinnest axis over its vertices (signed by the normals), up is node Z (Y if Z faces), the pivot is
  the node's translation. NIF modes 1 / 5 / 9 (rotate about up) become UP, every other mode becomes FACE. Rebuild meshes.osk,
  and with it atsolid.osk (convert_all.py keeps that order).
- **Runtime:** `osk_res_mesh_billboards(mesh, &n)`, `OskResSubmeshInfo.billboard` (1 + table index). world.c turns such a
  submesh about its pivot each frame (`world/billboard.h osk_billboard_world`), with the matrix in frame memory. Stat
  `OskWorldStats.billboards`. Effect: Helgen's fires (FXfireWithEmbers01: flame cards with palette and UV scroll), campfires
  and braziers face the camera as in the game, where they used to be flat or seen edge-on.
- **Gameplay effects, `engine/fx/particles.h`:** `osk_particles_fx_start(mesh_key, world, duration)` returns an `OskFxId`, used
  by `fx_move`, `fx_stop`, `fx_alive`; `fx_has(mesh_key)` reports whether a model has particles. These are dynamic candidates (cell
  id 0xFFFFFFFE) that start at once: one-shot bursts play, there is no prewarm, and they take the least seen ambient slots if all
  are in use. Births stop after `duration` (or at `fx_stop`), and the candidate goes away once its last particle is dead. Their
  batches come after the ambient ones and are never thinned. Their own fill share is `FX_BUDGET` (200k px), past which they
  shrink; their sprites keep the plain 96 px cap (a first-person hand is 40 units from the eye).
  - Models (`osk-particles --mesh`, the `fx` list next to osk-particles in convert_all.py): magdragonfire01 / magdragonfrost01 (breath, local +Y),
    fxdragonfireimpact, fxfire01new (FireDragonHazard, 7 s), bloodsprayimpact01 / bloodsprayalduinimpact /
    bloodspraylargeimpact01 (hits, +Z = surface normal), bloodspraydecap01 (beheading).
  - App (`app.c`, `fxe_*`): dragon BREATH_TICK (now every 0.05 s, damage still 4 / s) moves one breath effect along the mouth.
    Where the flame meets the ground (ray), an impact plays every 0.2 s and a burning patch every 0.6 s (at most 6, 150 units
    apart). Frost dragons (NPC_ SPLO `AbDragonFrost` 0xF77F9, `osk_quest_npc_has_spell`) use frost and leave no fire. Blood
    plays on melee hits (struck capsule, facing the striker), arrow hits (entry point), the player in third person, and the
    beheading (actor event "BloodDecap" at the neck, once per ref). The blood is chosen by race: Alduin, dragons, skeletons none,
    red. Without the models it falls back to `osk_magic_fx_dragon_breath`.
  - Dev check: `ux0:data/opensk/fxtest.txt` "MODEL DIST PERIOD DURATION MODE" plays a model in front of the camera (use with
    capture.txt).
- **Dragon perches (quest_ai.c / actor.c):** `OSK_QAI_PERCH_ROCK` (DragonPerchRockL02 0xAA934, 159 refs, e.g. Helgen's walls) and
  `OSK_QAI_PERCH_WORDWALL` (DragonPerchWordwall 0x1CC4A, 47 refs) join TOP and HOLE. They used to count as plain goals, so the
  dragon flew into the ground at the marker and never landed. Each kind has five clips (`OSK_DRAGON_CLIP_ROCK_*` / `_WALL_*`
  in anim_sets.h: idle, land, leave, inhale, flame). A shout on the perch plays inhale, then flame (breath ticks). Free flight
  keeps `DRAGON_CLEAR` (900) above the ground (`wf.ground`) under itself and one second ahead, and a ground goal is reached
  from above it. The landing curve's dip stays 250 over the ground.
- **The game's effect models with their mesh parts, `engine/app/fx_art.h` (app-local):** `osk_art_start(model, world, life,
  time)` / `move` / `stop` / `alive` / `has` drive one instance = the model's particles (`osk_particles_fx_*`) + its mesh parts
  (glow cones, fireball cores, hand glows) from `magicfx.osk`, drawn by `osk_art_draw` with the material animation on the
  instance's own clock (`OskArtTime` hold / release / linger). Vita renderer: `osk_gfx_mesh_anim_time(mesh, seconds)`
  (gfx.h; < 0 = back to the global clock) gives one GPU mesh's T-FXANIM slots their own time. The dragon breath uses it: the
  cone MAGdragonFireGlowLong fades in over 1 s, holds while the dragon breathes, fades out (2.0 → 2.333 s of its 2.333 s
  clamp animation).
- **Spell art (app_magic.c, engine/magic):** `OskMagicSpell.art_hand / art_proj / art_impact / art_expl` (osk_path_key of the
  first applied effect's casting art ARTO, projectile PROJ, impact set IPDS, explosion EXPL) and `art` (`OSK_MAGIC_ART_ON` when
  the app can draw them). The app shows the casting art in a readied or casting hand, the projectile model along a
  concentration stream (Flames, Frostbite; beams keep magic_fx's bolt) and on missiles in flight, the impact where a stream
  lands (every 0.15 s) and the explosion or impact where a missile strikes (`OskMagicProjectile.struck`, was `pad`). For such
  spells magic_fx's stand-in glow and flashes are off.
- **Contract `shared/include/osk/records_magic.h`:** new optional table `'IPDS'` `OskRecIpds` (16 B: model_key, model, materials
  = the IPCT model most of the set's materials get). records.osk from osk-records of 2026-12-17 has it (220 sets).
- **Converter:** `osk-particles --magic-art LIST` adds every MGEF's art models (ARTO casting / hit / enchant, PROJ, EXPL, the IPDS
  model) to the particle table (event-filtered world models are judged again) and writes them to LIST. convert_all.py
  (effects stage) builds `magicfx.osk` (osk-mesh over that list + the fx list) and `magicfx_tex.osk` (only textures that
  textures.osk and particles_tex.osk lack); the app mounts both after particles_tex.osk (ATSOLID_LATE order kept).
  Vanilla: 220 models, 446 particle sets (889 KB), magicfx.osk 3.0 MB, magicfx_tex.osk 4.2 MB.

### Issue #4, second pass (2026-12-17): wounded NPCs, the player's shout words, weapon blood, a script defect
- **Contract `shared/include/osk/mesh.h`:** `OSK_SUBMESH_WEAPON_BLOOD` (1 << 4). The shape's shader has SLSF2 Weapon_Blood
  (bit 17; vanilla: only `meshes/animobjects/animobjectexecutioneraxeroot.nif`, BloodFx), or osk-mesh made it for a model
  under `meshes/weapons/` without one (not bows, arrows, bolts, quivers, staves): a shell over the blade / head (triangles on
  the far 55% of +Y facing the flat sides, |n.z| > 0.35, pushed 0.05 out) with BloodFx's material (effect,
  `textures/blood/bloodedge01.dds`, the texture Skyrim's engine puts on a weapon that struck flesh). It is appended after
  the model's own submeshes, so their indices (OskRecInvm.hide scabbard masks) do not move. Engines without weapon blood
  must skip it: an older engine draws it always (a weapon that is always bloody). Vanilla actors_static.osk: 61 shells +
  BloodFx, +679 KB (3.43 -> 4.11 MB), actors_static_tex.osk +131 KB (bloodedge01).
- **Resource (`engine/asset/resource.h`):** `osk_res_mesh_draw_info` no longer lists the weapon-blood submeshes;
  `osk_res_mesh_blood_subs(h, &subs)` returns them (count, 0 = none) for the same gpu handle.
- **Draw contract (`engine/common/draw.h`):** `OskDrawItem.tint[3]`, when non-zero, also scales the material alpha
  (EMIT.a) by tint[3] / 255. External emittance writes 255 (unchanged); weapon blood writes its fade.
- **Actors (`engine/actor/actor.h`):** `osk_actors_weapon_blood(ref)` (its weapon struck flesh) and
  `osk_actors_weapon_blood_near(pos, radius, except)` (a beheading: the nearest armed actor). Player:
  `osk_body_weapon_blood()` (player_body.h; a weapon change cleans it). Fade: game/scabbard.h `osk_weapon_blood_alpha`
  (GMST fWeaponBloodLifetime 10 s full, then fWeaponBloodFadeDuration 60 s fading; [ASSUMED] reading). The app calls them
  on melee hits that bleed (`fxe_blood_model` not NULL; not arrows; the player's WEAP animation types 1-6) and on
  "BloodDecap". Cost: one compare per actor per frame while clean; one extra draw per bloody weapon (its shell, 30-700
  triangles, translucent).
- **Helgen's headsman:** his ATTA (osk-records, package_records.cpp) is now the ANIO model
  `meshes/animobjects/animobjectexecutioneraxeroot.nif` (the same axe vertex for vertex + BloodFx) in place of
  `meshes/weapons/executioner/executioneraxe.nif`. Needs records.osk/actor_records.osk + actors_static(.tex).osk rebuilt.
- **Bleedout (`engine/actor/actor.h`):** `osk_actors_set_bleedout(ref, on)`: the skeleton's bleedout clips (humans:
  bleedout_idle, bleedout_transout; draugr: bleedout_enter / _idle / _exit; giant, troll, spriggan, werewolf, sabrecat when
  anims.osk has them) over everything else; read on first use, dropped at a location change. The app puts an actor in it
  when the quest system does (`app_bleedout`) and checks every 15 frames, only while someone bleeds. A finished
  sit / sleep / eat / idle-marker package on a floor marker keeps its furniture idle (Helgen's wounded).
- **Records (`shared/include/osk/records.h`):** `OskRecRace.voice[2]` (VTCK male / female), present when the RACE table's
  row_size >= 168 (was 160). `osk_quest_voice_type(PLAYER)` answers from the player's race and sex.
- **Dialogue / magic:** `osk_dialogue_shout_say(speaker, shout, topic)` says a VoicePowers line (VPSS / VPSL / VPES /
  VPEL); the app says the first word when the hold reaches `OSK_MAGIC_SHOUT_WORD2_S` and the shout's words when it fires.
  osk-audio takes the VoicePowers lines of every playable race's voice type (voices.osk +870 lines, +22 MB).
- **Script VM (`engine/script/script_vm.h`):** `OskScriptStats.script_defects`: a call or property access on None through
  a local the function never assigns is the original script's own defect (e.g. PF_dunCGAlduinCShoutStrafe01P
  Fragment_2's `myQuest`); it is logged once as info and counted here, not in `errors`.

### Deaths like Skyrim's (2026-12-17): ragdoll contact and momentum, the Helgen beheading
- **Ragdoll (`engine/actor/ragdoll.h`):**
  - Start: `osk_ragdoll_start(r, def, count, skel, model, world, const OskRagdollMotion *mo)`. It replaces the old
    vel / fall arguments.
  - `OskRagdollMotion`:
    - `prev` + `prev_world` + `dt`: the bodies' bones a moment before (body order), so each body starts with its own
      speed and spin.
    - `vel`: used when there is no history.
    - `blow_at` / `blow`: an impulse (kg units/s) at a world point; it goes to the nearest body.
  - `osk_ragdoll_blow(r, at, J)` strikes a body already limp. `osk_ragdoll_speed(r, &v, &w)` returns the fastest body.
  - World contact:
    - Each frame, up to `OSK_RAG_CONTACTS` (4) planes per capsule against `osk_collision_gather` triangles
      (`OSK_RAG_TRIS` 96; when one gather of the whole body fills it, each capsule gathers its own).
    - Coulomb friction, mu 0.8.
    - Terrain is one-sided, and so is a static face whose winding points up (n.z > 0.7) when the capsule axis is no
      deeper than its radius + 10 under it.
  - Self-collision: up to `OSK_RAG_PAIRS` (128) capsule pairs, fixed at the start (not joined, not siblings, not
    already overlapping).
  - Done once the averaged speeds stay under 10 units/s and 0.8 rad/s for 0.4 s, after 8 s of slow creeping, or at
    20 s.
  - `OskRagdoll` is 20,048 B; `OskRagdollStats.us/steps/us_max` are the caller's timing.
- **Actors (`engine/actor/actor.h`):**
  - `osk_actors_blow(ref, at, J)`: a ragdoll takes it at once. A living actor keeps it for 0.6 s, for the ragdoll if
    the blow kills it.
  - `osk_actors_set_killer_fn(fn)`: for a quest kill with no blow, the blow comes from the killer's side (2200 from
    more than 400 units away, else 3000).
  - Helgen's block: the prisoner plays the whole of `aoexecutioneechop` (17.5 s): the chop at 11.84 s, the body drawn
    back off the block, the guard's kick and the fall beside it (16.5-17.25 s). He goes limp where the clip leaves him,
    with no push of our own (an added kick on top of the clip's threw him: removed 2026-12-17).
  - Bodies keep the last two poses of up to 32 ragdoll bones (`max_actors × 32 × 48 B`, allocated only with ragdoll
    data).
- **Beheading:**
  - When `beheaded` is first seen, the head's submeshes leave the body:
    - dismember parts 130/131/141-143/150, and plain parts skinned only to the head subtree;
    - drawn rigidly from the cut's pose (`world = P(t) · P0⁻¹ · W0`);
    - carried by a `osk_phys_add_sphere` ball (8.5 units, 4.5 kg, damping 0.6 / 5);
    - let go after 2.5 s, where it lies.
  - The neck draws `decapitatedneck(female)_1.nif` in place of part 230. The head shows
    `decapitatedheadgorehumanoid(male|female)_1.nif`.
  - Both are found in any mounted actor pak: actors_npc.osk once rebuilt, or the optional
    `actors_gore.osk` + `actors_gore_tex.osk`.
  - At most 2 heads at once (`SEVER_MAX`).
  - **Needs `osk_phys_step` in the frame**: without it the head hangs where it was cut. `-DOSK_DEATHS_TEST_STEP` steps
    it from actor.c, for tests only.
- **Quest (`engine/quest/quest.h`):**
  - `osk_quest_ref_killer(victim)`: the last 16 kills that had a killer.
- **Physics (`engine/game/physics.h`):** `osk_phys_set_damping(h, lin, ang)`.
- **oskc:**
  - actors_meshes_needed.txt (records stage) lists the four `decapitated*_1.nif`.
  - `OSK_NIFDUMP_PARTS=1 osk-nifdump` prints the dismember partitions.

## Physics: loose things move like Havok's (branch physics, 2026-12-17; additive)

- **Data:** `physics.osk` (convert_all stage `physics`, `osk-physics`). Format: `shared/include/osk/physics.h`, OSKY v2.
  - One body per mesh whose Havok collision is one dynamic body, and every mesh Skyrim's Havok calls dynamic (not only
    items). Its shape is a convex hull of at most 32 corners.
  - v2 adds `pieces`. A hollow shape (an open crate, a bucket, a bowl) is 2 to 8 convex pieces. Its planes come as N
    groups, each led by a marker plane `{0,0,0,count}`.
  - The engine reads only v2. A v1 file turns physics off; convert_all redoes the stage
    (`STAGE_FORMAT`: a stage mark records its format, and an older format runs again).
- **Solver (`engine/game/physics.h`, `physics.c`, built `-O3 -ffast-math`):**
  - Position-based, 1/120 s steps, gravity 686 units/s².
  - Contacts:
    - Contact planes are found once a frame, two frames ahead, from a per-body triangle cache: a swept box, the
      nearest 32 triangles.
    - Push-out and bounce act on the whole contact patch.
    - Coulomb friction comes from each corner's share of the normal impulse.
    - World material: friction 0.5 and restitution 0.4, mixed with the body's by geometric mean, like Havok.
    - Body against body: entry face, compound pieces.
  - Budget: contact finding stops after 600 µs a frame. A late body reuses last frame's planes, or holds if it is
    unsupported.
  - `osk_phys_list(out, max)` lists the awake bodies.
- **App (`engine/app/app_physics.h`):**
  - References with a physics def get a body when something comes near: the player, an NPC, a falling ragdoll, an
    arrow, a blast, or a moving body (a moving body wakes what lies in its way).
  - `app_phys_char(feet, r, h, vel)`: walkers. Ragdoll balls (`osk_actors_ragdoll_balls`) are fed as walkers too.
    At most 64 walkers (`CHARS_MAX`).
  - `app_phys_through(from, to, vel)`: an arrow in flight knocks the first loose thing whose 0.6 r sphere its segment
    crosses, with impulse `vel · min(1, 0.1 / mass)` (`OskArrowWorld.through`).
  - `app_phys_near()`: 0 when no body is awake or near, so the frame skips the walker list.
  - `physics.txt` / `OSK_PHYSICS` set to `0` turns physics off (for A/B runs).
- **Ragdolls (`engine/actor/ragdoll.c`):** ground friction `MU` is 0.632, Havok's mix of the body's 0.8 and the
  world's 0.5.
- **Draw distance:** `drawdist.txt` / `OSK_DRAWDIST` sets a multiplier: 1 is the old reach, up to 10, default 1
  (`engine/app/quality.h`). On the Vita, with the compacted far LOD blocks (convert_all's `lodblk` stage, format 2),
  the Helgen cart ride's first 450 frames average 16.69 ms (p95 18.5) at 1, 16.95 ms (p95 19.7) at 3, and about
  18.9 ms (p95 24, 55 frames over 25 ms) at 10, so the default stays 1 until the far drawing is cheaper.

### Dragon pose rate and tower shouts (issue #4, 2026-12-17; additive)
- **Animation rate (`osk_actors_update`, actor.c):** an actor of a set with `OSK_ASET_DRAGON` is posed every frame it is
  seen. The distance tiers (`lod_dist`, every 2 / 4 / 8 / 16 frames) still apply to everyone else. A dragon's `radius` is
  a human's (100 x scale), so the old large-body rule never applied to it: it was posed every 4-16 frames from 1000 units
  out, and its wings stepped across the sky as it flew over Helgen.
- **Tower and wall perch shouts (actor.c `perch_behave`):** a shout on a TOP perch plays `OSK_DRAGON_CLIP_TOWER_INHALE`
  (shout_towerinhale, 1.0 s) and then `OSK_DRAGON_CLIP_TOWER_FLAME` (shout_towerexhaleflame, 3.0 s), the
  ST_Perch_Tower_Shout states of dragonbehavior.hkx. The flame ticks from 0.333 s (Voice_SpellFire_Event) to 88 % of the
  clip. The roar `OSK_DRAGON_CLIP_PERCH_ROAR` is now only a fallback for when those two clips are missing; in the
  original game only MQ306's Dragon_PerchRoar idle asks for it. The clips come from the dragon's behaviour project, so
  anims.osk already has them.
- **Shout aim:**
  - `OskQuestAiDirective.act_at` (form id) / `act_pos[3]` is the first non-Self ref among a Shout leaf's inputs (the
    package's ShoutTarget, e.g. MQ101AlduinTowerAttackTargetREF 0xA700C, dunCGAlduinCShoutTarget01REF 0xD56A7), with its
    position. It is 0 when the only target is Self.
  - The spell still lands on the first target (the old rule, Self for the perch templates).
  - `OskActorDirective.act_aim` / `act_at[3]` pass it to the actor.
  - While a ground or perch breath has an aim ahead of the head (within about 100 degrees of the heading), the flame
    points from the mouth at it. Otherwise it keeps the old fixed pitch.

### Dragons a quest flies (issue #18, 2026-12-20; additive)
- **Who steers:** a dragon with a flight directive (`OskActorDirective.fly`) stays on the quest's path (actor.c `fly_to_goal` /
  `perch_behave`), in combat too. Only `fights` (new, both directive structs) hands it to the fight code (`dragon_behave`), once
  its target is inside the combat reach. `fights` is 0 while the package ignores combat, and always 0 for Alduin at Helgen
  (00032DB7): his combat style there neither lands nor perches. It never falls into the on-foot combat code.
- **Orbit:** a steady circle at the package's inner radius plus a quarter of the way to the outer one (1000 to 5000 units), up to
  2000 above its middle. **Hover:** finishes on arrival, or after 20 s when another procedure follows it.
- **Fly-past (dunCGAlduinShoutStrafeTemplate: Patrol, Simultaneous{Shout, Patrol}, Patrol):** he flies the middle Patrol and shouts
  on the way (`AiActor.with`), once he has turned to the target. Once past it the flame goes on ahead of him.
- **Simultaneous branches in general (any actor, quest_ai.c):** one leaf runs at a time, so the one that moves is picked:
  - {Guard, X}: X (Patrol, Travel, Orbit, Follow, Sleep ...). Guard alone never ends and has no way of its own.
  - {Guard, Sequence{Travel, Travel}} (TravelBackAndForthAndGuard, the road encounters): to and fro for as long as it runs.
  - {Shout, Orbit} (dragons, MQ206 / MQ306): the orbit, with a shout a round, 8 s apart at least.
  - {Shout, Sit} (dragons): down on the perch first, then the shout.
  - A Sequence that ends in {Find / Sandbox / Eat ..., Wait} still ends before that branch, so that scenes go on.
- **A package that is over, or gives no movement:** he goes on circling where he is. On the ground he stays.
- **`OSK_QAI_PERCH_GROUND` (5):** Travel to an XMarker / XMarkerHeading within 300 units of the ground, followed by a Shout, lands
  there and shouts standing (the ground landing, breath and take-off clips).
- **Distance:** dragons are spawned within 20,000 units and kept while far (others: 7500 / 8500).
- **Tools:** `OSK_DRAGON_TRACE=1` + `scripts/dragon_trace.py LOG`; `osk_app_watch(ref, seconds)`. Test: tests/quest_test.cpp
  `test_issue18_dragon_flight`.

### Helgen: props, the bear, the hallway, the bridge, black spots (issue #16, 2026-12-20; additive)
- **AnimObjects (`osk/packages.h` 'AOBJ', `engine/actor/anim_props.h`):**
  - Key: the low half of a clip's path key. Row: OskRecList of `OskClipProp` (mesh, bone, from, until).
  - osk-records reads them out of the behaviour graphs (tools/oskc/anim_props.cpp): the AnimObjLoad / AnimObjDraw events of
    states, the AnimObjDraw / AnimObjectUnequip triggers of clips. The bone is the prop NIF's "Prn".
  - The actor acquires the meshes when a clip that has some begins (resource cache, never waited for) and draws them, with
    their shadows, like attachments. `OskActorInfo.props`: how many are in hand.
  - `OskActorDirective.afoot`: a directive's clip is played standing on its mark, not in a vehicle.
- **Sneaking:** `OskQuestAiDirective.sneaks` (the package's "Always Sneak", PKDT 0x20000, or Actor.StartSneaking) ->
  `OskActorState.sneaking`. Humans go crouched with the sneak clips at their own pace; a fight stands them up.
- **Scenes:** an actor in two running scenes belongs to the one that began last (`SceneRun.order`, in what was padding, so
  saves stay valid). A skipped phase ends the actions due to end in it.
- **Scripts (`osk/script.h`):** an `OskScrBindAttach` with alias `OSK_SCR_ATTACH_REMOVED` names a script of its base's that
  the reference takes away (VMAD status 2 bit).
- **Doors (`osk/records_door.h`):**
  - `OSK_DOORF_REVERSED`: the model rests lowered / open; t = 1 is raised / shut. Collision goes with each part.
  - `OSK_DOORF_PIECES` + 'DPCE': a set piece (`engine/world/pieces.h`), drawn as it was before, piece by piece while it falls,
    and as it is after. "PlayAnim02" brings it down, "PlayAnim01" puts it back. Its end collision comes in at `col_t`.
- **Heads (`osk/actors.h`):** NPCA `flags` bits 8..15 say where the head's meshes begin (`osk_look_head_first`; 0 in older
  tables: nothing is hidden). `osk_head_part_hidden(partition, covered)`: hair, long hair and ears under what covers their
  slots; a helmet on slot 30 leaves the neck only.
- **Player's skin (`chargen.c`):** the race's body texture goes on SKIN materials only, never on the underwear.

### Who attacks the player (issue #22, 2026-12-20; additive)
- **The record that counts:** ask about an actor's template-controlled data (`OSK_TPL_*`) only through `osk_q_actor_npc_part_as` /
  `osk_q_actor_npc_part`. Most enemies are placed as an NPC_ whose template is a levelled list (LvlBanditMissile ->
  LCharBanditMissile): its own AI data and factions are filler (Unaggressive, no faction). Order: the placed record, the NPC_ the
  game picked, its traits NPC_, an entry of the list (`OskQuestTables.lvln`, records.osk 'LVLN', 45 KB).
- **`OskQuestWorldFns.actor_base`** (new, optional): the base form of a placed actor. Most are in no quest table.
- **Rule:** Aggressive attacks enemies, Very Aggressive also neutrals, both on sight. With the aggro radius flag
  (`OskRecNpc.ai[6]` bit 0) a neutral is attacked when near, at any aggression, unless the actor is Cowardly or Cautious.
- **`osk_quest_actor_aggro_range(qs, actor, npc, sight)`**: from how far off, 0 = it does not. Uses `OskRecNpc.aggro_radius` (was
  `pad0`; records format 7). With older paks it is 0 and `sight` is used, so the fix needs no new conversion.
- **Test on the whole game:** `hostiles IN OUT` in an OSK_SIM_SCRIPT file (osk-sim) asks for every actor of a CSV.

### What an actor fights with (2026-12-20; records v8, actors v5, anims v3)
- **'ATTA' (records.osk), one weapon per look:** the converter rolls the inventory once by `loot.c`'s rules (levelled lists with
  level, chance none and use-all; nested lists; the outfit) and takes the best damage. A bow wins when the combat style prefers
  ranged, or on a tie when the class is an archer. Each part comes from the NPC_ it is taken from (`LookParts`: inventory, AI, stats).
- **`actors_static_needed.txt`** holds every weapon an inventory could give, not only the rolled ones: the player's weapon shows
  only if its mesh is in a pak.
- **`OskRecNpcLook.inventory_npc`** (row 64 -> 72 B): the NPC_ whose inventory this look carries. Check the row size
  (`OSK_REC_NPC_LOOK_COLORS_SIZE`, `OSK_REC_NPC_LOOK_SIZE`): older paks have the short row.
- **Bodies:** `osk_actors_npc_carries(npc, &inventory, &weapon, &shield)`, given to the inventory with `osk_items_set_npc_carries_fn`. The body
  has the inventory of the NPC_ the game picked, and always the weapon and shield it fought with.
- **Arm clips (`osk/anim_sets.h`):** `kOskArmSets` lists, per skeleton, the idle, walk, run, two attack and equip clips for one-handed,
  two-handed and bow. Without the idle that kind of weapon stays sheathed. `osk_arm_set(skeleton)` is NULL for a skeleton that holds
  no weapon. A new armed creature is a row there plus a conversion.

### Level and stats of an actor (2026-12-20; records v9, actors v6, anims v4)
- **`osk_quest_actor_stats(qs, actor, npc, &out)`** (`engine/quest/quest_level.c`) is the one source of an actor's level, health, magicka,
  stamina and skills: for combat (`cb_register`), script actor values, `GetLevel` and conditions. Ask it when the actor is met: from
  then on its encounter zone keeps the level (`KV_ZONELVL`, saved) until it resets (`iHoursToRespawnCell`; never with flag 1).
- **Level for a levelled list:** the player's, clamped to the zone's min and max, times `fLeveledActorMult*` of the reference's modifier
  (XLCM; `PlaceActorAtMe` gives one too), at least 1. Data: records.osk 'ALVL' (`OskRecActorLevel`, key = ACHR; only where there is
  a zone or a modifier). Without it: the player's level.
- **Which entry:** one per reference, the same every time (see below). With paks before records v10: of those whose skeleton is that of
  the look, which the converter picked at level 1.
- **Health** = race start + ACBS offset + (auto calc) (level - 1) * (`fNPCHealthLevelBonus` + `iAVDhmsLevelUp` * the class's share).
  Never add the offset to `OskRecNpc.health`: that number has it already, and is stale where stats are not calculated.
- **'ATTA' entries:** the weapon first. Then may follow a shield (bone SHIELD, ARMO form; one-handed weapons only, and only when the
  outfit has none) and the ammunition (AMMO form, no mesh, no bone). Read them by what the form is, not by position.
  This shield is seen, and blocks in `iLeftHandType`, only in a fight and for 4 s after it (Hadvar has none in the intro).
- **The shield of an outfit** (NPCA, slot 39) is not worn with a two-handed weapon or a bow: `osk_actors_armor` leaves it out too, and
  gives the rating of a worn one apart. A creature's slot 39 is a part of its body and always stays.
- **`OskArmSetDesc.built_in`:** the weapon is a part of the body (the dwarven sphere's crossbow): nothing is attached or looted. Such an
  actor strikes when its target is near: `osk_actors_by_hand`, decided by `cb_near` in app.c.
- **NPC arrows** are of the AMMO they carry, count its damage, and can be picked up where it is playable.

### Who somebody from a levelled list is (2026-12-20; records v10, actors v7)
- **`osk_quest_person(qs, actor, npc, met, &p)`** (`engine/quest/quest_level.c`) is the one answer to "who is this": the entry its
  levelled list gives at its level, and the NPC_ each part comes from (traits, stats, AI, inventory, name, spells). Name, face, clothes,
  weapon, shield, stats, side, voice and loot all follow from that one entry. Never ask the placed record for them.
- **It stays that one:** `met = 1` when it comes into the world keeps its level (`KV_XSTATE`, `OSK_QX_MET`, saved) until its cell resets
  (`iHoursToRespawnCell`), a dead body's for good. At most 1024 are remembered, the dead last to go.
- **`osk_quest_people_follow(qs, 1)`**: scripts, conditions, factions and stats ask that entry too. `app_people_init` turns it on when
  actor_records.osk has 'BODY'; with older paks everything is as before (one draw per placed record, at level 1).
- **'BODY' (`osk/actors.h`)**: rows of 'NPCA' for every traits NPC_ the lists may give: the race's skin whole and the head, no clothes
  (`covered`, `outfit` 0; `pad0` = the race whose armour it wears). The converter also takes every piece and weapon of their lists
  into the paks, so whatever is rolled has its mesh.
- **`osk_loot_dress` (`engine/inventory/dress.c`)** rolls clothes, weapon, shield and ammunition from the reference's own seed, as `loot.c`
  rolls the body, so one has on it what it wore. Two pieces for one slot: the first. The best weapon at hand, a bow for who prefers it.
- **`engine/app/people.c`** joins the two (`osk_actors_set_person_fn`, `osk_loot_set_person_fn`) and names them (`app_person_name`,
  `app_person_traits`, `app_person_records`). An actor's `npc_id` is then the entry: ask for a part, not for that record's own data.
- **Tests:** `osk-sim --people 1,5,12,35,50 FILE` writes who every placed actor is at those levels. `OSK_PEOPLE_LOG=1` logs each one met,
  `OSK_CONSOLE_RUN="player.setlevel 30;..."` runs console commands at the start (both also from env.txt on the Vita).

### Quest marker routes (issue #21, 2026-12-20; additive)
- **Contract:** a target in another space is marked at the first door of the shortest way on foot (`engine/quest/quest_route.c`,
  `osk_q_route`), never at the nearest door of its dungeon. `OskQuestTarget.door / pos / world / cell` are that door's, as before.
- **`OskQuestTarget.way[nway]`** (new): the places of the way that are in a worldspace, first to last (doors; the target itself has
  door 0). The world map marks the last one it covers (`ui_map_quest_at`), so the entrance shows while the player is indoors too.
- **Data:** quest_ai.osk 'DNAV', 'RGNR', 'RGNP' (shared/include/osk/records_ai.h), from the navmeshes by tools/oskc/door_regions.cpp.
  Triangles joined both ways are a region; a drop leads one way. Only spaces whose doors lie in several regions are listed (48 of 577).
- **What cannot be walked** is a detour, not left out, in this order: locked door (unless QSTA flag 1 "ignores locks"), door no
  navmesh leads up to, no way between two regions, disabled door. So a marker shows whenever doors lead there at all.
- **Cost:** a way is kept until its target or the player is in another space or region. When one of them moved 512 units, or a
  door's state changed, a HUD refresh looks again for one way. Host: 33 us on average, 290 us at worst.
- **Older quest_ai.osk:** works, with every space as one region (the shortest way over the doors, wrong at one-way exits).
- **Tests:** tests/quest_route_test.cpp (synthetic), `--real` on converted data (skipped without it).

### Commanded actors, see-through actors, the player's death (2026-12-20; additive)
- **Commander (`quest.h`, `KV_COMMANDER`, saved):** `osk_quest_set_commander(actor, commander)` says whom an actor obeys: who
  conjured, raised or commands it. Every hostility question (`osk_quest_actor_hostile_as`, `osk_quest_actors_hostile`,
  `osk_quest_actor_friend`, IsHostileToActor, IsCommandedActor) is asked of the one at the end of that chain, not of the actor's
  own record. Teammates count to the player's side until a script sets them on the player. NPCs' summons obey their caster.
- **The player's summons (app.c `s_summon`):** one at a time, more with perk entry Modify Commanded Actor Limit. They go when their
  time is up, they die, they are banished, or a newer one takes the place. An effect that names no actor conjures nobody.
- **Looks (`actor.h`):** `osk_actors_set_alpha` (Actor.SetAlpha, saved as `OSK_QX_ALPHA`), `osk_actors_set_glow` (the EFSH's colour),
  `osk_actors_set_presence` (fade in / out of the world), `osk_actors_opacity`. Drawn with the dither programs, whose new uniform
  `uVeil` (hue, weight) colours the body; no shadow. `osk_quest_actor_visual_abilities` starts the scripts of an actor's abilities that have a hit
  shader and returns the shader: ghosts, familiars, the heroes of Sovngarde.
- **Death (`player_combat.h`):** `osk_pcombat_kill` is the only way to die and runs whenever health is gone, whatever took it;
  `osk_pcombat_revive` is the only way back (a load, a new game). After the death camera `osk_app_death_over()` is 1 and the front
  end ticks `osk_save_reload_tick` (`save.h`): the newest save, an older one if it cannot be loaded, else the title screen. The dead
  cannot save and open only the system menu.
- **Removed:** `app_magic_summon_state` (a second clock for the same summon, used by nobody).
- **osk-sim script:** `cast SPELL`, `hurt N`, `console LINE`, `reload FILE`; `dump` shows commander, hostility, opacity and glow. With
  `--fast` set `OSK_VISUAL_TIMEOUT_S=0`, or the player stays held behind the loading screen.

## Regeneration, enemy bar, autosave rules (Task C1, 2026-12-21; behaviour from TESV.exe / Skyrim.esm)
- `OskActorValues` (engine/combat/combat.h): `rate[3]` = HealRate / MagickaRate / StaminaRate (% of the maximum a second),
  `rate_mult_add[3]` = the *RateMult AVs above 100 (0 = 100 %, -100 = none), `combat_health_regen_mult` (CombatHealthRegenMult,
  set through `osk_av_set_combat_health_regen`; `osk_av_init` gives 0, the player gets 0.7 from PCHealRateCombat), `essential`
  (fEssentialNonCombatHealRateBonus out of combat). `osk_av_regen_per_sec(v, av, in_combat, g)` is the one formula; in combat
  health x CombatHealthRegenMult, magicka x fCombatMagickaRegenRateMult, stamina x fCombatStaminaRegenRateMult.
  Delays: `osk_av_damage` (fDamaged*RegenDelay; health only when CombatHealthRegenMult is 0), `osk_av_spend` (an action that
  empties the bar waits overdraft / regen-per-second), `osk_av_drain_sprint` (fOutOfBreathStaminaRegenDelay); all raise-only,
  capped by f*RegenDelayMax.
- "In combat" is the state, not a time after a blow: the player while `hostiles_engaged > 0`, an NPC while OSK_CBT_F_IN_COMBAT
  or it has a `foe`.
- NPC rates: RACE DATA regen + their ability spells' ValueMod / PeakValueMod on AVs 27-29 / 134 / 155-157
  (`app_magic_npc_regen`, once per combatant, `regen_done`). Player: race base + `app_magic_player_regen_av` (abilities, potions,
  enchantments) + perk/blessing percentages (`cb_player_regen`, every 10 frames).
- Console: `getav/setav/modav` take healrate, magickarate, staminarate, healratemult, magickaratemult, staminaratemult,
  combathealthregenmult; `damageav` / `restoreav` change the current value only.
- Enemy health bar (app.c `enemy_bar_target`): none once the target is dead; kept while it is in combat with the player or loses
  health; otherwise hidden iEnemyHealthDisplayTime:Interface (2000 ms) after the last loss or when more than
  iEnemyHealthDisplayAngle:Interface (90 deg) off the player's heading.
- Magic menu categories: only ALL is passed with bDontHide; FAVORITES, schools, SHOUTS, POWERS, ACTIVE EFFECTS hide while empty.
- Autosave (engine/save/save.h): a load door requests OSK_AUTOSAVE_CELL and fast travel (map, Game.FastTravel) OSK_AUTOSAVE_TRAVEL
  when the arrival has loaded (`DR.save_on_arrival`); the menu save needs fAutosaveEveryXMins since the last save of any kind
  (`osk_save_autosave_note_saved` after every successful write), no combat and health above fPlayerHealthSaveOnPauseLimit
  (`osk_save_autosave_set_player`). `quest.h osk_quest_fast_travelling` is 1 inside Game.FastTravel's player_moved hook.
