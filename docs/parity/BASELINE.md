# Host Test Baseline & `test_actor_data` Memory Corruption Hunt

Date: 2026-12-20
Host preset: `ctest --preset host` (`RelWithDebInfo`, macOS arm64, `~/OpenSK-Vita-data` present).

## 1. Five-run `ctest --preset host` baseline (unmodified tree)

- **Total tests:** 114
- **Pass (5/5):** 114
- **Fail (0/5):** 0
- **Flaky (1–4/5):** 0
- **Wall time per full run:** 88.41 s, 85.81 s, 86.69 s, 86.98 s, 87.38 s

| # | Test | Status | Passes | Avg (s) | Max (s) |
|---:|---|---|---:|---:|---:|
| 1 | `oskview_shade_test` | pass | 5/5 | 0.003 | 0.003 |
| 2 | `test_contracts` | pass | 5/5 | 0.002 | 0.003 |
| 3 | `test_papyrus_quest_parity` | pass | 5/5 | 0.011 | 0.012 |
| 4 | `oskc_actor_test` | pass | 5/5 | 0.003 | 0.004 |
| 5 | `test_actor_data` | pass | 5/5 | 1.452 | 1.712 |
| 6 | `oskc_package_test` | pass | 5/5 | 0.007 | 0.008 |
| 7 | `test_actor_nav` | pass | 5/5 | 0.030 | 0.031 |
| 8 | `test_actor_ragdoll` | pass | 5/5 | 0.019 | 0.019 |
| 9 | `test_actor_sched` | pass | 5/5 | 0.002 | 0.003 |
| 10 | `test_actor_race_stats` | pass | 5/5 | 0.002 | 0.002 |
| 11 | `test_actor_props` | pass | 5/5 | 0.003 | 0.004 |
| 12 | `test_anim_hkx` | pass | 5/5 | 0.004 | 0.005 |
| 13 | `test_anim_runtime` | pass | 5/5 | 0.004 | 0.004 |
| 14 | `test_anim_chars4` | pass | 5/5 | 0.004 | 0.004 |
| 15 | `test_anim_runtime_scalar` | pass | 5/5 | 0.004 | 0.005 |
| 16 | `test_app_world` | pass | 5/5 | 0.262 | 0.277 |
| 17 | `stream_readiness_real` | pass | 5/5 | 32.970 | 33.595 |
| 18 | `sync_io_real` | pass | 5/5 | 43.229 | 43.614 |
| 19 | `test_app_quality` | pass | 5/5 | 0.003 | 0.005 |
| 20 | `test_asset_pak_stream` | pass | 5/5 | 0.064 | 0.067 |
| 21 | `test_asset_resource` | pass | 5/5 | 1.314 | 1.345 |
| 22 | `test_asset_lowk` | pass | 5/5 | 0.003 | 0.003 |
| 23 | `test_asset_atsolid` | pass | 5/5 | 0.004 | 0.004 |
| 24 | `test_asset_textail` | pass | 5/5 | 0.033 | 0.034 |
| 25 | `test_asset_pakorder` | pass | 5/5 | 0.072 | 0.083 |
| 26 | `test_asset_actorlod` | pass | 5/5 | 0.031 | 0.041 |
| 27 | `test_asset_lodsnow` | pass | 5/5 | 0.005 | 0.005 |
| 28 | `test_audio_runtime` | pass | 5/5 | 0.264 | 0.278 |
| 29 | `test_audio_convert` | pass | 5/5 | 0.015 | 0.023 |
| 30 | `test_batch` | pass | 5/5 | 0.007 | 0.011 |
| 31 | `test_combat` | pass | 5/5 | 0.029 | 0.034 |
| 32 | `test_hud` | pass | 5/5 | 0.002 | 0.003 |
| 33 | `test_game_player_combat` | pass | 5/5 | 0.004 | 0.008 |
| 34 | `test_hud_art` | pass | 5/5 | 0.003 | 0.004 |
| 35 | `test_core_alloc` | pass | 5/5 | 0.045 | 0.050 |
| 36 | `test_core_handle` | pass | 5/5 | 0.003 | 0.003 |
| 37 | `test_core_jobs` | pass | 5/5 | 0.051 | 0.054 |
| 38 | `test_core_profile` | pass | 5/5 | 0.004 | 0.004 |
| 39 | `test_core_math` | pass | 5/5 | 0.002 | 0.003 |
| 40 | `test_dialogue` | pass | 5/5 | 0.010 | 0.012 |
| 41 | `env_test` | pass | 5/5 | 0.011 | 0.012 |
| 42 | `test_fx_particles` | pass | 5/5 | 0.005 | 0.005 |
| 43 | `test_game_entity` | pass | 5/5 | 0.002 | 0.002 |
| 44 | `test_game_collision` | pass | 5/5 | 0.004 | 0.005 |
| 45 | `test_game_player` | pass | 5/5 | 0.010 | 0.011 |
| 46 | `test_game_camera` | pass | 5/5 | 0.002 | 0.003 |
| 47 | `test_game_stealth` | pass | 5/5 | 0.002 | 0.003 |
| 48 | `test_game_physics` | pass | 5/5 | 0.008 | 0.009 |
| 49 | `test_chargen` | pass | 5/5 | 0.003 | 0.004 |
| 50 | `test_game_skills` | pass | 5/5 | 0.002 | 0.003 |
| 51 | `test_game_world_systems` | pass | 5/5 | 0.003 | 0.003 |
| 52 | `test_chargen_skin` | pass | 5/5 | 0.002 | 0.003 |
| 53 | `test_gfx_alloc` | pass | 5/5 | 0.009 | 0.010 |
| 54 | `test_gfx_texlayout` | pass | 5/5 | 0.002 | 0.003 |
| 55 | `test_gfx_testpak` | pass | 5/5 | 0.015 | 0.016 |
| 56 | `test_gfx_matpool` | pass | 5/5 | 0.002 | 0.002 |
| 57 | `test_gfx_drawblock` | pass | 5/5 | 0.006 | 0.007 |
| 58 | `test_gfx_governor` | pass | 5/5 | 0.040 | 0.043 |
| 59 | `test_gfx_actorshade` | pass | 5/5 | 0.002 | 0.003 |
| 60 | `test_gfx_lodcut` | pass | 5/5 | 0.050 | 0.053 |
| 61 | `test_gfx_lodranges` | pass | 5/5 | 0.024 | 0.025 |
| 62 | `test_gfx_cpuskin` | pass | 5/5 | 0.037 | 0.038 |
| 63 | `test_gfx_lightset` | pass | 5/5 | 0.015 | 0.016 |
| 64 | `test_light_slots` | pass | 5/5 | 0.003 | 0.004 |
| 65 | `infra_bench_compare` | pass | 5/5 | 0.085 | 0.093 |
| 66 | `convert_language_test` | pass | 5/5 | 0.277 | 0.296 |
| 67 | `installer_copy_test` | pass | 5/5 | 0.321 | 0.380 |
| 68 | `test_inventory` | pass | 5/5 | 0.018 | 0.019 |
| 69 | `test_magic` | pass | 5/5 | 0.006 | 0.006 |
| 70 | `test_magic_hands` | pass | 5/5 | 0.138 | 0.144 |
| 71 | `test_oskc_matanim` | pass | 5/5 | 0.035 | 0.036 |
| 72 | `test_menus` | pass | 5/5 | 0.049 | 0.064 |
| 73 | `test_ui_model` | pass | 5/5 | 0.003 | 0.004 |
| 74 | `test_neon2_cpu` | pass | 5/5 | 0.077 | 0.079 |
| 75 | `test_occ_neon` | pass | 5/5 | 0.065 | 0.066 |
| 76 | `test_oskc_assets` | pass | 5/5 | 0.132 | 0.137 |
| 77 | `test_oskc_collision` | pass | 5/5 | 0.024 | 0.025 |
| 78 | `oskc_landscape_test` | pass | 5/5 | 0.004 | 0.005 |
| 79 | `oskc_parity_test` | pass | 5/5 | 0.005 | 0.005 |
| 80 | `oskc_records_test` | pass | 5/5 | 0.007 | 0.008 |
| 81 | `test_oskc_anim_props` | pass | 5/5 | 0.003 | 0.004 |
| 82 | `oskc_world_test` | pass | 5/5 | 0.004 | 0.005 |
| 83 | `test_platform` | pass | 5/5 | 0.009 | 0.009 |
| 84 | `test_quest` | pass | 5/5 | 0.021 | 0.021 |
| 85 | `test_quest_helgen` | pass | 5/5 | 0.007 | 0.008 |
| 86 | `test_save` | pass | 5/5 | 0.055 | 0.063 |
| 87 | `test_app_save` | pass | 5/5 | 0.124 | 0.128 |
| 88 | `save_roundtrip_real` | pass | 5/5 | 2.571 | 2.591 |
| 89 | `test_script_pex_vm` | pass | 5/5 | 0.018 | 0.021 |
| 90 | `test_skills_app` | pass | 5/5 | 0.007 | 0.009 |
| 91 | `test_sky` | pass | 5/5 | 0.003 | 0.003 |
| 92 | `test_soundscape` | pass | 5/5 | 0.019 | 0.020 |
| 93 | `test_soundscape_convert` | pass | 5/5 | 0.003 | 0.003 |
| 94 | `test_world_cull` | pass | 5/5 | 0.177 | 0.179 |
| 95 | `test_world_stream` | pass | 5/5 | 0.193 | 0.204 |
| 96 | `test_world_enable` | pass | 5/5 | 0.004 | 0.005 |
| 97 | `test_world_lod_select` | pass | 5/5 | 0.037 | 0.038 |
| 98 | `test_occlusion` | pass | 5/5 | 0.318 | 0.343 |
| 99 | `test_world_emit` | pass | 5/5 | 0.002 | 0.003 |
| 100 | `test_world_snow` | pass | 5/5 | 0.002 | 0.002 |
| 101 | `test_terrain_convert` | pass | 5/5 | 0.003 | 0.004 |
| 102 | `test_world_sunmap` | pass | 5/5 | 0.003 | 0.004 |
| 103 | `test_world_fx_particles` | pass | 5/5 | 0.006 | 0.011 |
| 104 | `test_world_treelod` | pass | 5/5 | 0.008 | 0.016 |
| 105 | `test_world_grass` | pass | 5/5 | 0.005 | 0.011 |
| 106 | `test_world_occ_async` | pass | 5/5 | 0.004 | 0.008 |
| 107 | `test_world_occ_neon_outcode` | pass | 5/5 | 0.004 | 0.010 |
| 108 | `test_oskc_ragdoll` | pass | 5/5 | 0.003 | 0.007 |
| 109 | `test_oskc_physics_vmad` | pass | 5/5 | 0.004 | 0.009 |
| 110 | `test_world_pieces` | pass | 5/5 | 0.003 | 0.007 |
| 111 | `test_rpg_data_parity` | pass | 5/5 | 1.792 | 1.961 |
| 112 | `test_magic_combat_parity` | pass | 5/5 | 0.006 | 0.006 |
| 113 | `test_audio_ui_save_parity` | pass | 5/5 | 0.100 | 0.101 |
| 114 | `test_ai_physics_stealth_crime_parity` | pass | 5/5 | 0.007 | 0.008 |

## 2. `test_actor_data` intermittent corruption hunt

### Dynamic stress runs on unmodified `test_actor_data`
*(Note: numbers below are from this session's fresh baseline runs on unmodified `main`; any pre-existing logs under `docs/parity/.run/` are from an earlier interrupted run outside this session and are not cited here.)*

- **ASan + UBSan** (`-fsanitize=address,undefined`, `detect_stack_use_after_return=1:strict_string_checks=1:check_initialization_order=1`): 30/30 runs passed (0 failures) on hot OS cache; with simulated IO latency (`debug_read_delay_us` = 500–5000 µs), unmodified `test_actor_data` aborts deterministically under ASan with heap-use-after-free in `read_at()`.
- **macOS Malloc debugging** (`MallocGuardEdges=1 MallocScribble=1 MallocPreScribble=1 MallocErrorAbort=1`): 30/30 runs passed (0 failures).
- **macOS `libgmalloc`** (`DYLD_INSERT_LIBRARIES=/usr/lib/libgmalloc.dylib MALLOC_PROTECT_BEFORE=1`): 3/3 runs passed (0 failures).
- **ThreadSanitizer** (`-fsanitize=thread`): 5/5 runs passed, 0 data-race warnings.
- **Timing sensitivity note:** Under heavy artificial IO latency (`5000 µs` per read), `test_actor_data` itself has frame-count-sensitive readiness checks (`actor_data_test.cpp:468, 498, 745`) that time out waiting for assets even after the UAF is fixed (zero ASan errors, only readiness timeout).

### Root cause found (code inspection + deterministic ASan reproducer)
All hot-cache dynamic runs completed small `pread()` calls before the test reached `osk_actors_shutdown()`. Code inspection of `engine/actor/actor.c` and `engine/actor/nav.c` uncovered **three async `osk_stream` lifetime defects** during shutdown (plus a missed `qidle` cancellation branch):

1. **Skin header & payload reads (`engine/actor/actor.c`, `SkinSlot` / `skin_issue_hdr` / `skin_hdr_done` / `skin_data_done`):**
   - `skin_issue_hdr` queued an async read into `&G.skins[i].hdr` without saving its `OskStreamId`.
   - `skin_hdr_done` allocated `s->raw = osk_heap_alloc(G.heap, s->skin_size, 16)` (inside `G.heap_mem`) and queued an async read (`skin_data_done`) targeting `s->raw`, again without saving its `OskStreamId`.
   - `osk_actors_shutdown()` only called `furn_cancel_pending(1)` (which also skipped `S->qidle` whenever `S->furn == NULL`), then immediately called `free(G.heap_mem)` (post-fix `actor.c:5168`, pre-fix `actor.c:5141`) and `memset(&G, 0, sizeof G)` (post-fix `actor.c:5170`).
   - In `tests/actor_data_test.cpp`, `riverwood_schedules()` (lines 502–504) and `a1_measure()` (lines 837–839) switch back to exterior `0x3C`, run only **2 frames** (spawning actors and queueing `skin_hdr`/`skin_data` reads), and immediately call `osk_actors_shutdown()` while `osk_stream` remains live across all 6 subtests.
   - Whenever the IO thread is delayed by even ~0.5 ms (cold cache, parallel ctest I/O contention), the IO thread executes `pread()` directly into freed `G.heap_mem` (3.2+ KB heap-use-after-free write) after `malloc` has recycled those pages for later allocations — producing intermittent crashes in unrelated places (plausible cause of the historic three-place crashes, though historic core dumps are not available to prove 100% identity).
2. **On-demand creature animation set reads (`engine/actor/actor.c`, `set_request` / `set_request_source` / `set_read_done`):**
   - `set_request` and `set_request_source` allocated `S->pend[k]` / `S->src_pend` and queued async reads passing `&G.set_reads[si][k]` without saving `OskStreamId`.
   - `osk_actors_shutdown()` neither cancelled/drained them nor freed pending buffers before `memset(&G, 0, sizeof G)`. Zeroing `G.set_reads` causes any completing `set_read_done` callback in the next `osk_actors_init()` to write into `G.sets[0]` (`rd->set == 0, rd->slot == 0`).
3. **Navmesh cell loads (`engine/actor/nav.c`, `osk_nav_shutdown` / `slot_free` / `slot_loaded`) — defensive hardening:**
   - `slot_loaded()` (`nav.c:184`) already checked `s->sid != id || s->key == 0` and freed stale `dst`, so this path is not independently established as the observed heap corruption; however, `osk_nav_shutdown()` previously ran `memset(&N, 0, sizeof N)` without draining in-flight `SLOT_LOADING` reads first, which is now drained cleanly before zeroing `N`.

### Deterministic reproduction & fix verification
- **Reproducer:** Pausing the stream thread (`osk_stream_pause(1)`) right before `osk_stream_pump()` runs `skin_hdr_done`, calling `osk_actors_shutdown()`, and resuming the stream thread reproduced the bug **100% deterministically on iteration 1** under ASan:
  `ERROR: AddressSanitizer: heap-use-after-free WRITE of size 3200 in pread -> read_at (file_host.c:103) -> io_thread (stream.c:313)` inside the 1 MiB `G.heap_mem` allocated in `osk_actors_init()` and freed in `osk_actors_shutdown()`.
- **Fix applied (authorized by Step 1):**
  - `engine/actor/actor.c`: Track `OskStreamId` on `SkinSlot.sid`, `AnimSet.pend_sid[]`, and `AnimSet.src_sid` (clearing `src_sid` in `set_request`); guard `skin_hdr_done`/`skin_data_done` with `if (s->sid != id) return;` and guard `skin_acquire` eviction with `!s->sid`; fix `furn_cancel_pending()` so `S->qidle` is cancelled even when `S->furn == NULL`; drain `furn_cancel_pending(1)`, `skin_cancel_pending()`, and `set_cancel_pending()` unconditionally while `osk_stream_initialized()` (logging if slow I/O exceeds 20,000 spins, never freeing live buffers early).
  - `engine/actor/nav.c`: Drain any in-flight `SLOT_LOADING` nav cell reads (`s->sid != 0`) unconditionally while `osk_stream_initialized()` in `osk_nav_shutdown()` before `memset(&N, 0, sizeof N)`.
  - Regression test added: `tests/actor_shutdown_test.cpp` (target `test_actor_shutdown` in `tests/actor.cmake`), using `debug_read_delay_us = 6000` and starting every path from an idle stream (`osk_stream_idle()`) with no unrelated `osk_res_update()` traffic to deterministically isolate and assert all 4 paths: (1) `SkinSlot` `SKIN_DATA` `REQ_QUEUED` cancel into `G.heap_mem` (waits for all `SKIN_HDR` reads to finish unpumped, pauses IO, pumps `skin_hdr_done` to queue only `SKIN_DATA` reads, asserts `cancelled_total >= cancel_before + q_before` and `queued == 0 && in_flight == 0`), (2) `SkinSlot` `SKIN_DATA` `REQ_READING` in-flight drain into `G.heap_mem` (waits for all `SKIN_HDR` reads to finish unpumped, pumps once with IO unpaused so ONLY `SKIN_DATA` reads enter the stream, waits for `in_flight > 0`, calls `osk_actors_shutdown()`, and asserts `osk_stream_idle()` immediately), (3) lazy creature `AnimSet` cancel/drain (`EncBearSnow`, `set_loads > 0` with active reads, asserting `osk_stream_idle()` immediately after `osk_actors_shutdown()`), and (4) `osk_nav_shutdown()` in-flight drain (`in_flight > 0` -> `osk_stream_idle()`). *(Note: the `furn_cancel_pending()` fix for `S->qidle` when `S->furn == NULL` is verified by code inspection and is not separately exercised by `test_actor_shutdown`.)*
- **Post-fix & mutant verification:** Hardened `test_actor_shutdown` passed under ASan+UBSan and host (0 failures); `test_actor_data` passed under ASan+UBSan and host (`101 checks, 0 failures`); full `ctest --preset host` passed **115/115 (100%)**. Mutant checks in a scratch ASan+UBSan copy confirmed that removing `if (G.skins[i].sid) busy = 1;` in `skin_cancel_pending()` fails Path 2 (ASan UAF / `osk_stream_idle()` failure) and removing `set_cancel_pending()` from `osk_actors_shutdown()` fails Path 3 (`osk_stream_idle()` failure).
