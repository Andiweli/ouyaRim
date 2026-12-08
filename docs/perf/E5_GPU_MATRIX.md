# E5: GPU attribution matrix, static audit, GPU memory budgets

The first engine run on hardware (BENCHMARK_RESULTS.md, 12:40, build 63efb34) was GPU-bound: sampled GPU frames took
35-44 ms against 8.5-19 ms of CPU, and microbenchmark costs explain only ~10 ms of that. T-E5 adds a self-running
experiment that splits the GPU time by feature at fixed views on the real Vita. It also adds a static audit of
texture, mesh and depth placement, and makes the residency budgets fit the renderer's GPU pools.

Every number in this file is labelled. **EMULATOR** numbers come from Vita3K. They check correctness only (what ran,
how many draws, memory placement) and are never Vita performance.

## Matrix mode

The mode is on when `ux0:data/opensk/gpu_matrix.txt` exists. Like `route.txt`, the file skips the title screen. The
sequence is:

1. Any `route.txt` routes run first, unchanged.
2. Each pose travels to its location first (T-P3): an interior pose (`cell=`) travels into its cell through the
   loading state, as a door would; an exterior pose after an interior (a route or the previous pose ended inside)
   travels back out to the world. The screen shows `travelling`; the log shows `travel to …` and `arrived after N
   frames`.
3. For each pose, the app teleports the player under the pose (interior poses: the player stands at z = 0 where the
   travel placed it), pins a free camera, the hour (12:00) and a clear
   weather (0x81A), and waits for streaming to settle. Settled means:
   - at least 150 frames have passed;
   - for 30 frames, nothing is in flight and no cell or detail work is queued;
   - for 90 frames, the draw count stays within 0.5% (or within 4 draws).

   A pose that never settles is measured after `settle_max_s` anyway, with a warning in the log. The settle line
   also logs residency per type (resident and budget, evictions) and runs the audit.
4. The simulation is frozen (dt 0: NPCs, clouds and water stop), so every variant renders the same frame content.
5. For each variant, the matching gfx debug flags are set. The app discards `warmup` frames and arms the
   partial-render depth probe, then collects `samples` GPU-timed frames and writes one CSV row plus one log line.
   - Timing is *clean*: vblank interval 0, and before each sample frame the display queue is drained
     (`sceGxmDisplayQueueFinish`) and the previous frame finished, so the GPU is idle at scene start.
   - `gpu_us` is EndScene → fragment done (E4's sampled timing). `scene_us` is BeginScene → done, which includes
     vertex work that GXM kicks during submission.
   - Only frames whose `debug_flags` equal the variant's flags are counted.
   - Each variant has a frame cap, so a variant cannot hang the run.
6. After all variants, the next pass starts (default 2 passes), then the next pose.
7. At the end the app restores flags, timing and vblank 2, writes `gpu_matrix_meta.json` and logs
   `gpu_matrix: done (N rows, T s)`. The game is then interactive.

The screen shows one line, `GPU MATRIX i/n pose pass p/P: variant (n/N)`. The HUD, prompts and subtitles are hidden
while the matrix runs.

### Config (`gpu_matrix.txt`, all keys optional; an empty file uses the defaults)

```
samples 16          # GPU-timed frames per variant (4..64)
warmup 6            # frames discarded after a variant switch
passes 2            # full variant cycles per pose
settle_max_s 60     # give up waiting for streaming after this many seconds
pose NAME X Y Z YAW PITCH HOUR [WEATHER_HEX] [cell=CELL_HEX]   # replaces the default poses (repeatable, up to 10);
                    # cell= makes it an interior pose: X Y Z is the cell-local eye
variants baseline clear_only flat_frag ...     # subset of the variants below (default: all)
```

Default poses (Tamriel; YAW = degrees clockwise from north):

| pose | eye | yaw / pitch | what it shows |
|---|---|---|---|
| `riverwood_bridge` | 21600 -45600 -3 (player on the ground) | 20 / 0 | the `riverwood_bridge_idle` route view: town, river, NPCs |
| `whiterun_vista` | 24500 -30500 1600 | -15 / -6 | the `whiterun_plains_vista` view: terrain LOD, object LOD, tree LOD |
| `meadow_grass` | 14336 -22528 -3280 | 0 / -8 | W2's grass capture spot: grass + tree LOD cards in view |
| `riverwood_overlook` | 17500 -53500 4600 | 30 / -15 | looking down on Riverwood from the mountain: everything at once |
| `riverwood_inn` (T-P3) | cell 0x133C6, -285 -168 118 (cell-local) | -60 / -5 | Sleeping Giant Inn, the `riverwood_interior` route's heaviest HARDWARE run 2 view (frame 53, 137k tris): 4 point lights, fire FX, actors. Last, so the run ends inside |

### Variants (all are gfx debug flags, `OSK_GFX_DBG_*` in gfx.h; no renderer fork)

A *skip* drops draws by program category. The category comes from the vertex shader name (`gfx_program.c`). UI,
debug text and the clear are never skipped. A *twin* swaps the program pair for a cheaper pair with the same vertex
layout and blend state, built through the shader patcher on first use. The remap is cached until the flags change.

| variant | flag(s) | what it isolates |
|---|---|---|
| `baseline` | — | the normal renderer, clean timing |
| `baseline_run1` | — | the normal renderer timed like hardware run 1: vblank 2, every 6th frame, display queue not drained. **baseline_run1 − baseline = how much of run 1's 35-44 ms was display/vsync waiting rather than GPU work** |
| `clear_only` | SKIP_ALL | scene + clear + overlay floor (no world, no sky) |
| `flat_frag` | FLAT_FRAG | every world fragment program → constant colour (`dbg_flat_f`, no texture, no inputs). **baseline − flat_frag = fragment shading cost**; flat_frag = vertex + raster + HSR + tiling floor |
| `half_res_viewport` | QUARTER_VIEWPORT | 480x272 viewport: same vertices, 1/4 of the pixels. T = V + F → T_q = V + F/4, so **pixel-proportional work ≈ (baseline − half_res) × 4/3** |
| `flat_half_res` | FLAT_FRAG + QUARTER_VIEWPORT | the vertex-bound floor (minus `clear_only` = vertex work) |
| `no_discard` | NO_DISCARD | alpha-test twins → opaque (`lit_at_f`→`lit_f`, `effect_at_f`→`effect_f`): **cost of `discard` itself** (microbenchmark: ~446 vs ~30 us per full-screen layer) |
| `unlit_frag` | UNLIT_FRAG | lit/terrain/LOD/grass/tree LOD fragment programs → one diffuse sample (`dbg_unlit_f`, or `dbg_unlit_at_f` if the program still discards): **ALU cost of lighting, fog, point lights, grade** |
| `no_normalmap` | NO_NORMALMAP | normal-mapped pairs → per-vertex lit pairs (`litnm*`→`lit*`, skinned and point-light variants too) |
| `no_specular` | NO_SPECULAR | `litnm_spec` → `litnm` |
| `terrain_1layer` | TERRAIN_1LAYER | `terrain_f` → `dbg_terrain1_f`: base layer only (1 sample instead of 5 + blend) |
| `terrain_off` / `statics_off` / `actors_off` / `lod_off` / `treelod_off` / `grass_off` / `water_off` / `sky_off` | SKIP_TERRAIN … SKIP_SKY | **total cost of each category** (vertex + fragment + overdraw; skipping one category can expose what it hid, so these overlap) |
| `blended_off` | SKIP_BLENDED | alpha-blended draws (effects, translucent; not water or sky) |
| `discard_off` | SKIP_DISCARD | every alpha-tested draw (foliage, grass, tree LOD, hair…) |
| `tex_tiny` | TEX_TINY | every texture unit → the 8x8 default texture: **texture fetch bandwidth and cache misses** |
| `tex_lod_bias` | TEX_LOD_BIAS | maximum LOD bias on every texture (coarse mips): fine-mip bandwidth. The original bias is restored afterwards |
| `depth_store` | DEPTH_FORCE_STORE | depth force-store on: store cost, and the **positive control** of the partial-render probe |
| `no_point_lights` (T-P3) | NO_POINT_LIGHTS | frame point lights dropped: `*_pl` program twins → base programs, light slots zeroed. **Point-light cost** (interior torches/fire; exterior poses have none, so it reads ≈ 0 there) |
| `no_point_lights_unlit` (T-P3) | NO_POINT_LIGHTS + UNLIT_FRAG | lighting/fog/grade ALU floor without the point-light programs |
| `flat_no_blend` (T-P3) | FLAT_FRAG + SKIP_BLENDED | constant colour without blended draws: vertex + raster floor without FX overdraw (compare with `flat_frag`) |
| `vs_legacy` (T-V3) | VS_LEGACY | pre-T-V3 static vertex programs (`*_legacy_v`, uModel world-space path). **vs_legacy − baseline = GPU ms saved by T-V3** |
| `draw_dup` (T-D1) | DRAW_DUP | after every world draw: a new vertex block + one degenerate 3-index draw (rejected before raster). **(draw_dup − baseline) / extra draws = fixed GPU cost per draw** |
| `draw_split` (T-D1) | DRAW_SPLIT | every world draw split in two over its index halves: per-draw cost with real state and vertex streams (also re-transforms the shared vertices; the log prints `split verts … shared …`) |
| `draw_cpu_pad` (T-D1) | DRAW_CPU_PAD | CPU half of draw_dup only (block built into scratch, no GXM call): control for draw_dup |
| `lodblk_lod_off` (T-D1) | LODBLK_LOD_OFF | LOD blocks at full detail even when `meshes_lodblk.osk` gives them mesh LOD levels. **lodblk_lod_off − baseline = GPU ms saved by the LOD-block levels** (0 without the overlay) |
| `baseline_end` | — | the normal renderer again: drift over the run (thermal, streaming) |

**Partial-render probe:** the depth buffer is written to memory only on a parameter-buffer partial render or when
force-store is on. At the end of warm-up the probe writes a sentinel into every 16th word of the depth memory and
counts the words that changed in the following frame (`depth_probe_words`). On hardware, `depth_store` > 0 with
`baseline` = 0 means the 16 MB parameter buffer does not overflow. Vita3K never writes depth back (both read 0), so
the probe can only be validated on hardware. The diagnostics file `gfx_param_buffer_mb` (1..64, default 16) changes
the parameter buffer size for a follow-up run.

**Zero cost when off:**
- in submit, the only added work is one `if (dbg)` test per draw on a hoisted local (`gfx_submit.c`);
- program categories and skip masks are computed once per program at creation;
- the twin programs, LOD bias and depth mode are touched only when the flags change (`gfx_dbg_begin_frame`, which
  waits for the GPU once per change).

Host counts are unchanged (see Verification).

### Output

`ux0:data/opensk/gpu_matrix.csv`: one row per (pose, variant, pass), flushed after every row, so a crash keeps the
finished rows. Columns:

```
pose,variant,pass,flags,timing,samples,gpu_us_mean,gpu_us_median,gpu_us_p95,gpu_us_min,gpu_us_max,
scene_us_mean,scene_us_median,cpu_submit_ms_mean,draws,tris,program_changes,texture_changes,ub_binds,
terrain_draws,translucent_draws,skinned_draws,dbg_skipped,depth_probe_words,frames,label,build
```

- `label` is HARDWARE, EMULATOR, PREDICTED or UNVERIFIED, decided by the same rule as route.c.
- `gpu_matrix_meta.json` holds the config, the variant list with descriptions, and per pose the settle frame and the
  GPU memory audit at settle.
- `log.txt` gets one `gpu_matrix: <pose> <variant> pass N [LABEL]: gpu med … | depth probe …` line per row.
- T-D1: a second line per row, `gpu_matrix: <pose> <variant> pass N: T-D1 extra draws … | split verts … shared … |
  lod-block level draws … tris saved …` (the CSV schema is unchanged).

### Report

```
scripts/gpu_matrix_report.py <folder with gpu_matrix.csv> [-o report.md]
```

The script prints a markdown table per pose: each variant's GPU ms (median of the per-pass medians), its spread
across passes, Δ and % of baseline, scene/submit times, draws, triangles, binds, skipped draws and probe words. It
then derives these splits:
- the fixed floor;
- fragment shading;
- pixel-proportional work;
- the vertex floor;
- per-feature cost (baseline − variant);
- run-1 timing method vs clean;
- drift;
- the probe verdict.
- T-D1: `T-D1 per-draw GPU` lines for `draw_dup` / `draw_split` ((variant − baseline) / extra draws, both from the CSV
  draws column, and that cost extrapolated to the pose's draws) and a `draw_cpu_pad` control line.

It ends with a summary table over the poses, and warns when the label is not HARDWARE.

## How to run it on the Vita (user instructions)

One launch runs a fresh route set (P2's fixed routes, 5 routes including the interior) and then the matrix.

1. **Install the VPK.** Copy `build/vita/engine/app/OpenSKVita.vpk` to the Vita (VitaShell FTP or USB) and install it
   over the old one. The paks already on `ux0:data/opensk/` stay as they are.
2. **Queue the routes.** On the Mac, run `cat bench/routes/*.route > route.txt` and copy the result over
   `ux0:data/opensk/route.txt`. This replaces the old 4-route file.
3. **Turn on the matrix.** Create an **empty** file `ux0:data/opensk/gpu_matrix.txt`. In VitaShell: open the folder,
   press TRIANGLE, choose "New file", and name it `gpu_matrix.txt`. Or copy an empty file there.
4. **Check the folder.**
   - Keep `gfx_gpu_timing` (it samples the routes).
   - Make sure `bench_emulator` and `bench_predicted` do **not** exist.
   - Leave `gfx_cdram_mb` and `gfx_param_buffer_mb` absent (defaults).
5. **Run.** Plug in or charge the Vita, start OpenSK Vita, and do not touch it.
   - The routes take about 3 minutes.
   - The matrix then shows `GPU MATRIX …` at the top left and takes roughly 10-15 minutes on hardware: 5 poses × 2
     passes × 28 variants, about 1.5 s per variant, ~5 s for `baseline_run1`, plus settling and one interior travel.
   - The run is over when the overlay disappears and the HUD comes back. It should take about 15 minutes in total;
     wait up to 25 minutes before deciding it is stuck.
6. **Bring back** from `ux0:data/opensk/`:
   - `gpu_matrix.csv` and `gpu_matrix_meta.json`;
   - `log.txt`;
   - `bench_*_frames.csv` and `bench_*_summary.json` (the 5 routes).
7. **Afterwards,** delete `gpu_matrix.txt` and `route.txt` on the Vita. Otherwise both run again on every launch.

To run only the matrix, delete `route.txt` instead of step 2. To shorten it, put `passes 1` in `gpu_matrix.txt`, which
roughly halves the matrix time.

Then on the Mac:

```
scripts/bench_slice.sh import <folder>                      # routes -> build/bench/<time>-import/summary.md
scripts/gpu_matrix_report.py <folder> -o <folder>/gpu_matrix.md
```

Before using any number, check that every row says `HARDWARE`.

## Static audit

`osk_gfx_audit()` runs at every matrix settle and every 1800 frames. The first call (frame 1800, or the first pose)
also lists the offending textures and payloads. It logs three `[gfx] audit:` lines.

| check | result | evidence |
|---|---|---|
| Full mip chains | **0 streamed textures without mips and 0 with a short chain** (more than 2 levels short of 1x1; up to 32 and 8 offenders are logged). The only exceptions are the 8x8 built-in textures (default white, flat normal), which are excluded | EMULATOR audit lines; same converter output as hardware |
| Textures, VBs and IBs in CDRAM | everything is in CDRAM **until the CDRAM pool is full**; then payloads spill into the main pool. At the default bridge pose with fresh streaming nothing is in main. At the meadow pose and at the end of the flythrough, 25-94 textures (4.0-10.6 MB) and 9-87 meshes (0.5-4.0 MB) are in main (lists logged). Microbenchmark: textures in main sample +68% slower, VBs +31% | EMULATOR audit; HARDWARE_CONSTRAINTS.md |
| Depth not stored or loaded across scenes | **yes**: S8D24 tiled depth, no force load and no force store, background-depth clear. Memory is touched only on partial renders, which the probe checks on hardware | init log + audit line |
| Scenes per frame | **1** (the frame never splits into more than one scene; the parameter buffer is 16 MB) | audit line |
| Colour | A8B8G8R8 32 bpp, 3 display buffers | audit line |

Fixes made:
- the audit itself (a new runtime counter);
- the no-mips and short-chain thresholds, so the 8x8 built-ins no longer show up (no mips 2 → 0, short chain 2 → 0);
- the memory items below.

The main-memory spill is a placement trade-off, not a clear bug. The matrix's `tex_tiny` and `tex_lod_bias` variants
show whether texture bandwidth matters on hardware. Only then is it worth trading resident set size for CDRAM-only
placement (for example a texture budget of CDRAM minus meshes).

## GPU memory

### The problem (EMULATOR, f5de356)

| item | value |
|---|---|
| Pools | CDRAM 64 MB + main 32 MB = 96 MB |
| Residency budgets (app.c defaults) | mesh 48 + texture 64 + terrain 6 = **118 MB** |
| Renderer's own fixed allocations | ~14.5 MB |
| Result | the residency manager kept loading until the GPU allocator failed. Flythrough in Vita3K: **705 gpu_alloc_failures**, pool peak 98,215 / 98,304 KB. Hardware run 1 peaked at 95.9 of 96 MB with 2 budget stalls |

### Fix

1. **The CDRAM pool grows to 80 MB**, with a fallback ladder: 80 MB, then 72, then 64.
   - The diagnostics file `gfx_cdram_mb` (16..104) tries one size first.
   - 80 MB of CDRAM is what T-C2 allocated and verified on hardware next to a 16 MB parameter buffer
     (HARDWARE_CONSTRAINTS.md: "CDRAM 80 MiB").
   - The init log says which size was used.
2. **The residency budgets derive from the pools.** `osk_gfx_suggest_budgets()` is called by main_vita before
   `osk_app_init`:

   ```
   assets  = CDRAM pool + main pool − gfx-held (display, rings, depth, frame ring, patcher)
   reserve = remaining material pages (≤ 2 MB) + synthetic meshes (grass/water/tree LOD, 4 MB) + headroom (1/32 of pools)
   terrain = 5 MB; mesh = 3/8 of the rest; texture = 5/8 of the rest
   ```

   With 112 MB of pools: gfx-held 14,507 KB and reserve 9,728 KB give **mesh 31 MB, texture 52 MB, terrain 5 MB**
   (the `[gfx] budgets:` log line). If CDRAM falls back to 64 MB, the budgets shrink with it. The host (osk-sim,
   mock GPU) keeps the app.c defaults.
3. **Residency bug fixed** (`engine/asset/resource.c`, host test `test_texture_budget_unpins_cached_mesh`). A
   released mesh stays cached and keeps its textures acquired. Once such pinned textures filled the texture budget,
   the texture LRU was empty. With the mesh budget not under pressure, new textures stayed pending forever: after
   the routes every matrix pose had 106-160 requests stuck, with tex 53,099/53,248 KB and 6 texture evictions in
   total. The scene was missing textures and meshes (whiterun_vista 471 draws instead of 668, meadow 442 instead of
   1072). Now, when the texture LRU is empty, the texture budget evicts the oldest cached mesh, then terrain, to
   unpin their textures. `issue()` re-checks that its slot survived the eviction. After the fix the same poses have 0
   pending and exactly the fresh-launch draw counts (EMULATOR). The test fails without the fix.

### Peak breakdown

These are audit lines from Vita3K, labelled EMULATOR, but placement is the same allocator logic as on hardware. The
numbers are from the highest audit (every 1800 frames) of the final combined run (routes, then matrix, after the
residency fix): 102,688 of 114,688 KB, right after the walk route. The flythrough's per-frame peak was 102,116 KB.

| category | CDRAM KB | main KB |
|---|---|---|
| textures | 43,729 | 9,062 |
| meshes (VB+IB+tables) | 23,338 | 6,801 |
| terrain | 4,200 | 0 |
| synthetic (grass/water/tree LOD; 0.75-1.5 MB outdoors, 0 here) | 0 | 0 |
| display buffers (3 × 960×544×4) | 6,120 | — |
| VDM/vertex/fragment rings | — | 5,248 |
| depth/stencil | — | 2,040 |
| frame ring | — | 768 |
| shader patcher | — | 256 |
| material block pages | 160 | |
| pending deferred frees + other | ~970 | |
| **total** | **78,427 / 81,920** | **24,261 / 32,768** |

Flythrough before → after (EMULATOR):

| | main f5de356 | E5 |
|---|---|---|
| gpu_alloc_failures | **705** | **0** |
| pool peak | 98,215 / 98,304 KB | 102,116 / 114,688 KB |
| budget stalls (max per frame) | 2 | 1 |

### Proposed budgets

- Use the derived budgets above. The cap is safe: the budget sum plus the reserve stays below the pools by
  construction.
- For hardware, compare against the matrix: if `tex_tiny`/`tex_lod_bias` show texture bandwidth matters, cap
  texture + mesh at the CDRAM left for assets (~74 MB), so nothing spills into main memory.
- The synthetic reserve (4 MB) covers the measured 0.75-1.5 MB of grass, water and tree LOD with margin.

## Verification

- **HOST:**
  - `cmake --build --preset host` and `ctest --preset host` pass (49 tests; the new residency case is in test_asset_resource);
  - `scripts/check_no_gl.sh` OK;
  - `scripts/bench_slice.sh host --compare`: draw calls, visible objects, texture/mesh residency and budget stalls
    are **identical to main f5de356** on bridge_idle, interior, walk and vista;
  - the flythrough is within real-time streaming noise (draws 1,172,221 vs 1,172,653 summed over 811 frames; main
    against itself varies by the same amount);
  - the compare's FAILs (tex/mesh residency, main memory vs bench/baselines) are identical on main. They are
    baseline drift from earlier merges.
- **EMULATOR (Vita3K, muted):** one launch with the 5 routes plus an empty `gpu_matrix.txt` ran the routes, travelled
  out of the inn and produced all 200 CSV rows (4 poses × 25 variants × 2 passes), ending with `gpu_matrix: done`.
  - All twin programs built.
  - Skip counts are as expected (bridge: terrain 198, statics 811, actors 65, LOD 33, blended 70, discard 402 draws).
  - `unlit_frag` cuts texture binds 617 → 186.
  - `clear_only` draws 0.
  - Emulator GPU times are meaningless as performance: `flat_frag` comes out *slower* than baseline. Only the
    plumbing is verified.
- The Vita3K "Unhandled write protected region" markers at startup are pre-existing (identical on main) and make
  `vita3k_run.sh` exit 1.
