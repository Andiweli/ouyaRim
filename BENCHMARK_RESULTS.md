# Benchmark results

Format per experiment: **Hypothesis → Implementation → Test → Measurement → Decision**, with device,
build hash, scene, and raw data path (bench/results/*.json).

Labels: **HOST** (osk-sim, mock GPU), **EMULATOR** (Vita3K), **PREDICTED** (hwsim fork, provisional),
**HARDWARE** (a real Vita). Only HARDWARE numbers are Vita performance. Route benchmarks:
`scripts/bench_slice.sh` (bench/routes/README.md); running them on a real Vita (install VPK, auto-run
`ux0:data/opensk/route.txt`, collect over FTP/USB, `bench_slice.sh import`, compare): PERFORMANCE_BASELINE.md
"Benchmarking on a real Vita".

## 2026-12-08 — Riverwood slice, first integration run (EMULATOR — Vita3K, correctness only)
- **Hypothesis:** the integrated stack (gfx + asset streaming + world + game + env + audio) runs the Riverwood slice
  from converted paks without stalls or crashes.
- **Implementation:** build/vita/engine/app/OpenSKVita.vpk at commit 7340f13-era main; paks symlinked into Vita3K ux0.
- **Test:** `scripts/vita3k_run.sh --vpk build/vita/engine/app/OpenSKVita.vpk --seconds 120` (no input; spawn by the
  Riverwood bridge, 1st person, 12:00 SkyrimClear).
- **Measurement (Vita3K on Apple M4 Pro; NOT hardware performance):** frame pacing locked to vblank interval 2
  (avg 33.33 ms); ~1000 draws, ~573k triangles, 44 program changes, ~1000 texture binds per frame; resident mesh
  ~20 MB, texture ~25 MB, terrain 2.8 MB; app CPU zones world ~1.1 ms, env 0.05 ms (emulated CPU, not indicative).
  Raw: build/vita3k_results/slice2/log.txt, frames.csv/json.
- **Decision:** integration correct; proceed with fidelity (B5/E3) and gameplay (R1/F3/H2). Draw/texture-bind counts
  are high for SGX543 — reduce once real-hardware GPU timings exist (T-P1). No hardware claims made.

## 2026-12-08 — Benchmark routes: first HOST + EMULATOR baseline (P0; no hardware numbers)
- **Hypothesis:** scripted routes (bench/routes) played back through the real input path give repeatable
  per-frame data on every platform, and the GPU-side counters are deterministic enough to gate regressions
  even where timings are not trustworthy (host mock GPU, Vita3K).
- **Implementation:** `engine/app/route.{c,h}` (route parser, stick/button controller inverting the camera
  and player response curves, per-frame recorder, CSV + JSON writer, automatic HOST / EMULATOR / PREDICTED /
  HARDWARE / UNVERIFIED label), one `osk_route_tick` call in each main; `scripts/bench_slice.sh`
  (host | vita3k | hwsim | import, summary table, `--compare`, `--update-baseline`);
  `bench/host/bench_compare.py` extended (labels, 0.1% low, CPU p95/p99, route counters); thresholds in
  `bench/baselines/thresholds_{host,emulator}.json`; `scripts/ci.sh --bench`. Build 88e0669 + this branch
  (working tree, before commit).
- **Test:** `scripts/bench_slice.sh vita3k --update-baseline` (one Vita3K session, 124 s, all routes; stock
  Vita3K at ~/vita3k on Apple M4 Pro, 1/30 s fixed step, vblank interval 2), then
  `scripts/bench_slice.sh host --update-baseline` and a second host run with `--compare` (osk-sim, mock GPU,
  30 Hz sleep pacing, same Mac with other agents running). The interior route is skipped (no interior hook).
- **Measurement — EMULATOR (Vita3K; correctness and counters only, NOT Vita performance):**

| route | frames | frame avg / p99 / 1% low / 0.1% low (ms) | cpu avg / p95 (ms) | draws | tris | prog chg | tex chg | mesh/tex/terr peak MB | gpu pool KB | stream read | late req | alloc fail |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| riverwood_bridge_idle | 901 | 33.41 / 42.81 / 47.40 / 63.42 | 3.46 / 5.38 | 1084 | 600,570 | 38 | 1024 | 19.1/26.6/2.7 | 64,235 | 0 | 0 | 0 |
| riverwood_walk | 481 | 33.34 / 37.09 / 37.24 / 37.40 | 3.03 / 4.63 | 1076 | 592,593 | 34 | 753 | 20.2/28.5/2.7 | 66,613 | 2.5 MB / 54 req | 0 | 0 |
| riverwood_whiterun_flythrough | 811 | 33.33 / 37.14 / 39.04 / 53.11 | 3.74 / 5.39 | 1453 | 626,626 | 84 | 805 | 30.9/46.4/4.3 | 86,145 | 34.0 MB / 1173 req | 0 | 0 |
| whiterun_plains_vista | 601 | 33.33 / 37.23 / 37.40 / 37.85 | 4.40 / 6.59 | 1714 | 677,767 | 53 | 1087 | 30.9/46.0/4.3 | 97,879 | 0 | 0 | 0 |

  (cpu = `frame_sim` zone + `cpu_submit_ms`; world zone 0.7–1.0 ms avg, submit 2.2–3.3 ms avg on the
  emulated CPU.) Repeat check: a second Vita3K run (earlier build whose `cpu_ms` still included the vsync
  wait) had **bit-identical** draws, triangles, program/texture changes and residency for every route; its
  idle p99/0.1% low were 37.0/37.4 ms instead of 42.8/63.4 ms, i.e. Vita3K frame-time tails are noise.
- **Measurement — HOST (osk-sim, mock GPU, M4 Pro; our CPU code on a desktop, NOT Vita performance):**

| route | frames | cpu avg / p95 / p99 (ms) | world avg (ms) | draw items | mesh/tex/terr peak MB | stream read | refs pending avg/max | late req | alloc fail |
|---|---|---|---|---|---|---|---|---|---|
| riverwood_bridge_idle | 901 | 0.108 / 0.167 / 0.262 | 0.084 | 1084 | 19.1/26.6/2.7 | 0 | 0/0 | 0 | 0 |
| riverwood_walk | 481 | 0.120 / 0.176 / 0.265 | 0.087 | 1076 | 20.1/30.5/2.7 | 3.5 MB / 65 req | 0.1/16 | 0 | 0 |
| riverwood_whiterun_flythrough | 811 | 0.232 / 0.491 / 1.141 | 0.172 | 1454 | 32.5/47.0/4.3 | 36.0 MB / 1221 req | 3.3/97 | 0 | 0 |
| whiterun_plains_vista | 601 | 0.124 / 0.266 / 0.587 | 0.101 | 707 | 16.6/19.5/3.6 | 0 | 0/0 | 0 | 0 |

  Host frame time is 36.2–37.0 ms average: the 30 Hz pacing sleep overshoots by ~3 ms on macOS, so host
  frame times are informational only. The second host run passed the compare against the baseline on all
  routes (cpu avg varied 0.11–0.20 ms between runs). A synthetic +20% draw-call change fails the compare
  (exit 1). The host "draw items" equal Vita draw calls on the Riverwood routes, but the vista shows 707 world
  items against 1714 GPU draws in Vita3K (LOD/terrain items expand into several draws in gfx).
  Raw: build/bench/{emu_b,host_b,host_c}/ (not committed); baselines: bench/baselines/*.{host,emulator}.json.
- **Decision:** adopt the routes as the regression harness. Gate on counters (draws/tris/state changes/
  residency, late requests, allocation failures) everywhere; gate HOST CPU zones with loose limits; treat
  every Vita3K timing as a sanity check only. The streaming stress route reaches 31 MB mesh / 46 MB texture
  residency (budgets 48/64 MB) with up to 97 visible refs waiting for meshes: the first thing to measure on
  hardware is whether the memory card keeps up (late requests > 0, refs_pending). No hardware claims made.
  How to run on a Vita: PERFORMANCE_BASELINE.md "Benchmarking on a real Vita".

## 2026-12-08 — O1: offline static batching + batch LOD (HOST + EMULATOR; no hardware)
- **Hypothesis:** merging small static refs per cell (same material, opaque / alpha-test, no animation / billboard /
  effect / skin, below a size threshold) into per-cell world-space batch meshes cuts Riverwood draws AND texture binds
  by >= 2x without significantly increasing triangles or memory; meshoptimizer LODs for distant batches cut triangles.
- **Implementation (branch t3/cell-mesh-batching-lod):** `osk-batch` (tools/oskc/batch_build.cpp, main_batch.cpp), a
  post-pass over world_tamriel.osk: per exterior cell, eligible refs (ref flags; ESM veto: STAT or non-harvestable TREE
  base, no VMAD on ref/base, no XESP; mesh: STATIC/STATIC_NM, no BILLBOARD/ANIMATED submesh, no blend / effect /
  refraction / sky / water / decal / no-zwrite / shader-anim material; radius <= R) are grouped per sub-square (split x
  split) and vertex format, transformed to world space (relative to the batch centre), re-quantised, one submesh per
  byte-identical material, plus a meshopt_simplify LOD (35 % target, 2 % error, unused vertices dropped) used beyond
  6144 units. Contract v1.4 addition (osk/world.h end block, no layout change): OSK_REFF_BATCHED (bit 10),
  OskCellBatchTable + OskCellBatch appended to the OSKC payload, located by the last header word. `--overlay` writes
  only batched cells + batch meshes (world_tamriel_batched.osk, mounted by the app after world_tamriel.osk when
  present). engine/world: batched refs live in a second SoA segment that is culled only when a batch falls back; each
  batch is culled as one sphere and drawn with its full mesh near / LOD far (+-15 % acquire band); missing / failed
  batch meshes fall back to the refs (test_batch). osk-sim gained a mock submit replay (sort + redundant-state filter:
  draws / tris / texture binds / program changes / material-UB binds; approximate program ids).
- **Test:** Riverwood bridge spawn (pos 21600 -45600, 12:00), osk-sim `--still --frames 300` (avg of the last 150 frames)
  and `--frames 900` scripted walk (last 450 frames); Vita3K: one VPK (main 6907b44 with E3's renderer + O1, i.e. 36d68f2's
  content before its rebase onto e53a02f), 50-75 s idle at spawn, with and without the overlay in ux0 (copied under its own name, removed afterwards).
  Variants: R = 512 split 2 ("r512s2"), R = 1024 split 1 ("r1024s1"); sweep up to R = inf.
- **Region totals (osk-batch, 168 cells):** r512s2: 4,639 of 8,557 meshed refs batched into 391 batches; their 6,591
  submesh draws -> 2,618 batch submeshes (2.5x); batch meshes 68 MB / 2.29 M tris + LODs 34 MB. r1024s1: 5,143 refs,
  7,572 -> 1,780 (4.3x), 81 MB + 40 MB LOD. Overlay pak ~109 MB (the batches duplicate instanced geometry). 0.4-0.8 s.
- **Measurement — HOST (osk-sim, mock GPU; counts only, CPU times are desktop):**

| scene | variant | draws | triangles | tex binds (mock) | material-UB binds (mock) | resident mesh MB | world build us |
|---|---|---|---|---|---|---|---|
| spawn idle | baseline | 1,082 | 600,312 | 1,059 | 428 | 19.5 | 26-35 |
| spawn idle | r512s2 | 878 (-19 %) | 618,583 (+3 %) | 1,073 | 523 | 27.2 | 31-83 |
| spawn idle | r1024s1 | 801 (-26 %) | 660,534 (+10 %) | 1,073 | 462 | 27.3 | 26-74 |
| spawn idle | R=inf s1 | 792 (-27 %) | 698,676 (+16 %) | 1,073 | 483 | 29.5 | 61 |
| walk (avg) | baseline | 479 | 258,120 | 258 | 197 | 19.5 | 49 |
| walk (avg) | r512s2 | 407 (-15 %) | 302,498 (+17 %) | 268 | 260 | 27.5 | 54 |
| walk (avg) | r1024s1 | 372 (-22 %) | 356,448 (+38 %) | 276 | 238 | 27.6 | 51 |

  Where the binds come from (mock, baseline spawn): terrain 198 draws / **851 of 1,059 texture binds** (5 layers per
  quadrant, terrain sort key = distance only); refs 845 draws / ~208 binds (the sort key already groups by diffuse);
  LOD 39 draws / 183 k tris. World build times vary 2-3x between identical host runs (noise).
- **Measurement — EMULATOR (Vita3K, gfx stats from the app log; counts valid, timings are not hardware):**

| variant | draws | triangles | program changes | texture changes | material UB binds | res mesh / tex MB | world build (emulated) |
|---|---|---|---|---|---|---|---|
| baseline | 1,083 | 601,656 | 27 | 784 | 627 | 19.5 / 30.3 | 1,022 us |
| r512s2 overlay | 879 (-19 %) | 619,927 (+3 %) | 27 | 792 | 722 (+15 %) | 27.2 / 32.2 | 396 us |

  Raw: build/vita3k_results/o1_{baseline,batched}/log.txt, build/bench/o1/ (not committed). Both runs ran the full
  time (the 4 Vita3K write-protect notices appear in both). No visual capture: the window shot caught another emulator
  instance (fixed on main since by 4e7a770); geometry is covered by test_batch (vertex = ref world matrix * source).
- **Decision:** hypothesis **rejected** as stated. Draws drop 15-27 % (not 2x), texture binds do not drop at all
  (terrain dominates them and refs were already grouped by texture), triangles rise 3-38 % (coarser culling; the
  batch LOD only partly offsets it), resident mesh memory rises ~8 MB (+40 %) because batching duplicates instanced
  geometry, and material-UB binds rise (each batch submesh has its own material block). Keep the code (stage, contract,
  runtime path, fallback) but do NOT switch: build_data.sh builds the overlay only with OSK_BATCH=1 and otherwise
  deletes a stale one; nothing was published to the shared data dir. Revisit when real-hardware CPU submit cost per
  draw is known (T-P1): ~200 fewer draws is worth ~8 MB only if per-draw CPU cost is high. Bigger levers found:
  terrain texture binds (sort terrain quadrants by layer set, or fewer/merged distant terrain draws) and material-UB
  dedupe (identical OskShMaterial blocks shared across meshes).

## 2026-12-08 — First PREDICTED run, uncalibrated hwsim (PREDICTED, provisional coefficients; NOT hardware)
- **Hypothesis:** the hwsim fork (Vita3K-hwsim 9c336ff9, default profile) predicts frame time and the CPU/GPU
  bottleneck of the slice well enough to rank optimisations before real hardware is available.
- **Implementation:** `hwsim/tools/hwsim-run OpenSKVita.vpk` with ux0:data/opensk/route.txt = riverwood_walk; paks
  symlinked from OpenSK-Vita-data. Raw: /Users/jwalr/Vita3K-hwsim/hwsim/runs/osk-engine/ (hwsim_summary.json,
  frames.csv).
- **Measurement (PREDICTED, every CPU/GPU/storage coefficient provisional):** 30 fps; GPU-bound, 26.1 ms GPU vs
  12.2 ms CPU per frame; main memory peak 198.5 / 256 MiB; 394 storage stalls. The walk timed out before the last
  waypoint (it arrives in stock Vita3K), so the route did not play back as recorded. GXM bench: 59.6 fps,
  display-bound.
- **Decision:** not usable for decisions until (1) the calibration VPK has run on a real Vita and held-out errors are
  in hwsim ACCURACY.md, and (2) the walk timeout under hwsim is understood (T-P2). The GPU-bound direction agrees
  with O1/E4's draw/bind focus but is not evidence of it.

## 2026-12-08 — E4: terrain layer-set sort, shared material blocks, distant-terrain LOD texture study, submit/GPU instrumentation (HOST + EMULATOR; no hardware)
Branch t3/terrain-material-batching. Builds: baseline = main c1e416d; "E4" = c1e416d + E4 (VPK e4_v2). The final commit
(rebased on fe910e0) caches the greedy unit tuples; its bridge-idle check gave tex 608 / terrain 386 / UB 455 (v2:
615 / 393 / 453; draws/tris identical) — the order is not bit-identical to v2, the cause was not isolated (base also
moved). Vita3K: stock
~/vita3k via `scripts/bench_slice.sh vita3k --no-build` (all P0 routes, one session each), gfx `stats`/`stats2` log lines
every 300 frames (counters are bit-identical between runs at the same frame index; route CSV has no UB column).
HOST: osk-sim mock submit (`--still --frames 450`, Riverwood bridge spawn, last 225 frames; `--frames 900` walk).

**H1 — terrain sorted by layer set + per-unit bind cache cuts texture binds >= 40 %.**
- *Implementation:* gfx_submit.c re-keys terrain `pass | program | layer0 | layer1 | layer2 | hash(layer3,layer4)`
  (was `program | diffuse | mesh handle | depth`), then reorders the terrain run greedily (window 16: next quadrant =
  the one changing the fewest of the 5 units). The per-unit bind cache already existed (units are context state, kept
  across programs); E4 only counts terrain binds separately. `ux0:data/opensk/gfx_sort_legacy` = old key (A/B).
- *Measurement — EMULATOR (Vita3K counts; draws/tris identical in every row):*

| route / frame | tex binds base -> E4 | terrain tex binds base -> E4 | UB binds base -> E4 |
|---|---|---|---|
| bridge idle f300-900 | 804 -> **615 (-23.5 %)** | 583 -> **393 (-33 %)** (198 quadrants) | 673 -> **453 (-33 %)** |
| walk f1500-2100 | 436 -> 289 (-34 %) | — -> 163 (140 quadrants) | 510 -> 374 (-27 %) |
| flythrough f2400 / f2700 | 786 -> 609 (-23 %) / 978 -> 798 (-18 %) | | 690 -> 467 / 724 -> 485 (-32 / -33 %) |
| vista f3900 / f4200 | 958 -> 750 (-22 %) / 819 -> 582 (-29 %) | | 765 -> 528 / 587 -> 383 (-31 / -35 %) |
| route avg tex chg (summary) | bridge 804 -> 615, walk 428 -> 283, fly 695 -> 558, vista 859 -> 637 | | |

  Split (bridge idle): layer-set key alone 583 -> 463 terrain binds (e4_v1 run), greedy window 463 -> 393.
  Base terrain number from the legacy-key A/B run (same E4 VPK, `gfx_sort_legacy`): 583 terrain / 805 total.
- *Measurement — HOST mock (bridge spawn):* producer order (O1's model, `OSK_MOCK_SORT=producer`) 1,090 binds / terrain
  851 -> E4 key 697 / 461 -> E4 key + greedy **622 / 386** (-43 % vs producer order). O1's "851 of 1,059" was measured
  against producer order; E3's renderer already grouped terrain by diffuse, so the real baseline was 583.
- *Decision:* **partly confirmed; keep.** -18..-34 % total texture binds per route (terrain -33 %), short of the 40 %
  target against the real (already diffuse-sorted) renderer. The rest is structural: Skyrim assigns layer slots per
  quadrant, so the same texture can sit in different units in neighbouring quadrants (slot order comes from the
  converter per quadrant). Next lever = converter: canonical slot assignment (a texture keeps one slot within a region; empty weight
  channels where absent), see interface requests. Greedy cost: emulated sort time rose ~100-300 us/frame in v2 (v3
  caches the tuples); Vita3K CPU time is not hardware: check `sort_us` on a real Vita and drop the window if it costs
  more than the ~70 binds it saves.

**H2 — content-hashed shared material blocks + sort by block cuts UB rebinds >= 40 % and saves memory.**
- *Implementation:* `engine/gfx/gfx_matpool.[ch]` (content hash, refcount, zero-ref blocks stay findable, reuse only
  after the release frame retired; 64-block CDRAM pages; host test `test_gfx_matpool`). Every mesh/terrain submesh
  acquires its OskShMaterial from it; the mesh key groups by block id instead of mesh handle. Terrain: the cell origin
  and z bias moved from the block (POS_BIAS) to the per-draw uModel translation (`GfxMeshObj.model_bias`, computed as
  bias - cam_pos on the CPU), so all quadrants with the 0.25 z step share **one** block.
- *Measurement — EMULATOR:* UB binds -27..-38 % on every route (table above). Legacy-key A/B with shared blocks: 445
  (so sharing, mostly terrain 198 -> ~1, does the work; the E4 texture-major key gives back 8). Blocks at the bridge
  spawn: 1,322 submesh refs -> 679 unique (11 pages = 88 KB instead of 165 KB); 1,553 refs -> 715 unique later in the
  run. Meshes alone dedupe only ~24 %: OskShMaterial carries each mesh's pos_scale/pos_bias, so different meshes
  rarely match. HOST mock: 672 -> 460.
- *Decision:* **partly confirmed; keep.** -33 % UB binds (target 40 %), memory saving negligible (~80 KB). Further
  sharing needs the dequantisation out of the material block for meshes too (needs shader changes: normals, skinning
  and tree sway use the dequantised object position) — not worth it before hardware shows UB binds cost anything.
  Also untested: abi_draw rebinds the material UB after every program change (cur_mat_ub reset); GXM keeps UB
  bindings across programs, so <= 31 more binds could go, but only after a hardware check.

**H3 — distant terrain (beyond the detail ring) with Skyrim's pre-baked LOD terrain texture instead of the splat.**
- *Test (parity study only, no engine change):* osk-view `--terrain-radius` (new) renders splat terrain to radius 4 vs
  splat to radius 2 + level-4/8 LOD terrain (tamriel.L.x.y.dds) beyond, refs radius 2 in both. Captures:
  OpenSK-Vita-data/captures/oskview_e4_h3_{bridge,vista}_{splat,lodtex,diff}.png.
- *Measurement (HOST software renderer):* bridge PSNR 30.6 dB / SSIM-lite 0.962; vista 27.0 dB / 0.891. Differences are
  confined to distant mountain faces: the 24-repeat splat smears on steep slopes, the LOD bake shows rock/snow detail
  closer to Skyrim (proxy overstates the difference: LOD geometry and tree-LOD billboards also change). Counting:
  with terrain_radius 4 / detail 2, ~56 of the 81 terrain cells (69 %) are outside the detail ring; at the bridge
  ~140 of 198 visible quadrants would switch to 1 texture and 1 sample (vs 5 binds-worth and 5 samples per pixel).
- *Decision:* **promising, not implemented.** Needs a contract change (per-terrain LOD texture + uv rect, a
  `terrain_lod` program, and the world keeping the covering level-4 LOD texture resident while full terrain is
  drawn). Interface request filed below. Expect terrain binds -> ~60 and much less terrain fragment ALU.

**H4 — per-draw CPU submit cost + GPU time from route runs.**
- *Implementation:* osk_gfx_submit splits `sort_us` (key build + radix + greedy) and `draw_us` (draw loop)
  (sceKernelGetProcessTimeWide; the A9 PMU cycle counter is not user-readable on retail firmware), exposed in
  `osk_gfx_extra_stats()` and the `stats2` log line with us/draw. Sampled GPU timing: `osk_gfx_set_gpu_timing(N)` or
  file `ux0:data/opensk/gfx_gpu_timing` (contents N, empty = 30): every N frames the previous frame is drained and the
  sample frame waited for after EndScene; `gpu_us` in the route CSV is set on sample frames only (0 elsewhere).
- *Instrumentation check — EMULATOR (not Vita performance):* 1.6-4.8 "us/draw" in Vita3K (sort 50-460 us, draw loop
  1.4-3.9 ms for 420-1,850 draws); gpu sampling produced 30 samples on the 901-frame bridge route (Vita3K GPU time is
  meaningless). On a real Vita: copy the routes as usual plus `gfx_gpu_timing`, then
  `(sort_us + draw_us) / draws` from log.txt `stats2` lines and `gpu_us` > 0 rows of frames.csv. Note route frame-time
  stats include the 1-in-N sample frames (they stall the CPU): use N >= 30 or exclude them.
- *Decision:* adopt; first hardware run should report us/draw and gpu_us (T-P1) before any further draw-count work.

**Visual regression:** Vita3K window at 40 s, bridge idle, baseline vs E4 (OpenSK-Vita-data/captures/
vita3k_e4_{before,after,diff}_40s.png): PSNR 24.3 dB / SSIM-lite 0.978 with the whole difference in animated clouds,
HUD text and moving NPCs; terrain and statics pixel-identical (the model_bias change is exact). Raw:
build/bench/e4_{before,after,v2}_vita3k, e4_ab_legacy, e4_cap_base (not committed).

## 2026-12-08 — First real-hardware data: calibration microbenchmarks (HARDWARE)
- **Hypothesis:** synthetic GXM/CPU/memory microbenchmarks on a retail Vita give per-operation costs to (a) calibrate
  the hwsim fork and (b) rank engine optimisations before the engine itself runs on hardware.
- **Implementation:** Vita HW Calibration 0.2.0 (OSKB00001, Vita3K-hwsim repo), full mode, run by the user.
- **Test:** Vita model code 0x10000, firmware 3.73, 444/222/222/166 MHz, battery 92% not charging, 740 s, 276 results,
  1 error (storage test file creation hit a full memory card: storage throughput incomplete).
  Raw: bench/hardware/hwcal_20261208_121658.json.
- **Measurement (HARDWARE):** summary table in HARDWARE_CONSTRAINTS.md "Measured on hardware 2026-12-08". Key:
  CPU 1.0-1.7 us per draw and ~2.5 us per texture or program switch; GPU opaque overdraw nearly free (~30 us per
  full-screen layer, HSR), alpha blend ~485 us and alpha-test discard ~446 us per layer; non-mipmapped minification
  5-8x slower than mipmapped; ~11 ns per small triangle; VB or textures in main memory +31% / +68% vs CDRAM;
  4-weight skinning 2.4x a basic VS; depth store across scenes +1.1 ms per 4 layers.
- **Decision:** E4's bind reductions (-23% tex binds, -33% UB binds) are worth ~0.5 ms CPU per frame at measured
  costs: keep. Grass/foliage alpha test is the main fill risk (W2 steered). Audit that every texture has mips and
  that VBs/textures land in CDRAM. hwsim refit against this data: T-V2 (held-out median error of the old model
  79.6%, i.e. earlier PREDICTED numbers are not trustworthy). Engine route run on the Vita: staged (T-P1).

## 2026-12-08 — W2: tree LOD billboards, water planes, procedural grass, enable parents (HOST + EMULATOR; no hardware)
- **Hypothesis:** the v1.4 landscape data (OSKB tree LOD, OSKQ water, OSKG grass, XESP enable parents) can be drawn
  for ≤ ~50 extra draws and ≤ ~20 k extra grass triangles per frame, with < 0.1 ms extra main-thread CPU per frame
  outside chunk builds, because tree LOD is one static mesh per 4×4-cell block, water is one plane per cell and grass is
  one static mesh per cell quadrant built once.
- **Implementation:** docs/visual/W2_REPORT.md. Tree LOD: one synthetic mesh per OSKB block, camera-facing in
  `treelod_v`, per-cell submeshes hidden where full-detail cells are loaded. Water: 8×8 grid per WATR type, OSKQ
  parameters in the water material block, time-scrolled noise. Grass: engine/grass, osk-view's algorithm per 2048²
  quadrant, budgets radius 1536 / 16 chunks / 20 k tris per frame. Enable parents + quest callback masks in world.
- **Test:** HOST `scripts/bench_slice.sh host --no-build` before (main 5bf0805 + capture-mode patch) and after (W2
  2ab5f8b content, pre-budget-tuning); osk-sim `--still --frames 300 --x 14336 --y -22528` (meadow, pose B) before and
  after the grass budget change; Vita3K `scripts/vita3k_run.sh --data capB.txt:capture.txt --seconds 45`, counters at
  frame 600-1200 (main VPK vs W2 VPK, same pose, capture mode, HUD off).
- **Measurement — HOST (mock GPU; counts valid, CPU times are desktop):**

| route | draws before → after | cpu avg ms before → after | cpu p95 before → after | tex MB before → after |
|---|---|---|---|---|
| riverwood_bridge_idle | 1084 → 1114 (+30) | 0.138 → 0.159 | 0.191 → 0.219 | 30.3 → 33.7 |
| riverwood_walk | 782 → 809 (+27) | 0.372 → 0.266 | 0.686 → 0.432 | 32.3 → 35.8 |
| riverwood_whiterun_flythrough | 1448 → 1445 (−3) | 0.100 → 0.144 | 0.168 → 0.265 | 52.3 → 55.3 |
| whiterun_plains_vista | 710 → 743 (+33) | 0.123 → 0.163 | 0.230 → 0.351 | 21.4 → 25.5 |

  Frame avg is ~36 ms in every row on both sides (host pacing, not engine cost). CPU deltas are ±0.1 ms with mixed sign:
  noise at this resolution. Zones at the vista: world 0.097 ms, grass 0.004 ms (no chunk built that frame). Texture
  +3-4 MB = tree LOD atlases + water noise + grass textures. Riverwood spawn: 20 tree blocks / 1,409 billboards, 7 water
  planes. Pose B grass: 1,040 inst / 26,118 tris / 7 chunks with radius 2048 and no frame cap → **659 inst / 17,394 tris
  / 4 chunks** with radius 1536 + 20 k cap; max chunk build 583 µs (desktop).
- **Measurement — EMULATOR (Vita3K, pose B, counters only; timings are not hardware):**

| build | draws | tris | prog changes | material UB binds | trees | water | ep-hidden | grass |
|---|---|---|---|---|---|---|---|---|
| main | 1,022 | 395,421 | 18-19 | 481 | - | - | - | - |
| W2 (radius 2048, no cap) | 1,061 (+39) | 419,499 (+24 k) | 15-16 | 520 | 18 blk / 1,904 inst (13 cells hidden) | 1 | 3 | 905 inst / 23,454 tris / 6 chunks |
| W2 final (radius 1536, 20 k cap) | 1,055 (+33) | 417,669 (+22 k) | 16 | 514 | 18 blk / 1,904 inst | 1 | 3 | 659 inst / 17,394 tris / 4 chunks (same as HOST) |

  Pose A (above Riverwood): main 1,133 draws / 588,461 tris → W2 1,187 / 590,088 (21 tree blocks, 1,893 billboards,
  3 water, 8 ep-hidden, grass 62 inst / 2,292 tris). Max grass chunk build in emulation: 7.9 ms (HOST 583 µs).
  Emulated frame avg 33.2-33.3 ms in all runs (vsync-bound in Vita3K, meaningless for cost).
- **Follow-up (after the first HARDWARE microbenchmarks: alpha-test ≈ 446 µs per full-screen layer, ~15× opaque):**
  grass defaults tightened to radius 1280, alpha band 256, density LOD (35 % of blades in chunks beyond 384 units,
  thinning lowest-priority chunks before dropping any under the cap; priority = distance from a point 512 u ahead of
  the camera), cap 12 k tris. HOST pose B: **385 inst / 10,416 tris / 4 chunks (3 thinned)** (was 659 / 17,394 / 4), max
  chunk build 276 µs desktop. EMULATOR pose B (final VPK): 395 inst / 9,880 tris / 4 chunks (3 thinned), draws 1,049,
  tris 408,661, max chunk build 7.2 ms emulated; pose A: draws 1,186, tris 587,850, grass 25 inst / 918 tris.
- **Decision:** keep. Extra draws +27-39 and grass within the 15-20 k triangle target after the budget change; tree LOD
  billboards cost ~2 k quads for 16-cell coverage. Not decided by this data: real Vita cost of 1.5-2 k alpha-tested
  billboards and 17 k alpha-tested grass triangles (fill rate, alpha-test overdraw) and of a grass chunk build on the
  Vita CPU (583 µs desktop could be several ms on the A9 → move to a job or split across frames if hardware shows a
  hitch). Measure both on hardware (T-P1).

## 2026-12-08 — First engine run on a real Vita: benchmark routes (HARDWARE)
- **Hypothesis:** the Riverwood/Whiterun slice holds 30 fps on hardware at 960x544 (vsync interval 2), and the
  sampled GPU timing + CPU zones show which side limits it.
- **Implementation:** build 63efb34 (before W2), all paks on ux0:data/opensk, route.txt = 4 routes (interior skipped),
  gfx_gpu_timing = 30 (one GPU-timed frame every 30; those frames stall and are included in frame stats).
- **Test:** user's Vita (model code 0x10000, FW 3.73, 444/222/222 MHz), routes auto-run, ~170 s. Label HARDWARE
  (taiHEN present). Raw: bench/hardware/engine_20261208_run1/ (CSV, summary JSON, log, summary.md).
- **Measurement (HARDWARE):**

| route | frames | frame avg / p50 / p95 / p99 (ms) | sampled GPU frame avg / p95 (ms) | CPU avg / p95 (ms) | world | gfx submit avg / p95 | draws | tris | tex chg | hitches | GPU mem peak | main mem peak |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| riverwood_bridge_idle | 901 | 43.2 / 50.0 / 50.1 / 112.7 | 44.0 / 44.5 (n=30) | 8.5 / 9.3 | 2.2 | 4.2 / 4.3 | 1108 | 619k | 596 | 30 | 71.4 MB | 210 MB |
| riverwood_walk | 1021 | 33.4 / 33.4 / 33.4 / 56.9 | 34.6 / 34.9 (n=34) | 12.1 / 12.8 | 1.9 | 3.2 / 3.4 | 869 | 531k | 292 | 33 | 73.1 MB | 210 MB |
| riverwood_whiterun_flythrough | 811 | 38.6 / 33.4 / 50.1 / 101.1 | 36.8 / 48.7 (n=27) | 12.4 / 44.1 | 2.4 | 8.4 / 39.8 | 1290 | 591k | 558 | 70 | **95.9 MB of 96** | 212 MB |
| whiterun_plains_vista | 601 | 40.6 / 33.4 / 66.7 / 98.0 | 37.6 / 44.1 (n=20) | 19.4 / 41.9 | 2.8 | 15.8 / 38.0 | 1715 | 680k | 636 | 48 | 90.2 MB | 212 MB |

  Also: walk route game zone 5.1 ms avg (other routes 0.2-0.6 ms); actor update 3.5 ms on frame 1; the walk route
  timed out before its last waypoint (as in Vita3K; T-P2); after the routes (interactive, Whiterun plains, HUD on)
  frames settled at 58 ms avg. 0 allocation failures; 2 budget stalls and 6 stream stalls in the flythrough.
- **Decision:** the slice is **GPU-bound on hardware: ~35-44 ms GPU per frame vs 8.5-19 ms CPU**, so 30 fps is missed
  in 3 of 4 routes (vsync interval 2 turns a 35-44 ms frame into 50 ms). Microbenchmark costs (vertex ~6.8 ms for
  600k tris, draws ~2 ms, scenes ~0.5 ms) leave ~25-35 ms unexplained -> fragment shading / alpha-test fill is the
  prime suspect. Next: T-E5 GPU attribution matrix on hardware (per-feature toggles at fixed poses) before
  optimising; GPU memory nearly full in the flythrough (96 MB pools) -> budget review; gfx submit p95 ~40 ms in
  fly/vista (likely CPU blocking on the GPU) and the 5 ms game zone in the walk route need investigation. W2 (tree
  LOD cards, grass, water; merged after this build) adds alpha-tested fill and must be measured on hardware before
  its defaults stay on.
## 2026-12-08 — T-P2: riverwood_walk timeout root cause + route fixes (HOST + EMULATOR + PREDICTED; no hardware)
- **Hypotheses:** the walk route times out under the hwsim fork (1021 frames, "walk timed out before the last
  waypoint") but arrives in stock Vita3K (P0 baseline, 481 frames) because (H1) the app/route mixes the guest clock
  (simulated by hwsim) with the fixed 1/30 s step, (H2) collision/terrain is not resident in time with slower
  simulated storage, or (H3) steering assumes a frame rate.
- **Test 1 (root cause):** compared player/camera positions per frame. The hwsim run (build 22895ec, PREDICTED), E4's
  two *stock Vita3K* runs on c1e416d (EMULATOR, build/bench/e4_{before,after}_vita3k in E4's worktree) and osk-sim on
  512affb (HOST) are **identical frame by frame**: frame 0 at (20729.3, -45422.2), deflected south-east at frame 64,
  stuck at (21530.8, -45477.5) from frame 71 to the timeout. The P0 baseline that arrived was built on 88e0669, which
  predates R1's static Havok collision (b0bb549). An occupancy probe of the collision world (now `osk-sim --probe`)
  and osk-view renders show what blocks: the first waypoint (20700, -45400) is inside a prop (the player is pushed
  36 units on spawn and stands ~55 units higher), and the first segment runs into a cabbage cart next to the raised
  boardwalk edge east of the blacksmith; the player slides along the cart and wedges between the two.
  **H1-H3 rejected:** the sim path reads no clock (only stats timers and the door-load timeout use osk_time_us); the
  same inputs give the same path on host, Vita3K and hwsim. **Cause: route geometry vs R1 static collision** (an
  engine-side route bug, not a hwsim model issue). The stock Vita3K "16 s" number was from a build without collision.
  **HARDWARE confirms it:** the first engine run on the Vita (bench/hardware/engine_20261208_run1, build 63efb34)
  wedges at the same (21530.8, -45477.5) from frame 71, and its "5 ms game zone in the walk route" is the wedge: the
  `game` zone averages 1.65 ms over frames 0-69 (running) and 5.35 ms over frames 70-1020 (player controller pushing
  into the cart every substep; E4's stuck Vita3K run: 1.31 -> 3.04 ms). With the fixed route the walk's `game` zone
  averages 0.52 ms (EMULATOR) / 0.66 ms (PREDICTED). A wedged player costing ~3.7 ms/frame on hardware is worth a look
  by the gameplay owner (player.c stuck/depenetration path).
- **Implementation:** riverwood_walk re-authored from the probe (A* over 40-unit cells with a clearance penalty,
  simplified to 12 straight segments; `bench/routes/plan_walk.py` reproduces the waypoints exactly), 14 s at 370 u/s,
  start in the street. route.c: walk carrot `lookahead` directive (default 80, was a fixed 200 that cut corners into
  props), `stuck` detector (no 32-unit progress in 3 s ends the route with "walk blocked at X Y", summary
  `tracking.blocked`), settle waits for transition NONE + no collision cell pending (slow-storage guard, H2 made
  impossible rather than just absent), `interior CELL` routes via osk_app_travel (riverwood_interior now runs), Vita
  main demos (autoui / Q2 dialogue_demo.txt) no longer inject input while a route runs.
- **Test 2:** host runs with lookahead 48 / 80 / 140: all arrive, 421 frames (track max 11 / 51 / 79 units).
  Vita3K playlist (all 5 routes) and an hwsim run of the walk route.
- **Measurement** (builds 730c7fa + working tree = this branch's commit; Apple M4 Pro; stock Vita3K ~/vita3k; hwsim fork
  @ 9c336ff9 with provisional coefficients):

| route | label | frames | arrived | path vs host (max xy) | frame avg / p99 (ms) | cpu avg / p95 (ms) | draws | late req | alloc fail |
|---|---|---|---|---|---|---|---|---|---|
| riverwood_walk | HOST | 421 | yes | — | 37.54 / 41.77 (30 Hz sleep pacing) | 0.277 / 0.436 | 1102 items | 0 | 0 |
| riverwood_walk | EMULATOR | 421 | yes | 0.28 units | 33.34 / 37.18 | 4.61 / 6.45 | 1127 | 0 | 0 |
| riverwood_walk | PREDICTED (provisional) | 421 | yes | 0.28 units | 34.12 / 50.05 | 10.95 / 14.06 | 1132 | 0 | 0 |
| riverwood_interior | HOST | 661 | yes | — | 36.79 / 40.47 | 0.188 / 0.374 | 248 items | 0 | 0 |
| riverwood_interior | EMULATOR | 661 | yes | 0.00 units | 33.34 / 36.98 | 2.05 / 3.14 | 272 | 0 | 0 |

  PREDICTED run summary (hwsim-run, whole session incl. boot): GPU-bound, GPU 24.4 ms/frame vs CPU core0 10.7 ms,
  memcard 2229 reads / 100.1 MiB, 2156 storage stalls in 185 frames, main memory peak 198.5/256 MiB. Uncalibrated
  model (T-V2 refit pending): not hardware performance. Raw: build/bench/p2_{host,vita3k2,hwsim}/.
- **Side findings:** (1) A first Vita3K run of this branch was contaminated: Q2's `dialogue_demo.txt` in the shared
  Vita3K ux0 started a scripted dialogue at frame 600 and pressed CROSS/DOWN every 240 frames into route input (DOWN =
  sneak: the walk ran crouched, eye 38 units lower, and diverged by up to 98.7 units). Fixed (demo guard); numbers
  above are from the clean rerun. (2) The new `gpu_alloc_failures` counter (renderer pool full although the residency
  budget allowed the load; previously hidden in `budget_stalls`) is non-zero on riverwood_whiterun_flythrough in
  Vita3K: 739 failures in 648 of 811 frames, GPU pools at 98,193 / 98,304 KB (64 MB CDRAM + 32 MB main). P0's own
  EMULATOR baseline already showed `budget_stalls` 1.0 on every whiterun_plains_vista frame with the pool at 97.9 MB.
  The residency budgets exceed what the gfx pools can hold: a budget/pool sizing task for the gfx/asset owners.
  (3) hwsim runs launched from bench_slice.sh could end after ~5 s: hwsim-run's `--done-files data/opensk/log.txt`
  check matched the previous run's log (ending in "route: all done") before the app rewrote it. bench_slice.sh now
  deletes that log before launching.
- **Decision:** keep the fix. New HOST + EMULATOR baselines **only** for riverwood_walk (route changed) and
  riverwood_interior (new). Other routes not re-baselined: they differ from P0's baselines because of merges since
  then (e.g. bridge_idle, a route this work does not touch: mesh +12.6%, tex +28.3%, GPU pool +15.8%, main memory +25%
  in Vita3K), and flythrough's `alloc_failures` is now non-zero by definition (finding 2). The lead should re-baseline
  them once the wave settles. No hardware claims.

## 2026-12-08 — hwsim calibrated against hardware; engine end-to-end check (PREDICTED, calibrated)
- **Hypothesis:** refitting the hwsim fork to the real calibration run (bench/hardware/hwcal_20261208_121658.json)
  makes it predict the engine's hardware route results.
- **Implementation:** Vita3K-hwsim 648518a0 (T-V2): split VFP register tracking, physically indexed L2, all CPU/kernel/
  thread/memory coefficients and GPU per-draw/discard/submit terms fitted; profile vita-default.json.
- **Measurement:** held-out median error 79.6% -> **10.7%** (n=55, p90 34.6%; GPU 2.5%, CPU 19.2%, memory 11.5%).
  Engine build 63efb34, not fitted to the engine run:

| route | PRED frame / CPU / GPU (ms) | HARDWARE frame / CPU / GPU (ms) |
|---|---|---|
| riverwood_bridge_idle | 33.4 / 9.6 / 23.1 | 43.2 / 8.5 / 44.0 |
| riverwood_walk | 33.4 / 12.6 / 20.2 | 33.4 / 12.1 / 34.6 |
| riverwood_whiterun_flythrough | 33.5 / 10.1 / 23.3 | 38.6 / 12.4 / 36.8 |
| whiterun_plains_vista | 33.4 / 11.1 / 21.7 | 40.6 / 19.4 / 37.6 |

- **Decision:** CPU predictions usable (within ±18% on 3 of 4 routes); **engine GPU predictions are a lower bound
  (0.53-0.63x hardware)**. The model is vertex-bound on our shaders; candidate causes (vertex/fragment stage overlap,
  vertex-cache hit rate on real meshes, per-tile cost of large triangles, indexed constant reads) are probed by
  calibration VPK 0.3.0 (staged on the Vita as ux0:/VitaHWCalibration_030.vpk). Until then, GPU decisions come from
  HARDWARE runs only (T-E5 matrix).
## 2026-12-08 — T-E5: GPU attribution matrix mode, static audit, GPU memory budgets (HOST + EMULATOR; hardware run staged)
- **Hypothesis:** hardware run 1's 35-44 ms GPU frames come mostly from fragment work (alpha-tested fill, lighting,
  texture fetch), partly from the timing method (vblank 2 and an undrained display queue add waits). The 96 MB pools
  are overrun because the residency budgets (48+64+6 MB) exceed them.
- **Implementation:** see docs/perf/E5_GPU_MATRIX.md.
  - `gpu_matrix.txt` mode: 4 fixed poses, 25 variants as gfx debug flags (category skips, cheaper program twins,
    1/4 viewport, 8x8 textures, LOD bias, depth force-store, run-1 timing), clean GPU timing, partial-render depth
    probe, `gpu_matrix.csv` + meta JSON, and `scripts/gpu_matrix_report.py`.
  - `osk_gfx_audit()`.
  - 80 MB CDRAM, with a 72 → 64 fallback.
  - `osk_gfx_suggest_budgets()`: 31/52/5 MB on 112 MB of pools.
  - Residency fix: the texture budget evicts cached meshes that pin textures.
- **Test:**
  - HOST: ctest 49/49 (new case `test_texture_budget_unpins_cached_mesh`, which fails without the fix);
    `bench_slice.sh host --compare` counts are identical to main f5de356 on 4 routes, and the flythrough is within
    streaming noise. The compare FAILs vs bench/baselines happen on main too (baseline drift).
  - EMULATOR: Vita3K, muted, one launch with route.txt (5 routes) + an empty gpu_matrix.txt.
- **Measurement (EMULATOR, correctness only):**
  - The full sequence completed: 5 routes in 152 s, travel out of the inn, then 200 matrix rows in 82 s, ending with
    `gpu_matrix: done`. All twins built. Bridge skip counts: terrain 198, statics 811, actors 65, LOD 33, blended 70,
    discard 402.
  - The depth probe reads 0 for every variant including depth_store (Vita3K does not write depth back). It is only
    meaningful on hardware.
  - Emulator GPU times are not performance (flat_frag comes out slower than baseline).
  - Flythrough GPU memory: main **705 gpu_alloc_failures**, peak 98,215/98,304 KB → E5 **0**, peak 102,116/114,688
    KB. All 5 routes have 0 alloc failures.
  - Residency bug: after the routes, every pose had 106-160 requests stuck behind pinned textures (tex
    53,099/53,248 KB, 6 texture evictions in total). whiterun_vista drew 471 instead of 668 draws, meadow 442
    instead of 1072. After the fix: 0 pending, and the fresh-launch counts exactly (1190/668/1072/1218).
  - Audit: 1 scene/frame; depth has no force load/store; 0 streamed textures without mips or with short chains (the 8x8 built-ins are excluded). When
    CDRAM is full, up to 94 textures (10.6 MB) and 87 meshes (6.8 MB) spill into main memory (peak breakdown in the
    doc).
- **Decision:** merge. Then have the user run the staged VPK (routes + matrix in one launch, ~15 min; instructions
  in docs/perf/E5_GPU_MATRIX.md) and attribute the GPU time from HARDWARE rows before any shading optimisation. The
  CDRAM-only placement trade-off waits for the `tex_tiny`/`tex_lod_bias` hardware rows. No hardware claims.


## 2026-12-08 — HARDWARE run 2: GPU attribution matrix + 5 routes (build fe290ed)
- **Hypothesis:** the ~25-35 ms of GPU time the microbenchmarks could not explain is fragment shading / alpha-test fill.
- **Implementation:** E5 matrix mode (4 poses x 25 renderer variants x 2 passes, 16 GPU-timed samples each, clean timing)
  after P2's 5 fixed routes; CDRAM 80 MB, budgets from pools. Raw + report: bench/hardware/engine_20261208_run2/
  (gpu_matrix_report.md).
- **Measurement (HARDWARE):**

| pose | draws / tris | GPU ms | vertex-bound floor | fragment shading | statics | object LOD | alpha-tested draws (discard instr.) | normal-map programs | terrain | texture bw |
|---|---|---|---|---|---|---|---|---|---|---|
| riverwood_bridge | 1858 / 912k | 68.4 | 46.0 | 9.5 | 49.6 | 12.2 | 28.3 (3.9) | 14.1 | 2.9 | 0.9 |
| whiterun_vista | 673 / 412k | 23.3 | 13.8 | 8.2 | 8.2 | 2.1 | 6.8 (4.5) | 1.0 | 5.9 | 0.8 |
| meadow_grass | 1072 / 424k | 24.8 | 13.5 | 9.1 | 10.8 | 2.5 | 8.1 (5.5) | 2.2 | 3.1 | 1.0 |
| riverwood_overlook | 1218 / 606k | 30.8 | 19.6 | 9.0 | 14.2 | 5.6 | 9.4 (5.4) | 2.9 | 3.5 | 1.4 |

  (costs = baseline minus variant; categories overlap.) Grass, water, specular, terrain layers 2-5, fine mips: each
  <= 2.6 ms. Partial-render probe: the bridge pose overflows the 16 MB parameter buffer (partial render); the
  other poses do not. Run-1 timing method included display waits at some poses (+4.5..6.9 ms) but not at the bridge.
  Routes: GPU 37.5-43.4 ms (interior 30.6 ms at only 90k tris / 273 draws), frame avg 33.4-42.8 ms, 0 GPU allocation
  failures (E5 budgets work on hardware; GPU mem peak 104 MB of 112), CPU 3.7-21 ms.
- **Decision:** hypothesis REJECTED. The slice is **vertex/geometry-bound**: fragment shading is only 8-9.5 ms per pose;
  geometry (statics + LOD + alpha-tested meshes, normal-mapped vertex programs) dominates and grows with triangle count,
  with a parameter-buffer overflow at ~900k tris. Priorities: T-E6 (vertex-cache order, per-mesh LOD, screen-size
  culling, NM vertex shader cost, parameter-buffer size experiment). Not worth optimising now: texture bandwidth,
  terrain splat layers, grass, water. The interior's 30.6 ms at 90k tris needs its own look (lights/fill).

## 2026-12-08 — T-P5: pop-in latency attribution + visible-first streaming (HOST card model + EMULATOR; HARDWARE pending)

**Question.** HARDWARE runs (e7f9d51, `r2_coal_on` / `r2_coal_off`) show big refs (≥ 8 px) on riverwood_approach taking
about 45 frames from visible to drawable, with 209 events of 64 frames or more. IO was busy only 5.8 s of the 22 s route.
Where does the time go?

**Instrumentation.**
- `OskResTimeline` per residency slot: want → issue → io_start → io_done → callback → ready. The stream gives
  `osk_stream_callback_times`.
- Each appear event is split into phases that sum exactly to visible → drawn:
  - `res_queue`: visible → issued;
  - `io_queue`: issued → read start;
  - `io_read`: the device read;
  - `pump`: read end → main-thread callback;
  - `gate`: callback → textures ready;
  - `draw`: ready → the next build.
- Also recorded: cells whose box was in view before their refs were known (`cells_late`), the request lead time and
  scale-in counts.
- New summary blocks `appear_route` (route window) and `appear_phases`. The old `appear` block is unchanged (totals
  since init) so it stays comparable. HOST per-event CSV: `OSK_APPEAR_TRACE`.

**Finding 1: the HARDWARE `appear` block is cumulative since boot.** All routes run in one process on the Vita, and
`approach` is first, so its 45 frames include the boot load at the spawn and the approach teleport. bridge_idle reports
exactly the same numbers (0 new events). Per-route deltas from the HARDWARE run:
- interior +54 big events (~12.6 frames avg);
- walk +18 (~9.7);
- flythrough +127 (**~2.9 frames**);
- vista +23 (~7.2).

The pop-in in motion was already short on HARDWARE. The long latency is the load bursts: start, teleport, and new
areas.

**Finding 2: HOST reproduces HARDWARE.** HOST ran all 6 routes in one process in the HARDWARE order (`OSK_STREAM_SIM=card`,
before the change):

| route (cumulative since boot) | HARDWARE events / avg / big avg fr | HOST events / avg / big avg fr |
|---|---|---|
| approach | 426 / 54.7 / 45.3 | 424 / 69.6 / 62.4 |
| interior | 503 / 49.4 / 40.1 | 501 / 62.4 / 54.6 |
| flythrough | 746 / 34.9 / 29.1 | 713 / 45.5 / 40.6 |

- Event counts match within 5%. The approach histogram has the same shape (≥ 64 frames: HARDWARE 209, HOST 232).
- HOST is ~25-35% slower in frames because the `card` model spends more IO time than the real card: approach IO busy
  7.9 s HOST vs 5.8 s HARDWARE, which matches T-R2's ~1.1 ms per-read fixed cost on HARDWARE vs 3.3 ms in the model.
- The flythrough window is 3.3 frames on HOST vs ~2.9 on HARDWARE.

**Finding 3: the latency is request order inside a saturated burst, not IO capacity.** HOST approach, before:
- Phases of big refs: `res_queue` **2598 ms** (92%), `io_queue` 194, `io_read` 10, `pump` 18, `gate` 8, `draw` 0.1.
- In the first 7 s the card is 97-100% busy. IO time by pak: textures.osk 46% (almost all progressive mip
  *upgrades*; the 16 px sidecar tail is already drawn), meshes.osk 33%, other systems 21%.
- Only 16% of all IO time went to meshes of refs that were on screen and waiting. 17% went to meshes never seen
  waiting: acquired at cell load, but off screen.
- Why:
  - Upgrades of near textures (priority × 0.25) outrank meshes of smaller visible refs.
  - Freshly acquired off-screen meshes count as "touched" in the frame they are acquired.
- T-R2's "not IO-bound" holds for the whole route, but not for the bursts that make up the average.
- Other subsystems (collision 0x7fffff00, scripts, actors, navmesh, cells) outrank every mesh in the stream queue. They
  hold the first ~1.4 s after a cold start. That is gameplay-critical and left as is.

**Hypothesis.** If reads that make an on-screen object drawable go first (ahead of off-screen prefetch and texture
upgrades), burst latency drops to about the time the visible meshes alone need.

**Implementation.**
1. Residency issue order and stream priority (`engine/asset/resource.c`):
   - A non-resident request touched in the current or previous update gets class weight `visible_boost`.
   - Prefetch keeps weight 1 and upgrades 0.25.
   - A new `seen_frame`: an acquire alone no longer counts as visible.
   - Texture upgrades hold at most `max_upgrades_in_flight` = 4 of the 16 in-flight slots.
2. Scale-in (`engine/world/world.c`): the 8-frame T-S1 vertex scale-in now runs only for refs that would pop. That
   means seen while loading, or their cell just became ready in view. Refs whose mesh was already drawable when they
   entered the view (turning, loaded off screen) draw at full size at once. Before, every such ref "grew in".
   - Walk: 52 of 109 scale-ins were of this kind.
   - Interior and vista: all of them were.
3. A/B knobs: `OSK_RES_P5` / `res_p5.txt` ("1 0" = old order) and `OSK_WORLD_FADE_UNSEEN` / `fade_unseen.txt`.
   "Before" below is the same binary with both knobs set to the old behaviour.

**Sweep (HOST approach, card, `boost cap issue`; single runs unless noted).**

| config | big avg fr (since init) | max fr | all-refs window avg fr | low_mip avg | longest incomplete ms |
|---|---|---|---|---|---|
| 1 0 8 (old) | 60.1 | 164 | 79.6 | 155 | 7030 |
| 4 4 8 | 34.5 | 123 | 48.0 | 171 | 5519 |
| 16 4 8 (3 runs) | 26.2-27.0 | 103-105 | 15.4-18.5 | 186-188 | 4628-4651 |
| **64 4 8 (3 runs)** | **26.4-27.9** | **58-76** | **4.6-6.3** | 181-183 | **3778-3837** |
| 16 2 8 / 16 8 8 / 16 0 8 | 25.4 / 26.8 / 27.2 | 89 / 105 / 105 | 13.4 / 17.7 / 17.9 | 175-193 | ~4610 |
| 16 4 16 | 26.7 | 102 | 16.2 | 188 | 4546 |

- **Decision:** `visible_boost` 64, upgrade cap 4. The cap's exact value and `max_issue_per_update` 16 make no clear
  difference.

**Measurement (HOST, `scripts/bench_slice.sh host`, `OSK_STREAM_SIM=card`, each route its own process; mean of 2 runs per
configuration).** The appear columns count since init. The process starts at the route start, so they include the
start-up burst.

| route | appear all avg / max fr | big ≥ 8 px avg / max fr | big window ms (res_q/io_q/read/pump/gate) | longest incomplete ms | complete frames | late | low_mip avg | CPU avg / p95 ms | residency p95 / world p95 ms |
|---|---|---|---|---|---|---|---|---|---|
| approach before | 69.2 / 165 | 61.8 / 140 | 2846 (2595/216/10/18/8) | 7022 | 524 | 38 | 153 | 0.60 / 0.99 | 0.11 / 0.33 |
| approach after | **26.0 / 61** | **25.6 / 55** | **115** (33/42/22/14/4) | **3779** | 604 | 25 | 190 | 0.59 / 1.08 | 0.11 / 0.35 |
| bridge_idle before | 118.1 / 223 | 98.3 / 208 | — (6897, warm-up stragglers) | 8779 | 846 | 11 | 72 | 0.65 / 1.12 | 0.08 / 0.37 |
| bridge_idle after | **54.9 / 95** | **51.6 / 70** | no events in the window | **0** | 901 | 0 | 89 | 0.41 / 0.88 | 0.05 / 0.26 |
| interior before | 50.1 / 93 | 38.9 / 75 | — | 0 | 661 | 0 | 53 | 0.28 / 0.54 | 0.02 / 0.12 |
| interior after | **24.3 / 61** | **22.1 / 29** | — | 0 | 661 | 0 | 53 | 0.17 / 0.35 | 0.02 / 0.07 |
| walk before | 97.2 / 233 | 85.5 / 198 | 3345 (3187/136/5/16/0) | 9164 | 354 | 29 | 59 | 0.66 / 1.11 | 0.12 / 0.29 |
| walk after | **49.1 / 78** | **47.7 / 70** | **79** (18/23/12/24/0) | **152** | 412 | 6 | 80 | 0.63 / 1.03 | 0.12 / 0.31 |
| flythrough before | 76.7 / 223 | 67.4 / 198 | 125 (29/59/12/19/5) | 8781 | 674 | 8 | 109 | 0.71 / 1.34 | 0.13 / 0.54 |
| flythrough after | **36.1 / 81** | **36.2 / 76** | **87** (24/31/11/19/3) | **524** | 716 | 8 | 123 | 0.56 / 1.07 | 0.12 / 0.44 |
| vista before | 52.1 / 147 | 51.1 / 147 | — | 0 | 601 | 0 | 45 | 0.53 / 0.93 | 0.00 / 0.35 |
| vista after | **32.6 / 60** | **32.5 / 60** | — | 0 | 601 | 0 | 47 | 0.45 / 0.76 | 0.03 / 0.27 |

- Placeholder draws, failed reads and alloc failures: 0 in every run. Texture peak is unchanged or lower (approach
  46.1 → 44.9 MB).
- Reads and IO busy are unchanged (−6% to +2%): the same bytes are read, in a different order. The exception is
  vista, 24 → 298 ms, where texture upgrades moved from the warm-up into the window.
- Cell settle p50 on approach: 1040 → 409 ms.
- **Cost:** objects drawn with at least one texture still at its 16 px tail (`low_mip_avg`) rise 0-25% (approach
  153 → 190). Texture sharpness now waits for object presence. Upgrades still run, 4 at a time, and the visible-first
  burst ends sooner.
- CPU frame, residency and world zones are unchanged within HOST noise. The single max spikes (2-17 ms) appear in
  both configurations; they are host scheduling.
- After the change, the phases of a burst-time big ref are spread out (`io_queue` ~ `res_queue` ~ `read` + `pump`).
  No single phase dominates any more.
- In motion (flythrough), every waited big ref was visible from the first build after its cell became ready: the
  remaining pop-in is the detail-ring boundary.
  - `cells_late`: 68 cells, avg 75 ms, in view before their refs were known.
  - Those refs then wait ~90 ms for their mesh.
- HOST playlist in the HARDWARE order (one process, cumulative, after):
  - approach 424 → 442 events, big 62.4 → **25.1** frames;
  - interior big 54.6 → 22.2;
  - flythrough big 40.6 → **17.0**.

**EMULATOR (Vita3K, correctness only; build with the defaults; approach + walk in one process; `stream_sim.txt` "3300
82").**
- 0 placeholder draws, 0 failed reads, 0 alloc failures.
- Approach `appear` 437 events; big ≥ 8 px avg 32.7 frames, max 64 (since boot). Route window big 3.8 frames.
- Scale-ins: 240 started, 19 skipped as unseen (approach); walk 0 started, 12 skipped.
- Window shots at 20 / 26 / 40 s show no white or placeholder objects and sharp near textures.
- Two `not found in any pak` warnings also appear in T-R2.

**Decision: ACCEPTED (HOST + EMULATOR).** Defaults: `visible_boost` 64, `max_upgrades_in_flight` 4, `fade_unseen` 0.

**HARDWARE A/B (lead, after merging; clean build):**
1. `scripts/vita_auto.sh --no-matrix --file res_p5.txt="1 0" --file fade_unseen.txt="1" --tag p5_off`
2. `scripts/vita_auto.sh --no-matrix --no-build --tag p5_on`

Compare per route:
- `appear_route.big_ge8px` and `appear_phases.big_ge8px` (avg_ms and the phases);
- `appear.big_ge8px` (cumulative, comparable with e7f9d51);
- `readiness.low_mip_avg` and `incomplete_ms_max`;
- `cpu`.

The log of run 1 must say `res: visible_boost 1.0, max_upgrades_in_flight 0`. No pak changes.

**Next levers.**
- Cold-start / teleport second: collision, scripts, actors and cells outrank all meshes. Collision near the player is
  needed first, but its outer cells could rank below visible meshes.
- Texture upgrade reads: a tail-first mip order (T-R2) would make them coalesce.
- Ring-boundary pop in motion: a distance-dithered fade-in, or LOD → full-detail cross-fade (renderer).

## 2026-12-08 — HARDWARE full runs 8a/8b (7c9bef2: everything merged through T-P5)

Two unattended routes + matrix runs, back to back. Both completed with no GPU crash, so the intermittent GPU
crash count is now 1 in 5 matrix runs. Data: engine_20261208_1937_7c9bef2_full1 and _1946_..._full2.

| matrix pose (ms) | 8a | 8b |
|---|---:|---:|
| riverwood_bridge | 42.73 | 41.15 |
| whiterun_vista | 22.17 | 22.24 |
| meadow_grass | 21.84 | 21.70 |
| riverwood_overlook | 25.32 | 25.53 |
| riverwood_inn | 16.73 | 16.88 |

The bridge varies 1.6 ms between runs of the same binary. Earlier runs on the bridge: 44.08 (6b), 41.34 (LOD
A/B). Treat bridge deltas under about 2 ms as noise; within a run the matrix spread is under 0.1 ms. The other
poses vary by 0.3 ms or less.

## 2026-12-08 — T-P5 HARDWARE A/B: pop-in latency (8f2e4cd)

Same binary and paks. Off = `res_p5.txt` "1 0" + `fade_unseen.txt` 1 (the log confirms `visible_boost 1.0,
max_upgrades_in_flight 0`). On = the default. Data: bench/hardware/engine_20261208_1923_8f2e4cd_p5_off, bench/hardware/engine_20261208_1928_8f2e4cd_p5_on.

| route | big-object pop-ins (≥8 px): events, avg frames | longest incomplete stretch ms | frame avg / p99 (unsampled) | CPU avg |
|---|---|---|---|---|
| riverwood_approach | 104, **52.8** → 45, **3.33** | 5928 → 471 | 42.51 / 83.41 → 43.14 / 74.26 | 23.92 → 24.12 |
| riverwood_walk | 8, 2.75 → 8, 2.25 | 169 → 135 | 36.02 / 66.69 → 35.16 / 50.09 | 11.96 → 11.81 |
| riverwood_whiterun_flythrough | 130, 2.81 → 134, 2.31 | 969 → 436 | 35.15 / 50.54 → 35.13 / 50.08 | 17.51 → 17.31 |
| bridge_idle, interior, vista | no pop-in events | 0 → 0 | within ±0.8 ms | within ±0.8 |

- **Approach, big objects:** visible → drawable went from 2,122 ms to 124 ms (−94%). The queue wait in our own
  resource queue (`res_queue`) fell from 2,008 ms to 20 ms. Pop-in events fell from 104 to 45, because more
  objects are already resident when they come into view. The ≥2 s bucket went from 59 events to 0.
- **Cost:** draws at the low-res mip tail rose (approach 155.8 → 178.7 per frame, bridge 44 → 75): textures now
  sharpen after the object is present. Frame time and CPU are unchanged within noise.
- HOST matched the direction (37–62% better). HARDWARE gains are larger because the per-route `appear_route`
  isolates each route; the older cumulative `appear` block mixed in the boot load.
- **Decision:** keep T-P5 as the default.

## 2026-12-08 — T-R2 HARDWARE A/B: coalescing off vs on, re-laid-out paks (e7f9d51)

The 7 re-laid-out paks were copied over USB (md5 verified). Runs: engine_20261208_1834_e7f9d51_r2_coal_off
(`stream_coalesce.txt` 0) and engine_20261208_1840_e7f9d51_r2_coal_on. Old-layout, no-coalescing reference:
run 6b (bd4ebda repro).

| route | device reads off → on | IO busy ms | cell settle avg / p90 ms | late |
|---|---|---|---|---|
| riverwood_approach | 1244 → 934 (−25%) | 6153 → 5802 (−6%) | 2437 / 6025 → 2331 / 5799 | 2 → 2 |
| riverwood_whiterun_flythrough | 1336 → 1058 (−21%) | 6569 → 6264 (−5%) | 197 / 454 → 188 / 488 | 0 → 5 |
| riverwood_walk | 77 → 60 | 454 → 433 | 173 / 200 → 167 / 201 | 0 → 0 |

Appear latency for big objects (≥8 px) on riverwood_approach, from visible to drawable, frames at 30 Hz:

| | avg / max frames | incomplete_ms_max |
|---|---|---|
| old layout, no coalescing (6b) | 49.2 / 125 | 6945 |
| new layout, coalescing off | 48.6 / 113 | 6160 |
| new layout, coalescing on | 45.3 / 113 | 5934 |

- **Decision:** keep both (coalescing on by default, new layout). The gains are real but small on HARDWARE:
  −21 to −25% device reads but only −5 to −6% IO busy. The card's per-read fixed cost on these reads is lower
  than the 3.3 ms hwcal random-read figure: 310 fewer reads saved 0.35 s, so about 1.1 ms each. Frame times
  unchanged within noise.
- **The pop-in is not IO-bound.** Big objects still take about 45 frames (1.5 s) on average to appear after
  becoming visible; 209 events took 64 frames or more. On approach, IO is busy for 5.8 s of a 22 s route. The
  remaining latency is in queueing, priority, the mesh → texture dependency chain and the draw gate. That is the
  next pop-in task.

## 2026-12-08 — T-R2 on HARDWARE, first look (aa0a0da, coalescing on, mostly old pak layout)

The planned A/B did not run. WiFi pak upload broke on meshes.osk (Vita FTP measured 3–75 KB/s); only
collision.osk and interiors.osk had the new layout. This run has coalescing on, the {5,8,32} LOD default, and
mostly old-layout paks. It is not a clean A/B. Data: bench/hardware/engine_20261208_1812_aa0a0da_r2_coal_on.
- Coalescing works on hardware:
  - riverwood_approach: 1,001 device reads, of which 147 were merged (359 requests); 49.0 MB read, 0.8 MB of it
    gap bytes; IO busy 5.6 s (about 8.7 MB/s effective). Cell settle avg 2,327 ms, p90 5,705 ms.
  - whiterun_flythrough: 1,125 reads, 162 merged (372 requests); cell settle avg 195 ms, p90 487 ms.
- 0 alloc failures; late requests 1 (approach) and 3 (flythrough).
- **Next:** copy the 7 re-laid-out paks over USB, then run coalescing off vs on (docs/VITA_AUTOMATION.md).

## 2026-12-08 — HARDWARE A/B: LOD switch {5,8,32} vs {8,16,32} (bd4ebda) → new default

Same binary and paks. The control is run 6b (engine_20261208_1747_bd4ebda_repro); the test is
engine_20261208_1756_bd4ebda_lod5832 (`--file lod_switch_cells.txt="5 8 32"`).

| matrix pose | {8,16,32} ms | {5,8,32} ms | Δ |
|---|---:|---:|---:|
| riverwood_bridge | 44.08 | 41.34 | −2.74 |
| whiterun_vista | 22.69 | 22.15 | −0.54 |
| meadow_grass | 22.66 | 21.81 | −0.85 |
| riverwood_overlook | 27.60 | 25.34 | −2.26 |
| riverwood_inn | 17.24 | 16.97 | −0.27 |

| route (unsampled frames) | avg ms | p99 ms | tris |
|---|---|---|---|
| riverwood_approach | 42.41 → 42.48 | 66.76 → 72.86 | 625k → 561k |
| riverwood_bridge_idle | 38.85 → 36.83 | 50.09 → 51.03 | 717k → 655k |
| riverwood_interior | 31.98 → 32.01 | 33.41 → 33.41 | 65k → 65k |
| riverwood_walk | 38.05 → 36.06 | 66.74 → 66.73 | 548k → 478k |
| riverwood_whiterun_flythrough | 35.52 → 35.20 | 58.10 → 50.09 | 505k → 471k |
| whiterun_plains_vista | 38.30 → 39.37 | 64.41 → 58.53 | 521k → 488k |

**Decision:** default `lod_switch_cells` = {5, 8, 32} (engine/world/world.c). GPU time is lower at every pose.
Route averages are lower or within ±1 ms (single runs). T-LOD1's selection invariants hold for any setting
(test_world_lod_select). Not checked: L8/L16 popping in motion; this needs a visual review on hardware or Vita3K
video. `lod_switch_cells.txt` "8 16 32" restores the old setting.

## 2026-12-08 — HARDWARE run 5 (a4bf0af): first unattended run; E6 + S1 + P3 + LOD1 + crash fix

Fully automated with scripts/vita_auto.sh: WiFi deploy, run, collect, import. No crash. Routes, then the matrix,
496.7 s in total; the Vita stayed muted (mute.txt). Data: bench/hardware/engine_20261208_1643_a4bf0af/.
Comparison: run 3 (fe290ed engine, same paks; the full-scene repeat).

**GPU matrix baseline (ms, clean timing)**

| pose | run 3 (fe290ed) | run 5 (a4bf0af) | Δ |
|---|---:|---:|---:|
| riverwood_bridge | 68.19 (912k tris) | 44.51 (747k tris) | −23.7 (−35%) |
| whiterun_vista | 23.27 | 22.59 | −0.7 |
| meadow_grass | 24.87 | 22.52 | −2.4 |
| riverwood_overlook | 30.45 | 27.81 | −2.6 |
| riverwood_inn | — | 17.42 (new pose) | |

- **E6 was predicted at about −11 ms at the bridge (PREDICTED); measured −23.7 ms (HARDWARE).** The bridge counts
  include LOD1's restored distant ground.
- **Per-draw point lights:** `pl_framewide` (the old frame-wide light programs) costs +12.2 ms at the bridge.
- **Mesh LODs:** `mesh_lod_off` costs +6.7 ms at the bridge and +2.3 to +2.8 ms at meadow and overlook.
- **Terrain order:** in this run `terrain_rowmajor` (the pre-E6 terrain index order) was 6.1 ms faster at the
  bridge (spread 0.52) and 0.4 to 1.3 ms slower at the other four poses. **Resolved by run 6b**
  (bd4ebda repro, bench/hardware/engine_20261208_1747_bd4ebda_repro): row-major is +2.83 ms at the bridge, +0.57
  vista, +0.36 meadow, +0.41 overlook, −0.01 inn. Run 5's bridge row did not reproduce, so the E6 order stays.
  Matrix baselines in 6b: bridge 44.08, vista 22.69, meadow 22.66, overlook 27.60, inn 17.24 ms (run 5:
  44.51 / 22.59 / 22.52 / 27.81 / 17.42).
- **Intermittent GPU crash:** run 6 (bd4ebda) hit a GPU crash (psp2core GPUCRASH) in the matrix at
  riverwood_overlook when switching to `pl_framewide`, after all routes completed. The Vita powered off. The same
  binary ran cleanly in run 6b, so it does not reproduce reliably: 1 crash in 3 matrix runs (a4bf0af 0/1,
  bd4ebda 1/2). The dump's GPU_INFO register block is undocumented; the CPU threads show no fault. The dump is
  kept in build/vita_deployed/bd4ebda/. Next step: keep sampling with unattended runs; if it recurs, compare the
  pose and variant.
- **Bridge split:** fragment 9.7 ms, pixel-proportional 13.1 ms, floor 1.05 ms. The vertex-bound floor dropped
  from 46.9 to 29.4 ms (flat_half_res − clear_only).
- **Interior (riverwood_inn):** GPU 17.4 ms; the route is locked at the 30 Hz cap (p50 33.37, p95 33.40). The
  earlier "interior GPU cost" was the display wait.

**Routes (frame ms)**

| route | run 3 avg / p50 / p99 | run 5 avg / p50 / p99 | tris run 3 → 5 | hitches 3 → 5 |
|---|---|---|---|---|
| riverwood_approach | 51.64 / 50.04 / 139.6 | 45.38 / 42.15 / 136.1 | 739k → 624k | 32 → 44 |
| riverwood_bridge_idle | 62.83 / 66.73 / 168.9 | **41.68 / 33.39** / 136.1 | 888k → 716k | 30 → 36 |
| riverwood_interior | 33.37 / 33.37 / 44.6 | 33.70 / 33.37 / 84.2 | 90k → 65k | 0 → 22 |
| riverwood_walk | 42.48 / 33.40 / 101.3 | 40.66 / 33.37 / 130.6 | 625k → 548k | 41 → 63 |
| riverwood_whiterun_flythrough | 40.59 / 33.39 / 100.7 | 37.77 / 33.37 / 123.7 | 645k → 505k | 46 → 48 |
| whiterun_plains_vista | 40.95 / 40.30 / 99.5 | 40.70 / 35.72 / 118.7 | 664k → 521k | 36 → 44 |

- The bridge now holds the 30 Hz cap at the median (p50 33.4 ms, was 66.7).
- **Correction (same day): no tail-latency regression.** The p99 and hitch columns above include the GPU timing
  sample frames (gfx_gpu_timing 30, "clean" method). Each one drains the GPU and costs about 130 ms, and they
  are 1 frame in 30. Without them (summary `hitch_attribution.window_unsampled`, now in the import table):

| route | unsampled avg / p99 / max ms |
|---|---|
| riverwood_approach | 42.50 / 66.77 / 101.98 |
| riverwood_bridge_idle | 38.50 / 50.09 / 58.92 |
| riverwood_interior | 31.98 / 33.41 / 33.85 |
| riverwood_walk | 38.09 / 66.74 / 66.77 |
| riverwood_whiterun_flythrough | 35.23 / 50.09 / 66.73 |
| whiterun_plains_vista | 38.12 / 60.69 / 66.74 |

  The remaining slow frames miss the 30 Hz slot by one or two vblanks (50 or 67 ms): GPU load, not stalls. The
  interior is flat. HARDWARE run 6 (bd4ebda, T-P4 merged) logged only 2 slow stream callbacks (3.0 and 3.6 ms).

## 2026-12-08 — HARDWARE run 4 (f72ad43): crash after riverwood_interior, fixed

Data abort on the main thread when riverwood_walk loaded the exterior after the inn (dump
psp2core-1796707067, module osk text at 0x81009000; resolved against a rebuild of f72ad43).
- **Root cause:** `downgrade_lowest` (T-S1 texture downgrade, engine/asset/resource.c). Its top-8 insertion compared
  the 8th candidate with `cp[7]` while that slot was still unwritten. When the comparison `continue`d, `n` had
  already become 8 but `cand[7]` was never written. The downgrade loop then indexed `R.slots` with stack garbage
  (`cand[7] = 0x820c07c0` in the dump). It needs 8 or more downgrade candidates under texture budget pressure, which
  HOST and Vita3K never reached.
- **Fix:** engine/asset/lowk.h `osk_lowk_insert`, the same pattern as the other top-k scans (compare before
  claiming a slot). Test test_asset_lowk fails on the old code (3,372 failures) and passes on the fix.
- Routes before the crash: riverwood_approach, riverwood_bridge_idle, riverwood_interior completed. Partial data
  was not imported; the full run repeats with the fix.

## 2026-12-08 — HARDWARE run 3: repeat of build fe290ed (not the E6 build)

The new VPK was installed on the wrong storage card, so the Vita ran run 2's engine (summaries and matrix report
build `fe290ed`; installed eboot 403,014 B vs the f72ad43 eboot 466,595 B). Paks were the current ones, including
E6 meshes.osk; the fe290ed engine ignores its LOD table. Data: bench/hardware/engine_20261208_run3_fe290ed_repeat/.

- **Repeatability:** matrix bridge baseline 68.19 ms (spread 0.06) vs run 2's 68.4 ms. Same draws (1858) and
  triangles (912,451). Matrix numbers repeat to within 0.3%.
- **bridge_idle route: run 2 understated it.** Run 3 plays riverwood_approach first, so the bridge is fully streamed
  when bridge_idle starts.

| bridge_idle | frame avg | p50 | p95 | draws | tris | visible objects | refs pending (max) |
|---|---:|---:|---:|---:|---:|---:|---:|
| run 2 | 42.75 | 50.01 | 50.10 | 1100 | 607,945 | 467 | 308 |
| run 3 | 62.83 | 66.73 | 78.70 | 1793 | 888,227 | 864 | 0 |

  Run 3's 62.8 ms is the representative full-scene cost. Other routes are within ±2% of run 2.
- **New route riverwood_approach:** avg 51.64 ms, p95 66.78, p99 139.58, 32 hitches, 16 late requests.
- **Build id fix:** OSK_BUILD_ID was set at CMake configure time and could go stale between re-configures. It is now
  generated on every build (cmake/build_id.cmake → build/*/generated/osk_build_id.h, "+" suffix for uncommitted
  changes).

## 2026-12-08 — T-S1: streaming texture readiness (HOST + EMULATOR; hardware estimate from hwcal 0.3.0, not measured)
- **Hypothesis:**
  - White pop-in comes from refs drawing while their textures are still streaming (white fallback).
  - The slow fill comes from per-texture card seeks (~3.3 ms each, hwcal 0.3.0) and an issue order that keeps
    serving refs that already left the view.
- **Implementation:**
  - Draw gate in resource.c.
  - OSTT mip-tail sidecar `textures_tail.osk`: 6269 tails of 16x16 or smaller, 1.7 MB, read once at init, so every
    texture is usable without a read.
  - Progressive mips: one contiguous read of only the levels the projected size needs.
  - Tail downgrade under budget pressure.
  - Issue order decays with frames since the last touch.
  - 8-frame vertex scale-in for refs of radius 160 or less (no alpha).
  - New route `riverwood_approach`.
  - Storage model `OSK_STREAM_SIM=card` (3300 us + 82 us/KiB per read, fitted to hwcal 0.3.0 random reads), so HOST
    runs see card-like IO.
  - "Before" = the same build with `OSK_RES_LEGACY=1` (no gate, no decay) and no sidecar.
- **Measurement (HOST, osk-sim, OSK_STREAM_SIM=card):**

| route | placeholder draws (frames) | complete frames | longest incomplete streak | appear latency, refs >= 8 px (avg / max frames) | reads (MB) | texture peak | p99 / max frame | residency CPU max |
|---|---|---|---|---|---|---|---|---|
| riverwood_approach, before | 10,989 (290) | 376 / 661 | 13.7 s | 128.8 / 255 | 1,709 (60.7) | 46.2 MB | 41.3 / 43.3 ms | 0.33 ms |
| riverwood_approach, after | **0** | 442 / 661 | 10.8 s | 75.3 / 184 | 1,256 (60.1) | 45.6 MB | 40.9 / 56.1 ms* | 0.20 ms** |
| riverwood_walk, before | 4,830 (173) | 244 / 421 | 13.1 s | 99.6 / 272 | 889 (33.8) | 42.6 MB | 39.7 / 43.8 ms | |
| riverwood_walk, after | **0** | 333 / 421 | 9.5 s | 91.3 / 237 | 525 (32.6) | 44.5 MB | 40.4 / 43.5 ms | |
| riverwood_whiterun_flythrough, before | 11,475 (242) | 518 / 811 | 13.0 s | 123.6 / 296 | 2,388 (62.4) | 62.0 MB | 40.4 / 47.6 ms | |
| riverwood_whiterun_flythrough, after | **0** | 591 / 811 | 11.7 s | 81.0 / 254 | 1,634 (62.8) | 63.0 MB | 41.0 / 44.0 ms | |
| whiterun_plains_vista, before / after | 0 / 0 | 601 / 601 | 0 | 116.7 / 64.1 | 3 / 2 | 28.1 / 28.3 MB | ~40 / ~47 ms | |

  \* That frame had 1.9 ms CPU; it is host pacing, not engine work.
  \** The first run showed one 1.42 ms frame with 4 requests and no tail work. A rerun gave 0.195 ms, so the
  1.42 ms frame is host noise.

  Without the storage model (HOST, approach):
  - Before: 1,517 placeholder draws, 553 complete frames, longest incomplete streak 5.7 s, 1,411 reads.
  - After: 0 placeholder draws, 626 complete frames, longest incomplete streak 0.37 s, 751 reads.
- **Measurement (EMULATOR, Vita3K, correctness only; stream_sim.txt "3300 82"; approach):**
  - Before (legacy): 12,683 placeholder draws (338 frames).
  - After (build 1346dec, rebased on main): 0 placeholder draws, 0 allocation failures, sidecar mounted (6269 tails).
  - Window shots after the fix show no white objects, including mid-stream with 290 pending.
  - The first sidecar also held tails for LOD and tree-billboard atlases. Their 16x16 tails lost the alpha
    cut-outs and drew light horizon quads, so OSK_TEXCLASS_LOD is now excluded.
- **Hardware estimate (from hwcal 0.3.0, NOT measured):**
  - IO for the approach route at 3.3 ms per read plus 82 us/KiB: before ~10.6 s (5.6 s seeks + 5.0 s transfer),
    after ~9.1 s (4.1 + 4.9).
  - With the engine-measured 113 us/KiB: before ~12.5 s, after ~10.9 s.
  - The HOST card-model runs above (13.7 s → 10.8 s longest incomplete streak) are the best current predictor
    of hardware time to complete. No object ever draws white on any path.
  - Remaining fill time is transfer-bound: about 60 MB of mesh and texture payload per approach.
- **Decision:** ACCEPTED.
  - Placeholder draws are 0 on every route.
  - Small-ref appear latency drops 10-40%, the time-to-complete streak drops ~2-4 s, and reads drop 26-41%.
  - Texture peak is unchanged (within 2 MB), and the CPU cost stays within noise.
  - **Next lever:** pak locality ordering by cell plus an IO elevator to coalesce adjacent reads (estimated ~28%
    less IO; needs a meshes/textures re-layout), and lower-detail mesh LODs for distant refs to cut transfer.
  - Verify time to complete on HARDWARE with the riverwood_approach route.

## 2026-12-08 — T-P3: hardware hitch attribution + interior GPU (HARDWARE run 2 analysed offline; fixes HOST + EMULATOR)
- **Hypotheses:**
  1. The route hitches (p99 100-117 ms on HARDWARE run 2) come from streaming / cell work.
  2. gfx_submit spikes are CPU work in the draw loop.
  3. The interior's 30.6 ms GPU at 90k tris / 273 draws is point lights, fog or blended FX overdraw.
- **Analysis (HARDWARE run 2 CSVs + log.txt, offline):** hitch = frame > 1.5 × route median.

| route | median | hitches | GPU-timing sample frames | CPU sim > 12 ms | draw-loop stall (submit > 10 ms) | GPU/display wait | p99 all | p99 without sample frames | hitches without samples |
|---|---|---|---|---|---|---|---|---|---|
| riverwood_bridge_idle | 50.0 | 29 | 29 | 0 | 0 | 0 | 110.4 | 64.7 | 0 |
| riverwood_walk | 33.4 | 34 | 11 | 2 | 7 | 14 | 101.7 | 66.8 | 23 |
| riverwood_whiterun_flythrough | 33.4 | 49 | 18 | 1 | 21 | 9 | 106.6 | 66.7 | 38 |
| whiterun_plains_vista | 40.1 | 37 | 15 | 0 | 22 | 0 | 100.4 | 66.7 | 22 |
| riverwood_interior | 33.4 | 2 | 0 | 0 | 0 | 2 | 44.8 | 33.4 | 2 |

  - **The 100-117 ms p99 is a measurement artefact.** Every 30th frame is a `gfx_gpu_timing` sample: begin_frame
    drains the previous frame and end_frame waits for completion, so the sample frame is serialised. Without those
    frames p99 is 64.7-66.8 ms and the bridge has 0 hitches. Hypothesis 1 REJECTED for the p99.
  - **gfx_submit spikes are GPU backpressure, not CPU work.** corr(gfx_submit, draw_us) = 1.00, sort time is flat,
    and spikes happen only above ~600k tris (vista 700-800k tris: submit p50 34.8 ms; flythrough 800-900k: 34.3 ms).
    No correlation with stream_read_kb, cells_queued, refs_pending, uploads or program changes. sceGxmDraw blocks on a
    full VDM/vertex ring while the GPU is still busy with the previous frame (the bridge pose already overflows the
    parameter buffer). Hypothesis 2 REJECTED → reported to E6 (geometry). New columns `gxm_stall_ms`,
    `stall_gpu_done` and `gpu_busy_at_submit` will confirm on the next run.
  - **Log flushes block the game thread 12-16 ms.** The `[gfx] stats` → `stats2` timestamp gaps are 12-16 ms
    (19.399→19.411, 32.345→32.357, 45.291→45.307 s). Both interior hitches (f261, f561) are exactly 300 frames apart:
    the frame%300 log burst plus a synchronous 16 KB sceIoWrite.
  - **Unattributed CPU spikes are synchronous card reads on the game thread.** Frames whose simulation time is not
    covered by any run-2 zone (8-55 ms; flythrough 47 frames > 5 ms) match the frames where HOST, with the new
    counters, issues synchronous reads:
    - flythrough f104, 116, 130, 239, 269, 270, 440, 449, 469, 652, 659, 677 (55 ms), 694, 729;
    - bridge f87 (42 ms, 195 KB) and f274 (30 ms, 285 KB);
    - interior f40 and f43.

    The other spikes fall in zones run 2 did not record (actors, combat, items, grass, quest); they are now columns.
    Sources (HOST call stacks):
    - cb_register NPC_/RACE row reads on the first sight of an NPC;
    - osk_items_get rows and STRP names (cell setup asks `osk_items_kind` for every ALCH ref);
    - furniture clip loads (40-98 KB × 3 per use, ~7-10 ms each on the card);
    - Papyrus class loads;
    - grass tables on a world change.

    On the card each small random read costs ~3.3 ms (hwcal 0.3.0).
  - **Stream zone spikes** (bridge f36 18 ms, flythrough f20 12.6 ms) are in the stream pump. Reported to S1.
- **Implementation:**
  - **Instrumentation** (cheap, always on; one compare per file call on other threads; ~20 per-frame counters):
    - route CSV columns for the app zones missing in run 2, plus `untracked_ms`, `gpu_sampled`, `gfx_wait_ms`
      (begin/end-frame waits), `gxm_stall_ms` / `_chunks` / `stall_gpu_done` / `max_chunk_us` (32-draw chunks over
      1 ms), `gpu_busy_at_submit`, `programs_created` / `program_ms` (lazy shader patcher), `sync_io` / `_kb` / `_ms`
      (game-thread file IO), `log_block_ms`;
    - a summary `hitch_attribution` block: the window without sample frames, hitch classes and zone stats.
  - **Fixes:**
    - async log writer thread (A/B file `log_sync`);
    - record tables held in RAM (~2.4 MB: whole tables ≤ 512 KB, NPC_ rows 1.1 MB; STRP stays on the card);
    - furniture clips through `osk_stream` (async);
    - `osk_items_kind` reads only the ALCH row;
    - route GPU samples drain the display queue (clean) so they measure GPU time (A/B file `gfx_gpu_timing_raw`);
    - a CSV write buffer (run 2 took ~8 s per route to write ~300 KB).
  - **Matrix:**
    - interior pose `riverwood_inn` (Sleeping Giant Inn 0x133C6, route frame 53 view, 137k tris), with travel in and
      out;
    - variants `no_point_lights`, `no_point_lights_unlit` and `flat_no_blend`.
- **Measurement (HOST, osk-sim, synchronous game-thread file calls per route; before = the counters on the run-2
  code paths, before the fixes):**

| route | sync file calls before | after | frames with sync IO before | after |
|---|---|---|---|---|
| riverwood_approach | 57 | 0 | 17 | 0 |
| riverwood_bridge_idle | 6 (480 KB) | 0 | 2 | 0 |
| riverwood_interior | 10 | 0 | 2 | 0 |
| riverwood_walk | 10 (480 KB) | 0 | 4 | 0 |
| riverwood_whiterun_flythrough | 100 (577 KB) | 0 | 28 | 0 |
| whiterun_plains_vista | 0 | 0 | 0 | 0 |

  HOST frame times are paced by the mock GPU and do not change (p50 37.3-38.1 ms both runs). The fixes remove card
  reads that HOST serves from page cache in microseconds.
- **Measurement (EMULATOR, Vita3K, correctness/counters only):**
  - Routes (interior, then walk):
    - `log_block_ms` 0 on every frame: the frame%300 bursts go to the writer thread;
    - sync IO interior 0, walk 3 calls in 2 frames (quest zone active: Papyrus class loads, not fixed here);
    - interior 269 draws / 88.6k tris, matching HARDWARE 273 / 90k;
    - 0 allocation failures, 0 hitches.
  - Matrix (`gpu_matrix.txt`: riverwood_inn + riverwood_bridge, 6 variants, 1 pass):
    - travel into the inn took 32 frames; settled at 438 draws / 153k tris, 4 point lights;
    - the variants applied (actors_off skips 60 draws, blended_off 37);
    - travel back out took 623 frames, then the bridge pose was measured;
    - `gpu_matrix: done (12 rows)`. EMULATOR GPU ms are not quoted.
- **Interior findings:**
  - **Rooms 0/0 is correct.** The converted cell has no room or portal markers: 5 primitives, all XPRM boxes. The
    new log line reads `world: interior 000133c6: no room culling (5 prims: rooms 0 portals 0 …)`. R1 culling works
    where markers exist (Bleak Falls Temple). Nothing to fix in the culling.
  - **The 30.6 ms is most likely a display wait, not GPU work.** The HARDWARE interior GPU samples are flat at
    31.3-32.2 ms whatever the load (55k-136k tris, 162-417 draws), while frames lock at 33.4 ms with CPU 3.7 ms. The
    run-1/2 sample method did not drain the display queue, so in a vsync-bound scene a sample reads about one display
    interval. The two samples taken right after the log-flush frames (display queue already drained) read 22.8 ms
    (f262) and 14.0 ms (f562). True interior GPU time is therefore probably ~14-23 ms. Hypothesis 3 is untested; the
    next run's clean route samples and the interior matrix pose (point lights, unlit, blended, flat) will settle it.
- **Decision:** ACCEPTED (fixes); HARDWARE confirmation pending.
  - Expected on the next HARDWARE run:
    - window p99 ≈ 66 ms, and less where GPU-bound;
    - no 12-16 ms log stalls;
    - no 8-55 ms sync-read spikes (except Papyrus class loads → Q3);
    - submit stalls unchanged until E6 cuts geometry.
  - Owners: GPU backpressure > 600k tris → E6; stream pump spikes → S1; Papyrus `load_class` on the game thread
    and grass tables on a world change → Q3 / W2.
## 2026-12-08 — T-E6: vertex cost (HOST + EMULATOR measured; hardware ms PREDICTED from hwcal 0.3.0 + run-2 matrix)

Hypothesis: HARDWARE run 2 showed the GPU is vertex-bound (bridge 68.4 ms, vertex floor 46 ms, 912k tris). Vertex time
is proportional to transformed vertices × VS cost (hwcal: shuffled 15.9 vs ordered 5.5 ms; ns/transform ≈
max(11.1, 2.4 + 0.283 × USSE instr)). The run-2 residual fit adds ≈ 14 ns per triangle. Fewer transforms (cache order,
LOD) and cheaper programs cut it.

- **Cache audit (HOST, osk-vcache, cache size assumption FIFO 16; 24/32 and LRU 16/32 also in the JSON).**
  - meshes.osk (7,902 meshes, 14.1M tris), ACMR before → after: 0.925 → 0.892 (exact-weld floor 0.877; FIFO 32
    0.864). Exact weld merged 298,684 vertices.
  - .btr terrain-LOD chunks were unwelded (1.25 → 0.53 vertices/tri possible).
  - Actor paks are already good: actors_npc 0.767, actors_static 0.891, player_skin 0.756, actors 0.759. Weld gains
    only 0.8%, so they are **not regenerated**.
  - Terrain (17×17 quadrant grids): row-major order 1.062. With 4-quad column bands it is 0.664 for any FIFO/LRU
    of 12 or more (−38% transforms).
- **Draw-weighted (HOST, bridge pose, OSK_VCACHE_STATS; VS ms PREDICTED for the HOST scene):** a point light is
  active on every frame.
  - The frame-wide pl variants cost 16.37 ms; per-draw pl variants cost 12.22 ms (−4.15).
  - Adding terrain bands gives 11.68; adding weld gives 11.40.
  - EMULATOR bridge_idle: only 29 of 1,139 draws still use a pl program.
- **Distance / screen size (HOST):** statics sit mostly at 2-8k units and 8-64 px radius.
  - A < 2 px small-object cull saves ~0.6k tris: negligible. Keep min_screen_px = 1.
- **Per-mesh LODs (HOST, osk-sim mock with the gfx selection, 1.0 px, main 96f256e + new meshes.osk):**

| route / pose | tris LOD off → on | saved |
|---|---|---|
| riverwood_approach | 737,339 → 567,856 | −23.0% |
| riverwood_bridge_idle | 596,452 → 510,953 | −14.3% |
| riverwood_interior | 94,091 → 69,918 | −25.7% |
| riverwood_walk | 573,483 → 474,153 | −17.3% |
| riverwood_whiterun_flythrough | 652,144 → 488,109 | −25.2% |
| whiterun_plains_vista | 403,457 → 364,236 | −9.7% |
| pose bridge / vista / meadow / overlook | 635,490 / 409,120 / 424,193 / 603,382 → 546,100 / 368,468 / 312,907 / 475,395 | −14.1 / −9.9 / −26.2 / −21.2% |

  - `OSK_MESH_LOD_PX=0` reproduces the pre-LOD counts exactly (draws and tris).
  - Converter result: 0/1/2 levels on 4,825 / 525 / 2,552 meshes. In the LOD meshes, 4.28M tris → L1 56.4% →
    L2 36.1%.
- **Visual (osk-view, 9 views at 960×544, same pak, LOD off vs 1 px):**
  - PSNR 44.6-54.9 dB; 0.04-0.64% of pixels differ by > 8, and 0.01-0.11% by > 24 (worst: overlook).
  - Crops show the residue is sub-pixel foliage speckle.
  - Two artifacts were found and fixed before publishing:
    - Translucent glow cards vanished. They are now never simplified.
    - Posts lost their baked vertex-colour AO. Normals and colours are now in the simplification metric.
  - Old pak vs new pak with LOD off (weld/order only): PSNR 57-99 dB.
  - Vita3K (overlook capture, LOD on vs off): no artifacts. The difference is cloud animation plus speckle.
- **NM vertex shader:**
  - Applied: one normalisation factor for normal + tangent. litnm_spec_v 69 → 62, litnm_pl2_v 93 → 91,
    litnm_v 51 → 50, litnm_skin_v 107 → 106, litnm_skin_pl2_v 158 → 155. Vita3K before/after on static NM surfaces is
    identical; the remaining diff is clouds and actors.
  - Rejected: a scalar fog varying. VS −1 to −9, but fragment programs +1 to +2 instructions per pixel. Experiment
    rows are in docs/visual/SHADER_STATS.md.
- **Coarser .bto selection (HOST + EMULATOR):**

| lod_switch_cells | bridge tris | overlook tris | vista / meadow tris |
|---|---|---|---|
| 8 16 32 (default) | 546,100 | 475,395 | 368,468 / 312,907 |
| 6 12 32 | 522,656 | 439,368 | 374,256 / 317,518 |
| 5 8 32 | 498,585 | 413,380 | 374,256 / 311,089 |

  - Vita3K at the overlook pose shows floating LOD-block geometry with "6 12 32" (a shard) and "5 8 32" (a band
    across the sky). osk-view does not reproduce it with either pak.
  - **Rejected** until the world/LOD owner fixes block selection at those levels. The override stays available
    (OSK_LOD_SWITCH / lod_switch_cells.txt). Root cause found and fixed in T-L1 (section below).
- **EMULATOR (Vita3K, correctness):** bridge_idle route, 901 frames:
  - Second half: draws 1,139, tris 530,568, pl_draws 29, mesh_lod_draws 376, saved 89,390.
  - 0 hitches, 0 allocation failures, log `mesh LOD threshold 1.0 px`.
  - Vita3K's 3 "write protected region was valid" markers also appear in every other agent's runs.
- **PREDICTED vs the HARDWARE run-2 bridge row (HARDWARE scene = HOST × 1.436: 27 vs 20 ready cells; other poses
  match HOST within 1%):**
  - Per-draw point-light programs: −6.0 ms VS. The pl2 varyings are also gone from most NM draws, part of the
    −14.1 ms no_normalmap row.
  - Terrain band order: −0.8 ms at the bridge, about −0.5 ms at the other poses.
  - Weld / cache order: −0.4 ms.
  - Per-mesh LOD: about 128k HARDWARE tris × 26-32 ns = −3.3 to −4.1 ms at the bridge.
    - Overlook −3.3 to −4.1 ms, meadow −2.9 to −3.6 ms, vista −1.1 to −1.3 ms (of their 13.5-20 ms vertex floors).
  - NM normalisation: −0.1 to −0.3 ms.
  - **Total at the bridge: about −11 ms of the 46 ms vertex floor (68.4 → ~57 ms)**, before any partial-render
    change.
  - About 784k tris remain, and per vertex the output is smaller than with the pl2 programs. The 16 MB parameter
    buffer may stop overflowing.
- **Hardware run to stage:**
  - The gpu_matrix variants `pl_framewide`, `terrain_rowmajor` and `mesh_lod_off` measure each E6 saving directly
    (report lines "E6 ... saved").
  - Run the matrix twice, with `gfx_param_buffer_mb` 16 (default) and 32, and compare the bridge depth probe and
    baseline. If 16 no longer partial-renders with E6, keep 16 (less memory).
  - Route CSVs carry `pl_draws`, `mesh_lod_draws` and `mesh_lod_tris_saved`.
- **Memory:** meshes.osk +4.2% (LOD indices stay resident with the mesh). HOST bridge pose resident mesh
  21.0 → 21.8 MB (+3.8%), inside the 31 MB Vita mesh budget.
- **Decision:** ACCEPTED (meshes.osk republished; default 1.0 px).

## T-L1 distant LOD selection (branch t3/fix-distant-lod-selection)
- **Hypothesis:** the floating shard / sky band seen with coarser `lod_switch_cells` (T-E6) is a selection or
  placement bug in engine/world, not bad data. osk-view placed the same blocks correctly.
- **Root cause (confirmed, EMULATOR):** world.c drew every terrain LOD block (.btr) with `world = NULL`. .btr vertices
  are local to the block's SW corner (osk/world.h), so every selected terrain block was drawn at the world origin,
  i.e. cells 0..L north of Whiterun, with heights from elsewhere. Frustum culling still used the real footprint, so
  junk appeared only when a misplaced block's real location was in view. Coarser settings select L8/L16 blocks
  closer, and their misplaced copies span 8-16 cells at mountain heights: the shard ("6 12 32") and band ("5 8 32").
  osk-view adds the block offset itself (main_view.cpp draw_lod), which is why it never reproduced the artifact.
  With only the matrix fix, Vita3K at the overlook with "6 12 32" loses the shard and the distant range moves to its
  real place.
- **Further selection defects found and fixed:**
  - `lod_block_covered` treated cells outside the converted grid as fully replaced. Every L4/L8 terrain LOD block
    wholly or partly outside the region was hidden, leaving holes in the distant ground. At the overlook this
    included the cells under the camera (y -16..-14).
  - Nothing stopped a coarse block from overlapping loaded cells when the switch distance was below the
    terrain-ring radius. New rule: any block above L4 that overlaps the loaded-cell rect (terrain/detail keep
    regions + prediction) always splits.
  - Splitting could open terrain holes where the children are missing (converter margins). A block is now kept
    whole when any terrain child is missing.
  - LOD frustum culling used the cell-index z range, which is the default land height ±1 cell outside the region.
    .bto mountains rise far above that, so visible blocks were culled. It now uses footprint ∪ mesh AABB
    (`osk_res_mesh_bounds`).
- **Test:** `test_world_lod_select`, on world/lod_select.h (the code world.c runs). 4,000 random cases: default,
  6/12/32, 5/8/32, 0/0/0, 1/2/4, 100/100/100, 4/8/16 and random switch values; dense and sparse terrain. It checks
  exact tiling (every cell covered once), no block above L4 over loaded cells, minimal splits, and no terrain hole
  under a coarser block. `test_world_stream` now checks that LOD draw items carry the block translation. ctest 55/55.
- **HOST triangles, matrix poses** (osk-sim `--pose`, mock submit, frame 300). Old = base cffcbe7 (E6 table;
  overlook re-measured 475,395):

| lod_switch_cells | bridge | overlook | vista | meadow |
|---|---|---|---|---|
| old 8 16 32 | 546,100 | 475,395 | 368,468 | 312,907 |
| new 8 16 32 | 583,993 (+6.9%) | 517,242 (+8.8%) | 400,190 (+8.6%) | 342,858 (+9.6%) |
| new 6 12 32 | 552,227 (+1.1%) | 472,920 (−0.5%) | 388,019 (+5.3%) | 325,793 (+4.1%) |
| new 5 8 32 | 519,767 (−4.8%) | 440,589 (−7.3%) | 388,019 (+5.3%) | 315,228 (+0.7%) |
| new 5 8 32 vs new default | −11.0% | −14.8% | −3.0% | −8.1% |

  - The default rises because terrain LOD that used to be missing (holes outside the region, wrongly culled blocks)
    is now drawn. It is correct geometry, not a regression.
  - "4 8 16" selects exactly the same as "5 8 32" at these poses: the loaded-rect rule sets the floor.
- **HOST triangles, routes** (`scripts/bench_slice.sh host`, route avg; base = cffcbe7 osk-sim on the same data):

| route | base default | new default | new 5 8 32 |
|---|---|---|---|
| riverwood_approach | 568,640 | 603,956 (+6.2%) | 542,104 (−4.7%) |
| riverwood_bridge_idle | 510,953 | 545,663 (+6.8%) | 486,705 (−4.7%) |
| riverwood_interior | 68,607 | 68,443 | 68,460 |
| riverwood_walk | 473,584 | 508,148 (+7.3%) | 447,958 (−5.4%) |
| riverwood_whiterun_flythrough | 488,746 | 515,559 (+5.5%) | 480,712 (−1.6%) |
| whiterun_plains_vista | 364,236 | 382,957 (+5.1%) | 357,857 (−1.8%) |

  - Resident mesh MB at bridge_idle: base 21.8, new 22.8, new 5 8 32 20.1.
  - `--compare`: only riverwood_interior fails (mesh/tex resident +48/+40%). The base commit fails it identically
    (6.6/30.1 MB, unchanged by T-L1): the fe290ed baseline is stale.
- **Optional LOD beyond the grid** (`lod_radius_cells` = 4th override value; default 0 = unchanged). The roots
  only cover L32 blocks over the converted grid, so there is no distant LOD west of x = 0 or south of y = -32.
  HOST cost at radius 48: bridge 639,264 / overlook 586,350 / vista 508,506 / meadow 463,788 with 8 16 32, or
  563,451 / 498,110 / 458,610 / 422,275 with 5 8 32. Not enabled; it is a visual-range vs vertex-budget decision.
- **EMULATOR (Vita3K capture mode, correctness only; `captures/l1_vita3k_*.png` in the data folder):**
  - Overlook, unfixed: "6 12 32" shard and "5 8 32" shards + band reproduced.
  - Overlook, fixed, 8 16 32 / 6 12 32 / 5 8 32: no floating geometry. Coarser vs default: PSNR 36.5-36.9 dB; the
    diff is only cloud animation, an animated sky streak band at the horizon, and detail on the distant range.
  - Bridge xy raised to z 400 (yaw 20): default vs 5 8 32 PSNR 54.7 dB (0.02% of pixels > 8); vs 6 12 32 39.3 dB.
  - The bridge pose at z -3 shows the player's helmet, so it is not usable for LOD.
  - Open, outside T-L1's scope: the vertical streaks at the horizon in the sky band are present before and after,
    animate with the sky, and are not LOD.
- **Decision:** ACCEPTED (fix). **Proposal (not applied):** default `lod_switch_cells` = {5, 8, 32}. It is −4.7 to
  −5.4% triangles on the Riverwood routes vs the old default, while keeping the hole and placement fixes, and has no
  artifacts in Vita3K stills. The default stays {8,16,32} until the lead decides. Motion popping of the closer
  L8/L16 transitions is unverified (stills only), and only a hardware run shows the real vertex-time saving
  (HARDWARE run 2: geometry-bound).

## 2026-12-08 — T-P4: no game-thread sync file reads after init + stream pump spikes (HOST + EMULATOR; HARDWARE pending)

Hypotheses:
1. The sync reads that P3 left open (Papyrus classes, grass tables, M1 magic, water/nav tables) can all be served
   asynchronously or kept resident, with no change to quest, save (STK2) or gameplay semantics.
2. The HARDWARE run-2 stream-zone spikes (bridge f36 18.1 ms, flythrough f20 12.6 ms) are not IO in the pump. They
   are lazy GXM shader-patcher program creation (estimated ~4 ms each from the run-2 log) inside
   `api_mesh_create`, which runs in stream completion callbacks.

- **Before (HOST, base b9d49df, `OSK_SYNC_IO_TRACE=1`).** Game-thread sync file calls from route start, including
  settle/travel frames that the CSV does not record:

| route | CSV frames (P3 counter) | whole run | sources |
|---|---|---|---|
| riverwood_walk | 0 | 36 | grass 17, soundscape 4, Papyrus load_class 15 |
| riverwood_whiterun_flythrough | 1 (f269) | 37 | the same + 1 magic (NPC_ spell list) |
| riverwood_interior | 1 (f47) | 37 | grass 17, soundscape 4, water table 1, nav slot 1, load_class 13, magic 1 |
| approach / bridge / vista | 0 | not traced | |

  EMULATOR before (T-P3 entry above, CSV frames): interior 0; walk 3 calls in 2 frames (Papyrus class loads).
- **Implementation:**
  - **Papyrus:** classes load through `osk_stream` (quest_app class cache) once quest init is done.
    - The VM queues engine calls (attach, event, fragment) per object until their classes are resident, in order.
    - Running stacks that reach a missing class wait (WAIT_CLASS) and re-run the instruction.
    - Save flushes the queue (STK2 unchanged). Load and init stay synchronous (they happen before the mark).
  - **Grass:** the table and meshes load asynchronously at the grass tier (below cells, above textures; first try at
    0x7ffff400 moved down, see below). Grass is parked in interiors.
  - **World and nav:**
    - water table streamed;
    - interior nav cell streamed;
    - worldspace indexes resident, with door-destination worlds prefetched. This was found on EMULATOR: walk after
      interior reopened Tamriel with a 15.5 KB sync read; HOST runs each route in its own process and missed it.
  - **Soundscape:** preloaded at audio init.
  - **Magic:** the RACE spell list is used from the resident table; the NPC_ list is streamed when not resident.
  - **Stream spikes:** 51 (vs, fs, layout, blend) programs are prewarmed in `gfx_programs_init`. The table comes from
    the HARDWARE run 1+2 logs; it takes 1.7 ms on EMULATOR, once.
  - **Measuring and tests:**
    - `sync_io_route` in the summary (whole run) and `OSK_SYNC_IO_TRACE`;
    - ctest `sync_io_real` (walk/flythrough/interior, card model, fails on any call);
    - `test_app_world` asserts 0 calls across door trips.
- **After (HOST, aaa93ee; the final grass-priority and world-index changes re-checked on the routes they affect):**
  - Whole-run game-thread sync calls: 0 on all 6 routes, both default and `OSK_STREAM_SIM=card`.
  - interior → walk in one process: 0 (the old build read 1).
  - flythrough (card): 0. The WhiterunWorld index (10 KB) is prefetched near the gate.
  - The old binary fails `sync_io_real`.
- **Stream zone, HOST (max / p99 ms of `stream_ms` per CSV frame):**

| route | default before | default after | card before | card after |
|---|---|---|---|---|
| riverwood_approach | 0.44 / 0.16 | 0.14 / 0.03 | 0.44 / 0.10 | 0.38 / 0.17 |
| riverwood_bridge_idle | 0.01 / 0.00 | 0.01 / 0.00 | 0.17 / 0.06 | 1.20 / 0.08 |
| riverwood_interior | 0.10 / 0.01 | 0.01 / 0.01 | 0.20 / 0.01 | 0.08 / 0.01 |
| riverwood_walk | 0.11 / 0.02 | 0.26 / 0.06 | 0.66 / 0.12 | 0.21 / 0.04 |
| riverwood_whiterun_flythrough | 1.46 / 0.31 | 0.58 / 0.18 | 1.26 / 0.25 | 0.19 / 0.11 |
| whiterun_plains_vista | 0.01 / 0.00 | 0.05 / 0.00 | 0.01 / 0.00 | 0.23 / 0.00 |

  - HOST cannot show the HARDWARE spikes. With `OSK_STREAM_PROFILE=1`, every completion callback is small:
    on_read_done avg ~2 µs (max 51), on_cell_read 16-19 µs (max 67), grass on_mesh max 80 µs. HOST maxima are
    sub-2 ms noise either way, and the mock GPU creates no programs.
  - Card-model `late` requests (≥ 256 ms) are unchanged within noise. Approach with the same binary gave 98, 113 and
    120 (before: 99). Other routes moved by ±4.
- **After (EMULATOR, Vita3K, all 6 routes in one process, final build):**
  - `sync_io route 0` on all 6 routes (whole run), and `sync_io` 0 on every CSV frame.
  - `programs: 51 of 51 prewarmed in 1736 us`. `programs_created` stays 0 and `program_ms` 0 on every frame of every
    route: no lazy program creation is left on these routes.
  - Stream zone max / p99 (ms): approach 0.88 / 0.28, bridge 0.09 / 0.01, interior 2.57 / 0.10, walk 0.43 / 0.08,
    flythrough 1.38 / 0.48, vista 0.01 / 0.01. EMULATOR timings are not Vita performance, and no EMULATOR before
    exists for this column.
  - 0 late, 0 allocation failures. Walk has 1 hitch (f255: `gfx_wait` 147 ms, CPU 4 ms, an emulator GPU stall).
    The first run's single hitch was on interior instead.
- **Decision:**
  - Hypothesis 1 CONFIRMED: game-thread sync IO after init is 0 on every route (HOST and EMULATOR), and ctest guards
    it.
  - Hypothesis 2 WEAKENED, root cause OPEN. HARDWARE run 3 (merged during this task; same build fe290ed) logs
    program creations 4 at a time within 1-3 ms (≤ ~1 ms each, not the ~4 ms estimated from run 2). Its stream
    spikes moved: approach f27 8.9 ms / f110 8.3 ms with only 58 / 26 KB read, and bridge has none. The run-2/3
    CSVs have no wall clock (`t_s` is sim time), so spikes cannot be matched to log lines.
  - The prewarm stays: 1.7 ms at init, and it removes up to ~1 ms per program from stream callbacks. EMULATOR shows
    `programs_created` 0 on every route.
  - Remaining candidates:
    - a heavy cell's `on_cell_read`: parse + enable + listeners. HOST maxima over 107 cells are parse 0.43 ms,
      enable 0.16 ms and listener 0.16 ms, which could be several ms on the Vita CPU;
    - a queue-lock wait while the IO thread is preempted.
    The pump budget (1.5 ms) cannot split a single callback.
  - **New instrumentation for the next HARDWARE run:**
    - route CSV `stream_max_cb_us` / `stream_lock_us`;
    - `OskStreamStats` `last_pump_lock_us` / `max_lock_us` / `slow_events`;
    - log line `stream: slow callback|lock wait N us (cb ADDR ref ADDR, B, result)` for anything ≥ 3 ms (first
      64). Symbolise with addr − ref + `nm` address of `osk_stream_pump` in the ELF.
    - HOST check: one 6.3 ms `on_cell_read` was logged during a settle once and did not reproduce (host
      scheduling).
    - EMULATOR walk/interior: max callback 0.36 ms, lock wait 0.20 ms.
  - The next HARDWARE run decides between them. If it is cell callbacks, defer cell-ready work to a budgeted
    per-frame queue. The prewarm table needs a refresh when shaders or content add programs; `programs_created` /
    `program_ms` show any that are missing.

## 2026-12-08 — T-R2: access-order pak layout + read coalescing (HOST card models + EMULATOR; HARDWARE pending)

**Hypothesis.** Streaming on the memory card is seek-bound for small reads: a random read costs at least ~3.3 ms,
while sequential reads cost ~0.3 ms + 85 us/KiB (HARDWARE hwcal 0.3.0, both series). Payloads that are used together
lie megabytes apart in converter (key-hash) order. Two changes should cut read count and IO time:
- lay paks out in world first-use order;
- merge near-adjacent queued requests of a pak into one read.

T-S1 estimated −28% IO time from these two changes.

**Measurement method (HOST, osk-sim, mock GPU).**
- Every route runs in its own process: 3 runs per configuration with `OSK_STREAM_SIM=card` and 2 with `cardseq`.
- New per-request IO trace `OSK_STREAM_TRACE=file`, summarised by `scripts/stream_trace.py`.
- New summary blocks:
  - `stream_io`: physical reads, coalesced reads, sequential reads, device KB, gap KB, IO busy time;
  - `cell_settle`: time from a cell's OSKC request until every mesh it acquired is drawable; cells that settled
    during the route.
- **Storage-model fix, applies to before and after alike.** The HOST card model slept after every read, and macOS
  sleep overshoot added 1.8 ms (p50) and 4.2 ms (p90) per read. Modelled IO ran ~30% slow (approach: busy 16.95 s vs
  12.9 s modelled), which also overstates any change in read count. The model now runs on a deadline clock (busy
  13.3 s vs 13.07 s modelled). Card-model numbers from T-S1 and T-P4 are therefore not comparable with these (e.g.
  approach late requests: 98-120 before the fix, 59-63 after).
- New model `OSK_STREAM_SIM=cardseq` (3300,85,300,900):
  - a read that continues the previous one costs 300 us + 85 us/KiB;
  - any other read costs max(3.3 ms, 900 us + 85 us/KiB).
  - It fits both hwcal series within ~6% (64 KiB random: 6.3 vs 6.8 ms). `card` (3300 + 82 us/KiB per read) stays
    the reference.

**Baseline read pattern (HOST trace, riverwood_approach, whole run including init and warm-up):**
- 1,826 reads, 88 MB, 1 sequential.
- Request size p50 21 KiB, p90 139 KiB; 459 requests under 4 KiB (collision 148, meshes 80, actors_npc 69,
  textures 51, cells/OSKX 81).
- Seek distance from the previous read end in the same pak: p50 5.4 MB, 701 seeks of 16 MB or more, 676 pak
  switches.
- By pak: textures.osk 457 reads (40 MB, seek p50 35 MB), meshes.osk 515 (26 MB, seek p50 28 MB), collision.osk 241
  (2 MB), actors_npc_tex 151, world 195.
- Modelled IO: 13.1 s card, 10.7 s cardseq.

**Implementation.**
- `osk-pakorder` (tools/oskc/main_pakorder.cpp):
  - Order: per exterior world, LOD blocks coarse to fine, then cells along a Hilbert curve. Per cell: cell, OSKX,
    terrain, terrain layer textures, then meshes by largest ref radius, each followed by its collision and its
    material textures. Interiors follow by form id. A key is placed at its first use.
  - The order comes from world data only, not from route traces, so the routes are an independent test.
  - `apply` rewrites a pak; `verify` checks byte-identical payloads; `stats`.
  - Format unchanged (OSKP v1, TOC sorted by key); only payload offsets move.
- `scripts/relayout_paks.sh` stages world_tamriel, world_whiterun, interiors, meshes, textures and collision, plus
  textures_tail.osk, which is rebuilt because its entries record source offsets. It verifies everything and
  publishes with `--publish`, keeping `*.pre-r2`. build_data.sh stage 10 runs it; skip with `OSK_SKIP_RELAYOUT=1`.
- Stream coalescing (engine/asset/stream.c):
  - The highest-priority request leads. Queued requests of the same pak join greedily, smallest gap first.
  - A request joins only if:
    - the gap is ≤ 64 KiB and the span ≤ 512 KiB;
    - the bytes the read grows by cost less than the request's own read: ext × 85 us/KiB < max(3.3 ms, 0.9 ms +
      size × 85 us/KiB).
  - At most 32 members per read. The read goes into a 512 KiB bounce buffer and is copied to each destination.
  - Callbacks run in priority order. A member cancelled in flight gets OSK_STREAM_CANCELLED and no copy.
  - A/B switch: host `OSK_STREAM_COALESCE="gap_kib,max_kib"`, Vita `ux0:data/opensk/stream_coalesce.txt` ("0" =
    off).
- Sweep, 1 run each, card model, re-laid-out paks: gap/max 8/256, 32/256 and 64/512. 64/512 was best on all four
  streaming routes (approach settle avg 2985 vs 3065 ms, reads 928 vs 979).
- `OSK_RES_IN_FLIGHT` / `res_in_flight.txt` (measurement knob) tried 32 and 64 against the default 16.
  - Settle improved 3-9%, but late requests rose 3-10× (requests wait longer in the stream queue) and the
    appear latency of refs ≥ 8 px got worse (approach 57 → 61-64 frames).
  - Kept 16.

**Measurement (HOST, route window; mean of 3 runs for card, 2 for cardseq; range in brackets).** "before" = old
paks, coalescing off. "after" = re-laid-out paks, coalescing on (defaults).

| route | model | settle avg ms | settle p90 ms | late | reads | IO busy s | complete frames | incomplete max ms | appear ≥8px avg fr |
|---|---|---|---|---|---|---|---|---|---|
| approach | card before | 3933 (3907-3962) | 9288 | 61 (59-63) | 1354 | 9.8 | 477 / 661 | 9338 | 71.3 |
| approach | card after | **3106** (3032-3148) | **7513** | 42 (30-51) | **966** | **8.2** | 515 | 7684 | 59.2 |
| approach | cardseq before | 2777 | 6687 | 12 | 1302 | 7.4 | 536 | 7393 | 54.2 |
| approach | cardseq after | **2526** | **6232** | 16 | **924** | **6.4** | 549 | 6371 | 49.7 |
| bridge_idle | card before | 9339 | 10181 | 28 | 469 | 3.7 | 813 / 901 | 9968 | 110.1 |
| bridge_idle | card after | 8702 | 9468 | 19 | 345 | 2.8 | 839 | 9200 | 98.2 |
| bridge_idle | cardseq before / after | 7902 / 7678 | 8562 / 8146 | 3 / 1 | 286 / 174 | 1.4 / 0.8 | 874 / 885 | 8299 / 7900 | 86.6 / 75.6 |
| walk | card before | 8360 | 10511 | 61 (54-69) | 565 | 4.5 | 343 / 421 | 9755 | 89.4 |
| walk | card after | 7497 | 9553 | 23 (15-28) | 422 | 3.5 | 352 | 9459 | 82.1 |
| walk | cardseq before / after | 6546 / 5989 | 8742 / 8300 | 8 / 4 | 385 / 258 | 2.1 / 1.5 | 388 / 402 | 8522 / 8010 | 76.2 / 66.9 |
| flythrough | card before | 2301 | 9725 | 33 (23-39) | 1677 | 11.0 | 637 / 811 | 10146 | 76.9 |
| flythrough | card after | 2009 (1832-2124) | 9170 | 15 (10-20) | 1259 | 9.4 | 671 | 9489 | 68.4 |
| flythrough | cardseq before / after | 568 (472-664) / 172 | 531 / 408 | 10 / 8 | 1382 / 1076 | 7.6 / 7.0 | 704 / 706 | 1002 / 936 | 60.9 / 54.3 |
| interior, vista | all | no cell loads during the route | | 0 / 0 | 55-61 / 2 | ≤ 0.8 | 661 / 601 (all) | 0 | |

- Placeholder draws, failed reads and alloc failures: 0 in every run.
- The route-window settle values near 8-10 s are cells requested at route start (the start-up burst). Their p50 is
  what a moving camera sees: approach 1484 → 612 ms (card), 662 → 546 ms (cardseq).
- Flythrough cardseq "before" includes one slow cell: the re-layout-only run gave 179 ms, so most of that
  difference is one outlier, not the change.
- **Contributions, 1 run each.**
  - Coalescing on the old layout (card): approach reads 1094, settle 3164 ms.
  - Re-layout adds ~12% fewer reads on top (966) and slightly better settle.
  - Re-layout alone does nothing under `card` (no sequential discount), and under `cardseq` it is within noise
    (approach 2751 vs 2777 ms). Its value is the extra coalescing it enables.
- **Whole-run trace (including init and warm-up, 1 run each, card / cardseq):**
  - reads −20% to −29% (approach 1826 → 1291, flythrough 2721 → 2149, walk 1429 → 1132);
  - device bytes +1.3% to +2.2% (gaps read);
  - modelled IO (PREDICTED from the hwcal fit): approach 13.07 → 11.43 s card (−12.5%), 10.78 → 9.75 s cardseq
    (−9.6%); walk −7.9% / −6.1%; flythrough −8.5% / −6.8%;
  - seek distance p50 5.4 MB → 2.2 MB.
  - The −28% estimate is not reached for whole runs: the start-up burst is dominated by texture upgrade reads,
    which cannot merge (each reads the tail end of its payload, so neighbours are separated by their unread large
    mips). Actor paks are not re-laid out, and only ~10 requests are queued at a time.
- **Main-thread cost (HOST, stream zone p95 / max ms, 3 runs):** unchanged within noise.
  - approach: 0.08-0.11 / 0.3-1.5 before, 0.08-0.11 / 0.3-0.5 after;
  - flythrough: 0.10-0.14 / 0.7-1.2 before, 0.13-0.14 / 0.3-0.4 after.
  - Bounce copies run on the IO thread. Their Vita cost is unmeasured: ≤ 512 KiB memcpy per merged read into GPU
    memory.
- **EMULATOR (Vita3K, correctness only; staged paks; stream_sim.txt "3300 82"; approach + walk in one process):**
  - 0 placeholder draws, 0 failed reads, 0 alloc failures; sidecar mounted (6269 tails, no stale fallback).
  - Approach: 1325 requests in 996 reads (232 coalesced, 578 members).
  - Window shots at 22, 28, 34 and 48 s are clean (no corrupt geometry or textures).
  - Two `not found in any pak` mesh warnings also appear with the old paks.
- **Decision: ACCEPTED** (HOST + EMULATOR).
  - Coalescing is on by default (64 KiB / 512 KiB).
  - Paks republished in `~/OpenSK-Vita-data` (old ones kept as `*.pre-r2`; every payload verified identical):
    world_tamriel, world_whiterun, interiors, meshes, textures, collision, textures_tail.
  - HARDWARE A/B pending: HANDOFF.md T-R2 has the commands.
- **Next levers:**
  - texture upgrade reads: a tail-first mip order inside the payload would make neighbouring upgrades contiguous
    (format change);
  - re-layout of actors_npc / actors_npc_tex by placement;
  - an IO elevator that orders same-priority requests by offset.

## 2026-12-08 — T-O1: occlusion culling of exterior static refs (HOST + EMULATOR + PREDICTED; no hardware) → rejected as a default, kept opt-in

**Hypothesis.** riverwood_bridge is ≈ 41 ms GPU on HARDWARE and vertex-bound (statics_off ≈ −25 ms, vertex floor
≈ 29 ms). Many static refs (houses behind houses, refs behind hills) are fully hidden. Culling them conservatively
on the CPU within ≤ 1.5 ms/frame (444 MHz) should remove a large share of static vertex work.

**Step 1: depth reference (HOST oracle, what any occlusion scheme could win).**
- New HOST oracle (`engine/app/host/occ_oracle.c`, `OSK_OCC_ORACLE=N`): rasterises every opaque occluder triangle
  (terrain + opaque, non-alpha-tested static submeshes, culled back faces) of the real draw list at 960×544 and checks
  every static ref (all its draws, translucent-only refs included). "hidden" = 0 visible pixels; "exact AABB" = its
  world AABB is behind the depth everywhere (the best an AABB/OBB test can do with a perfect depth buffer).
- Data: live paks + `occluders.osk` built for cells 1,-14..8,-5. Frames: second half of 300 (poses), every 10th route
  frame. Mock GPU tris = all LOD levels as drawn.

| HOST | static draws | static tris | hidden (0 px) tris | exact AABB tris | runtime culled (final table) | false culls |
|---|---|---|---|---|---|---|
| riverwood_bridge | 852 | 229,277 | 41.1% | 28.3% | 2 draws, 617 tris (0.3%) | 0 |
| whiterun_vista | 369 | 142,371 | 37.9% | 16.1% | 0 | 0 |
| meadow | 856 | 126,670 | 33.6% | 12.8% | 0 | 0 |
| riverwood_overlook | 944 | 200,604 | 14.5% | 6.9% | 0 | 0 |
| riverwood_walk (route) | 801 | 220,400 | 42.3% | 26.4% | 10 draws, 1,315 tris (0.6%) | 0 |
| riverwood_approach | 1230 | 282,602 | 25.3% | 13.2% | 1 draw, 40 tris (0.0%) | 0 |
| riverwood_whiterun_flythrough | 1228 | 287,298 | 43.8% | 28.6% | 2 draws, 117 tris (0.0%) | 0 |
| whiterun_plains_vista | 405 | 152,155 | 38.7% | 15.2% | 0 | 0 |

- Even a perfect full-resolution depth buffer hides only 7–29% of static tris with an AABB test. Bridge occluder
  attribution: house ref 00018FE2 alone holds 44% of the hidden tris; terrain alone hides 4.7%.
- Bridge, occluder subsets (exact AABB, HOST): terrain only 4.7%; terrain + coplanar opaque triangle groups ≥ 50×50
  units 15.7%; ≥ 100×100 units 11.7% (`OSK_OCC_PLANAR_MIN`; upper bound of a planar wall-polygon scheme).

**Implementation (conservative, deterministic, offline data).**
- `osk-occluders` (tools/oskc/main_occluders.cpp + occluder_build.cpp) → `occluders.osk` (new contract
  `osk/occluder.h` OSKO v1, `OSK_ASSET_OCCLUDER = 14`):
  - Per static ref ≥ 256 units: voxelise the ref + same-cell neighbour occluders (ESM-vetoed: scripted, enable
    parents, markers, flora, lights, activators, containers, doors without XTEL); flood-fill the solid interior.
  - Pick up to 4 axis boxes inside it, then validate them with rays from rings and exterior voxels. Every box
    sample must be blocked by a front-facing opaque triangle.
  - Each box stores a camera-height slab, a keep-out box, its contributor refs and their allowed LOD error.
- Runtime (`engine/world/world.c` + `world/occlusion.c`):
  - Uses boxes of in-frustum cells only when every rule of the contract holds: the frame ref and each contributor are
    drawn at full scale this frame within the LOD bound (or are frustum-out), the camera is inside the slab, and the
    camera is outside the keep-out box.
  - Rasterises the boxes into a 128×72 inner-conservative depth buffer with 8×8 tile hi-Z, then tests each
    candidate ref's OBB before emission.
- `occlusion_off` gpu_matrix variant; route CSV columns `occ_refs_culled`, `occ_draws_culled`, `occ_boxes`,
  `occ_us`.
- Builder: 72 cells, 1,285 frame refs → 739 with boxes, 2,548 boxes, 290 KB, 125 s wall on 14 threads (HOST).
  - Why the other refs get no boxes: 371 have no solid interior and 165 fail validation.
  - Skyrim houses have alpha-tested roof and window shells, which the GPU does not count as occluding. Their
    interiors are therefore visible from eye level, and only small boxes survive.

**Test.**
- ctest 59/59 passes, including the new `test_occlusion`: buffer exactness cases, plus builder closed / open /
  mirrored / inside-out cubes.
- Fixed during the test: ray/triangle edge rounding let rays slip between two triangles of a closed mesh. It now uses
  a 1e-6 barycentric tolerance, which can only cost boxes.
- Vita build and `check_no_gl.sh` OK.
- Oracle: 0 false culls on all 4 poses and 4 routes, and 0 unverified culls.

**Measurement.**

| HOST, final table, OSK_OCCLUSION 0 → 1 | mock draws avg | occ_us mean / p99 | world_ms median |
|---|---|---|---|
| riverwood_walk | 1133.8 → 1121.6 (−1.1%) | 133 / 549 µs | 0.179 → 0.302 |
| riverwood_approach | 1510.0 → 1509.1 | 150 / 467 µs | 0.200 → 0.321 |
| riverwood_whiterun_flythrough | 1460.4 → 1458.0 | 115 / 533 µs | 0.202 → 0.317 |
| whiterun_plains_vista | 741.5 → 741.5 | 89 / 479 µs | 0.169 → 0.242 |

- HOST riverwood_bridge pose: world build 123 → 215 µs for −3 draws / −625 tris.
- Rejected boxes at the bridge: frustum 279, LOD bound 97, slab 81, off-screen 40; 6 boxes used.
- **EMULATOR (Vita3K, muted; correctness only), gpu_matrix with baseline vs occlusion_off:**
  - riverwood_bridge: 1166 draws / 520,494 tris vs 1168 / 521,111, i.e. 2 draws and 617 tris culled, identical to
    HOST.
  - riverwood_overlook: 1804 / 570,256 both.
  - riverwood_walk and riverwood_approach completed with occlusion on. Walk culled avg 8.2 refs / 12.2 draws (max 117
    draws), approach 0.8 / 0.9, the same as HOST.
  - Only the known three "write protected region" Vita3K lines appeared. Emulator timings are not quoted.
- **PREDICTED Vita CPU:**
  - Method: HARDWARE riverwood_walk `world_ms` median 2.58–2.76 ms (runs 2–5) vs HOST 0.179 ms, so the world code
    runs about ×15 slower on the Vita.
  - Occlusion cost ≈ 1.3–2.3 ms/frame mean and ≈ 7–8 ms at p99. That is over the 1.5 ms budget.
- **PREDICTED GPU win:** ≤ 0.6% of static tris on any route, i.e. < 0.2 ms of the ≈ 25 ms static cost, if vertex
  time scales with tris. That is within the run-to-run noise.

**Decision.**
- **Rejected as a default.** The conservative box method culls ≤ 0.6% of static tris for a PREDICTED 1.3–2.3 ms of
  CPU.
- Occlusion is now **opt-in**: `OskAppConfig.occlusion_on`; osk-sim `OSK_OCCLUSION=1`; Vita
  `ux0:data/opensk/occlusion.txt`. When it is off, occluders.osk is not even mounted, and nothing is published to
  the data directory.
- Kept: the contract, the tool, the runtime path, the oracle and the test, for a future attempt.
- **Ceiling for any AABB-test occlusion scheme at these views** (perfect depth): 7–29% of static tris. The best
  realistic scheme — planar opaque wall polygons extracted offline + terrain, ≈ 12–16% exact at the bridge, less at
  128×72 inner-conservative — is PREDICTED at ≤ 1.5–3 ms GPU at the bridge and less elsewhere.
- Occlusion therefore cannot close the 41 → 33 ms gap on its own. Vertex cost per drawn tri (E6 LOD aggressiveness,
  static LOD switch distances) remains the bigger lever.
- Raw data:
  - HOST: osk-sim stdout (`OSK_OCC_ORACLE`, `OSK_OCC_VERBOSE`) and route CSVs.
  - EMULATOR: gpu_matrix.csv + route CSVs, in the agent scratchpad (not committed; regenerate with the commands in
    HANDOFF.md T-O1).

## 2026-12-08 — T-LOD2: per-mesh LOD threshold (HARDWARE A/B, e3b7ab0)

**Hypothesis.** The vertex floor scales with drawn tris (~26–33 ns/tri on HARDWARE). Raising the E6 per-mesh LOD
threshold from 1.0 px to 2–3 px cuts tris at an acceptable image cost.

**Test.** Three matrix-only runs (`scripts/vita_auto.sh --no-routes --file gfx_mesh_lod_px=N`), same eboot, log line
`mesh LOD threshold N px` checked in each. Results: bench/hardware/engine_20261208_{2003,2008,2013}_e3b7ab0_lodpx{10,20,30}.
Image cost: osk-view at the four exterior matrix poses, 960×544, `--mesh-lod-px 1/2/3`, img-diff (HOST, not committed).

**Measurement (HARDWARE GPU median, mean of 2 passes; baseline_end within 0.05 ms).** These matrix-only runs start
cold, so the bridge scene is 521k tris, not the 683k of the full runs (see T-W3 below).

| pose | 1.0 px | 2.0 px | 3.0 px | PSNR 1→2 / 1→3 (dB) |
|---|---|---|---|---|
| riverwood_bridge | 28.61 ms / 521,111 tris | 27.63 / 491,378 | 27.16 / 471,215 | 42.8 / 37.2 |
| riverwood_overlook | 25.45 / 443,229 | 24.39 / 402,467 | 24.39 / 391,582 | 44.4 / 42.8 |
| whiterun_vista | 22.15 / 389,868 | 21.88 / 376,896 | 21.63 / 362,807 | 52.8 / 48.7 |
| meadow_grass | 21.84 / 314,923 | 21.52 / 295,518 | 21.13 / 285,034 | 51.1 / 45.0 |
| riverwood_inn | 17.09 / 110,654 | 16.76 / 99,352 | 16.47 / 92,893 | — |

- Slope: ≈ 33 ns per removed tri at the bridge (0.98 ms / 29.7k), consistent with the E6 estimate.
- Image: the 1→2 px difference is on silhouettes of mid-distance statics (gate posts, rocks); at 2× zoom 1 and 2 px are
  indistinguishable. 3 px visibly thins the bridge gate post. 1→2 px PSNR is in the range E6 accepted for 1 px vs off
  (44.6–54.9 dB).

**Decision.** Default **2.0 px** (Vita `gfx_mesh_lod_px` default 20; osk-sim mock and the occlusion LOD bound follow).
1.0 px stays available with `--file gfx_mesh_lod_px=10`. 3.0 px rejected (image cost, +0.5 ms more at most).
Not yet checked: LOD switching in motion on the Vita screen (hysteresis 25%, gfx_meshlod.h).

## 2026-12-08 — T-W3: drawn scene independent of camera history (hysteresis cells)

**Hypothesis.** The matrix-only runs above drew the bridge with 1,168 draws / 521k tris (28.6 ms), the full runs
(matrix after the routes) 1,859 / 683k (41–43 ms) at the same pose. Only the bridge pose differs; terrain draws are
equal (198). Cells kept only by `hysteresis` (detail_radius 2 + 1 = 7×7 kept, 5×5 wanted) after the routes stay
C_READY and draw every ref at full detail, and also hide the L4 object LOD block they sit in. So the frame cost
depends on where the camera came from, and in normal play (after any walk) up to 24 extra detail cells are drawn.

**Test (HOST, deterministic).** osk-sim `riverwood_bridge_idle` alone vs after `riverwood_approach` in one process
(same camera 21600 −45600 −3): 1,116 draws / 467 visible objects vs **1,770 / 864** (the HARDWARE full run had
1,794 / 864 on that route). Same mesh residency difference (20.2 vs 27.1 MB).

**Implementation.** `cell_detail_drawn()`: an exterior C_READY cell draws its refs and counts for object-LOD hiding
only inside the wanted squares (camera and prediction, detail_radius). Hysteresis cells stay resident (cheap return,
no IO) and keep drawing terrain. A cell drawn again after a gap resets its per-mesh first-drawable frames and scales
in like a cell that just became ready. `OskWorldStats.cells_ring_hidden`. A/B switch `OskWorldConfig.draw_keep_ring`
(host `OSK_WORLD_DRAW_KEEP_RING=1`, Vita `ux0:data/opensk/draw_keep_ring.txt`) restores the old behaviour.

**Measurement (HOST).** bridge_idle after approach: 1,770 → **1,115** draws (cold start 1,116); with
`OSK_WORLD_DRAW_KEEP_RING=1` 1,770 again. Route set vs baselines: no regression beyond thresholds (vista draws −5.9%).
59/59 tests, check_no_gl OK.

**Measurement (HARDWARE, full run = routes then matrix, 1041b0b, mesh LOD 1.0 px; vs the 7c9bef2 full runs 8a/8b).**
Results: bench/hardware/engine_20261208_2032_1041b0b_w3_on.

| matrix pose (GPU median) | 7c9bef2 full1 / full2 | 1041b0b T-W3 |
|---|---|---|
| riverwood_bridge | 42.73 / 41.15 ms, 1,859 draws, 683k tris | **28.61 ms**, 1,176 draws, 522k tris |
| whiterun_vista | 22.17 / 22.24 | 22.19 |
| meadow_grass | 21.84 / 21.70 | 21.74 |
| riverwood_overlook | 25.32 / 25.53 | 25.36 |
| riverwood_inn | 16.73 / 16.88 | 16.82 |

| route (frame ms) | 7c9bef2 full1 avg / p50 / unsampled avg, p99, max | T-W3 | draws |
|---|---|---|---|
| riverwood_approach | 45.73 / 40.69 / 43.10, 76.12, 86.38 | 42.60 / **33.38** / 39.90, 71.10, 74.20 | 1,580 → 1,506 |
| riverwood_bridge_idle | 39.64 / 33.37 | 37.76 / 33.37 | 1,794 → 1,140 |
| whiterun_plains_vista | 43.05 / 33.42 / unsampled hitches 130 | **34.20** / 33.37 / 6 | 1,736 → 736 |
| riverwood_walk / flythrough | 37.57 / 37.81 | 38.04 / 37.58 | unchanged |

- The approach "unsampled hitches" count rises 89 → 126 only because its median fell from 40.7 to 33.4 ms: the hitch
  threshold is 1.5 × median, so ordinary 50 ms (one missed vsync) frames now count. avg, p99 and max all dropped.
- 0 allocation failures on every route.

**Decision.** Adopted (default `draw_keep_ring` 0). The bridge pose in normal play is now ≈ 28–29 ms GPU at 1.0 px,
under the 33 ms target, and the earlier "41 ms bridge" was this history-dependent extra ring. A same-build A/B
(`--file draw_keep_ring.txt=1`) at HEAD follows.
## 2026-12-08 — T-V3: cheaper static vertex programs (HOST + EMULATOR + PREDICTED; no hardware)

**Hypothesis.**
- riverwood_bridge is ≈ 41 ms GPU on HARDWARE (target 33 ms) and vertex-bound.
- The calibrated vertex model is ns per vertex transform ≈ max(11.1, 2.4 + 0.283 × USSE instr); the knee is
  ≈ 31 instr.
- Every static program was above the knee (37–67 instr). Per-vertex work that only depends on the draw can be moved
  to the CPU, once per draw (~1100 draws):
  - world × viewProj;
  - position dequantisation (scale/bias);
  - moving the sun / ambient / eye into the object's frame.
- Expected: ≥ 7 instr less per program, and ≈ 1–2 ms GPU at the bridge.

**Step 1: which programs transform the vertices (HOST, osk-sim `--pose`, `OSK_VCACHE_STATS`, FIFO-16 post-transform
cache, frames 290–300).**
- vcache stats now simulate the mesh-LOD index range that is actually drawn, so these counts are post-E6.

| HOST pose | draws on the 7 programs | their transforms per frame | share of all VS transforms | top programs (transforms) |
|---|---|---|---|---|
| bridge | 1031 | 488,957 | 90% | lodmsn 185k, foliage 80k, terrain 67k, litnm_spec 62k, litnm 57k, lit 38k |
| overlook | 1089 | 477,774 | 95% | lodmsn 184k, litnm 67k, foliage 67k, litnm_spec 64k, lit 52k, terrain 43k |
| meadow | 985 | 296,520 | 88% | lodmsn 108k, litnm 50k, litnm_spec 46k, terrain 41k, foliage 34k, lit 18k |
| vista | 598 | 369,882 | 95% | lodmsn 145k, foliage 74k, terrain 71k, litnm 70k |

- `lod_v` has no draws at these poses.
- Bridge foliage split (`OSK_VCACHE_SPLIT_SOFT=1`): 35k transforms with soft light, 45k without.

**Implementation (all in engine/shaders + engine/gfx; contract in INTERFACES "Per-draw vertex block").**
- Per-draw block `uDraw[8]` (`uDraw[9]` for litnm_spec_v), built on the CPU (`engine/gfx/gfx_drawblock.h`, NEON):
  - clip rows = viewProj(camera-relative) × [R·diag(S) | T − cam + R·B], so the VS does 4 dot products on the raw
    s16 position;
  - sun and ambient rows in object space (Rᵀ·x / |R|);
  - for spec, the eye in quantised object space.
- litnm / litnm_spec no longer renormalise the normal and tangent. Converter normals are unit length; s8
  quantisation error ≤ 0.7%.
- foliage:
  - the sway phase and displacement are computed in quantised space;
  - the soft-light wrap is a vectorised float2 smoothstep, with wrap clamped ≥ 0 (same result as the old saturate).
- terrain: uv is one planar mad per axis.
- lodmsn: the light direction comes straight from the block.
- The pre-T-V3 programs are kept as byte-identical `*_legacy_v` twins for the A/B:
  - debug flag `OSK_GFX_DBG_VS_LEGACY`;
  - Vita file `ux0:data/opensk/gfx_vs_legacy` (sticky for the run);
  - gpu_matrix variant `vs_legacy`;
  - osk-view `--vs-legacy`.

**Measurement: instruction counts (gxpstat.py on the CMake GXPs; details in docs/visual/SHADER_STATS.md).**

| program | primary instr before → after | secondary | SA | default-buffer bytes per draw |
|---|---|---|---|---|
| lit_v | 37 → 30 | 18 → 14 | 77 → 57 | 48 → 128 |
| lod_v | 37 → 29 | 14 → 10 | 79 → 61 | 48 → 128 |
| foliage_v | 67 → 55 | 23 → 28 | 87 → 75 | 48 → 128 |
| litnm_v | 50 → 34 | 17 → 13 | 77 → 57 | 48 → 128 |
| litnm_spec_v | 62 → 48 | 17 → 14 | 77 → 65 | 48 → 144 |
| terrain_v | 39 → 30 | 14 → 14 | 83 → 59 | 48 → 128 |
| lodmsn_v | 38 → 31 | 28 → 13 | 82 → 62 | 48 → 128 |

Rejected or kept-out experiments are in SHADER_STATS:
- normalising h in spec would cost 3 instr;
- fog (~11 instr) stays because fog power varies 0.3–1.0 by weather;
- half precision changes nothing;
- foliage without soft light would be 46 instr (possible later per-material variant).

**Measurement: PREDICTED GPU saving (vertex model × HOST transforms per program).**

| PREDICTED | VS ms saved (HOST scene) | HARDWARE scene | biggest rows (ms, HOST scene) |
|---|---|---|---|
| riverwood_bridge | 1.36 | **≈ 1.96** (× 1.436 bridge scene factor) | lodmsn 0.367, foliage 0.271, litnm 0.256, litnm_spec 0.244, terrain 0.157, lit 0.068 |
| riverwood_overlook | 1.34 | ≈ 1.34 (E6: other poses within 1% of HOST) | lodmsn 0.365, litnm 0.304, litnm_spec 0.255, foliage 0.227 |
| meadow | 0.87 | ≈ 0.87 | litnm 0.227, lodmsn 0.214, litnm_spec 0.183 |
| whiterun_vista | 1.05 | ≈ 1.05 | litnm 0.315, lodmsn 0.286, foliage 0.250 |

- Bridge: 41 ms → ≈ 39 ms PREDICTED. On its own this does not reach 33 ms.
- lit / terrain / lodmsn now sit at or just above the knee (30–31 instr ≈ 11.1–11.2 ns). Further instruction cuts in
  those programs would save almost nothing under this model.
- What is left above the knee: foliage 55, litnm_spec 48, litnm 34.

**Measurement: CPU cost of the block.**
- HOST: 5.4 ns per draw (Apple arm64 NEON, tests/gfx_test_drawblock.c).
- EMULATOR: Vita3K self-timer 0.69–0.73 µs per draw. This is JIT time and does not predict the A9.
- PREDICTED: ~0.3–0.5 µs per draw on the 444 MHz A9 (~190 compiled instructions, no NEON → core stalls), so
  ≈ +0.3–0.5 ms CPU per frame at ~1031 block draws.
- The real figure is in the HARDWARE log line `T-V3 per-draw block: X us per draw`.
- Uniform upload grows by 80–96 B per draw (≈ 90 KB per frame), against a 4 MB vertex ring.

**Test: correctness.**
- `test_gfx_drawblock` compares the block with the old world-space path. Max error relative to magnitude:
  - clip 2.2e-7, N·L 3.0e-7, ambient 2.4e-7, tangent-space sun 3.6e-7;
  - tangent-space half vector 2.0e-4;
  - NEON vs scalar reference 1.7e-5.
- HOST osk-view at 960×544, new vs `--vs-legacy` (CPU mirror of the shading model), 9 views:
  - PSNR 63.95–94.28 dB, **0.000% of pixels > 8 and > 24**, max diff 1–2 levels;
  - views: bridge_back 71.10, bridge_pose 65.81, mountain_west 73.55, overlook_pose 94.28, riverwood_bridge 70.47,
    riverwood_centre 63.95, riverwood_wide 73.64, valley_west 75.19, whiterun_approach 66.22.
- EMULATOR (Vita3K via scripts/vita3k_run.sh, muted, capture.txt poses, window shots at 50/65 s), new vs legacy:
  - **Bridge**, with the first-person body, NPC and sky masked: 51.56 dB, 0.039% > 8, 0.014% > 24. Same-run noise
    (two shots of one run) is 31.5 / 34.3 dB. Unmasked it is 24.9 dB: animated helmet, NPC and clouds.
  - **Overlook**, unmasked: 45.59 dB, 0.188% > 8, 0.097% > 24. With the sky masked: 47.53 dB, 0.086% / 0.045%.
    Same-run noise is 46.9 dB.
  - The legacy run prewarmed its 12 legacy programs. Both runs were free of errors and settled normally.
- ctest all pass; `scripts/check_no_gl.sh` OK; host + Vita builds have no warnings.

**Decision.**
- **Applied as the default.** The output is equal within float rounding, and the PREDICTED GPU saving is ≈ 2.0 ms at
  the bridge for ≈ 0.3–0.5 ms PREDICTED CPU.
- HARDWARE confirmation, commands in HANDOFF T-V3:
  - matrix `vs_legacy` − `baseline` = GPU saved;
  - log line = CPU cost per draw.
- If the CPU cost on HARDWARE is above ~1 µs per draw, fold the frame terms into fewer NEON ops or build the block
  only on draws whose world matrix changed. Most statics never move.

## 2026-12-08 — T-W3 same-build HARDWARE A/B (bea8a8c, mesh LOD 2.0 px): new baseline

Full runs (routes then matrix), same eboot; B adds `--file draw_keep_ring.txt=1` (pre-T-W3 behaviour).
Results: bench/hardware/engine_20261208_2041_bea8a8c_head_full (A), engine_20261208_2050_bea8a8c_w3_keepring (B).

| matrix pose (GPU median) | B keep ring | **A T-W3 (new baseline)** |
|---|---|---|
| riverwood_bridge | 39.14 ms, 1,859 draws, 625k tris | **27.86 ms**, 1,176 draws, 492k tris |
| whiterun_vista | 22.02 | 21.88 |
| meadow_grass | 21.39 | 21.41 |
| riverwood_overlook | 24.18 | 24.20 |
| riverwood_inn | 17.05 | 16.60 |

| route | B avg / unsampled avg, p99, max / unsampled hitches / draws | A |
|---|---|---|
| riverwood_bridge_idle | 38.22 / 35.46, 51.43, 58.51 / 64 / 1,794 | **34.53 / 32.24, 33.41, 50.05 / 1 / 1,140** |
| whiterun_plains_vista | 39.42 / 36.97, 54.03, 62.35 / 62 / 1,736 | **34.17 / 32.11, 50.02, 50.08 / 4 / 736** |
| riverwood_approach | 40.81 / 38.26, 70.01, 75.97 / 132 / 1,578 | 40.18 / 37.65, 76.00, 77.41 / 104 / 1,504 |
| riverwood_walk | 36.30 / 34.10, 50.08, 66.73 / 22 | 35.62 / 33.41, 50.08, 66.76 / 13 |
| riverwood_whiterun_flythrough | 37.93 / 35.50, 66.73, 91.71 / 47 | 38.04 / 35.70, 66.73, 66.77 / 47 |
| riverwood_interior | 33.70 | 33.70 |

0 allocation failures in both. **Decision: confirmed** (−11.3 ms GPU at the bridge pose in a same-build A/B). All five
matrix poses are now under 28 ms GPU; route frame time is no longer GPU-bound at the bridge. The remaining route
cost above 33.4 ms is in approach / flythrough (streaming bursts; see T-P5 / T-R2).

## 2026-12-08 — T-V3 HARDWARE (c79ae2a, full run; matrix variant vs_legacy = pre-T-V3 static vertex programs)

Results: bench/hardware/engine_20261208_2059_c79ae2a_tv3 (route baseline: engine_20261208_2041_bea8a8c_head_full).

| matrix pose | GPU baseline / vs_legacy (saved) | submit CPU ms baseline / vs_legacy |
|---|---|---|
| riverwood_bridge | 26.53 / 27.84 (−1.32 ms) | 7.92 / 6.75 |
| riverwood_overlook | 22.78 / 24.14 (−1.36) | 7.35 / 6.29 |
| whiterun_vista | 20.91 / 21.84 (−0.93) | 4.22 / 3.58 |
| meadow_grass | 20.59 / 21.50 (−0.91) | 6.51 / 5.42 |
| riverwood_inn | 16.39 / 16.51 (−0.12) | 2.80 / 2.71 |

- PREDICTED was −1.96 ms at the bridge for the pre-T-W3 scene (more draws); −1.32 ms measured on the T-W3 scene.
- CPU: log `T-V3 per-draw block: 1.352 us per draw` (NEON), above the ~1 µs the PREDICTED 0.3–0.5 µs allowed.
  Route CPU avg +0.9 to +1.2 ms (bridge_idle 11.71 → 12.89, flythrough 15.72 → 16.61, vista 7.76 → 8.43).
- Routes vs bea8a8c: unsampled hitches bridge_idle 1 → 0, vista 4 → 1, approach 104 → 73, flythrough 47 → 38;
  approach avg 40.18 → 39.04 ms.

**Decision.** Adopted: the GPU is the critical path (26.5 ms GPU vs 12.9 ms CPU at the bridge), so −1.3 ms GPU for
+1.1 ms CPU is a net win. Follow-up T-V3b: cut the per-draw block build (1.35 µs → < 0.5 µs target).

**Approach route after T-W3 + T-V3 (HARDWARE).** 68 of 94 hitches are `gxm_stall` (GPU back-pressure): sampled GPU
time is 33–35 ms with 2,000–2,400 draws at t = 6–11 s, where the camera is above Riverwood looking down onto the
5×5 detail square. Experiment (HOST, not committed): drawing only the camera's wanted square and not the prediction
square removes up to ~45% of draws at t = 0, 3–5, 8 and 13 s but not at the 6–9 s peak, and the cells entering the
camera square then pop (no scale-in). **Rejected.**

## 2026-12-08 — T-D1-DRAWS: per-draw GPU cost at the approach peak + LOD-block mesh levels (HOST + EMULATOR + PREDICTED; no hardware)

Task id T-D1 from the lead; the T-D1 row in TASK_GRAPH is the pak mount, so this row is T-D1-DRAWS.

**Hypothesis.** At the riverwood_approach peak (t = 6–11 s, HARDWARE 33–35 ms GPU, 2,000–2,400 draws, 600–670k tris)
a large part of the GPU time is fixed per-draw overhead, so fewer draws would cut the `gxm_stall` hitches.

**Measurement 1: per-draw GPU cost from existing HARDWARE data.**
- hwcal `gpu.draws.tiny_uniform_per_draw` (bench/hardware/hwcal_20261208_134710.json, 444 MHz; one uniform write +
  one tiny draw per draw), slope from 1,000 to 4,000 draws:
  - vertex/TA tail (1909 − 1246) / 3000 = **0.22 µs/draw**;
  - fragment part of the tail ((3809 − 1909) − (1970 − 1246)) / 3000 = **0.39 µs/draw**;
  - GPU tail total (3809 − 1970) / 3000 = **0.61 µs/draw**.
  - (The other hwcal file, hwcal_20261208_121658, gives 0.61 µs/draw too.)
- At the approach peak, 2,094 draws (EMULATOR window mean) × 0.61 µs = **1.3 ms ≈ 3.7–3.9% of 33–35 ms**.
  - Real draws also change programs, textures and fragment state, so the per-tile state cost can be higher.
  - Even at 2× (1.2 µs/draw) it is 2.6 ms ≈ 7.5%.
- **PREDICTED:** per-draw overhead is below 10% of the approach-peak GPU time. Cutting draws alone is not the lever.
- The matrix data cannot separate it on its own:
  - `flat_half_res` regressed over poses gives 0.9–3.3 µs/draw;
  - route sampled frames give 0.75–3.6 µs/draw.
  - In both, draws, tris and covered pixels grow together, so the bootstrap intervals are wide.
- New matrix variants measure it directly on HARDWARE (same scene, same pixels, one changed term each):

| variant | flag | what changes | reads |
|---|---|---|---|
| `draw_dup` | DRAW_DUP | after every world draw, a new vertex block + one degenerate 3-index draw (`g_gfx.zero_idx`, rejected before raster) | pure fixed per-draw cost: (draw_dup − baseline) / extra draws |
| `draw_split` | DRAW_SPLIT | every world draw split into two draws over its index halves (new block before the second) | per-draw cost with the real state + vertex stream; the split re-transforms the vertices the halves share (log: `split verts … shared …`) |
| `draw_cpu_pad` | DRAW_CPU_PAD | only the CPU half of draw_dup (block built into scratch, no GXM call) | control: CPU-side cost of the extra block |

- `gpu_matrix_report.py` prints, per pose, `T-D1 per-draw GPU: X us/draw` = (variant − baseline) / (extra draws) from
  the CSV, and the cost extrapolated to that pose's draws (ms and % of baseline).
- EMULATOR check of the variants (approach_peak pose, timings not quoted):
  - baseline 2,151 draws / 621,766 tris;
  - draw_dup 4,302 draws (2,151 extra);
  - draw_split 4,298 draws (2,147 extra; 677,137 split verts, 10,161 shared = 1.5%);
  - draw_cpu_pad 2,151 draws;
  - tris unchanged in all of them.
  - Only the 3 known Vita3K "write protected region" lines appeared.

**Measurement 2: what the approach peak is made of (HOST mock submit, settled pose 14931 −48534 895 yaw 62 pitch −5,
`scripts/draw_dump_report.py`).**

| part | draws | tris |
|---|---|---|
| refs (mesh LOD 0/1/2 = 540/391/858) | 1,789 | 327,136 |
| LOD blocks (.btr/.bto, drawn at full detail before T-D1) | 99 | 196,183 |
| terrain | 114 | 58,368 |
| total | 2,002 | 581,687 |

- 792 draws (40%) have ≤ 64 tris, together 21.5k tris (3.7%).
- Submit-order changes: material 642, texture 260, program 48, state 54.
- Merging refs per cell + pass + program + state + textures is bounded at 1,789 → 371 draws. That needs pre-transformed
  static batches (memory) and at 0.61 µs/draw saves at most ~0.9 ms. Not pursued.
- Size cull 1 → 4 px removes 151 draws and 13k tris (≈ 0.1 + 0.3 ms PREDICTED) and drops visible small objects.
  Rejected.
- The 99 LOD-block draws are 34% of the tris with 5% of the draws, and they had no mesh LOD levels: `osk-mesh` skipped
  LOD meshes in the simplifier. That is the cheapest real lever left after T-O1, T-W3, T-LOD2 and T-V3.

**Implementation (LOD-block mesh levels).**
- `osk-mesh --lod-blocks` (tools/oskc mesh.cpp / main_mesh.cpp):
  - adds 2 mesh LOD levels (v1.5 per-mesh LOD tables, same format as refs) to the .btr/.bto LOD-block meshes;
  - target 80% / 60% of the indices;
  - `meshopt_SimplifyLockBorder` on terrain blocks (.btr), so block edges stay watertight with their neighbours;
  - a level is kept only if it saves ≥ 5%.
  - Sweep at the approach peak: 50%/20% was never selected at 2 px (level-1 error 5–12 px); 70%/45% and 85%/70%
    saved less.
- `scripts/build_lodblk.sh` builds a separate overlay pak `meshes_lodblk.osk` with only those 668 meshes.
  - Default output ~/OpenSK-Vita-data-td1; the script refuses ~/OpenSK-Vita-data.
  - 92.7 MB; levels 0/1/2 = 2/2/664 meshes; level 1 = 80.4% and level 2 = 61.0% of the tris.
  - Vertex, submesh, material and base-index data are byte-identical to meshes.osk (all 668 checked); only the LOD
    table is new.
- app.c mounts `meshes_lodblk.osk` after `meshes.osk` when it exists (last mounted wins); log
  `app: mounted …meshes_lodblk.osk (LOD block levels)`. Without the file nothing changes.
- gfx selects block levels with the same 2 px rule as refs (`gfx_meshlod.h`).
- **A/B switch:**
  - debug flag `OSK_GFX_DBG_LODBLK_LOD_OFF` (1u << 29): LOD blocks at level 0 (pre-T-D1);
  - Vita file `ux0:data/opensk/gfx_lodblk_off` (sticky for the run; log `diag: T-D1 LOD blocks at full detail`);
  - gpu_matrix variant `lodblk_lod_off` (report "saved" row);
  - host `OSK_LODBLK_OFF=1` (osk-sim mock);
  - `osk-view --mesh-overlay PATH --lodblk-off`.
- `OskGfxExtraStats` adds `lodblk_lod_draws` and `lodblk_tris_saved`; the matrix log prints them.

**Test.**
- Host + Vita builds; ctest 60/60; check_no_gl OK.
- HOST poses (osk-sim mock, 240 frames, LOD blocks on / off):

| pose | tris on / off | Δ tris | image (osk-view on vs off) |
|---|---|---|---|
| approach_peak | 547,067 / 581,687 | −34,620 (−6.0%) | identical |
| riverwood_bridge | 463,738 / 490,034 | −26,296 (−5.4%) | identical |
| whiterun_vista | 357,382 / 375,047 | −17,665 (−4.7%) | 59.0 dB, 1.18% px differ (faint distant terrain shading) |
| meadow_grass | 280,211 / 295,823 | −15,612 (−5.3%) | 73.1 dB, 0.019% px |
| riverwood_overlook | 376,319 / 399,827 | −23,508 (−5.9%) | 59.4 dB, 0.10% px |

- Draw counts are unchanged at every pose.
- HOST routes (osk-sim, route avg of mock submit):

| route | tris on / off (no overlay) | Δ |
|---|---|---|
| riverwood_approach | 452,803 / 477,191 (477,335) | −24.4k (−5.1%) |
| riverwood_bridge_idle | 431,851 / 456,335 (456,335) | −24.5k (−5.4%) |
| whiterun_plains_vista | 327,912 / 340,735 (340,735) | −12.8k (−3.8%) |
| riverwood_whiterun_flythrough | 406,895 / 422,889 (422,762) | −16.0k (−3.8%) |

  - `OSK_LODBLK_OFF=1` matches the run without the overlay within 0.03% (streaming timing), so the switch is a
    faithful A/B.
  - Mesh resident +2.5–3.0 MB with the overlay (approach window 25,140 → 28,180 KB; bridge 20,163 → 22,662;
    vista 14,887 → 16,974; flythrough 31,324 → 34,489 avg). That is inside the 31,744 KB mesh budget (EMULATOR
    matrix: 23,957 KB at approach_peak).
- EMULATOR (Vita3K via scripts/vita3k_run.sh, muted; device code path; counts only):
  - approach route, t = 6–11 s window (151 frames):
    - lodblk on: 2,094 draws, 603,760 tris, max 644,500;
    - `gfx_lodblk_off`: 2,094 draws, 639,798 tris, max 681,599;
    - Δ −36.0k tris (−5.6%).
  - Matrix approach_peak: `lod-block level draws 27, tris saved 34,620`, the same as HOST.

**PREDICTED hardware.**
- Cost per triangle: 21–24 ns.
  - 21 ns/tri from the HARDWARE `mesh_lod_off` variant;
  - 24 ns/tri from HARDWARE `lod_off` (3.80 ms / 155.8k LOD tris, including their fill).
- Saving: approach peak −36k tris → **−0.76…−0.86 ms GPU (~2.3–2.5% of 33–35 ms)**; bridge −0.55…−0.63 ms; overlook
  −0.49…−0.56; vista −0.37…−0.42; meadow −0.33…−0.37.
- No CPU change (same draw count; level selection is the existing per-draw rule).

**Decision.**
- Per-draw overhead is **not material** (PREDICTED ≈ 1.3 ms ≈ 4% at 2,094 draws). The `draw_dup` / `draw_split`
  variants confirm or refute that on HARDWARE.
- The LOD-block levels are a small, image-neutral GPU cut (−0.8 ms PREDICTED at the peak). Kept as an opt-in overlay
  pak until HARDWARE confirms it.
- The approach peak is 600k+ tris and alpha-tested foliage. The HARDWARE matrix puts `no_discard` at −5 to −6 ms, so
  the next real lever is fragment cost of alpha-tested draws (e.g. front-to-back order inside the alpha-test pass,
  or fewer discard layers), not draw count.

## 2026-12-09 — Unattended-run "hangs" were Vita auto-standby (not an engine bug)

From 21:41 on 2026-12-08 every unattended run stopped ~13 s after launch, whatever the pose (approach_peak,
riverwood_bridge, a3826f7 and later builds alike): log.txt and the new heartbeat.txt stopped together, the
high-priority watchdog never fired, no psp2core was written, a second `launch` did not restart the app (still
alive, suspended), and the Vita stayed reachable. The last run that power-ticked ended ~21:07; the Vita's shortest
auto-standby is 30 min; the engine's first `sceKernelPowerTick` came at frame 300 (the freezes were at frame ~133).
vitacompanion's `nosleep` is off until `nosleep on` is sent (VITA_AUTOMATION.md wrongly said it was on).
**Fix (abdec76):** vita_auto sends `nosleep on` + `screen on` before every launch; the engine ticks at boot, every 60
frames and every 5 s from the unattended heartbeat thread. The next run passed the old freeze point and completed.
Runs engine_20261208_{2147,2156,2203,2226,2247,2319,2354}_* and engine_20261209_0010_* are these suspended runs (no
measurements). The watchdog (main loop stuck 45 s → deliberate fault → psp2core with all threads, vita_core.py --all)
and heartbeat.txt stay for unattended runs.

## 2026-12-09 — T-D1 per-draw GPU cost (HARDWARE, abdec76, matrix-only)

Results: bench/hardware/engine_20261209_0048_abdec76_td1_matrix. No meshes_lodblk.osk on the Vita (lodblk_lod_off =
baseline, as expected).

| pose | baseline GPU | draw_dup (+1 empty draw per draw) | draw_split (each draw in two) | draw_cpu_pad (CPU only) | drift |
|---|---|---|---|---|---|
| approach_peak (2,154 draws, 656k tris) | 36.52 ms | 33.26 (−1.51 µs/draw) | 35.30 (−0.57 µs/draw) | 36.38 | +0.04 |
| riverwood_bridge (1,168 draws, 483k tris) | 28.32 | 31.23 (+2.49 µs/draw) | 32.30 (+3.41 µs/draw) | 26.87 (−1.45) | −1.44 |

- The estimates disagree in sign between poses, and at the bridge the CPU-only control moves GPU time by as much as the
  drift: the GPU timestamps also follow CPU submit pacing (submit 8 → 10.7 ms, 13.7 → 21 ms with the extra draws).
  A stable per-draw cost cannot be read from this method. Upper bound: ~10–14% of bridge GPU time; at approach_peak
  doubling the draws did not raise GPU time.
- approach_peak (static pose) is 36.5 ms GPU, over budget; `flat_half_res` gives 24.5 ms, so ~12 ms scales with
  pixels/fragment work. The fragment side (alpha-tested foliage: HARDWARE `no_discard` −5 to −6 ms earlier) is the
  lever there, not draw count.

**Decision.** Draw-count reduction is not pursued for now. The T-D1 probes stay in the matrix (off by default). The
LOD-block levels (meshes_lodblk.osk, PREDICTED −0.8 ms at the peak) are still unmeasured: they need the 92.7 MB overlay
copied by USB.

## 2026-12-09 — T-F1 alpha-tested pass order + depth prepass (HARDWARE, WIP branch t3/alpha-tested-foliage 49bf0a7): rejected; overnight session was slow

The T-F1 agent was interrupted twice (host sleep, then an API stall); its WIP (2 commits) has gpu_matrix variants for
an A/B: default = alpha-test pass in 64 distance bands front-to-back (`gfx_at_sort.txt`), `at_state_order` = the
pre-T-F1 key (state order), `at_prepass` = depth-only punch-through prepass + depth-EQUAL opaque twins.
Results: bench/hardware/engine_20261209_0636_49bf0a7_tf1_wip.

| pose | bands (default) | at_state_order | at_prepass | no_discard | discard_off | drift |
|---|---|---|---|---|---|---|
| approach_peak | 31.83 ms (prog 89 / tex 903) | 31.90 (52 / 719) | 41.16 (+9.3) | 23.02 (−8.8) | 21.03 (−10.8) | +0.03 |
| riverwood_bridge | 26.47 (74 / 771) | 26.32 (38 / 658) | 32.13 (+5.7) | 19.96 (−6.5) | 17.53 (−8.9) | −0.03 |
| riverwood_overlook | 22.89 (37 / 455) | 22.85 (22 / 377) | 26.25 (+3.4) | 18.21 (−4.7) | 16.02 (−6.9) | +0.02 |

- Order inside the alpha-test pass: no GPU effect (±0.15 ms), +0.4 ms submit CPU and ~2× program/texture changes.
  **Rejected.** Depth prepass: +3.4 to +9.3 ms (doubled vertex work and draws). **Rejected.** The branch is not merged.
- The `discard` cost itself is real (no_discard −4.7 to −8.8 ms); cutting it needs fewer alpha-tested fragments
  (distant foliage handling), not ordering.

**Session effect (important for older numbers).** `at_state_order` reproduces the pre-T-F1 state counts exactly yet
approach_peak measures 31.9 ms here vs 36.30 / 36.52 ms in engine_20261209_0116_abdec76_peak_allvars and
engine_20261209_0048_abdec76_td1_matrix (same scene: draws, tris, state changes identical). The bridge agrees with
the 2026-12-08 20:59 run (26.5) but was 28.3 at 00:48. The Vita ran out of power after those overnight runs (the user
reported it "back on"), so the 00:48–01:16 runs were most likely on a nearly flat battery: their absolute ms are
~1.8–4.5 ms high; their within-run deltas still hold. **approach_peak is ≈ 31.9 ms GPU, under the 33 ms budget.**
Keep the Vita on the charger for absolute numbers; always compare within one run.

## 2026-12-09 — Baked original HUD on HARDWARE (same-build A/B, 70565ab)

Hypothesis: the baked HUD (hud.osk art + glyph quads on the text pass) costs < 0.5 ms on the Vita.
Runs: bench/hardware/engine_20261209_0736_70565ab_hudart (baked HUD) then engine_20261209_0741_70565ab_hudrect
(`hud_rect.txt=1`: old rect HUD), same eboot and session, back to back. engine_20261209_0732_211a80d_hudart is the
first baked-HUD run (approach 82 → 89 unsampled hitches across the 211a80d/70565ab pair: run-to-run noise).

| route | avg ms art / rect | unsampled avg art / rect | unsampled hitches art / rect |
|---|---|---|---|
| riverwood_approach | 39.32 / 38.62 | 36.78 / 36.08 | 82 / 66 |
| riverwood_whiterun_flythrough | 36.91 / 36.19 | 34.54 / 33.88 | 43 / 28 |
| riverwood_walk | 35.15 / 35.15 | 32.98 / 32.94 | 13 / 9 |
| riverwood_bridge_idle | 34.50 / 34.50 | 32.23 / 32.23 | 0 / 0 |
| riverwood_interior | 33.53 / 33.59 | 31.84 / 31.91 | 0 / 0 |
| whiterun_plains_vista | 33.98 / 33.98 | 31.95 / 31.94 | 1 / 0 |

Measurement: no cost where the GPU has headroom (bridge, interior, vista identical); +0.7 ms avg on the two GPU-bound
routes (approach, flythrough), where every extra blended pixel lands on a frame already over budget. Run order is not
counterbalanced (art ran first), so part of it may be drift. Decision: keep the baked HUD (the goal requires the
original look); its cost goes into the T-SPIKE frame-cost governor budget rather than a HUD cut. Follow-up: trim the
art quads (the compass frame and meter backgrounds are mostly transparent texels).

## 2026-12-09 — Actors grounded on the walkable surface they stand on (HOST)

Hypothesis: NPCs "clip into the ground" because `ground_z` took the terrain height first, so an actor standing on a
plank walkway, dock, bridge or porch was put on the terrain under it; and placed actors whose floor streamed in later
were never re-grounded.
Implementation (engine/actor/actor.c): `ground_z` casts down from 32 units above the feet and takes the first walkable
hit (normal z > 0.5; steep hits such as rails are skipped, up to 3), with the terrain height (only if not above the
step) as the fallback. Standing actors (idle / face / turn, no path, no furniture, no combat) re-probe once a second,
staggered; near their placement spot they probe from the placed z. The 48-unit snap limit stays (64 pulled Alvor off
his forge platform: test_actor_data caught it).
Measurement (new ground audit: every 30 frames, a ray 40 up / 80 down per actor; `OskActorStats.ground_*`,
`OSK_GROUND_AUDIT=1 osk-sim --data ~/OpenSK-Vita-data/ --frames 1800`, Riverwood spawn):

| | actor checks | sunk > 2 units | floating > 4 units |
|---|---|---|---|
| before | 492 | 168 (max 37.8) | 21 |
| after | 476 | 4 (max 36.4) | 0 |

The 4 left are single-sample transients (an actor stepping off a walkway edge), each seen once in 60 samples.
Cost: one extra ray per standing actor per second plus one audit ray per actor per 30 frames (stats only).
Decision: keep. HARDWARE check pending in the next run (look at Riverwood's sawmill walkway and the bridge).

## 2026-12-09 — T-SPIKE: frame-time spikes (hitch attribution, frame-cost governor, sliced grass builds; HOST + EMULATOR + PREDICTED; no hardware)
Branch `t3/reduce-frame-hitches` (base 3c15417). No new HARDWARE numbers: everything measured below is HOST or
EMULATOR; HARDWARE effects are PREDICTED with the method stated.

**Hypothesis.** After T-P3/T-P4 (async log, no game-thread sync IO, prewarmed programs), the remaining hitches are GPU
over-budget frames, not CPU events. A per-frame cost governor that drops the smallest objects first should remove
most of them. Slicing grass chunk builds should remove the largest CPU spike that is left.

**Attribution (HARDWARE c79ae2a route CSVs, unsampled frames; hitch = frame > 1.5 × median; route.c classes).**

| route | unsampled hitches | gxm_stall | gpu_wait | other | cpu_sim / sync_io / log_write / program | GPU-sample frames (excluded) | what they are |
|---|---|---|---|---|---|---|---|
| riverwood_approach | 73 | 68 | 3 | 1 | 0 / 0 / 0 / 0 | 22 | 55–72 ms frames at t = 5–10 s, 2,000–2,400 draws / 580–680k tris: sceGxmDraw blocks with the GPU still on the previous frame |
| riverwood_whiterun_flythrough | 38 | 6 | 22 | 1 | 0 | 27 | 50 ms frames (vsync quantisation) at 1,500–1,900 draws / 480–560k tris |
| riverwood_walk | 12 | 0 | 12 | 0 | 0 | 14 | same 33/50 alternation as the flythrough |
| whiterun_plains_vista | 1 | 0 | 1 | 0 | 0 | 20 | — |
| riverwood_bridge_idle | 0 | — | — | — | 0 | — | fixed 1,140 draws, model 33.5 ms |
| riverwood_interior | 0 | — | — | — | 0 | — | — |

- CPU zone maxima on the same run (relevant for 40/60 fps, not hitches at 30): grass 10.4 ms (flythrough, a whole
  chunk build), world 5.5, actors 3.2, stream 2.4, residency 1.75, quest 1.7.
- Cost model (113 route GPU samples, interior excluded): `scene_ms = 7.2 + 8.54 µs × draws + 35.4 ns × tris`, rms 1.89 ms.
  It predicts the matrix poses within 2 ms: approach_peak 48.8 vs 46.9, bridge 34.7 vs 34.66, overlook 31.7 vs 30.3,
  meadow 26.7 vs 27.25, vista 26.2 vs 25.3. Scene ≈ CPU submit + GPU after the last draw, so per-draw CPU submission is
  on the GPU's critical path.
- Lateness (frame > 40 ms) by model cost, all non-interior unsampled frames:

  | model ms | ≤ 30 | 30–33 | 33–34 | 34–35 | 35–36 | 36–37 | 37–38 | 38–40 | 40–45 | ≥ 45 |
  |---|---|---|---|---|---|---|---|---|---|---|
  | frames | 1,067 | 258 | 988 | 83 | 73 | 102 | 69 | 180 | 275 | 187 |
  | late | 0.9% | 1.2% | 0.4% | 4.8% | 1.4% | 5.9% | 23% | 27% | 16% | 59% |

  Check: applied to the same CSVs it gives 125 / 89 / 22.5 / 5.4 / 3.5 expected late frames against 116 / 95 / 27 / 6 / 2
  measured (approach / flythrough / walk / vista / bridge).

**Implementation.**
- `engine/gfx/gfx_governor.h`: header-only policy, shared by Vita gfx_submit.c and osk-sim's mock submit.
  - It predicts the frame with the model above.
  - It drops static full-detail meshes (opaque and alpha-test passes) whose projected radius is under a threshold,
    taken from a 0.25 px histogram. Objects in [thr, 1.5 thr] shrink about their sphere centre instead of popping.
  - The threshold rises ≤ 0.5 px/frame and falls ≤ 0.05 px/frame.
  - At max_px it raises the per-mesh LOD threshold multiplier (up to ×2).
  - Defaults: budget 34 ms, 1–6 px, LOD ×2.
  - Contract: INTERFACES.md "T-SPIKE".
- Grass chunk builds are time-sliced (`build_slice_us` 1500), covering placement expand (per row) and vertex generation
  (every 8 instances). The payload alignment gaps are now zeroed, so payloads are deterministic.
- GXM ring sizes are A/B knobs (defaults unchanged).
- Route CSV `gov_*` columns, summary `governor` block; HOST `draw_calls`/`triangles` now from the mock submit.

**Test.**
- `test_gfx_governor` (policy); ctest 61/61 pass; check_no_gl OK; host + Vita builds clean.
- Grass: `OSK_GRASS_HASH=1` flythrough, whole (0) vs 30 µs slices, twice each: all 40 chunk payloads byte-identical,
  sliced builds take 1–4 frames. Before the gap zeroing, whole builds themselves differed run to run in the alignment
  padding only (`mesh_alloc` memory is not cleared; the GPU never reads it).
- EMULATOR (Vita3K, muted, correctness only) approach + flythrough: governor log line, gov columns active, routes
  finish, 0 hitches, no new errors. The `|C|` write-protect lines at start are the known Vita3K noise.

**Measurement.**
- HOST (osk-sim, same binary, `OSK_GOVERNOR=0` vs default). Model ms is the cost of what is drawn. Expected late frames
  use the HARDWARE lateness table per frame:

  | route | draws off → on (avg / max) | tris avg off → on | model ms off (avg / p95 / max) | model ms on | frames > 34 ms | expected late frames |
  |---|---|---|---|---|---|---|
  | riverwood_approach | 1,506 / 2,395 → 1,303 / 1,964 | 503k → 466k | 37.9 / 50.2 / 51.8 | 34.8 / 44.8 / 45.4 | 370 → 304 | 131 → 63 |
  | riverwood_whiterun_flythrough | 1,450 / 2,199 → 1,302 / 1,830 | 413k → 372k | 34.2 / 44.7 / 48.2 | 31.5 / 39.4 / 41.4 | 432 → 283 | 93 → 38 |
  | riverwood_walk | 1,146 / 1,663 → 1,046 / 1,473 | 439k → 414k | 32.5 / 39.1 / 40.7 | 30.8 / 36.0 / 38.2 | 193 → 74 | 24 → 8 |
  | whiterun_plains_vista | 741 / 882 (unchanged) | 380k | 27.0 / 29.8 / 29.8 | same | 0 | 5.6 |
  | riverwood_bridge_idle | 1,140 (unchanged) | 473k | 33.7 | same | 0 | 3.6 |
  | riverwood_interior | 270 / 422 (unchanged) | 59k | 11.6 / 13.1 / 13.7 | same | 0 | 6.2 |

  - HOST off matches HARDWARE draw counts: approach avg 1,506 vs 1,503, max 2,395 vs 2,397. HOST frame times are paced
    by the mock GPU and barely move: approach 37.28 → 37.17 ms avg, flythrough 37.06 → 36.93 (off → on).
  - Variant `OSK_GOVERNOR="34 8 3"` (8 px, LOD ×3): approach 131 → 35 expected late frames (model max 41.6), flythrough
    93 → 25, walk 24 → 5.
  - `bench_slice --compare` flags `triangles` as a regression on every HOST route. This is a column change, not a
    regression: the HOST baselines have triangles = 0 (the column was empty on HOST before T-SPIKE). Baselines were
    not updated.
- EMULATOR same build, governor off vs on. Draws and model ms match HOST within 1% (shared header):
  - approach: 1,507 → 1,304 draws, model 37.9 → 34.9 ms.
  - flythrough: 1,448 → 1,300 draws, model 34.2 → 31.5 ms.
  - Renderer CPU: `sort_us` +125…+210 µs (eligibility + projected radius), `draw_us` −420…−510 µs, so route CPU avg
    6.41 → 5.85 ms (approach) and 6.03 → 5.70 ms (flythrough). EMULATOR CPU times are relative only.
- EMULATOR grass, flythrough, `grass_slice.txt` 0 vs default:
  - grass_ms max 9.30 → 5.10, p99 4.20 → 1.75. Frames > 2 ms: 23 → 4.
  - Whole builds took 7.0–7.4 ms in one frame. Sliced builds ran 2–5 frames, step max 4.1 ms, on the first build only
    (likely JIT warm-up).
  - The 4 remaining frames > 2 ms show the same values with slicing off, so they are other grass-zone work.

**PREDICTED HARDWARE effect** (method: HARDWARE c79ae2a lateness-by-model-cost table applied per frame to HOST route
draw lists with the governor off and on; validated above on the HARDWARE CSVs themselves):
- Default governor: expected late (> 40 ms) frames −52% approach (131 → 63), −59% flythrough (93 → 38), −67% walk
  (24 → 8); vista / bridge / interior unchanged (never over budget). At one extra vblank (16.7 ms) per late frame, that
  is about −1.7 ms avg frame time on the approach and −1.2 ms on the flythrough.
- The approach peak (model 45 ms with the default levers) stays over budget. Only the "34 8 3" variant gets close
  (41.6 ms max).
- Renderer CPU: −0.3…−0.6 ms per frame at 1,300–1,500 draws (EMULATOR ratio). That is separate from the model-cost cut
  above: ~200 fewer draws ≈ 1.7 ms of model cost.
- Grass: the game-thread grass spike (HARDWARE max 10.4 ms) should drop to about the slice (1.5 ms) plus one placement
  row / 8 instances plus the layout + mesh_create. PREDICTED ≤ 3 ms; to confirm with the `grass: build ... step max`
  log line.
- 40 / 60 fps: the governor alone cannot get there. At the bridge (1,140 draws, 473k tris, model 33.7 ms, nothing
  under 1 px), a 25 ms budget needs −8.7 ms of model cost. That needs per-draw CPU cost (T-V3b) or draw merging, not
  culling.

**Decision.**
- Governor ON by default (budget 34, 1–6 px, LOD ×2) pending the HARDWARE A/B below. Revert with
  `gfx_governor.txt=0`.
- Grass slicing ON (1500 µs).
- Ring knobs: diagnostics only.
- Visual cost is not yet measured on images: objects ≤ 6 px radius shrink and drop, and LOD coarsens only while the
  frame is over budget. The HARDWARE run should include a look at the approach.
- HARDWARE commands: HANDOFF.md "T-SPIKE".

## 2026-12-09 — T-WORLD: the whole Skyrim open world, interiors and every worldspace (HOST + EMULATOR; no hardware)

Branch t3/scale-tamriel-world-data. The data is a separate folder, `~/OpenSK-Vita-data-full` (scripts/build_data_full.sh).
The slice in ~/OpenSK-Vita-data is unchanged.

**Hypothesis.** The formats and the engine were sized for the Riverwood–Whiterun slice (12×14 cells, 168 cells, 6 MB
world index pak). Whole-game data needs:
- converter support for whole worldspaces, child worlds and every interior;
- an engine whose index, LOD selection, memory budgets and pak readers scale to 11k+ cells and a 4 GB data folder
  without leaving the Vita budgets.

**Implementation.**
- Converter:
  - `osk-world --whole/--all-worlds/--exclude-worlds/--exclude-pak/--list-worlds`: several worldspaces into one pak;
    child worlds reuse Tamriel's terrain keys.
  - .btr LOD blocks without their diffuse texture are no longer indexed: 191 vanilla Markarth .btr drew white.
- `scripts/build_data_full.sh`:
  - world, worlds and interior passes;
  - meshes/textures from every pass's lists (plus sky + grass prefixes);
  - collision, navmesh for all worldspaces, textail;
  - APFS clones of the region-independent paks.
- Engine:
  - O(n log n) LOD index sort;
  - world open stats;
  - `worlds.osk` mount;
  - shared mesh/texture residency budget;
  - cached residency dropped on a worldspace switch;
  - `data_root.txt` pak folder on the Vita;
  - route `world` / matrix `world=`;
  - osk-sim `OSK_BUDGETS` + `T-WORLD summary`;
  - `scripts/world_full_sweep.sh`;
  - 3 routes in `bench/routes_full`.
- Size limits checked: the pak TOC offsets and entry offsets are u64; the biggest payload is 12 MB (u32 size); Vita
  reads take a 64-bit SceOff; the PakWriter position is u64. No format change and no version bump.

**Data (built in ≈ 25 s with warm converter caches; totals in bytes):**

| pak | full | slice | contents |
|---|---|---|---|
| world_tamriel.osk | 329,741,304 | 6,082,583 | 11,186 cells, 250,832 refs, 2,973 LOD entries, 329 tree LOD blocks (40,839 instances), 495 door links |
| worlds.osk (new) | 120,038,019 | (world_whiterun 940,594) | 33 worldspaces (all but Tamriel and 3 test/FX worlds), 10,094 payloads |
| interiors.osk | 44,798,674 | 1,294,365 | all 590 interior cells (= every CELL in Skyrim.esm's interior group), 400,482 refs, 976 door links, 0 unresolved |
| meshes.osk | 639,090,603 | 357,346,121 | 11,955 meshes (0 failed; 5 referenced paths missing in vanilla) |
| textures.osk | 744,638,887 | 592,374,975 | 9,335 textures |
| collision.osk | 62,689,105 | 15,833,380 | 6,247 |
| navmesh.osk | 134,741,876 | 3,814,987 | 6,794 (Tamriel + all worldspaces + interiors) |
| textures_tail.osk | 1,989,838 | | |
| everything else (cloned from the slice) | 1,986,687,719 | | records, scripts, actors*, anims, sounds, music, voices, voices_generic (841 MB) |
| **folder** | **4,064,416,025** (3.22 GB without voices_generic) | | 25 paks, 85,266 TOC entries = 2.6 MB of TOC resident |

**Measurement 1: world open (HOST).**
- Tamriel index: 221 KB read plus 135 KB derived; grid 119 × 94.
- Open takes 236–702 µs HOST (EMULATOR 4.6 ms, not a timing).
- WindhelmWorld index 21 KB + 34 KB derived. Blackreach 6 + 6 KB.
- Cell heap peak 110–489 KB.

**Measurement 2: 21 locations, HOST** (osk-sim `--pose`, mock GPU, card storage model, Vita budgets mesh 31 / tex 52
/ terrain 5 MB, 450 frames, `scripts/world_full_sweep.sh`, final build):
| location | world | draws | tris | lod draws / tris | peak mesh / tex / terrain MB | cell heap KB | missing payloads | first complete ms | longest incomplete ms | late cells (max ms) | budget-stall frames |
|---|---|---|---|---|---|---|---|---|---|---|---|
| riverwood_bridge | 0 | 1183 | 534059 | 78 / 202943 | 26.8 / 45.4 / 3.6 | 262 | 2 | 6764 | 6728 | 9 (980) | 0 |
| bleak_falls_ext | 0 | 964 | 566150 | 87 / 233247 | 22.1 / 32.3 / 3.6 | 164 | 0 | 5150 | 5115 | 11 (939) | 0 |
| helgen | 0 | 898 | 521451 | 97 / 222330 | 32.3 / 46.7 / 3.6 | 410 | 1 | 8659 | 8623 | 9 (1351) | 0 |
| falkreath | 0 | 738 | 364429 | 90 / 143297 | 25.4 / 37.9 / 3.6 | 335 | 2 | 5256 | 5220 | 9 (1244) | 0 |
| high_hrothgar | 0 | 538 | 433316 | 72 / 201673 | 20.4 / 31.4 / 3.6 | 110 | 0 | 5056 | 5022 | 9 (546) | 0 |
| throat_of_the_world | 0 | 267 | 340738 | 68 / 229710 | 20.0 / 31.7 / 3.6 | 130 | 0 | 4660 | 4623 | 16 (688) | 0 |
| whiterun_ext | 0 | 958 | 457512 | 72 / 181383 | 25.4 / 46.5 / 3.6 | 284 | 1 | 7644 | 7608 | 10 (1130) | 0 |
| solitude_ext | 0 | 1232 | 420776 | 79 / 125811 | 24.1 / 39.2 / 3.6 | 226 | 3 | 5444 | 5410 | 8 (759) | 0 |
| morthal | 0 | 1400 | 493873 | 81 / 110294 | 25.1 / 42.5 / 3.6 | 278 | 2 | 6204 | 6169 | 12 (1024) | 0 |
| dawnstar | 0 | 506 | 249054 | 46 / 69089 | 23.8 / 41.9 / 3.6 | 222 | 0 | 5229 | 5191 | 9 (1081) | 0 |
| winterhold | 0 | 1183 | 401510 | 30 / 78915 | 23.5 / 37.8 / 3.6 | 241 | 0 | 5528 | 5487 | 10 (1066) | 0 |
| windhelm_ext | 0 | 1080 | 403605 | 85 / 143364 | 21.9 / 48.6 / 3.6 | 266 | 1 | 5606 | 5564 | 11 (1153) | 0 |
| riften_ext | 0 | 1264 | 434452 | 76 / 69919 | 25.7 / 42.1 / 3.6 | 326 | 1 | 6908 | 6871 | 12 (1197) | 0 |
| markarth_ext | 0 | 595 | 268995 | 29 / 48653 | 20.3 / 50.3 / 3.6 | 195 | 1 | 5132 | 5098 | 9 (1012) | 0 |
| solitude_city | 0x37EDF | 201 | 174433 | 45 / 73958 | 28.4 / 33.9 / 1.0 | 240 | 2 | 3700 | 3663 | 5 (720) | 0 |
| windhelm_city | 0x1691D | 665 | 297945 | 65 / 97101 | 34.3 / 43.6 / 1.1 | 247 | 4 | 6146 | 6112 | 8 (903) | 0 |
| riften_city | 0x16BB4 | 710 | 233841 | 52 / 57441 | 24.4 / 40.3 / 0.7 | 219 | 1 | 6356 | 6320 | 10 (1085) | 0 |
| markarth_city | 0x16D71 | 1912 | 434478 | 0 / 0 | 15.5 / 39.9 / 2.2 | 217 | 1 | 4856 | 4821 | 9 (1017) | 0 |
| whiterun_city | 0x1A26F | 1314 | 510063 | 56 / 133274 | 29.2 / 43.2 / 2.0 | 211 | 2 | 6310 | 6273 | 10 (1017) | 0 |
| blackreach | 0x1EE62 | 1354 | 342453 | 0 / 0 | 13.5 / 20.4 / 2.5 | 344 | 0 | 3558 | 3523 | 9 (1153) | 0 |
| sovngarde | 0x2EE41 | 1917 | 412032 | 29 / 28865 | 9.0 / 31.2 / 3.6 | 258 | 0 | 3529 | 3491 | 11 (904) | 0 |

- draws / tris are second-half averages. `first complete` is a cold boot followed by a teleport, under the card model.
- `late cells` count cells whose content appeared after they were visible (max = time since init).
- Every missing payload is also missing in vanilla:
  - `textures/err` and `textures/nor`, which are referenced paths;
  - Windhelm `whicedecal01(_n).dds`;
  - `stockadebarricade01.nif`, which has no static geometry (the same in the slice).
- Before the shared budget (separate per-type budgets): Helgen had 122 budget-stall frames and windhelm_city 228,
  both with mesh pinned at 31 MB. With it: 0 everywhere; windhelm_city borrows 161 times (mesh peaks at 34.3 MB) and
  Helgen 69 times. Without the budgets, windhelm_city wants 34.4 MB mesh + 45.5 MB tex.

**Measurement 3: whole-map routes, HOST** (card model, Vita budgets; bench/routes_full; shared budget vs
`OSK_RES_SHARED=0`):

| route | what | draws avg | peak mesh/tex/terr MB | cell settle avg / p50 / p90 / max ms | longest incomplete ms | late req | placeholder draws | budget-stall frames (shared / separate) |
|---|---|---|---|---|---|---|---|---|
| eastmarch_gallop | free cam ~1,100 u/s (≈ 2× a galloping horse), 33 s, Eastmarch toward Windhelm | 623 | 31.0/51.2/5.0 | 3233 / 640 / 8787 / 9522 | 6637 | 26 | 0 | 168 / 169 |
| solitude_approach | 31 s, Haafingar coast up to the Solitude arch | 518 | 34.6/51.3/5.0 | 4743 / 600 / 14902 / 15703 | 10957 | 31 | 0 | 132 / 241 |
| riften_city_flyover | `world 0x16BB4`: travels Tamriel → RiftenWorld (cache drop: 17 items), 28 s loop over the city | 683 | 25.6/43.6/0.7 | 36 / 35 / 38 / 38 | 184 | 0 | 0 | 0 / – |

- sync_io_route is 0 on the Tamriel routes. On the flyover it is 2: the RiftenWorld index read when a route enters
  the world without a door, so there is no door-destination prefetch.
- The streaming metrics are equal within noise between the shared and separate budgets.
- Under the card model the long p90 settle times are the cold start, when the whole 5×5 + LOD set loads at once (io
  busy 8.9 s of 33 s on the gallop). After that, cells arriving at ~1,100 u/s settle with a median of ~0.6 s.

**Measurement 4: EMULATOR** (Vita3K via scripts/vita3k_run.sh, muted; full paks through
`data_root.txt = ux0:data/opensk_full/`, which held symlinks and is removed again; correctness only, no timings).
- gpu_matrix with 6 poses: throat_vista, solitude_ext, markarth_ext, windhelm_city `world=1691D`, blackreach
  `world=1EE62`, palace_kings `cell=1677C`.
  - Every pose travels and renders: 267 / 1,233 / 583 / 657 / 1,355 / 663 draws, matching HOST.
  - Window captures (kept out of git): Windhelm streets, the Solitude palace as distant LOD, and the Palace of the
    Kings hall with NPCs look correct.
- **Found: CDRAM fragmentation after long-range travel.**
  - Before the fix, windhelm_city (after three Tamriel teleports):
    - 99 failed GPU allocations and 349 requests left pending;
    - CDRAM 69 of 80 MB used, but the largest free block was 472 KB (main pool 341 KB);
    - Blackreach: 120 failures.
  - The same pose from a cold start: 0 failures, and meshes borrow up to 35.1 MB.
  - Separate per-type budgets (res_shared_budget.txt = 0): the same 98 / 117 failures, so the shared budget is not
    the cause.
  - Fix: on an exterior worldspace switch, drop every cached (unreferenced) residency item; the switch drops 914 and
    925 items, in ~1 ms on the emulator. After the fix:
    - **0 failed GPU allocations at every pose**;
    - windhelm_city: 0 pending, the same residency as the cold start;
    - Blackreach: CDRAM 55 of 80 MB used, largest free block 3.9 MB.
  - Within Tamriel, teleports (Throat → Solitude → Markarth) leave the largest free CDRAM block at 0.5–1.0 MB with 0
    failures. Same-world fast travel does not drop the cache yet; watch for this on HARDWARE.
- The runner's exit code 1 comes from Vita3K's "write protected region was valid" messages, which appear in 48 of the
  56 earlier OpenSK Vita3K runs; the app finished and exited normally.

**Measurement 5: slice regression check, HOST** (`scripts/bench_slice.sh host --compare`, slice paks, default host
budgets).
- 4 of 5 routes: OK.
- riverwood_interior flags `tex_resident_kb` +35.1% (28,269 vs 20,930 KB, baseline fe290ed). The merge-base build
  (before T-WORLD) gives exactly the same value, so this is older baseline drift, not this task. The baseline was not
  updated.

**Decision.**
- Keep the full set as an opt-in data folder (`data_root.txt`); the slice stays the default.
- Shared mesh/texture budget: ON by default. It is neutral on the routes and removes all stall frames at dense
  cities. HARDWARE A/B: `res_shared_budget.txt=0`.
- Cache drop on a world switch: ON by default. It removes the EMULATOR alloc failures. A/B: `world_keep_cache.txt`.
- PREDICTED: every location fits the Vita budgets. The shared budget caps mesh + texture at 83 MB (the highest sum of
  the separate mesh and texture peaks is 79.0 MB, at Helgen) and terrain at 5 MB. EMULATOR: 0 failed GPU allocations after the cache-drop fix.
- Open questions for HARDWARE:
  - card streaming at speed (cold-start settle of 5–11 s under the card model);
  - frame time at Solitude, Morthal and Markarth city (1,232–1,912 draws).

## 2026-12-09 — T-SPIKE on HARDWARE: frame-cost governor + sliced grass builds (same-build A/B, 6ed4702)

Hypothesis (T-SPIKE PREDICTED): the governor removes about half of the late frames on the GPU-bound routes; sliced
grass builds cut the flythrough grass spike from ~10 ms to ≤ 3 ms.
Runs, one session on the charger, in order (bench/hardware/engine_20261209_*_6ed4702_*):
spike_gov_off (`gfx_governor.txt=0`), spike_gov_on (default: budget 34, 1–6 px, LOD ×2), spike_gov_agg (`34 8 3`),
spike_grass_whole (`grass_slice.txt=0`, governor default), spike_gov_off2 (control again; it brackets the drift).

Unsampled frames (no GPU timing samples) — avg ms / p99 ms / max ms / hitches (> 1.5 × median), draws avg:

| route | off | on (default) | aggressive | off2 |
|---|---|---|---|---|
| riverwood_approach | 36.71 / 70.78 / 71.86 / **83**, 1506 | 32.57 / 44.53 / 52.20 / **2**, 1305 | 32.38 / 42.15 / 50.09 / **1**, 1215 | 35.87 / 63.26 / 66.77 / **67**, 1506 |
| riverwood_whiterun_flythrough | 34.11 / 50.09 / 68.66 / **25**, 1444 | 32.84 / 50.05 / 66.78 / **15**, 1297 | 32.48 / 50.05 / 50.05 / **5**, 1246 | 33.96 / 50.08 / 54.41 / **36**, 1444 |
| riverwood_walk | 32.92 / 50.08 / 50.09 / **10**, 1149 | 32.15 / 33.97 / 46.16 / **0**, 1051 | 32.23 / 39.87 / 50.05 / **1**, 1007 | 33.16 / 50.05 / 50.09 / **10**, 1149 |
| whiterun_plains_vista | 31.96 / 33.41 / 50.05 / 1, 736 | 32.02 / 33.91 / 50.08 / 3, 736 | 32.00 / 33.90 / 50.04 / 0, 736 | 32.00 / 33.87 / 50.06 / 1, 736 |
| riverwood_bridge_idle | 32.22 / 33.42 / 45.63 / 0, 1140 | 32.22 / 33.41 / 45.24 / 0 | 32.22 / 33.41 / 45.67 / 0 | 32.22 / 33.41 / 45.75 / 0 |
| riverwood_interior | 31.88 / 33.41 / 33.92 / 0, 269 | 31.90 / 33.41 / 33.96 / 0 | 31.88 / 33.40 / 33.87 / 0 | 31.88 / 33.40 / 33.93 / 0 |

Grass zone (hitch_attribution.zones.grass, flythrough): max 2.23 (off) / 2.35 (on, sliced) / **10.43 (whole builds)** /
2.31 (off2) ms; p95 1.6 sliced vs 2.8 whole. Approach 1.8 vs 4.4 ms, walk 1.6 vs 3.1 ms.

Measurement: the governor beats the prediction. Approach unsampled hitches 83 / 67 → 2, walk 10 / 10 → 0, flythrough
25 / 36 → 15 (aggressive 5). Approach p99 70.8 → 44.5 ms, unsampled avg −3.3 to −4.1 ms. vista / bridge / interior are
unchanged (bridge draws identical: never over budget). The governor culls on every frame of approach / flythrough
(145–200 draws avg), on 406 of 421 walk frames. Grass slicing does what it predicted: max 10.4 → 2.4 ms.
Decision: keep both on by default. The remaining M1 misses are flythrough 50 ms frames (15) and vista (1–3).
Next: compare the aggressive setting's visual cost (8 px objects, LOD ×3) with screenshots of the approach before
making it the default; T-M2 (per-draw CPU, draw merging) for the rest.
## 2026-12-09 — T-V3b submit CPU + T-M2 static instancing (HOST + EMULATOR + PREDICTED; no hardware)

Branch `t3/reduce-draw-cost` (base 6ed4702). Goal (M2, 40 fps = 25 ms): cut the CPU cost per draw of the submit and the
number of draws, with no visible change. Every part has an A/B switch (INTERFACES "Submit CPU cuts + static
instancing"). HOST = osk-sim mock submit on the dev Mac (counts). EMULATOR = Vita3K (correctness; its CPU timings are
JIT timings, indicative only). PREDICTED = the HARDWARE-fitted cost model `7.2 ms + 8.54 µs × draws + 35.4 ns × tris`
(gfx_governor.h; scene = CPU submit + GPU tail). No HARDWARE numbers: the lead runs the commands in HANDOFF.

### Hypothesis

- HARDWARE c79ae2a / 70565ab at the bridge (1,140 draws): sort_us 2,770 (2.4 µs per item), draw_us 5,061 (4.4 µs
  per draw, 3.3 before T-V3). The T-V3 block costs 1.35 µs per draw. The EMULATOR sort is much cheaper than the
  HARDWARE one, so the passes look memory-latency bound (DRAM 250–280 ns on the A9), not ALU bound.
- About half the draws are submeshes of a ref already drawn this frame. HOST `OSK_MOCK_DRAW_STATS=1`, bridge: 1,110
  draws, 564 (world, mesh) block runs. So one block per run is enough.
- Many draws repeat one small mesh. HOST: −437 draws at the bridge and −590 at the approach if every repeated
  (mesh, submesh, LOD) drew once; −362 / −505 for those of ≤ 256 triangles. That is ~35–46k triangles per frame, about
  9% of the scene.
- Other merges are not worth it. Same-ref submesh merges (same state) save only −17 (bridge) / −29 (approach) draws.

### Implementation

- T-V3b (bits of `gfx_v3b.txt`, all on by default):
  1. New NEON block builder. Light rows are pre-transposed per frame, the clip and light columns are computed in two
     phases and written with transposed stores. The Vita disassembly is 169 instructions with no NEON spills.
  2. Block cache: blocks are built in the key-build pass once per (world, mesh, governor scale) run into cached
     memory. The draw loop then copies 128/144 B instead of rebuilding.
  3. Prefetch: PLD hints in both passes. Mesh and submesh lookups happen once per item.
  4. The per-mesh LOD range table gets a CPU copy; it was read from CDRAM per draw before.
- T-M2 static instancing (`gfx_inst.txt`, default 256 triangles):
  - Opaque and alpha-test items of one (mesh, submesh, LOD) are sorted next to each other. The key's depth bits are
    unused on the TBDR.
  - A run of 2–64 such items is one `sceGxmDrawInstanced`. The cached blocks go into the frame ring as per-instance
    attributes, read by the `*_inst_v` twins of the six block programs.
  - The twins have the same instruction count (±3). They use more PA registers (16/20 → 48/56) and fewer SA.
  - Point-light variants, skinned, terrain, effects, water and sky are not instanced.

### Test

- tests/gfx_test_drawblock.c: new builder vs scalar reference 1.71e-5 max error, T-V3 builder 1.71e-5. `nvec = 8`
  writes exactly 8 rows. HOST micro: 3.9 ns per block vs 9.9 ns (T-V3 builder).
- Host ctest 62/62 pass. check_no_gl OK. The Vita build is clean.
- Every existing GXP is byte-identical except the 4 header bytes at offset 16, which change for every program
  including fragment programs that do not use the edited code. They track the include text, not the code.
- EMULATOR: no GXM errors. Log: `programs: 51 of 51 prewarmed + 11 instanced twins`.
- EMULATOR visual check, riverwood_bridge_idle window shots at the same wall-clock times (build/bench/m2_emu_inst_on
  vs _off, raw/window_35s.png / window_45s.png):
  - Instancing on vs off: PSNR 40.5 / 39.0 dB.
  - The difference image is only cloud and foliage-sway animation; shot timing is wall-clock while the route time is
    fixed-dt.
  - The same run 10 s apart is 31.7 / 31.4 dB.
  - No instanced static differs.

### Measurement

T-V3b, EMULATOR A/B (`--emu-file gfx_v3b.txt=0`, build/bench/m2_emu_v3b_on vs _off). Medians after warm-up, µs per
frame:

| route | draws | blocks built off → on | sort (prep) off | sort (prep) on | draw loop off → on | sort + draw off → on |
|---|---|---|---|---|---|---|
| riverwood_bridge_idle | 1,141 | 1,028 → 532 | 934 (785) | 936 (821) | 2,745 → 1,726 | 3,689 → 2,670 (−1,019) |
| riverwood_approach | 1,328 | 1,000 → 544 | 1,067 (929) | 1,276 (1,162) | 2,947 → 2,085 | 4,071 → 3,392 (−679) |
| riverwood_whiterun_flythrough | 1,253 | 1,105 → 511 | 830 (702) | 1,208 (1,077) | 2,724 → 2,352 | 3,551 → 3,578 (+27) |

- EMULATOR selftime at gfx init (µs per draw): T-V3 builder 0.55–0.88, T-V3b builder 0.58–0.67, cached-block copy
  0.05–0.08.
- The emulator is noisy run to run. The same bridge config measured 2,670 µs here and 3,399 µs in the instancing
  run below.
- Flythrough is flat: the draw loop saving (−372) moved into the key-build pass (+375) on the emulator.

T-M2 instancing, HOST (osk-sim, 6 slice routes, `OSK_INST=0` vs default; build/bench/m2_inst_off_host vs
m2_inst_on_host2; per-frame means after the first 20% of frames). PREDICTED = cost model.

| route | draws off | draws on | Δ draws | instanced draws / items | instanced tris | model off → on | PREDICTED Δ | pessimistic Δ |
|---|---|---|---|---|---|---|---|---|
| riverwood_approach | 1,326 | 811 | −515 (−39%) | 138 / 653 | 55.8k | 35.3 → 30.9 ms | −4.4 ms | −2.4 ms |
| riverwood_bridge_idle | 1,140 | 789 | −351 (−31%) | 121 / 472 | 45.2k | 33.7 → 30.7 ms | −3.0 ms | −1.4 ms |
| riverwood_walk | 1,045 | 661 | −384 (−37%) | 114 / 498 | 44.7k | 30.6 → 27.3 ms | −3.3 ms | −1.7 ms |
| riverwood_whiterun_flythrough | 1,242 | 761 | −481 (−39%) | 140 / 621 | 53.5k | 30.2 → 26.1 ms | −4.1 ms | −2.2 ms |
| whiterun_plains_vista | 783 | 605 | −178 (−23%) | 54 / 232 | 26.9k | 28.1 → 26.5 ms | −1.5 ms | −0.5 ms |
| riverwood_interior | 250 | 244 | −6 (−3%) | 4 / 10 | 1.8k | 11.3 → 11.2 ms | −0.1 ms | 0.0 ms |

- Triangles are unchanged (±0.2%, governor / LOD jitter).
- "Pessimistic" assumes instanced triangles cost twice as much on the GPU. This covers the 8–9 extra F32×4
  attributes per vertex (PA 48/56) the model cannot see: + instanced tris × 35.4 ns.

EMULATOR instancing A/B (`--emu-file gfx_inst.txt=0`, build/bench/m2_emu_inst_on vs _off):

| route | draws off → on | instanced draws / items | sort + draw median, µs (off → on) |
|---|---|---|---|
| riverwood_bridge_idle | 1,141 → 790 | 121 / 472 | 3,479 → 3,399 |
| riverwood_approach | 1,328 → 824 | 136 / 586 | 3,430 → 3,574 |
| riverwood_whiterun_flythrough | 1,251 → 824 | 133 / 591 | 3,656 → 3,056 |

- EMULATOR draw counts match HOST at the bridge (790 vs 789). Approach and flythrough differ by EMULATOR streaming
  timing.
- Each instance needs one 128/144 B block copy into the ring. The emulator CPU totals are within its noise.

### PREDICTED HARDWARE effect

- T-V3b CPU at the bridge:
  - Method: the HARDWARE T-V3 block cost (1.35 µs per draw) scaled by the measured ratios. New builder / T-V3 builder
    = 0.39 (HOST) to 0.76 (EMULATOR); copy / build = 0.07 (EMULATOR).
  - 532 builds × 0.53–1.03 µs + 1,141 copies × 0.1 µs = 0.40–0.66 ms, vs 1,141 × 1.35 = 1.54 ms.
  - That is −0.9 to −1.15 ms of CPU submit per frame, i.e. 0.35–0.58 µs per draw for the block (target < 0.5).
  - The prefetch and LOD-copy parts work on the memory-latency-bound passes. Their HARDWARE effect is not predicted;
    use the per-bit A/B.
  - On the critical path (scene ≈ CPU submit + GPU tail), the CPU saving is frame time.
- Instancing: −1.5 to −4.4 ms per frame on the exterior routes, −1.4 to −2.4 ms with the pessimistic per-vertex
  cost.
  - The per-draw term of the model mixes CPU submit and GPU per-draw overhead. An instanced draw pays it once, plus r
    block copies.
- Together at the bridge: ~33.7 ms → ~29.5 ms model cost (instancing −3.0, T-V3b −0.9 to −1.15). The 25 ms M2 target
  still needs the open T-M2 items (distant alpha-tested fragments, the LOD-block overlay).

### Decision

- Both are on by default: no HOST/EMULATOR regression and no visible change in the EMULATOR shots.
- HARDWARE A/B decides (HANDOFF):
  - matrix variants `v3b_off` (T-V3b and instancing off) and `inst_off`;
  - route runs with `gfx_inst.txt=0` and `gfx_v3b.txt=0`.
- If instancing raises GPU time on HARDWARE, set `GFX_INST_DEFAULT_TRIS` to 0 (or a lower triangle cap) and keep
  the path as an opt-in.
- Known limits:
  - The governor still predicts cost per item, so it over-estimates frames with many instanced items and may cull a
    little more than needed. Follow-up: give instanced items a lower per-item cost once HARDWARE measures it.
  - Instance blocks keep 128 KB of the 256 KB frame ring free for text. Past ~990 instances per frame, runs draw item
    by item. The approach uses ~650.
## 2026-12-09 — T-CHARGEN: race menu / character creation (HOST + EMULATOR; no hardware)

Branch t3/race-menu-character-creator. Data: `~/OpenSK-Vita-data-chargen` (never committed; derived from the user's
Skyrim.esm, Meshes/Textures/Interface BSAs).

**Hypothesis.** The RaceSex menu fits the Vita without a GPU morph path. FaceGen morphs are applied on the CPU once
per slider change: one look is ~6k vertices, so a rebuild plus a one-time upload should cost a few ms. That is fine
for a menu running at 30 fps, and the game frame pays nothing. The menu art replays racesex_menu.gfx through a
second OSKU file. hud.osk and the HUD code path stay as they are.

**Implementation.**
- Converters:
  - `osk-chargen --out DIR`: chargen.osk (index, head-part meshes, morph payloads, tint samples, race skins) and
    chargen_tex.osk.
  - `osk-hud bake-racemenu <Data> <out>`: racemenu.osk. hud.osk output is byte-identical to the previous baker.
- Engine:
  - `engine/chargen` (look, sliders, CPU morph + build).
  - `engine/ui/racemenu` (menu state machine + layout).
  - `engine/hud/hud_view` (generic OSKU drawing).
  - `osk_res_mesh_from_memory`.
  - player_body alias meshes.
  - app_chargen (look → body, save chunk, menu requests).
  - The Vita menu loop.
  - Details are in INTERFACES "Character creation".

**Converter (HOST):**
- Content:
  - 10 races, 714 head parts, 200 presets, 167 colours, 577 tint layers.
  - 461 meshes (0 failed), 120 morph payloads, index 333,555 bytes, 250 textures.
- Morph vertex matching (.tri → OSKM):
  - Max error ≤ 0.224 units.
  - Loose matches (> 0.05): femalehead 24, malehead 2, mouthhuman 96, mouthorcfemale 181, khajiitbeardalpha 10
    (2 unmatched).
- File sizes:

  | File | Size | Notes |
  |---|---|---|
  | chargen.osk | 26.8 MB | |
  | chargen_tex.osk | 23.5 MB | 60.1 MB of DDS → 22.4 MB OSKT; 87 UBC1, 40 UBC2, 123 UBC3 |
  | racemenu.osk | 4.48 MB | 105 sprites, 5 fonts (11.2–19.4 px), 1024² RGBA art atlas + 512² A8 glyph atlas |

**HOST (`test_chargen`, MockGpu, real data):**
- Every race × sex builds 8–13 meshes (3–4 skins), 5.3k–7.3k vertices, 221–300 KB of vertex data.
- Build cost per look (read + morph + upload): 0.1–0.3 ms with a warm file cache; worst 3.0 ms on a cold first run.
- One look's resident meshes are freed after release.
- Slider check (nose length +1, jaw width −1): 307 of 929 face vertices move, max 0.63 units.
- Every preset stays in range.
- Menu layout: 280 quads, 0.06–0.08 ms.

**EMULATOR (Vita3K, muted runner, build with this branch; correctness only, timings are emulator timings):**
- Run 4 (final): `autoracemenu.txt` tour, 34 look rebuilds.

  | Measure | Result |
  |---|---|
  | Build (all 34) | avg 5.95 ms, min 3.10 ms, max 14.5 ms (the first build: read+morph 10.0 ms, upload 3.5 ms) |
  | Read + morph | avg 5.53 ms |
  | Upload | avg 0.36 ms |
  | Largest look | 10 meshes, 7,182 vertices, 297 KB (Khajiit) |
  | Menu frames | avg 33.3–33.7 ms (30 Hz vsync); max 36–48 ms, except 118 ms in the first second (art upload + first build) |
  | Layout | 229–444 µs with 262–324 quads (edit categories); 55–101 µs with 73–146 quads (dialogs) |
  | Startup | racemenu.osk loaded (4,476,032 bytes); chargen index 325 KB resident |

- Window captures (scratch only) show:
  - the original art and fonts;
  - High Elf and Orc heads in front of the camera, with hair, brows, eyes, tints and textures;
  - preset/skin/weight sliders, nose sliders and the name keyboard;
  - "race menu closed, look TE" at the end.
- In-app BMP captures (`rm_shot_NN.bmp`) are black under Vita3K, the same as the existing shot_*.bmp. They are
  expected to work on hardware.
- Crash markers: 3 "write protected region was valid" lines at boot, also present in earlier runs on main (Vita3K).

**Fixes found by the EMULATOR runs:**
1. The worn iron helmet hid the head: head/hair/circlet armour is skipped while the menu is open and restored on
   close.
2. The body stood in the fall pose (arms out, head tilted). The race menu's free camera stopped the player
   simulation, so a player who had not landed yet (New Game, boot) never became grounded. The player now keeps
   simulating with no input under the menu camera.

**Memory (from the files and logs; not a resident-texture measurement):**
- racemenu art: 4 MB + 256 KB of CDRAM UI images, loaded only when the menu first opens; the file is kept in RAM.
- chargen index: 325 KB of RAM.
- One look: ~0.2–0.3 MB of mesh vertex/index memory (F_MEMORY residency, freed on the next rebuild).
- Look textures stream through the normal texture budget from chargen_tex.osk.

**Decision.** Keep: the CPU morph plus one upload is cheap enough (EMULATOR avg 6 ms per change, only on a change),
and the menu runs at the vsync rate in the emulator. HARDWARE should confirm the build cost and the menu frame
time. Expect the CPU morph to be slower on hardware than on HOST; there is no prediction model for it.

**Gaps.**
- No system IME dialog: the on-screen keyboard fallback is used.
- Beast races use the human body textures; their 1st-person hands are not converted.
- Tint layers are per-vertex colour, not composited per pixel.
- The NAM9 (NPC face morph) sign convention is unverified.
- Age and facial-hair colour are not offered.
- Normals are not recomputed after morphing.
- The confirm and name dialogs are plain boxes, not the original TextEntry/MessageBox art.
- The save chunk has no HOST round-trip test through a real save, because that needs the chargen data.

## 2026-12-09 External emittance (white LOD-window dashes) — EMULATOR + HOST

- Hypothesis: the white dashes above Whiterun come from WRLODWindowGlow01 ("WhiterunLODlights"), an additive
  BSEffectShaderProperty flagged External_Emittance. Its XEMI region weather's Sunlight row is black by day, so the
  original hides it in daylight; we drew it at its stored emissive colour.
- HOST (osk-sim flythrough, mock draw dump frame 900, hour 12): the window draw carries tint 000000ff (black, active).
  World: 5213 emittance refs loaded.
- EMULATOR (Vita3K, same flythrough, window shots 20-44 s, emittance.osk staged): no white dashes or glowing wall slits
  above Whiterun (before: dashes in the 38 s and 44 s shots, governor on and off). Cost: one 128 B frame-ring copy per
  tinted draw (a handful per frame); not measured on HARDWARE.
- Decision: keep. Stage `~/OpenSK-Vita-data-emit/emittance.osk` to `ux0:data/opensk/emittance.osk`.

## 2026-12-09 — T-QUEST / T-NEWGAME: AI packages, triggers, vehicles, New Game intro (HOST + EMULATOR; no hardware)

Branch t3/quest-ai-intro-flow. Data: `~/OpenSK-Vita-data-helgen`: the shared paks plus quest_ai.osk and the Tamriel
region x 0..11, y −25..0 (scripts/build_helgen_data.sh, 5 s HOST). Nothing in it is committed.

**Hypothesis.** Most forced stages are stages whose trigger is not dialogue: AI packages finishing, trigger volumes,
activation, combat and death events, scene phases waiting on those, and the player being moved or ridden by scripts.
Simulating packages logically (no animation, straight-line walks, door hops) and sending the matching Papyrus events
to the ref and its alias scripts should let MQ101 run without forcing. The cost should stay well under the 1.5 ms
quest budget if work is time-sliced: 16 evaluations per update, triggers every 0.1 s, alias scan every 1 s.

**Implementation.**
- `osk-questai` → quest_ai.osk (records_ai.h).
- engine/quest/quest_ai.c: package stack, procedures, trigger grid, animation-event emulation, vehicles, combat
  events.
- App:
  - New Game, player MoveTo/controls/camera/race menu hooks;
  - quest-owned actor positions → actor directives + visitors.
- Replay bot:
  - walks to scene goals, set-stage triggers and doors, follows greeters, trades hits;
  - `--then` chain.
- Details: docs/quest/README.md "T-QUEST / T-NEWGAME".

**Test.**
- osk-quest-replay, 400000-frame cap, same data dir for both binaries.
- "Before" = the merge-base binary (115c651) on the same data: no AI runtime, forced = stages the replay had to set.
- ctest 65/65.
- osk-sim `--new-game`.
- Vita3K via the scripts/vita3k_run.sh path, muted.

**Measurement 1: HOST replay, natural / forced stages.**
- "c" = the quest completed within the cap.
- Frame µs = the replay's quest system per frame (VM + AI + scenes), HOST.

| Quest | Before nat / forced (c) | After nat / forced (c) | After frame µs avg / p99 / max |
|---|---|---|---|
| MQ101 Unbound | 27 / 62 (1) | **82 / 0** (1) | 21.2 / 77 / 12903 |
| MQ102A (Hadvar path) | 6 / 11 (1) | 6 / 11 (1) | 6.7 / 50 / 546 |
| MQ102 Before the Storm | 4 / 18 (1) | 5 / 16 (1) | 6.5 / 49 / 358 |
| MQ103 Bleak Falls Barrow | 3 / 7 (1) | 3 / 7 (1) | 16.5 / 68 / 1680 |
| MS13 Golden Claw | 1 / 15 (1) | 1 / 15 (1) | 15.2 / 66 / 380 |
| MS14 Laid to Rest | 1 / 17 (1) | 2 / 16 (1) | 11.9 / 56 / 447 |
| MS11 Blood on the Ice | 4 / 16 (1) | 4 / 16 (1) | 15.3 / 66 / 1077 (before: max 251203) |
| Favor104 (radiant favour) | 2 / 3 (1) | 2 / 3 (1) | 31.7 / 98 / 399 |
| Favor017 (favour) | 2 / 2 (0) | 2 / 2 (0) | 38.1 / 131 / 384 |
| FavorJobsBeggars (favour) | 0 / 0 (0) | 0 / 0 (0) | 44.4 / 143 / 337 |
| FreeformRiverwood01 (misc) | 1 / 5 (0) | 1 / 5 (0) | 27.7 / 88 / 339 |

- Chain MQ101 → MQ102A → MQ102 (`--then`):
  - MQ101: 82 natural / 0 forced, ends at frame 50999 (850 s game).
  - MQ102A: 4 / 9.
  - MQ102: 3 / 14, ends in Riverwood.
  - Frame avg 17.5 µs, p99 71, max 12520.
- MQ101 before vs after:
  - Before, 62 stages were forced: cart ride, execution, keep, cave, bear, exit.
  - After: 0 forced and 9 scene phase timeouts. Those are ambient scenes plus DEDBB phase 9, which waits on stage 200 (the
    player's Hadvar/Ralof choice, where the replay takes the other branch).
- Other quests: the AI helps only MS14 and MQ102 by one stage. Their remaining forced stages are dialogue choices,
  combat in dungeons (no abstract fights outside scene waits), escort chatter triggers missed by straight-line walks,
  and objectives that need item pickups.

**Measurement 2: worst frames (alias fills on story-event quest starts), HOST.**

| Case | Before this pass | After |
|---|---|---|
| MQ101 one KILL event starting WIKill03/04/05 | 193 ms (WIKill05 fill 171 ms) | 12.9 ms (WIKill05 5.3 ms) |
| MS11 MS11WuunferthArrest #2 (HasRefType) | 38.7 ms | 1.1 ms |

Changes:
- actor-only conditions skip non-actor rows;
- identical "closest" alias searches of one start share one scan;
- a failing subject-free AND condition skips the scan;
- sorted HasRefType index;
- GetIsVoiceType FLST memo.

Side effect: ALFC alias factions no longer make markers pass GetInFaction. WIKill05 had filled MQ101PlayerMarker6
(an XMarker) as a "witness"; it now fills actors.

**Measurement 3: live app CPU, HOST.**
- Setup: `osk-sim --data ~/OpenSK-Vita-data-helgen --new-game --frames 150000 --fast`; the HUD line's quest script µs, 49 samples per run.
- The MQ101 intro is running:

| Build | Quest update avg | Max sample | Peak |
|---|---|---|---|
| First app build (after the T-CHARGEN merge) | 318 µs | 805 µs | 11.8 ms |
| Trigger / alias-package / position fixes, last run before the commit | 196 µs | 533 µs | 11.6 ms |
| Committed build 96c552d, rerun | 167 µs | 505 µs | 11.5 ms |

- `sample` of the committed build, in osk-sim samples (inclusive):
  - osk_quest_ai_update 678;
  - trigger volume checks (trig_check_ref) 397;
  - alias load scan (load_scan) 177.
- Triggers are still the largest part of the AI update.
- The peak is the same story-event start as Measurement 2.

**Measurement 4: memory, HOST, same on Vita.**
- Quest state block: 462 KB → 758 KB (the `quest: ... state` log line).
- Loaded quest data: +4.5 MB (quest_ai.osk is read whole).

**Measurement 5: EMULATOR (correctness only; Vita3K speed is not a measurement).**
- Setup:
  - intro.txt boot; the Helgen paks + quest_ai.osk + chargen paks linked into ux0 for the run only, then restored;
  - three `|C|` write-protect lines, the same count as other agents' normal runs.
- 300 s run: the cart ride through the forest with the other prisoners, then Helgen with "Imperial Captain: Get these
  prisoners out of the carts. Move it!"; MQ101 0 → 70.
- 420 s run with chargen data:
  - "Wait. You there. Step forward.";
  - Game.ShowRaceMenu opens the T-CHARGEN race menu at 321.7 s, accepted by the test hook after 5 s;
  - MQ101 continues to 82.
- No crash.

**PREDICTED HARDWARE.** Not measured; no hardware run in this task. What to watch:
- the story-event quest start peak: 12.9 ms HOST, expected several times longer on the Vita CPU;
- the quest update average (196 µs HOST in the intro).
The HANDOFF commands record both.

**Decision.**
- Keep: MQ101 runs unforced in the replay and plays in the live app up to the point where the player gets control.
- Next:
  - time-slice story-event quest starts (one start per update) before shipping the intro on hardware;
  - escort/follow walks on the navmesh in the logical simulation (MQ102A chatter triggers).

## 2026-12-09 — T-FXANIM: animated effect / lighting shader controllers (HOST + EMULATOR; no hardware)

- **Hypothesis:** waterfalls, rapids, river foam, smoke wisps and fog cards look frozen because osk-mesh drops the
  shader float/colour controllers. Their curves can be resampled into a small per-material table and evaluated once
  per frame per animated submesh into a frame-ring copy of the material block (the external-emittance path) for
  well under 0.1 ms of CPU per frame, without changing OskMaterial or breaking old paks.
- **Implementation** (branch t3/animate-effect-shaders; contract in INTERFACES.md "Material animation"):
  - OSKM v1.6 side table (`OSK_MESH_F_MATANIM`, header.reserved[1]).
  - Parser: tools/oskc/nif.cpp, including manager-controlled controllers via their NiControllerSequence ("Idle").
  - Resampler: tools/oskc/matanim.cpp. Linear / quadratic Hermite / TBC / constant keys go to ≤ 32 linear keys
    within 0.5 % of the curve's range.
  - Runtime: engine/gfx/gfx_matanim.h + gfx_resource.c slots + gfx_submit.c abi_bind; osk-sim mock_submit
    mirrors it.
  - A/B switches: ux0:data/opensk/gfx_matanim_off / OSK_MATANIM_OFF=1 / osk-mesh --no-matanim.
- **Data (HOST, osk-mesh on the slice → ~/OpenSK-Vita-data-fxanim/meshes.osk, 357,769,753 B):**
  - 353 meshes with animated materials, 639 animated materials, 1548 tracks, 22,091 keys.
  - 1333 tracks resampled; 619 needed a tolerance above 0.5 % to fit 32 keys.
  - Dropped 348 controllers: 340 constant at the rest value, 7 refraction strength, 1 env-map scale.
  - Tracks by target: U offset 349, V offset 340, U scale 186, V scale 167, falloff start opacity 157, falloff stop
    144, emissive multiple 85, emissive colour 73, alpha 29, specular colour 12, alpha-test ref 5, specular
    strength 1.
- **Test (HOST):**
  - test_oskc_matanim builds a synthetic NIF and checks parse, resampling, cycle math, the mesh table, eval values,
    corrupt-table rejection and a pre-v1.6 payload. The NIF has a linear V scroll, a quadratic reverse-cycle U ease,
    a falloff angle in degrees, and a manager-controlled alpha with an Idle sequence.
  - ctest 66/66. The Vita build has no warnings in the touched files.
- **Measurement:**
  - **HOST unit test:** 36 ns per material eval (4 tracks); 112 ns worst case (8 tracks x 32 keys).
  - **HOST osk-sim riverwood_whiterun_flythrough, same pak, animation on vs OSK_MATANIM_OFF=1, 1026 frames each:**

    | Metric | On | Off |
    |---|---|---|
    | Evals per frame | avg 25.6, max 44 | — |
    | Eval CPU per frame | avg 0.53 us, max 4.00 us (21 ns per eval) | — |
    | Material binds | 508 | 491 |
    | Draws | 785 | 786 |
    | Tris | 441,668 | 442,368 |
    | Route frame avg | 0.38 ms | 0.38 ms |

    Animated draws bind their own block, so binds rise by 17 (+3.5 %). Instanced runs share one mesh + submesh,
    hence one block, so instancing is unaffected.
  - **EMULATOR microbench (Vita3K, init log; JIT timing, not hardware):** 0.73-0.80 us per material per frame for a
    2-track UV scroll, 1.64-1.67 us for 4 tracks x 32 keys. At the stats2 counts (17-37 evals per frame) that is
    about 12-60 us per frame in Vita3K. HARDWARE not measured.
  - **EMULATOR visual, static camera** (scratch route: two fixed free-camera poses from the flythrough at t 8.9 s and
    22.1 s, 8 s each; window shots one second apart; same build and pak, second run with gfx_matanim_off):

    | View | Animation on (pixels changed, diff > 16) | gfx_matanim_off |
    |---|---|---|
    | Rapids, lower half | 227k-255k per second (mean diff 8.8-9.7) | 20-120 |
    | Whiterun dark column over the plains district | 7.8k-11.8k | 8.8k-18.0k |
    | Whiterun town | 0 | 0 |

    The rapids water surface (xwhitewater01 / xfluidtile01 V and U scroll) moves in Vita3K. The Whiterun column
    changes the same with and without animation; the change is continuous with the sky's clouds, so it is not a
    controller-driven mesh. The smoke wisp meshes nearby (fxsmokewisps*, cloudtile V 33.8 s / U 60 s scroll) are
    evaluated (HOST trace) but too faint in that pose to show in the diff. stats2 (EMULATOR): matanim 17-37 evals,
    53-80 live slots; route frame avg 33.3 ms in both runs (vsync-locked; Vita3K is correctness only).
  - Captures (scratchpad only, not committed): emu_static_after/ and emu_static_before/ (rapids window_23-29s,
    Whiterun window_37-43s); flythrough emu_after/ and emu_before/ (27-33 s, 42-47 s).
- **Decision:**
  - Keep: the rapids animate, CPU cost is about 0.5 us per frame on HOST, the data is additive (old paks and
    `--no-matanim` paks load unchanged), and instancing is untouched.
  - Stage ~/OpenSK-Vita-data-fxanim/meshes.osk (as meshes.osk, or as the meshes_lodblk.osk overlay).
  - Next: a HARDWARE gfx_matanim_off A/B for the CPU cost; identify the dark column at Whiterun (sky / weather
    layer?); particle smoke (NiParticleSystem chimneys) is still non-render.

## 2026-12-09 — T-QSPIKE: quest-system frame spikes (HOST + PREDICTED; no emulator timing, no hardware)

Branch t3/reduce-quest-frame-spikes (base 4f31f01). Data: `~/OpenSK-Vita-data-helgen` (read only). "Before" = the
merge-base binary built from a scratch worktree on the same data. Goal: no frame spends more than ~2 ms HOST in quest
code (target < 1 ms). Worst case before: one MQ101 KILL event starts WIKill03/04/05 in one frame, 12.9 ms HOST, of
which the WIKill05 alias fill is 5.3 ms.

**Method.**
- The machine was heavily loaded (load average 9–21 during the runs), so single runs show random multi-ms frames that
  are not in the code.
- `OSK_REPLAY_FRAMES=<file>` (new) writes per-frame quest µs. For each frame, the minimum over 5 runs is kept: noise
  only adds time, so a spike that exists in the code is in every run.
- Every alias fill result (`OSK_FILL_TRACE=1`, all fills) was diffed against the base binary for all 11 quests:
  identical, except where noted under the trade-offs.

**(a) Cheaper alias fills.**
- Hypothesis: the WIKill fills are slow because "first match" / "closest" searches with failing conditions walk all
  55,828 REFL rows and evaluate the full condition list for each.
- Implementation (engine/quest/quest_cond.c, quest.c):
  - actor-only candidate list (10,512 rows) when a three-valued prefilter shows the conditions cannot pass for a
    non-actor;
  - an 8-entry REFL lookup memo;
  - a local used-alias list;
  - HasRefType (type, ref) sorted index: membership by binary search, and an AND-level `HasRefType == 1` on the
    subject enumerates only that type's refs (form-id order = table order, so the first match is unchanged).
- Test: chain replay, fill diff.
- Measurement (HOST, chain, minimum per frame over 5 runs): KILL frame 12,027 → 4,671 µs; average 15.5 → 14.5 µs.
  MS11WuunferthArrest alias #2: 823 → 550 µs (HasRefType candidates).
- Decision: keep. Not enough on its own: WIKill05 still costs ~3 ms of fills.

**(b) Spread quest starts across frames.**
- Hypothesis: the story manager does not need the quest to be fully started in the frame the event arrives, as long as
  node selection, event consumption, max_quests and run-once are decided at once against the event data.
- Implementation:
  - `osk_q_start_deferred`: the story manager decides as before and the quest becomes RUNNING at once, but alias fills
    run as a queued, resumable job (QS_STARTING). Each update has a wall-clock budget (`start_slice_us`, app default
    400 µs, env `OSK_QUEST_START_SLICE`; 0 = synchronous as before), checked every 16 candidates.
  - Then scripts are attached, OnInit runs, start scenes and the startup stage follow, in the same order as before.
  - Quest.Start and SendStoryEventAndWait become latent: they return when the start has finished, with the same result.
  - SetStage / Start / Stop / GetAlias / OnDeath-to-alias / save finish a pending start synchronously first.
- Test: ctest (new dialogue_test block: pending start, no double start, sliced fill, SetStage and save flush), chain
  replay, fill diff.
- Measurement (HOST, chain, minimum per frame over 5 runs): max 4,671 → 449 µs; WIKill05 finishes over 8 updates
  (3,181 µs of fills), WIKill03 over 4. 3 of 5 single runs had max ≤ 505 µs; the other two had random-frame host noise.
- Decision: keep.

**(c) Bound the periodic passes.**
- Hypothesis: the trigger check (every 6th frame, max 76–115 µs) and the 1 s alias load scan (max 137–144 µs) are the
  next-largest periodic costs.
- Implementation (engine/quest/quest_ai.c):
  - triggers: round-robin over the player + 96 AI slots, a share each update, so each ref is still checked every 0.1 s;
  - load scan: the scan frame only builds the list; load events go out over the next 8 updates (≤ 24 per update).
- Measurement (HOST, chain): trigger pass per update avg 2.6 µs, max 29–54 µs; scan + load step max 38–74 µs. Chain
  p99 (minimum per frame) 56 → 40 µs.
- Decision: keep. MQ101 now ends at frame 51043 instead of 50999 (deterministic; load events are a few frames later).

**Measurement 1: chain MQ101 → MQ102A → MQ102, HOST, quest µs per frame.**

| Build | Single runs avg / p99 / max | Minimum per frame over 5 runs: avg / p99 / max |
|---|---|---|
| Before (4f31f01) | 16.3–19.1 / 63–80 / 12,027–13,800 | 15.5 / 59 / **12,027** (frame 23944, the KILL event) |
| (a) | 15.1–17.7 / 59–79 / 4,671–5,416 | 14.5 / 57 / 4,671 |
| (a)+(b) | 14.9–17.6 / 58–76 / 453–8,173 | 14.3 / 56 / 449 |
| (a)+(b)+(c) | 16.3–16.4 / 44–46 / 448–4,590 | 15.0 / 40 / 446 |
| Final (f2caee2) | 16.3–16.7 / 44–47 / 1,227–4,191 | 15.0 / 40 / **449** |

The final build's single-run maxima are noise frames: a different frame each run, absent from the per-frame minimum.

**Measurement 2: natural / forced stages, all 11 replay quests, HOST.** Identical before and after:
MQ101 82/0 (c1), MQ102A 6/11 (c1), MQ102 5/16 (c1), MQ103 3/7 (c1), MS13 1/15 (c1), MS14 2/16 (c1),
MS11 4/16 (c1), Favor104 2/3 (c1), Favor017 2/2 (c0), FavorJobsBeggars 0/0 (c0), FreeformRiverwood01 1/5 (c0).
Chain: MQ101 82/0, MQ102A 4/9, MQ102 3/14 (same as before).

**Measurement 3: per quest, single runs, HOST, quest µs avg / p99 / max.**

| Quest | Before | After |
|---|---|---|
| MQ101 | 20.4 / 72 / 13,277 | 19.2 / 48 / 443 |
| MQ102A | 6.2 / 47 / 426 | 6.6 / 25 / 287 |
| MQ102 | 6.2 / 48 / 354 | 6.5 / 33 / 218 |
| MQ103 | 15.2 / 58 / 461 | 14.6 / 42 / 192 |
| MS13 | 14.6 / 57 / 312 | 14.7 / 44 / 184 |
| MS14 | 11.4 / 53 / 309 | 11.3 / 37 / 378 |
| MS11 | 14.7 / 58 / 1,049 | 13.8 / 41 / 812 (final build, minimum per frame over 5 runs: 12.9 / 38 / 501) |
| Favor104 | 30.1 / 86 / 359 | 30.4 / 73 / 216 |
| Favor017 | 34.8 / 124 / 332 | 35.4 / 112 / 311 |
| FavorJobsBeggars | 42.7 / 132 / 360 | 40.7 / 125 / 178 |
| FreeformRiverwood01 | 25.8 / 85 / 305 | 25.9 / 76 / 182 |

"After" is the (a)+(b)+(c) build in a calmer period. The final build's single runs, taken while the machine was busier,
match it within noise except for one noise frame each in MQ101/MQ102A/MS11. MS11's 501 µs is its Start() of
MS11WuunferthArrest, now latent (it was 785 µs before HasRefType candidates and the latent Quest.Start).

**Measurement 4: live intro, `osk-sim --new-game --frames 150000 --fast`, HOST.**
Three runs each, alternating base and new; all six reach MQ101 "Make your way to the Keep" (stage 160, where osk-sim
stops). Quest µs per update from the app's shutdown line (the base binary got the same counters, patched into the
scratch worktree only).

| Run | Before avg / peak, updates > 1 ms / > 2 ms | After avg / peak, updates > 1 ms / > 2 ms |
|---|---|---|
| 1 | 17.6 / 11,735, 2 / 2 | 17.8 / 499, 0 / 0 |
| 2 | 17.4 / 12,154, 5 / 5 | 17.1 / 1,334, 1 / 0 |
| 3 | 17.1 / 12,305, 1 / 1 | 17.9 / 724, 0 / 0 |

- After: 6 deferred starts per run. WIChangeLocation01/02 and WIKill03/05 take 4–8 updates (WIKill05: 8 updates,
  3,099–3,181 µs of fills); the other two finish within one update. The longest single slice is 514–534 µs.
- Run 2's 1,334 µs update was 1,259 µs in scenes (scene code is unchanged). It was not in runs 1 and 3, so it looks
  like host noise, but that is not proven.

**PREDICTED HARDWARE.** Not measured. With the Vita CPU 5–8× slower than HOST:
- the start slice is wall-clock, so it stays 400 µs; with ~100 µs HOST of other quest work (×8), the worst quest frame
  is ~1.2 ms;
- a WIKill-sized start (~3 ms HOST of fills, ~24 ms on Vita) completes over ~60 frames (~1–2 s at 30–40 fps);
- watch the app's `quest: updates N avg X us peak P us, over 1 ms N, over 2 ms N` shutdown line and the first 32
  `quest: update N us (scenes, starts, AI, scripts)` lines (HANDOFF).

**Trade-offs.**
- A story-manager or Quest.Start start is RUNNING at once but completes over several updates: until then its aliases
  are partly filled and OnInit / the startup stage have not run. Other scripts, AI alias packages, dialogue conditions
  and QAFC can see that partial state. GetAlias, SetStage, Start, Stop, OnDeath to an alias and save finish it first.
- Start completion is tied to wall-clock time, so the frame on which it completes can vary between runs (the VM budget
  already varies the same way). The replay's stage counts did not change.
- Trigger checks are staggered per ref (each still every 0.1 s); alias load events arrive up to 8 updates later.
- GetIsVoiceType with a FLST parameter on a non-actor subject is now 0 (was unknown → passes). No fill changed in
  the 11 quests.
- Alias flag 0x20 "In Loaded Area" is still not honoured.

**Decision.** Keep all three. The quest system's worst frame in the replay goes from 12.0 ms to 0.45 ms HOST (target
< 1 ms met on HOST). Next: confirm on HARDWARE; if the slice is too long there, lower `OSK_QUEST_START_SLICE`.

## 2026-12-09 — T-CHARS2: skin soft light, skin specular, eye glint (HOST + EMULATOR + PREDICTED; no hardware)

- **Hypothesis:** skin reads ashen grey because the FaceGen / SkinTint shading lacks Skyrim's soft light through the
  `_sk` map and the `_s` specular. Adding both, plus the type-16 eye cubemap, costs about +12 fragment instructions and
  one fetch per skin pixel if the soft multiplier and the half vector come from the vertex shader.
- **Reference:** Skyrim LE's own FaceGen / SkinTint / Eye pixel shaders, disassembled locally. Formulas are in
  docs/actors/README.md "T-CHARS2".
- **Test (HOST):** ctest 67/67 (test_oskc_assets: materials, `_s` sibling, derived texture; test_gfx_actorshade:
  gating, eye block, soft-light reference soft(0, 0.4) = 0.198). The Vita build is clean. check_no_gl OK.
- **EMULATOR A/B** (Vita3K muted, same build and data `~/OpenSK-Vita-data-chars2`; "before" = the gfx_skinss_off +
  gfx_eyeenv_off triggers; route chars2_closeup, NPC_ 00035533 seated on the Riverwood porch, 12:00 SkyrimClear;
  30x30 window-pixel patch means):

  | patch / shot | before | after |
  |---|---|---|
  | cheek 38 s | 64.4, 63.7, 57.6 | 67.9, 65.9, 59.3 |
  | cheek 41 s | 62.5, 60.8, 54.2 | 66.1, 62.9, 56.0 |
  | cheek 44 s | 59.4, 57.6, 50.1 | 61.0, 58.4, 50.9 |
  | hand 38 s | 44.2, 41.6, 34.8 | 47.3, 43.4, 36.4 |
  | hand 41 s | 45.3, 41.5, 34.3 | 47.3, 42.4, 35.1 |

  - Eyes: catchlights visible after, flat dark irises before.
  - A first "after" run gave chrome-like hands: a missing `_s` defaulted to a full mask, and the hands NIF has no slot 7.
    Fixed with the TXST `_s` sibling and "missing = no specular", then re-run.
  - Route frame avg 33.33 ms in every run. This is Vita3K, correctness only.
- **PREDICTED cost (gxpstat):**
  - head fragment 23 -> 35 instructions (4 -> 5 textures);
  - body/hands fragment 22 -> 34 (2 -> 3);
  - skin vertex 109/110 -> 149/150;
  - eyes litnm_f 17 -> litnm_eye_f 32 (cube fetch non-dependent).
  - A face covering 10 % of the screen: about +0.6 M fragment instructions per frame.
  - HARDWARE not measured.
- **Decision:** keep. These are Skyrim's terms, and the cost is bounded to skin and eye pixels. The face front at noon
  stays mostly ambient-lit, as in Skyrim's formula. Its cool tone comes from the cyan DALC ambient and the unapplied
  HDR sunlight scale (2.70), both env follow-ups.

## 2026-12-09 — HARDWARE: main 217be1e routes + instancing A/B + GPU attribution matrix (lead)

Results folders:
- bench/hardware/engine_20261209_1039_217be1e_merged_main (routes)
- bench/hardware/engine_20261209_1044_217be1e_inst_off (routes, gfx_inst.txt=0)
- bench/hardware/engine_20261209_1051_217be1e_gpumatrix (GPU matrix, 5 poses)

The Vita data was the slice paks from before T-FXANIM / T-CHARS / T-CHARS2, so their data-side changes are not
in these numbers. Their code-side program changes are.

**Routes (unsampled frames: GPU-timing sample frames excluded; ms; hitches = frames over the 33.4 ms vsync):**

| route | 08:20 bc90a18 avg / p99 / hitches | 10:39 217be1e avg / p99 / hitches | 10:44 inst off avg / p99 / hitches |
|---|---|---|---|
| riverwood_approach | 32.47 / 41.40 / 0 | 33.32 / 50.08 / 15 | 32.87 / 53.33 / 12 |
| riverwood_bridge_idle | 32.21 / 33.41 / 0 | 32.24 / 33.42 / 0 | 32.24 / 33.41 / 0 |
| riverwood_interior | 31.90 / 33.41 / 0 | 32.01 / 33.41 / 0 | — |
| riverwood_walk | 32.16 / 33.93 / 0 | 32.31 / 42.10 / 0 | 32.41 / 50.00 / 3 |
| riverwood_whiterun_flythrough | 32.74 / 50.06 / 13 | 34.30 / 50.09 / 46 | 33.60 / 50.08 / 29 |
| whiterun_plains_vista | 31.99 / 33.87 / 2 | 32.10 / 49.75 / 0 | 32.13 / 49.73 / 3 |

- Hitch class: every new hitch is `gpu_wait`, plus 1 `cpu_sim` on the approach.
- CPU per frame (217be1e): 4.9 ms (interior) to 16.0 ms (approach).
- Sampled GPU time on the flythrough: median 24.5 ms → 25.6 ms, p90 27.0 → 31.8, max 31.7 → 38.1.
- The slow frames sit in the first 10 s (Riverwood / the river), where triangles rose by about 55k.

**Instancing (T-M2) on Vita:**
- GPU-neutral: matrix inst_off −0.04 ms; flythrough sampled GPU median 25.6 on vs 25.9 off.
- Saves 0.3–0.8 ms CPU per frame on the routes.
- Route hitch counts move both ways (flythrough 46 → 29 off, walk / vista 0 → 3 off), which is within run-to-run noise at this GPU load.
- Decision: keep it on.

**GPU matrix, riverwood_bridge (same pose as the 06:36 49bf0a7 matrix):**
- Baseline 26.43 ms / 483k tris → 27.53 ms / 539k tris.
- riverwood_overlook: 22.88 ms / 403k → 24.14 ms / 460k.
- That is about 1.2 ms for about 56k triangles, matching the matrix's own LOD cost (lod_off: −4.6 ms for −199k tris, about 23 µs per 1k tris).
- Cause: e21477d (LOD quadtree rooted over every LOD block: the floating-tree fix).

**HOST check of that cause (osk-sim flythrough, triangles avg):**
- Current: 431k.
- Object LOD (kind 1) limited to the old grid roots: 340k.
- LOD radius 61 cells (Skyrim fBlockMaximumDistance 250000): 442k; 40 cells: 440k.
- So the extra triangles are object LOD just outside the slice grid, which is visible from Whiterun and Riverwood.
- Decision: keep them (fidelity) and recover GPU time elsewhere.

**Largest GPU levers by the matrix, riverwood_bridge 27.5 ms:**

| lever | cost | variant |
|---|---|---|
| all alpha-tested draws | 8.5 ms | discard_off |
| discard instruction alone | 6.7 ms | no_discard |
| lit fragment lighting | 5.8 ms | unlit_frag |
| normal mapping | 4.6 ms | no_normalmap |
| object LOD | 4.6 ms | lod_off |
| point lights | 1.8 ms | — |
| actors | 1.5 ms | — |
| sky | 0.6 ms | — |

- Vertex + raster floor is 15.3 ms (flat_half_res − clear).
- CDRAM is 81.6 / 81.9 MB at the vista pose and 79.7 at the overlook: near full. New texture data (T-CHARS2 derived skin maps, sky) needs budget checks.

## 2026-12-09 — T-SKY: Skyrim cloud layers on clouds.nif (EMULATOR correctness + PREDICTED GPU cost; no hardware)
- **Hypothesis:** the dark grey "smoke column" over Whiterun (T-GLITCH) is the v seam of the planar cloud projection
  (inc_sky_vert.cg, `uv = d.xy / (z + 0.15)`). Skyrim's cloud textures are dome textures: they tile in u and not in v,
  and `skyrimcloudshorizon01` is 4 strips stacked in v. Drawing each weather layer on its own `meshes/sky/clouds.nif`
  shape, with the original UVs and vertex alpha, removes the seam and gives Skyrim's sky.
- **Implementation:** `osk-sky` -> `sky.osk` (osk/sky.h OSKY v1: 29 layers, 1228 verts, 1401 tris, 35,360 B). The env
  keeps every layer (`OSK_ENV_MAX_CLOUDS` 32, draw order `osk_env_cloud_draw_order`). gfx draws one alpha-blended
  `skylayer_v/f` draw per enabled layer after a cloud-free dome. The layer mapping is in INTERFACES.md "Sky cloud
  layers". Fallback without `sky.osk` = the old planar path, unchanged.
- **Test (HOST):** ctest 68/68 (new `test_sky`: converter, payload contract, coverage estimator; env_test: draw order).
  `scripts/check_no_gl.sh` OK. Vita build clean.
- **Test (EMULATOR, Vita3K, audio muted, correctness only):** same VPK; capture mode (`capture.txt`: pinned free
  camera, held hour, weather forced, now without a transition); window shots at 75 s and 105 s. "Before" = the same
  build without `sky.osk` staged, i.e. the unchanged planar fallback.
  | view (capture.txt) | before | after |
  |---|---|---|
  | Whiterun `24230 -9340 -3000 -69 0 12 12F89` SkyrimCloudy | dark grey column rising from the horizon left of the shrine, smeared band beside it (= the lead's T-GLITCH artefact) | no column; cumulus field over the whole sky, a horizon bank behind the mountains, blue gaps (Skyrim's cloudy day) |
  | same pose, `... 12 81A` SkyrimClear | streaky planar cirrus, no seam in this heading | thin wispy cirrus up high + soft horizon clouds, mostly blue |
  | same pose, `... 12 C821F` SkyrimOvercastRain | a dark vertical column on the left (the same v-seam), light streaky sky around it | no column; a dark, even storm ceiling down to the horizon |
  | same pose, `... 19 81A` SkyrimClear dusk | red-lit planar cirrus over the whole sky | sun disc visible; sky mostly clear and darker; sparse blue-grey clouds near the horizon, little red tint (open: not yet compared against the original game's sunset look) |
  | Riverwood `17500 -50500 1400 45 20 12 81A` clear, looking up | blue sky with clouds through the canopy | almost the same; cloud shapes differ slightly, no artefacts |
  The gfx stats line shows `sky 13` draws for SkyrimClear (dome + 12 layers) and `sky 9` for SkyrimCloudy (dome + 8)
  in the after runs, and `sky 1` before. Shots are kept out of the repo (game content).
- **Measurement: layer counts and coverage (PREDICTED, geometric, `~/OpenSK-Vita-data-sky/sky_report.txt`).**
  - Enabled layers per weather (Skyrim.esm, 67 weathers with clouds): mean 8.7, max 12 at a given time of day
    (13 listed for SkyrimClearVT_A). Clear 12, Cloudy 8, Fog 6, OvercastRain / StormRain / OvercastSnow 9.
  - Cloud fragments in screens (522,240 px = 1), counting only pixels above the horizon, 8 headings averaged, FOV 65.
    This is an upper bound: terrain and buildings hide more. Sky pixels: 0.50 screens at pitch 0, 0.88 at pitch 20.
  - The biggest layer is 27 `14_CDLower` (whole hemisphere): 0.50 / 0.88 screens.
- **Measurement: shader cost.** gxpstat.py on the Vita build:
  - `skylayer_f`: 2 USSE instructions + 1 non-dependent texture read.
  - `skylayer_v`: 11 instructions.
  - The old `skycloud_f` was 30 + 2 textures; the dome now uses `sky_f`, 24 + 0.
  - Per frame: 1401 cloud triangles at most; 8-12 extra draws, about 20-30 us CPU at 2.5 us per draw + texture switch
    (HARDWARE calibration row).
- **Measurement: GPU cost model (PREDICTED).** Slopes from the HARDWARE calibration `hwcal_20261208_121658.json`:
  - blended full-screen layer: 0.484 ms;
  - UBC1 1:1 texture fetch: 0.506 ms per screen (tex.ubc1.uv1 1318 - fs varying_only 812 us);
  - one fragment instruction: about 0.30 ms per screen (fs_alu float slope).
  - So each screen of cloud fragments costs 0.99-1.29 ms, and the old planar clouds cost 2.8 ms per screen of sky
    (6 instructions + 2 fetches more than `sky_f`).
  | weather (day) | layers | screens p0 / p20 | new clouds ms p0 / p20 | old planar ms p0 / p20 |
  |---|---|---|---|---|
  | SkyrimClear | 12 | 1.45 / 2.14 | 1.4-1.9 / 2.1-2.8 | 1.4 / 2.5 |
  | SkyrimCloudy | 8 | 1.34 / 2.27 | 1.3-1.7 / 2.2-2.9 | 1.4 / 2.5 |
  | SkyrimFog | 6 | 1.31 / 2.59 | 1.3-1.7 / 2.6-3.3 | 1.4 / 2.5 |
  | SkyrimOvercastRain | 9 | 1.84 / 3.15 | 1.8-2.4 / 3.1-4.1 | 1.4 / 2.5 |
  | SkyrimStormRain / OvercastSnow | 9 | 1.76 / 3.08 | 1.7-2.3 / 3.0-4.0 | 1.4 / 2.5 |
  | SovngardeFog (worst) | 12 | 2.53 / 4.17 | 2.5-3.3 / 4.1-5.4 | 1.4 / 2.5 |
  - Net change against the old path, unoccluded sky:
    - clear / cloudy / fog: -0.4 to +0.5 ms;
    - overcast / storm: +0.4 to +1.0 ms at pitch 0, +0.6 to +1.6 ms looking up.
  - In towns, buildings hide part of the sky, so the real cost is lower than these numbers.
- **Decision:** keep. Stage `~/OpenSK-Vita-data-sky/sky.osk` to `ux0:data/opensk/sky.osk`; `scripts/build_data.sh` now
  builds it after env.osk.
  - No layer merging: no two layers of a weather share geometry. Each shape is a different dome piece; only
    `12_CDHorizon_1..4` have the same shape, and a weather enables one of them.
  - Zero-alpha triangles are dropped offline, and layers with alpha <= 1/255 or a non-resident texture are skipped.
  - Next, if HARDWARE shows the overcast cost: a sky-quality cap that drops the `13_*_E/W` side pieces and layers
    whose alpha-weighted coverage is small.
  - Open: cloud scroll speed (env model, (byte - 127) / 1270 uv per real second) looks fast in the 75 s -> 105 s
    shots; it is unchanged here and not compared with the original.

## 2026-12-09 — HARDWARE: T-SKY cloud layers A/B (same build 334f6c3, sky.osk absent / present)

Results folders:
- bench/hardware/engine_20261209_1116_334f6c3_sky_off
- bench/hardware/engine_20261209_1120_334f6c3_sky_on

Sampled GPU ms (median / p90), unsampled hitches:

| route | sky.osk absent (planar fallback) | sky.osk present (clouds.nif layers) | Δ GPU median |
|---|---|---|---|
| riverwood_approach | 29.2 / 32.3, 3 hitches | 29.8 / 32.8, 10 hitches | +0.6 |
| riverwood_bridge_idle | 26.2 / 26.3, 0 | 26.4 / 26.6, 0 | +0.2 |
| riverwood_walk | 23.9 / 28.4, 1 | 24.2 / 28.4, 2 | +0.3 |
| riverwood_whiterun_flythrough | 25.9 / 32.7, 37 | 26.6 / 32.8, 42 | +0.7 |
| whiterun_plains_vista | 23.3 / 24.5, 2 | 24.0 / 25.1, 1 | +0.7 |
| riverwood_interior | 14.9 / 16.0, 0 | 15.0 / 16.0, 0 | +0.1 (noise) |

- Cost: +0.2 to +0.7 ms GPU at the default clear weather. That is inside T-SKY's PREDICTED −0.4..+0.5 ms for clear weather, plus a small overshoot.
- CPU: +0.1 ms. Draws: +19 (the layers).
- Decision: keep (the planar path's v-seam column was a visible artefact). sky.osk stays staged on the Vita.
- The remaining gpu_wait hitches (approach, flythrough) are the GPU budget at about 30-33 ms p90 -> T-ALPHA.

## 2026-12-09 — T-LIGHT: Skyrim scene lighting composition (HOST + EMULATOR; PREDICTED cost; no hardware)

- **Hypothesis:** exteriors look grey-cyan and flat because the directional light misses Skyrim's imagespace HDR
  sunlight scale (2.70 at a clear noon). Skyrim's HDR tonemap is close to the identity once eye adaptation settles, so
  the scale shows almost 1:1 in Skyrim's image. Applying it together with Skyrim's contrast pivot (the adapted scene
  luminance) on the CPU costs nothing on the GPU.
- **Reference [DIS]:** Skyrim LE imagespace002 PS #15 (tonemap + cinematic) and the runtime adapt pass, disassembled
  locally. Formulas and evidence levels are in docs/env/LIGHTING.md. DALC is read correctly: the cyan is real sky light
  in the data.
- **Implementation:** `engine/env` only: `sun_color = sunlight × sunlight_scale`, plus the tonemap ratio and a
  calibrated pivot folded into the grade matrix. No shader change. A/B: `light_off` / `OSK_LIGHT_OFF=1`.
- **Pivot calibration (HOST, osk-view `--hdr --no-grade --stats`):** 288 frames (6 views × 6 weathers × 8 hours).
  The fit `0.26 luma(amb) + 0.33 luma(fog far)` has RMS 0.051 (rel 19 %); the old formula with the scaled sun has
  rel 30 %. Per-hour means are within 0.03.
- **HOST A/B (osk-view 960×544, `--no-hdr` vs default; channel ≥ 254 = clip):**

  | view | before luma / R−B / clip | after luma / R−B / clip |
  |---|---|---|
  | Riverwood noon (SkyrimClear) | 64.6 / −2.4 / 0.00 % | 94.9 / +7.1 / 0.76 % |
  | Riverwood street noon | 60.8 / +0.7 / 0.03 % | 89.6 / +10.3 / 2.31 % |
  | Whiterun approach 18:30 (ClearTU) | 51.2 / +13.9 / 0.02 % | 59.8 / +19.1 / 0.10 % |
  | Riverwood 00:00 | 16.3 / −9.0 / 0.00 % | 30.6 / −14.8 / 0.00 % |
  | snow mountain noon (ClearSN) | 84.6 / −26.4 / 0.05 % | 93.5 / −22.6 / 0.07 % |
  | valley with river noon | 45.8 / +5.2 / 0.00 % | 72.3 / +16.1 / 0.51 % |
  | Riverwood cloudy noon | 73.7 / −3.2 / 0.00 % | 103.8 / +7.4 / 0.98 % |

- **EMULATOR A/B (Vita3K muted, same build and data, private pak folder via data_root.txt, `light_off` for
  "before"; static free-camera routes with `weather … instant`; whole 960×544 frame from the window shot):**

  | view (shot) | before luma / p95 / R−B / clip | after luma / p95 / R−B / clip |
  |---|---|---|
  | Riverwood street 12:00 (65 s) | 64.2 / 124.1 / −1.6 / 0.00 % | 90.5 / 189.1 / +5.6 / 0.54 % |
  | Whiterun approach 18:30 ClearTU (116 s) | 52.1 / 84.8 / +14.2 / 0.00 % | 61.6 / 112.9 / +19.2 / 0.00 % |
  | Riverwood street 00:00 (89 s) | 18.1 / 40.4 / −7.4 / 0.00 % | 31.7 / 67.1 / −11.7 / 0.00 % |
  | Sleeping Giant Inn (146 s) | 35.1 / 68.2 / +3.7 / 0.10 % | 37.9 / 77.0 / +3.3 / 0.10 % |
  | NPC close-up, porch 12:00 (41 s) | 33.2 / 76.9 / −2.7 / 0.00 % | 32.9 / 127.1 / −1.4 / 0.06 % |

  NPC close-up patches (15×15, run 1, 41 s, before → after): face 55.5,56.8,56.0 → 56.2,55.0,53.3 (in shade, ambient
  lit, slightly warmer); sunlit hand 40.4,36.9,33.6 → 56.8,48.6,41.7; sunlit plank 63.8,66.3,60.2 → 117.6,118.3,104.9;
  shaded wall 26.0,29.2,28.7 → 18.2,21.4,20.9 (darker: higher contrast pivot). Every route ran all 541 frames in both
  runs (frame avg 33.3 ms: Vita3K, correctness only).
- **Cost:** GPU 0 (no shader, program or uniform-size change; two frame-block values differ). CPU PREDICTED < 1 µs
  per frame (about 20 flops in `finish_light` / `finish_grade`).
- **Decision:** keep. Sunlit surfaces turn warm and dominant over the cyan sky light, dusk turns golden and nights
  moonlit blue, all from the record values, with ≤ 0.8 % clipped pixels in emulator and host views (2.3 % on a
  sun-facing cobbled street, HOST). Known limits: no sun shadows, so surfaces Skyrim shades stay sunlit; the CPU
  pivot cannot follow per-view adaptation (mostly-shade frames come out darker than Skyrim's measured adaptation
  would make them). HARDWARE look pending.

## 2026-12-09 — HARDWARE: T-LIGHT on main a3f6637 vs 334f6c3 sky_on

Folder: bench/hardware/engine_20261209_1128_a3f6637_light.

**GPU:** unchanged, as PREDICTED (no shader change).

| route | GPU median, 334f6c3 sky_on | GPU median, a3f6637 |
|---|---|---|
| approach | 29.8 | 29.7 |
| bridge | 26.4 | 26.4 |
| walk | 24.2 | 24.3 |
| flythrough | 26.6 | 26.6 |
| vista | 24.0 | 24.0 |
| interior | 15.0 | 14.8 |

**CPU:** −0.1 to −0.2 ms.

**Unsampled hitches:**

| route | 334f6c3 sky_on | a3f6637 |
|---|---|---|
| approach | 10 | 21 |
| flythrough | 42 | 47 |

GPU p90 is equal in both runs, so the hitch counts are noise: these routes run at the edge of the 33.4 ms budget, and every sub-ms GPU variation changes the count. That edge is T-ALPHA's target.

## 2026-12-09 — T-VMEM: Vita GPU memory budget for the merged data (HOST pool model + EMULATOR + PREDICTED; no hardware)

- **Question:** does the merged data fit in GPU memory without allocation failures or streaming stalls? The merged
  data is T-FXANIM meshes.osk with material animation tables, T-CHARS2 actor paks with derived skin textures,
  T-CHARS actor_records, T-SKY sky.osk and the T-GLITCH waterfall fix. Is "CDRAM full" by design or an overcommit?
- **CDRAM accounting (HARDWARE 334f6c3 init log + audit, Riverwood/Whiterun routes):**
  - CDRAM pool 80 MB: display buffers 6,120 KB, built-ins 78 KB, UI images ~1,536 KB (hud.osk, counted under
    "other"), material pages 136 KB, then streamed payloads (textures ~40 MB, meshes ~28.6 MB, terrain 2.7 MB,
    W2 synthetic 0.8 MB).
  - Main pool 32 MB (uncached): rings 5,248 KB, depth 2,040 KB, frame ring 768 KB, patcher 256 KB, plus payload spill
    (textures 10–13 MB, meshes 3.5 MB).
  - OS: 110 MiB CDRAM free at app start (largest block 96 MiB). The 16 MiB parameter buffer is most likely in CDRAM,
    which leaves ~14 MiB of CDRAM unused beyond our 80 MB pool.
  - **By design, not an overcommit.** `osk_gfx_suggest_budgets` sizes the residency budgets (31/52/5 = 88 MB) for
    CDRAM + main together (112 MB minus 14.2 MB gfx-held minus reserve). CDRAM fills first and the rest spills to
    main. At the limit, a payload that fits in neither pool (full or fragmented) is a GPU alloc failure. The
    residency manager counts it (`gpu_alloc_failures`, `budget_stalls`) and retries; the object draws late.
  - Spill placement is arbitrary (first fit after CDRAM is full). HARDWARE hwcal: textures fetched from main cost
    1.68× CDRAM, a vertex buffer in main costs +3.40 ms per Mtri (+31 %).
- **Model (HOST, new):** osk-sim `OSK_GPU_POOLS` places every payload with the renderer's GfxRange allocator, using
  the same pools, fixed allocations, pool order and deferred frees. All six bench routes run in one process (as on
  hardware) with `OSK_STREAM_SIM=cardseq`.
  - Calibration, slice data, 80 + 32, UI in CDRAM (the HARDWARE configuration):

    | | peak used | CDRAM peak | GPU alloc failures |
    |---|---|---|---|
    | HOST model | 108,189 KB | 81,837 KB | 1 |
    | HARDWARE audit 334f6c3 | 107,816 KB | 81,832 KB | 0 failures logged |

- **Headroom candidates (measured HOST, or PREDICTED from the HARDWARE slopes):**
  - **Unused CDRAM → secondary pool (taken).** About 14 MiB of free CDRAM, PREDICTED ≈ 10 MB usable after a 4 MB margin.
  - **UI images CDRAM → main (taken).** 1.5 MB. PREDICTED cost < 0.02 ms: two HUD images, few pixels.
  - **Mip drop / tighter mesh budget (rejected).** Not needed once CDRAM2 exists. A tighter budget is the fallback
    without it (below).
  - **CPU-only mesh tables in GPU memory (rejected).** 3.25 + 0.61 MB of 340 MB of payload (1.2 %).
  - **Derived skin textures (fine).** 25 RGBA8 textures, each ≤ 342 KB.
  - **Duplicates / leaks (none found).** The model's live count returns to the resident set. Deferred frees were
    pending 0 at exit.
  - **Render targets (unchanged).** Display 3 × RGBA8, 6.1 MB, D24S8 depth in main.
  - **Frame ring (no change).** Now audited: EMULATOR peak 240 of 256 KB per frame, 0 failures (128 KB is the
    instancing reserve).
- **Implementation:**
  - `GFX_POOL_CDRAM2` is allocated after every fixed allocation from the CDRAM the OS still has free:
    `min(free − 4 MB, 32 MB)`. Payload order is CDRAM → CDRAM2 → main.
  - **CDRAM2 is headroom, not budget.** If the budgets grew with CDRAM2, failures went up (below), and emulator and
    hardware budgets would diverge.
  - Without CDRAM2 (or under 4 MB), the shortfall is reserved, giving 29 / 50 / 5.
  - UI images go to main.
  - Audit fields and log lines were added. The budget formula moved into portable `gfx_budgets_from_pools`, shared
    with the host model.
  - Knobs: `gfx_cdram2_off`, `gfx_cdram2_margin_mb`, `gfx_cdram2_budget` (INTERFACES.md).
- **Data set:** `~/OpenSK-Vita-data-vita2` (NEW; `scripts/stage_vita_vmem.sh build`).
  - meshes.osk was regenerated with this checkout's osk-mesh: 7,902 meshes, 27 no-shader shapes skipped,
    T-FXANIM tables on 353 meshes, v1.8 classes. It was re-laid out in T-R2 order, 357,769,737 B.
  - textures_tail.osk was rebuilt (2,143,406 B). It is byte-identical to chars2's.
  - From chars2: actors, actors_npc, actors_npc_tex, player_skin. From chars: actor_records, records.
  - sky, hud and meshes_lodblk come from their own folders. Everything else is slice symlinks.
- **HOST pool model, new data (all routes, 5,176 frames, 80 + 32 MB):**

  | configuration | budgets MB | GPU alloc failures | peak used KB | main peak KB | payloads placed in main | budget-stall frames |
  |---|---|---|---|---|---|---|
  | old policy (UI in CDRAM) | 31/52/5 | **29** | 108,157 | 29,686 | 378 | 153 |
  | UI in main, no CDRAM2 | 31/52/5 | **17** | 108,169 | 30,176 | 367 | 81 |
  | + CDRAM2 10 MB, budgets grown from it | 34/59/5 | **132** | 117,992 | 30,371 | — | 132 |
  | + CDRAM2 5 MB, fixed budgets | 31/52/5 | 0 | 108,051 | 25,887 | 189 | 64 |
  | **final: + CDRAM2 10 MB (hardware PREDICTED)** | 31/52/5 | **0** | 108,125 (CDRAM 81,840, CDRAM2 9,964) | 21,040 | 82 | 64 |
  | no CDRAM2, hand budgets | 30/49/5 | 0 | 104,094 | 26,429 | 304 | 257 |
  | no CDRAM2, hand budgets | 29/47/5 | 0 | 100,451 | 24,399 | 248 | 337 |
  | **final, no CDRAM2 (formula fallback)** | 29/50/5 | **0** | 104,093 | 26,192 | 314 | 240 |

  - **Peak resident per category (final, 10 MB CDRAM2):** mesh 38,310 KB, texture 53,579 KB, terrain 4,354 KB.
  - **Per pool (final, 10 MB CDRAM2):**
    - CDRAM: mesh 37,980, texture 46,004, terrain 3,940 KB.
    - CDRAM2: mesh 3,435, texture 7,073, terrain 907 KB.
    - main: mesh 7,692, texture 4,441, terrain 0 KB.
  - **Per route (final, 10 MB CDRAM2):** `gpu_kb` max is 106,333 / 104,786 / 90,720 / 105,433 / 108,125 / 106,393
    for approach / bridge_idle / interior / walk / flythrough / vista. Placeholder draws are 0 on every route.
  - **Stream stalls:** 14 frames on approach and 5 on the flythrough. The same route starts have 10 and 4 on the
    slice data, which has no memory pressure, so these are first-load stalls of the cardseq stream model and not
    memory stalls.
  - **No-CDRAM2 fallback:** more LRU churn (walk: 76 budget-stall frames vs 15) but no failures and no placeholders.
- **PREDICTED GPU effect (hwcal slopes; not measured):** fewer payloads in main: 82 instead of 367, and main mesh
  peak 7.7 vs 11.3 MB.
  - Mesh cost ≈ Δ(main fraction of drawn tris) × tris × 3.40 ms/Mtri. Today's spill costs at most ~0.5 ms.
  - Texture cost ≈ Δ(main fraction) × 0.68 × texture fetch time (0.42–1.20 ms in the HARDWARE matrix). Today at most
    ~0.16 ms.
  - Expected saving: a few tenths of a ms where the spill is drawn. UI in main: < 0.02 ms.
- **EMULATOR (Vita3K muted, correctness only):** final build, private pak folder `ux0:data/opensk_vita2/`
  (symlinks to the vita2 set), all six routes in one boot.
  - Pools and budgets:
    - `pool osk_cdram2: 28672 KB`. Vita3K reports 112 MB of CDRAM free and does not count the parameter buffer.
    - `budgets: … CDRAM2 28672 KB headroom, not counted … -> mesh 31 MB, texture 52 MB, terrain 5 MB`, the same as
      hardware.
  - Results: 6 run, 0 skipped. Every route has `allocfail 0`, `gpu_alloc_failures` 0, `stream_stalls` 0 and
    placeholder draws 0. Budget-stall frames: 26 approach, 48 walk, 26 flythrough, 0 elsewhere (at most 2 per
    frame).
  - `gpu_kb` max: 106,168 / 104,599 / 90,822 / 104,892 / 107,827 / 103,575.
  - Audit: CDRAM2 used 16,756 then 15,524 of 28,672 KB, UI images 1,280 KB in main, frame ring peak 241 of 256 KB,
    0 frame ring failures.
  - The `EXC_BAD_ACCESS` / write-protect markers in vita3k.out are at boot, before the first route, as in every
    Vita3K run.
  - An earlier run with budgets grown from CDRAM2 (41/69/5) also had 0 failures. Only 28 MB of CDRAM2 covers that,
    so it was rejected for hardware.
- **Decision:** keep.
  - CDRAM2 as uncounted headroom + 31/52/5 budgets (29/50/5 without CDRAM2) + UI in main: the HOST model shows 0 GPU
    alloc failures on the merged data in both cases (17–29 with the old policy).
  - EMULATOR is clean.
  - Payloads in main drop from 367 to 82 with a 10 MB CDRAM2 (PREDICTED small GPU win).
- **HARDWARE to check (lead):**
  - Log lines:
    - `T-VMEM: OS free CDRAM … after the pools`;
    - `pool osk_cdram2 … KB` (PREDICTED ≈ 10 MB);
    - `budgets: … -> mesh 31 MB, texture 52 MB` (29/50 if CDRAM2 < 4 MB);
    - the audit `T-VMEM` line.
  - Route `allocfail` 0.
  - A/B `ux0:data/opensk/gfx_cdram2_off` for GPU ms (spill cost).

## 2026-12-09 — HARDWARE: T-VMEM A/B and the 12:31 GPU slowdown (device state, not code)

**Hypothesis:** T-VMEM (2d96c01: CDRAM2 pool, UI images in main) made the GPU 0.7–2.9 ms slower than a3f6637 at 11:28.
**Test:** same-session hardware runs, all on the same Vita and the same data set:
- `engine_20261209_1231_2d96c01_vmem`: T-VMEM default.
- `engine_20261209_1235_2d96c01_vmem_off`: with `gfx_cdram2_off`.
- `engine_20261209_1239_2d96c01+_ui_cdram`: UI images moved back to CDRAM.
- `engine_20261209_1243_a3f6637_rerun_a3f`: the old a3f6637 build, rebuilt and rerun.
- `engine_20261209_1250_2d96c01+_clocklog`: adds a log of the clocks and device state.

**Measurement:** median sampled GPU time in ms, taken from the `gpu_us` column.

| route | a3f6637 @11:28 | a3f6637 rerun @12:43 | 2d96c01 @12:31 | 2d96c01+ clocklog @12:50 |
|---|---|---|---|---|
| riverwood_approach | 29.7 | 30.3 | 30.1 | 30.1 |
| riverwood_bridge_idle | 26.4 | 27.2 | 27.2 | 27.1 |
| riverwood_walk | 24.3 | 25.4 | 25.5 | 25.3 |
| riverwood_whiterun_flythrough | 26.6 | 26.9 | 27.2 | 27.1 |
| whiterun_plains_vista | 24.0 | 26.5 | 26.3 | 26.1 |
| riverwood_interior | 14.8 | 17.7 | 17.5 | 17.7 |

- The unchanged a3f6637 build is just as slow at 12:43 as T-VMEM at 12:31. The slowdown therefore comes from the device state, not from T-VMEM.
- Turning CDRAM2 off or moving the UI images back to CDRAM made no difference.
- The clocklog run reads back ARM 444, bus 222, GPU 222 and xbar 166 MHz, so the clocks are at maximum. It also reads battery 65%, not charging, and battery temp_raw 3104–3111 (probably 31 °C).
- The cause of the shift between 11:28 and 12:31 is still unknown. Possible causes are thermal state or charging state; neither was logged at 11:28.
- From this build onward, every summary.json includes a `device` block and the log contains a `platform: clocks` line.

**T-VMEM itself on hardware:**
- CDRAM2 pool is 12288 KB; OS-free CDRAM goes from 98304 to 4096 KB.
- Budgets are 31/52/5 MB.
- 0 GPU allocation failures on every route, with CDRAM2 on and off.
- Textures placed in main memory drop from 83 to 3.

**Decision:** keep T-VMEM. Compare hardware results only within the same session. Check the `device` block before comparing runs.

## 2026-12-09 — T-ALPHA: alpha-tested fragment cost (HOST + EMULATOR correctness + PREDICTED; HARDWARE A/B pending)
- **Hypothesis.** Per the HARDWARE matrix at 217be1e (riverwood_bridge, baseline 27.53 ms GPU), all alpha-tested draws
  cost 8.53 ms (`discard_off`) and the discard instruction alone costs 6.67 ms (`no_discard`). On the SGX543 TBDR a
  punch-through (PT) primitive flushes the opaque fragments queued under it, so every PT fragment and the opaque
  surfaces behind solid texels get shaded. Five levers:
  1. Draw alpha-tested materials that can never discard as opaque. These are authoring leftovers such as walkways and
     thatch (`OSK_MAT_ALPHA_TEST` with solid texture alpha).
  2. A depth pre-pass for the alpha-test pass, late or early.
  3. Front-to-back distance bands inside the alpha-test pass.
  4. A normal-map program LOD for small statics.
  5. Fix: gpu_matrix skip variants drew instanced items anyway.
- **Implementation.** INTERFACES.md "Alpha-tested fragment cost (T-ALPHA)". Every switch defaults to OFF, and each has
  a Vita switch file in `ux0:data/opensk/` and a gpu_matrix row:

  | switch | file (content) | matrix row |
  |---|---|---|
  | never-discarding alpha test → opaque, same image | `gfx_at_solid.txt` (`1`) | `at_solid_1` |
  | same, with the material program (normal / specular maps back, Skyrim look) | `gfx_at_solid.txt` (`2`) | `at_solid_2` |
  | depth pre-pass, late (after opaque + terrain) | `gfx_at_prepass.txt` (`1`) | `at_prepass` |
  | depth pre-pass, early (before all draws) | `gfx_at_prepass.txt` (`2`) | `at_prepass_early` |
  | front-to-back bands in the alpha-test pass | `gfx_at_order.txt` (`1`) | `at_f2b` |
  | normal-map program LOD (< N px radius → per-vertex lit twin) | `gfx_nm_lod.txt` (`32`) | `nm_lod_32` |
  | at_solid 2 + bands | — | `talpha_all` |
  | all off | — | `talpha_off` |

  - `at_solid` needs the derived table `atsolid.osk` (osk/atsolid.h). It was built by
    `osk-view --atsolid-scan` in 2-3 s and lists 286 meshes / 305 of 2,461 alpha-tested materials (6,896 B).
    - HARDWARE set: `~/OpenSK-Vita-data-talpha/hw_vita2/atsolid.osk` (vita2 meshes.osk + td1 meshes_lodblk.osk).
    - Vita3K set: `~/OpenSK-Vita-data-talpha/base/atsolid.osk` (`~/OpenSK-Vita-data`).
    - A stale table is ignored.
- **Test (HOST).**
  - ctest 69/69, with the new `test_asset_atsolid` (sidecar → `OSK_MAT_AT_SOLID` hint, stale entry ignored, residency
    pass unchanged).
  - `scripts/check_no_gl.sh` OK; Vita build has no warnings.
  - The scan's per-material result equals osk-view's per-pose, per-triangle analysis at all 4 matrix poses: same draws
    and same pixels.
- **Measurement (HOST, osk-view `--talpha-stats`, 960x544, mesh LOD 2 px, hour 12).** Units are screens of
  522,240 px. "PT frags" = punch-through fragments that pass the scene depth (shaded on the Vita).

  | pose | alpha-test cutout: PT frags (f2b) | never-discards: draws / PT frags / visible | opaque px hidden behind solid alpha texels (cutout + never-discards) | NM visible < 32 px |
  |---|---|---|---|---|
  | riverwood_bridge | 0.949 (0.921) | 136 / 0.277 / 0.245 | 0.135 + 0.231 | 0.004 |
  | riverwood_overlook | 0.938 (0.932) | 82 / 0.028 / 0.015 | 0.144 + 0.022 | 0.011 |
  | whiterun_vista | 1.052 (1.049) | 3 / 0.000 / 0.000 | 0.208 + 0.000 | 0.000 |
  | meadow_grass (+grass) | 1.398 (1.312) | 41 / 0.000 / 0.000 | 0.225 + 0.000 | 0.006 |

  - Without any opaque depth (early pre-pass), the alpha-test pass has more PT fragments: bridge 2.042 + 0.364,
    meadow 1.573, whiterun 1.127, overlook 1.083 + 0.036.
  - Splitting cutout submeshes per triangle would gain nothing: ≤ 0.004 screens of PT fragments.
  - gxpstat (Vita build):

    | program | instructions | textures |
    |---|---:|---:|
    | lit_at_f | 11 | 1 |
    | lit_f | 7 | 1 |
    | at_depth_f | 7 | 1 |
    | litnm_f | 17 | 2 |
    | litnm_spec_f | 23 | 2 |
    | lit_v | 30 | — |
    | litnm_spec_v | 48 | — |

- **Measurement (PREDICTED, GPU ms vs baseline; negative = saves).** Model inputs:
  - The PT cost slope is 6.67 ms / 1.226 screens = 5.44 ms per screen of PT fragments (HARDWARE no_discard ÷ HOST PT
    fragments at the bridge). It includes the opaque shading under the PT surfaces.
  - The hwcal slopes are 0.30 ms per fragment instruction per screen and 0.506 ms per UBC1 fetch per screen.
  - The vertex + raster floor is 15.3 ms for 1.23 M submitted triangles at the bridge; 371 k of them are alpha-tested.

  | lever | bridge | overlook | whiterun | meadow |
  |---|---|---|---|---|
  | at_solid_1 | **-1.5** (-0.9…-2.1) | -0.15 | 0 | 0 |
  | at_solid_2 (adds NM shading on 0.245 screens: +0.9…+1.3) | -0.3 (-0.7…0) | -0.1 | 0 | 0 |
  | at_f2b | -0.17 | -0.03 | -0.02 | -0.47 |
  | at_prepass (late: doubled alpha-test vertex work) | +1.8…+4.4 | loss | loss | loss |
  | at_prepass_early | +1.1…+5.7 | loss | loss | loss |
  | nm_lod_32 | ≈ -0.02 | ≈ -0.05 | 0 | ≈ -0.03 |

  The pre-pass predictions carry the most uncertainty: how much of the PT penalty an early depth pass removes is not
  known. The matrix rows settle it.
- **Test (EMULATOR, Vita3K, muted, correctness only).**
  - Method: `scripts/vita3k_run.sh` with `capture.txt` at the matrix poses (weather 81A, hour 12), window shots at
    55 / 70 s, and a masked compare of the 70 s shots (sky and first-person body masked).
  - Configs:
    - off: atsolid.osk staged, every switch off;
    - same image: at_solid 1 + early pre-pass + bands;
    - fid: at_solid 2 + nm_lod 32.

  | pose (content) | same-run noise (55 vs 70 s, off) | off vs same image | off vs fid |
  |---|---|---|---|
  | riverwood_bridge (thatch, walkways, fences, pine, helmet fur = skinned alpha test) | 31.4 dB | 41.0 dB, 0.19 % > 24 | 40.3 dB, 0.20 % > 24 |
  | whiterun_vista (pines, tree LOD, distant city) | 39.6 dB | 54.4 dB, 0.009 % > 24 | 50.4 dB, 0.016 % > 24 |
  | meadow_grass (grass, tree LOD) | 40.5 dB | 54.1 dB, 0.006 % > 24 | 53.8 dB, 0.007 % > 24 |

  - Bridge nm_lod 32 alone: 36.95 dB. Bridge at_solid 2 alone: 31.7 dB, 0.95 % > 24. This is the intended change: the
    walkway planks and thatch get their normal maps back (plank grooves show relief), with no artefacts.
  - Bug found and fixed in this pass: in mode 2, GfxSubDraw records from create paths other than mesh_create are
    zero-filled, and `program_solid = 0` meant "program 0" (the clear program), so terrain and sky were drawn with it.
    The fix stores 1 + index. Also, `write_vertex_default` no longer writes through a NULL default uniform buffer: it
    logs and skips.
  - All runs after the fix: 0 guard errors, 0 invalid accesses. The switch files were removed from the shared ux0
    folder after each run. Shots stay outside the repository (game content), in the agent scratchpad.
- **Decision.**
  - All switches stay OFF by default until the lead's HARDWARE matrix run.
  - Expected keepers:
    - `at_solid` (Riverwood village): 1 for pure speed, 2 for Skyrim fidelity at about neutral cost;
    - `at_f2b` (grass-heavy poses).
  - Expected rejects: both pre-pass modes (vertex cost) and nm_lod (too little coverage below 32 px).
  - For an on-by-default `at_solid`, `atsolid.osk` must be staged with the exact meshes.osk on the device.

## 2026-12-09 — T-HUD2: HUD audit against hudmenu.gfx (HOST + EMULATOR; PREDICTED cost; no hardware)

- **Question:** does every HUD element look, move, fade and show or hide as in Skyrim LE? The source of truth is
  `interface/exported/hudmenu.gfx` (Skyrim - Interface.bsa): clip timelines dumped with `osk-hud timeline`, plus its
  ActionScript 2 (HUDMenu, Meter, Messages, QuestNotification, ...).
- **Element status (main 2d96c01 → this branch):**

  | Element | Before | After |
  |---|---|---|
  | Compass + markers | quest, quest-door and enemy markers only, all drawn in one pass, unclipped | all 152 marker frames baked. Location (discovered / undiscovered) and player-set kinds added. Non-quest markers draw under quest markers. Markers clip to the mask; quest markers pin to the edge. Location markers have no provider (no XMRK table) |
  | Health / magicka / stamina | rect-HUD alpha ramp; fill snapped to the value; no flash | 200-frame meter clip fade (in 40 frames, hold, reverse); fill eased +2 / −3 %/frame; stamina FadeOutStamina at full; magicka / stamina blink (30-frame double pulse) on fizzle / refused sprint; shrink modes from the movie (health both ends, magicka to the left, stamina to the right) |
  | Charge meters L/R | **missing** | baked (BottomLeft/RightLockInstance) with the meter clip. Provider: equipped weapon has WEAP EITM and is drawn → right meter, full (no charge model yet) |
  | Shout meter | baked but never fed (`has_shout` unset); app drew a non-original rect cooldown bar | fed from the magic shout recharge; 8 steps cross-faded; 'Normal' (nothing) at 100 %; ShoutWarning 26-frame flash when pressed while recharging; rect bar removed with the art |
  | Crosshair + activate prompt | first person only; PS3 cross art; no item line | both camera modes (as TESV); PS3 cross (`btn_PS3_A`, Skyrim's own art); WEIGHT / VALUE line (Bold 24 numbers) with the grey bar for world items |
  | Sneak eye | eye + label always on while sneaking | eye fades over 4 frames, closed → open by detection. Label follows SneakTextHolder (45 frames): fades in on each change, then out |
  | Quest updates | title and objectives **28 px too low** (QuestUpdateBaseInstance not moved with the compass lock); no letter spacing | moved with Lock("T") as InitExtensions does; letterSpacing + kerning on objectives |
  | Location banner | 3 s + 1 s fade, no spacing / kerning | LocationNameBase 170-frame timeline (10-frame fade in, hold to 160, fade to 169); letterSpacing 0.75 px + kerning |
  | Notifications (top left) | **missing** (pickups shown on the prompt line) | Messages.as: 4 shown, newest on top, 15-frame slide, 80-frame MessageText. Pickup notices are routed here |
  | Subtitles | one line, no wrap | wrapped in the 600 px box, bottom-aligned (verticalAutoSize "bottom"), spacing + kerning |
  | Level-up / skill-up | **missing** | SKILL_LEVEL_UPDATE: title letters, LevelMeterBase fade, UniformTimeMeter 48 × 30 ms, "LEVEL UP" with level + 1. API only (no skill progression) |
  | Arrow count | **missing** | ArrowInfo 300-frame clip, icon, "name (count)". API only (no bows) |
  | Enemy health + name | fixed bracket frame; fill snapped | brackets track the name width (9 baked frames); names wider than the field use the smaller size (autoSize "shrink"); new target jumps to its value, then eases |
  | Breath meter | — | not in the original: hudmenu.gfx has no breath clip; drowning drains the health bar. Nothing to add |

- **Layout check (EMULATOR, `hud_demo.txt` over black, final build).** Vita3K window shots were box-filtered to
  960x544, and lit-pixel boxes (max channel > 24) compared with the same sprites drawn from hud.osk at their baked
  positions (hud.gfx stage coordinates × 0.75, stage y 0 at screen y 2, safe-rect locks replayed):

  | Element | hud.gfx placement (960x544) | Expected lit box | EMULATOR lit box | Δ |
  |---|---|---|---|---|
  | crosshair | (468, 260) 24×24 | x 466..494 y 265..280 | x 466..494 y 265..280 | 0 |
  | sneak eye (closed) | (456, 268) 48×8 | x 459..501 y 265..280 | x 459..501 y 265..280 | 0 |
  | item bar | (382, 372) 196×6 | x 384..576 y 375..376 | x 384..576 y 375..376 | 0 |
  | arrow icon | (873, 480) 15×15 | x 875..886 y 482..493 | x 875..886 y 482..493 | 0 |
  | charge L (top edge) | (59, 495) 194×12 | x 67..245 y 497..502 | x 67..245 y 497..502 | 0 |
  | charge R (top edge) | (707, 495) 194×12 | x 715..893 y 497..502 | x 715..893 y 497..502 | 0 |
  | magicka | (47, 503) 217×17 | x 49..262 y 502..519 | x 50..261 y 502..519 | ≤ 1 px |
  | health | (372, 503) 217×17 | x 374..587 y 504..519 | x 376..586 y 505..519 | ≤ 2 px |
  | stamina | (696, 503) 217×18 | x 698..911 y 502..519 | x 699..909 y 502..519 | ≤ 2 px |
  | compass frame | (343, 16) 274×23 | x 347..613 y 20..33 | x 347..613 y 17..33 | markers rise 3 px above the frame (16×28 marker sprites at y 14) |

  | Text anchor (hud.gfx field) | Rule | Expected | EMULATOR |
  |---|---|---|---|
  | location (text_location, right) | right edge = x + w − 1.5 | 944.3 | 943 (last lit column + 1) |
  | messages (MessageText.tf1, left) | first pen = x + 1.5 | 12.9 | 13 |
  | subtitle (centre, bottom) | centre 480, line box bottom = 466.0 − 3 | 480 / 463 | 480.5 / 462 |
  | item info (centre) | 233.7 + 493.5 / 2 | 480.5 | 479.5 |
  | quest title (letter clips) | top of the letter clip, stage 151.7 − 37.7 → screen 87.4 + gutter | glyph tops ≈ 93 | 93..113 |
  | objective (position one) | stage 123 − 37.7 → screen 66.1 + gutter | glyph tops ≈ 69 | 70 |

  - HOST `test_hud_art` (real hud.osk): quest title y 92..114, objective top 69 (were 120 / 97 before the lock fix).
    Messages x0 13 y 14; subtitle x 200..761, bottom 463, 2 lines; charge meters in both bottom corners.
  - Shots stay in scratch (game content: never committed).
- **Real game (EMULATOR, autoloot in Riverwood, no demo):**
  - "Take Cabbage" prompt with WEIGHT 0.3 / VALUE 2 under the grey bar.
  - The pickup shows as "Cabbage added" in the top-left message list.
  - The container prompt ("Open Barrel") has no item line.
  - Quest notes ("Completed: …") from the journal show at the corrected height.
- **Cost:**
  - Draws: one per run of equal images (art atlas / glyph atlas). Counts are deterministic, so the EMULATOR log
    numbers below hold on any target.
    - Gameplay (EMULATOR log, Riverwood): 4–52 quads → 1–4 draws, fill 1.9–3.8 % of 960x544 (9.7–19.6 k px).
    - `hud_demo` (every element at once, plus messages, subtitle and notes; final build, 73 samples): 63–253 quads
      → 7–12 draws, fill 8.0–15.6 % (42–82 k px).
    - Before (T-HUD v1, `test_hud_art` sample frame): 41 quads.
  - CPU: HOST `test_hud_art` busy frame (195 quads, every element) builds in 11.2 µs (Apple M-series, one core).
    PREDICTED Vita: 0.1–0.2 ms, assuming 10–20× slower per frame. Vita3K timings are not quoted.
  - The subtitle word wrap was quadratic in the line length; it is linear now.
  - GPU, PREDICTED: ≤ 12 draws of blended unlit quads, ≤ 82 k px fill, < 0.1 ms. Same program and pass as T-HUD (no
    new shader, nothing in T-ALPHA's passes).
  - Memory: hud.osk 1,611,776 B (was 1,327,872), GPU images 1,532 KB (1024×296 RGBA8 + 512×696 A8), inside the
    1,536 KB T-VMEM UI allowance.
- **Data:**
  - `osk-hud bake <Skyrim Data> ~/OpenSK-Vita-data-hud2/hud.osk` (202 sprites, 9 fonts, 1,683 glyphs, 852 kerning
    pairs).
  - EMULATOR staging: a new folder `ux0:data/opensk_hud2/`, holding symlinks to `~/OpenSK-Vita-data-vita2/*.osk` and
    the new hud.osk. A temporary `data_root.txt` (`vita3k_run.sh --temp-data`) points at it during the run.
  - On HARDWARE, copy the new hud.osk to the pak folder or to `ux0:data/opensk/hud.osk`.

## 2026-12-09 — HARDWARE: T-ALPHA matrix (5d2bc9a) and route A/B (21c5a8c)

**Hypothesis (T-ALPHA, PREDICTED):** drawing never-discarding alpha-tested materials opaque (at_solid 1) saves about 1.5 ms at riverwood_bridge. The alpha-test pre-pass and normal-map LOD are uncertain.
**Matrix** (`engine_20261209_1302_5d2bc9a_talpha_matrix`, atsolid.osk mounted: 286 meshes, 305 materials). GPU ms Δ vs baseline; drift between baseline and baseline_end ≤ 0.21 ms.

| variant | bridge | vista | meadow | overlook | inn |
|---|---|---|---|---|---|
| at_solid_1 | −0.22 | +0.15 | +0.04 | +0.01 | −0.03 |
| at_solid_2 | −0.16 | +0.01 | +0.02 | +0.12 | −0.05 |
| at_f2b | −0.28 | +0.03 | −0.20 | −0.17 | +0.03 |
| nm_lod_32 | −0.18 | +0.12 | −0.45 | −0.21 | −0.16 |
| at_prepass (late) | +6.87 | +2.24 | +2.21 | +3.52 | +0.76 |
| at_prepass_early | +7.72 | +1.24 | +1.93 | +3.47 | **−2.99** |

The predicted 1.5 ms did not materialise: at_solid is within noise everywhere.
**Route A/B**, same build 21c5a8c, back to back (`..._talpha_on` = new defaults at_solid 2 + f2b bands; `..._talpha_off` = `gfx_at_solid.txt=0`, `gfx_at_order.txt=0`; `..._talpha_prepass_early` = defaults + `gfx_at_prepass.txt=2`). Median sampled GPU ms / unsampled hitches:

| route | on | off | on + early pre-pass |
|---|---|---|---|
| riverwood_approach | 29.96 / 6 | 30.23 / 23 | 37.16 / 8 |
| riverwood_bridge_idle | 26.82 / 0 | 27.28 / 0 | 33.15 / 0 |
| riverwood_walk | 25.11 / 0 | 25.27 / 2 | 29.62 / 20 |
| riverwood_whiterun_flythrough | 26.83 / 38 | 26.99 / 36 | 29.79 / 21 |
| whiterun_plains_vista | 25.82 / 3 | 26.08 / 3 | 26.89 / 15 |
| riverwood_interior | 18.00 / 0 | 17.44 / 0 | 19.38 / 0 |

**Decision:**
- Keep at_solid 2 and f2b bands on by default. Outdoors they are −0.15..−0.46 ms, and walkways and thatch get Skyrim's normal maps back. The interior's +0.56 ms is inside the run-to-run spread (the matrix inn pose shows −0.05) and stays under budget.
- Reject the pre-pass in both modes, including interiors: the matrix inn pose showed −3.0 ms, but the interior route got +1.9 ms.
- nm_lod stays off. It saves at most −0.45 ms and has a visible cost, so it remains a candidate for the T-M3 profiles.
- Alpha testing is still about 6–8 ms of GPU time (discard_off), and none of these levers reduces it. The remaining unsampled hitches are GPU frames over 33 ms on heavy views (1000–1200 draws, 500–650k tris) where the T-SPIKE governor reaches its limits (max_px 6, lod_max 2). The next experiment is a governor A/B.

## 2026-12-09 — HARDWARE: frame-cost governor range A/B (1323434, f0efd3c, 323cea4) → default 34 ms / 12 px / LOD ×4

**Hypothesis.** The remaining unsampled hitches (approach, flythrough) are GPU frames over 33 ms on heavy views with 1000–1200 draws and 500–650k tris. On those frames the T-SPIKE governor sits at its ceiling: cull_px is 8 (the old maximum) and the LOD multiplier is at its maximum, while the predicted kept cost is still 31–40 ms. A wider range should let it reach the budget.
**Implementation.**
- The histogram now covers 0–16 px (64 bins).
- A/B switch file `gfx_governor.txt` = "budget max_px lod_max".
- Each round was a set of back-to-back runs on the same Vita: round 1 at 1323434, round 2 at f0efd3c, round 3 at 323cea4.

**Measurement.** Median sampled GPU ms / unsampled hitches (> 1.5 × median) / frame p95 ms (p95 includes the sampled frames):

| route | default 34/6/×2 (f0efd3c) | 34/8/×3 (1323434) | 31/8/×3 (1323434) | 31/12/×4 (f0efd3c) | 31/16/×5 (f0efd3c) | **34/12/×4 (323cea4)** | 31/12/×4 again (323cea4) |
|---|---|---|---|---|---|---|---|
| approach | 30.01 / 3 / 45.2 | 29.80 / 2 / 43.0 | 28.17 / 3 / 42.4 | 27.36 / 2 / 39.9 | 27.23 / 0 / 40.2 | 29.12 / 3 / 40.1 | 27.30 / 1 / 39.7 |
| bridge_idle | 26.82 / 0 / 33.4 | 26.98 / 0 / 33.4 | 25.67 / 0 / 33.4 | 25.14 / 0 / 39.6 | 25.06 / 0 / 40.8 | 27.01 / 1 / 33.4 | 25.10 / 0 / 39.6 |
| walk | 25.12 / 1 / 38.5 | 24.15 / 0 / 33.9 | 24.25 / 0 / 33.5 | 23.43 / 0 / 37.5 | 22.72 / 0 / 37.7 | 24.50 / 0 / 33.9 | 23.43 / 0 / 37.4 |
| flythrough | 27.16 / 34 / 50.1 | 25.76 / 22 / 50.1 | 25.78 / 16 / 50.1 | 24.74 / 5 / 46.9 | 23.69 / 2 / 42.1 | 25.25 / **4** / 50.0 | 24.56 / 5 / 50.0 |
| vista | 25.80 / 2 / 46.2 | 25.83 / 1 / 46.1 | 25.47 / 3 / 47.3 | 25.60 / 3 / 47.3 | 25.74 / 5 / 47.8 | 25.93 / 1 / 46.5 | 25.71 / 1 / 47.6 |
| interior | 17.42 / 0 / 33.4 | 17.99 / 0 / 33.4 | 17.62 / 0 / 33.4 | 18.17 / 0 / 33.4 | 17.83 / 0 / 33.4 | 17.75 / 0 / 33.4 | 17.53 / 0 / 33.4 |

The default column is the same-session control of round 2 (gov_default2). Round 1's control (gov_default) gave flythrough 26.53 / 29.

**Visual cost (HARDWARE screenshots).** Capture mode, approach pose (16115 −47899 828, yaw 61.7) and flythrough pose (27700 −31500 450, yaw 26.6), noon. The images are kept in ~/OpenSK-Vita-shots and never committed.
- Same-run noise: 38.1 / 32.5 dB.
- 31/12/×4 vs default: 29.3 / 29.5 dB (2.6 / 2.9 % of pixels > 24).
- 31/16/×5 vs default: 27.9 / 29.2 dB.
- The diff overlay shows mid-distance trees, roofs and rocks on lower mesh LODs. No objects are visibly missing.

**Decision.**
- New default: 34 ms / 12 px / LOD ×4. Flythrough hitches drop from 34 to 4 and walk p95 from 38.5 to 33.9 ms. The bridge keeps full detail because it is never over budget (budget 31 trims it by 1.7 ms of GPU for nothing).
- 31/16/×5 is a candidate for the T-M3 profiles.
- Still open for M1: flythrough 4, approach 3 and vista 1–3 hitches.

## 2026-12-09 — HARDWARE: M1 (30 fps) met on every benchmark route (152559b, GPU sampling off)

**Hypothesis.** Most of the remaining "unsampled hitches" are artefacts of the GPU timing samples, plus a few real flythrough frames that the wider governor (34 / 12 px / LOD ×4) now prevents.
- A sampled frame drains the display queue and serialises the GPU, giving a frame of about 104 ms.
- The next two frames catch up at 14–16 ms each.
- The third frame then waits about 50 ms and gets counted as a hitch.
- In 323cea4_gov_34_12_4, every hitch on approach (3), bridge (1) and vista (1) falls within 4 frames after a sampled frame. The flythrough's 4 hitches do not.

**Test.** Routes with `gfx_gpu_timing=99999` (no sampled frame within a route) on the same build and the same session:
- `..._m1_nosample` and `..._m1_nosample2`: new governor default.
- `..._m1_nosample_oldgov`: control with `gfx_governor.txt=34 6 2`, the previous default.

**Measurement.** Frames per vblank count (16.68 ms units, presentation interval 2). Hitch = frame > 1.5 × median.

| route | new governor, run 1 | new governor, run 2 | old governor 34/6/×2 |
|---|---|---|---|
| riverwood_approach | 661 × 2 vblanks, 0 hitches (p99 33.45) | 0 hitches (p99 33.43) | 0 hitches |
| riverwood_bridge_idle | 901 × 2, 0 (p99 33.43) | 0 (p99 33.41) | 0 |
| riverwood_walk | 421 × 2, 0 (p99 33.41) | 0 (p99 33.41) | 0 |
| riverwood_whiterun_flythrough | 811 × 2, 0 (p99 33.43) | 0 (p99 33.42) | **38 × 3 + 4 × 4 vblanks, p95 50.0** |
| whiterun_plains_vista | 601 × 2, 0 (p99 33.42) | 0 (p99 33.41) | 0 |
| riverwood_interior | 661 × 2, 0 (p99 33.43) | 0 (p99 33.41) | 0 |

- The single slowest CPU-side frame measured is 40.2 ms (bridge 0.1% low). It still presented at 2 vblanks.
- CPU averages: approach 16.0–16.2, flythrough 14.7, bridge 13.6–13.7, walk 13.0, vista 9.2–9.4, interior 5.1 ms.
- GPU allocation failures: 0.

**Decision.** M1 (30 fps, 0 hitches, p99 ≤ 33.3 ms + vblank jitter) is met on HARDWARE on all six benchmark routes with the current defaults.
- The governor change is what fixes the flythrough: 42 missed frames → 0.
- From now on, the M1 hitch check uses runs with `--file gfx_gpu_timing=99999`. The sampled runs stay the source of GPU ms medians.
- Not yet covered: M1 on the merged vita2 data set (needs USB staging), cities beyond Whiterun, combat-heavy scenes, and quest scenes on hardware. M2 (25 ms) and M3 (16.7 ms) are open (T-M3).

## 2026-12-09 — HARDWARE: whiterun_city route (city density, WhiterunWorld), M1 holds (392c668)

New route `whiterun_city`: a free camera about 200 units above the streets of Whiterun city (WhiterunWorld 0x0001A26F, reached via `world` travel). It runs gate → Plains District market → Wind District → toward Dragonsreach, then looks back over the city. HOST osk-sim: 400–1000 draws, 340–590k tris.

| run | frames at 2 vblanks | hitches | sampled GPU median / max | CPU median / p95 | draws / tris avg | alloc fail |
|---|---|---|---|---|---|---|
| `..._city_nosample` (`gfx_gpu_timing=99999`) | 721 / 721 | 0 (p99 33.42, max 33.91) | — | 12.9 / 18.5 ms | 752 / 455k | 0 |
| `..._city_sampled` | — (sampled frames ~100 ms) | 0 outside sampled frames | 26.1 / 33.6 ms | 13.0 / 18.4 ms | 751 / 455k | 0 |

In the same no-sampling run, the six original routes again had 100% of frames at 2 vblanks (third repeat). This makes 7 of 7 benchmark routes at M1 on HARDWARE.

## 2026-12-09 — T-M3: quality profiles m1 / m2 / m3 for 30 / 40 / 60 fps (HOST + EMULATOR + PREDICTED; no hardware)
- **Hypothesis.** M2 (p95 ≤ 25 ms) and M3 (p95 ≤ 16.7 ms) can be reached as selectable profiles. The levers:
  - presentation pacing;
  - render resolution;
  - triangle and draw count (world draw distance, LOD, mesh LOD, the governor);
  - the cheap fragment-program levers (normal-map program LOD, point-light cap).
  The default stays today's 30 fps look. On the HARDWARE matrix 5d2bc9a at riverwood_bridge (28.3 ms):
  - 9.5 ms is pixel-proportional (`half_res_viewport` −7.1 ms, × 4/3);
  - 18.8 ms is vertex / raster / primitive work.
  So resolution buys at most about a third, and triangle and draw counts must carry the rest.
- **Implementation.** INTERFACES.md "Quality profiles (T-M3)" has the profile table and the precedence rules.
  - `quality.txt` (Vita) / `OSK_QUALITY` (osk-sim) holds `m1` | `m2` | `m3` plus optional `key=value` overrides. One
    struct reaches the world, grass, lights, gfx, the governor, the mock submit and the route summaries.
  - Render size: 720x408 / 640x368 render targets, sized per frame, passed to sceDisplay, which scales them to the panel.
    UI stays in 960x544 units.
  - m2 pacing: alternating 2 / 1 vblank flips (40 fps on the 60 Hz panel), with the simulation fed the 2-frame mean
    dt. The judder trade-off is in INTERFACES.md.
  - Route summaries gain a `quality` block: frames over 1.25 × budget, 2-frame pair p50 / p95, and GPU p95 vs budget.
    Routes with the default 1/30 s step use the profile's step.
  - Built on main 152559b. m1 = the main defaults: governor 34 ms / 12 px / LOD × 4, T-ALPHA at_solid 2 + bands. m2
    and m3 keep at_solid 2 + bands, which the HARDWARE A/B found cost-neutral.
- **Method.**
  - HOST:
    - osk-sim on all 6 routes per profile, on the HARDWARE data set: `~/OpenSK-Vita-data` +
      `~/OpenSK-Vita-data-td1/meshes_lodblk.osk`. The hardware logs show `mounted ux0:data/opensk/meshes_lodblk.osk`;
      without the overlay, HOST counts overstate m2 / m3 triangles by 15-25 %.
    - The mock submit mirrors per-mesh LOD and the governor.
  - PREDICTED: a GPU model fitted to the HARDWARE matrix 5d2bc9a and calibrated on the HARDWARE main-default route
    run 323cea4 (`engine_20261209_1357_323cea4_gov_34_12_4`):
    - `gpu = 1.15 + 28.2 ns × tris + 0.55 µs × draws + (R − S) × ((1 − p) × tris / T_m1 + p × area)`;
    - p is the pixel-proportional share of the fragment part (`half_res_viewport` × 4/3). Bridge 0.83 (9.47 ms), overlook
      0.54, vista 0.58, meadow 0.68, inn 0.61; the flythrough is classed at 0.60;
    - area is the render area / 960x544;
    - R_route is set so that m1 equals the HARDWARE route median;
    - S holds the fragment savings: half of `no_point_lights` for a 2-light cap (bridge 0.8, inn 3.6 ms), and
      `no_normalmap` × the osk-view share of visible normal-mapped pixels below the NM LOD radius. At 32 px that share
      reproduces the HARDWARE `nm_lod_32` rows: predicted bridge −0.23 / overlook −0.16, measured −0.18 / −0.21. At
      128 px it is an extrapolation;
    - the "conservative" column takes no NM-LOD saving beyond 32 px and keeps the non-pixel fragment part constant.
  - Per-draw cost uses `inst_off` (the same geometry as +350…540 separate draws: 0-0.8 µs / draw). `draw_split`
    reads 3.4-4.5 µs / draw. That would add −0.3…−1.1 ms to the m3 savings, so the central figures are on the safe
    side.
  - CPU (PREDICTED): HARDWARE m1 CPU median / p95 − 9.5 µs × fewer draws. World / game CPU is kept at m1.
  - EMULATOR: Vita3K via `scripts/vita3k_run.sh` (muted), `capture.txt` at 5 poses (weather 81A, hour 12), window
    shot at 70 s.
    - Configs: main 152559b and m1 / m2 / m3 on the branch. The noise mask comes from two runs of 5d2bc9a: pixels
      that differ by > 12 between identical builds (animated water / foliage / NPCs / clouds).
    - Preprocessing: crop the title bar, 2× box to 960x544.
    - Metrics: masked PSNR, plus a 240x136 low-pass PSNR (missing or changed objects rather than sharpness).
    - m3 shots are registered first: Vita3K presents the 640x368 frame scaled x 0.985 relative to 960x544. That is
      exactly the aspect difference, 1.739 vs 1.765. The projection keeps the 960/544 aspect, so a full-panel
      hardware scaler shows correct geometry. **CHECK ON HARDWARE.**
    - The in-app BMP captures are black under Vita3K, so window shots are used.
    - The emulator ux0 has no `atsolid.osk`, so at_solid has no materials there; it is the same in every config.
  - Renders stay in the agent scratchpad (game content).
- **m1 = main (identity).**
  - HOST: at the 4 settled matrix poses (bridge, vista, meadow, overlook), the main 152559b and branch m1 draw lists
    (sorted, handle-free columns) are identical on the last 5 dumps: 976 / 690 / 1087 / 1213 draws, 0 differences.
    The same held on the pre-merge base 5d2bc9a.
  - EMULATOR: m1 vs main 152559b: 36.0 / 37.2 / 50.5 / 42.3 / 41.4 dB at the 5 poses, ≤ 0.9 % of pixels off by > 24. Diff images
    show only the cloud layer (it scrolls with wall-clock time) and the first-person body's animation phase.
- **HOST counts + PREDICTED ms per route** (median / max over the route; GPU p95 central and conservative):

  | route | profile | HOST draws med / max | HOST tris med / max (k) | GPU med | GPU p95 | GPU p95 conservative | CPU med | CPU p95 | budget |
  |---|---|---:|---:|---:|---:|---:|---:|---:|---:|
  | riverwood_approach | m1 | 721 / 1018 | 443 / 528 | 28.9 | 30.9 | 30.6 | 15.8 | 21.5 | 33.3 |
  | riverwood_approach | m2 | 672 / 784 | 367 / 443 | 20.8 | 22.0 | 22.2 | 15.3 | 21.1 | 25 |
  | riverwood_approach | m3 | 481 / 631 | 255 / 342 | 14.3 | 15.4 | **17.2** | 13.5 | **19.3** | 16.7 |
  | riverwood_bridge_idle | m1 | 791 / 791 | 484 / 484 | 27.0 | 27.0 | 27.0 | 13.6 | 14.5 | 33.3 |
  | riverwood_bridge_idle | m2 | 622 / 624 | 387 / 388 | 19.4 | 19.4 | 19.8 | 12.0 | 12.9 | 25 |
  | riverwood_bridge_idle | m3 | 371 / 371 | 255 / 255 | 12.6 | 12.6 | 14.4 | 9.6 | 10.5 | 16.7 |
  | riverwood_interior | m1 | 260 / 384 | 59 / 84 | 17.7 | 20.7 | 18.4 | 5.1 | 6.5 | 33.3 |
  | riverwood_interior | m2 | 307 / 383 | 62 / 80 | 14.2 | 16.2 | 14.3 | 5.6 | 7.0 | 25 |
  | riverwood_interior | m3 | 230 / 338 | 55 / 76 | 10.0 | 11.9 | 10.8 | 4.8 | 6.3 | 16.7 |
  | riverwood_walk | m1 | 713 / 899 | 442 / 557 | 24.3 | 26.3 | 26.1 | 13.4 | 17.1 | 33.3 |
  | riverwood_walk | m2 | 612 / 820 | 341 / 467 | 17.1 | 20.2 | 20.2 | 12.5 | 16.1 | 25 |
  | riverwood_walk | m3 | 393 / 519 | 253 / 308 | 11.9 | 13.0 | 14.5 | 10.4 | 14.0 | 16.7 |
  | riverwood_whiterun_flythrough | m1 | 776 / 1069 | 386 / 478 | 25.3 | 27.9 | 27.1 | 14.9 | 20.2 | 33.3 |
  | riverwood_whiterun_flythrough | m2 | 680 / 964 | 330 / 419 | 19.4 | 21.5 | 21.6 | 14.0 | 19.2 | 25 |
  | riverwood_whiterun_flythrough | m3 | 500 / 742 | 235 / 318 | 14.2 | **16.9** | **18.4** | 12.3 | **17.5** | 16.7 |
  | whiterun_plains_vista | m1 | 592 / 695 | 426 / 461 | 25.9 | 27.2 | 26.9 | 9.4 | 10.7 | 33.3 |
  | whiterun_plains_vista | m2 | 437 / 557 | 318 / 357 | 18.3 | 19.8 | 20.7 | 7.9 | 9.2 | 25 |
  | whiterun_plains_vista | m3 | 270 / 294 | 236 / 245 | 14.1 | 14.3 | 16.6 | 6.3 | 7.6 | 16.7 |

  Bold = over the profile budget. m1 GPU median = the HARDWARE 323cea4 median by construction.

  - m2 meets 25 ms GPU p95 on all 6 routes with ≥ 3 ms margin. The worst is the approach at 22.0 central / 22.2
    conservative. Predicted CPU p95 is ≤ 21.1 ms.
  - m3 meets 16.7 ms GPU p95 on 5 of 6 routes. The flythrough is 16.9, 0.2 over and inside the model's error. The
    conservative column is over on the approach (17.2) and the flythrough (18.4). The NM LOD 128 matrix row settles
    which column is right.
  - m3's CPU p95 is over 16.7 on the approach (19.3) and the flythrough (17.5): at m1 those p95 frames are streaming
    / game spikes, not submit. **M3 on those two routes needs CPU work beyond this task.** Their p95 frame time will
    be CPU-bound even where the GPU fits.
  - HOST m2 interior: an NPC (00013485) stands in the path at dt 1/40 and the stuck detector ends the route at 14.9 s
    (597 frames). m1 and m3 finish. This is route timing, not the profile.
- **Which knob bought what** (PREDICTED GPU p95, median in brackets; each step adds to the previous; HOST triangle
  median after the step. "Governor / dt" = the full profile's counts at full resolution without fragment knobs;
  "fragment knobs" = NM LOD, plus the 2-light cap for m3):

  m2:

  | route | m1 | world knobs | + mesh LOD | + governor / dt | + fragment knobs | + render size = m2 |
  |---|---:|---:|---:|---:|---:|---:|
  | riverwood_approach | 30.9 (28.9), 443k | -0.7 (+0.2), 446k | -0.8 (-0.7), 426k | -1.9 (-2.0), 367k | -0.2 (-0.2), 367k | -5.3 (-5.3), 367k -> **22.0** (20.8) |
  | riverwood_bridge_idle | 27.0 (27.0), 484k | -2.2 (-2.2), 418k | -0.9 (-0.9), 391k | -0.1 (-0.1), 387k | -0.2 (-0.2), 387k | -4.2 (-4.2), 387k -> **19.4** (19.4) |
  | riverwood_whiterun_flythrough | 27.9 (25.3), 386k | -0.5 (-0.1), 383k | -0.2 (-0.7), 367k | -2.2 (-1.5), 330k | -0.2 (-0.2), 330k | -3.3 (-3.3), 330k -> **21.5** (19.4) |

  m3:

  | route | m1 | world knobs | + mesh LOD | + governor / dt | + fragment knobs | + render size = m3 |
  |---|---:|---:|---:|---:|---:|---:|
  | riverwood_approach | 30.9 (28.9), 443k | -2.9 (-4.4), 318k | -1.3 (-1.4), 276k | -3.0 (-0.7), 255k | -2.8 (-2.8), 255k | -5.4 (-5.4), 255k -> **15.4** (14.3) |
  | riverwood_bridge_idle | 27.0 (27.0), 484k | -6.6 (-6.6), 287k | -1.0 (-1.0), 255k | +0.0 (+0.0), 255k | -2.7 (-2.7), 255k | -4.0 (-4.0), 255k -> **12.6** (12.6) |
  | riverwood_whiterun_flythrough | 27.9 (25.3), 386k | -0.5 (-2.8), 319k | -2.0 (-1.6), 281k | -3.7 (-1.9), 235k | -0.8 (-0.8), 235k | -3.9 (-3.9), 235k -> **16.9** (14.2) |

  - m2: render size is the biggest single step (−3.3…−5.3 ms). Then come the governor at 25 ms / 16 px / × 5
    (−1.9…−2.2 on the spiky approach / flythrough), the world knobs (terrain ring 3 + LOD switch {4, 8, 32}:
    −0.5…−2.2) and mesh LOD 3 px (−0.2…−0.9). NM LOD 32 gives −0.2, as the HARDWARE row shows.
  - m3: the world knobs (refs grid 1, terrain ring 2, LOD {2, 4, 12} r16, tree LOD 12, size cull 2 px, grass 896)
    give −0.5…−6.6. The governor (16.7 ms / 16 px / × 5) gives −3.0 / −3.7 at the approach / flythrough p95, and
    mesh LOD 4 px gives −1.0…−2.0. Render size gives −3.9…−5.4. The fragment knobs give −0.8…−2.8, mostly NM LOD 128
    at the village (the extrapolated part).
  - Tried and rejected (HOST + PREDICTED):
    - m3 governor budget 15 ms and mesh LOD 5-6 px (≤ 0.2 ms at the flythrough p95, and they cost detail in every
      heavy frame);
    - size cull 3 px (no change);
    - LOD radius 12 vs 16 cells (no difference);
    - m3 with the 5x5 refs grid (`m3 detail=2`): +1.7 ms approach, +2.0 flythrough, +1.9 vista, all over budget.
- **EMULATOR image compare** (masked PSNR, share of pixels off by > 24; low-pass share > 16):

  | pose | noise mask (main vs main, 5d2bc9a) | m1 vs main | m2 vs m1 | m2 vs m1 low-pass | m3 vs m1 | m3 vs m1 low-pass |
  |---|---:|---:|---:|---:|---:|---:|
  | riverwood_bridge | 48.4% masked, 16.5 dB unmasked | 36.0 dB (0.9% px > 24) | 23.7 dB (7.2% px > 24) | 27.0 dB (2.2%) | 23.8 dB (11.6% px > 24) | 28.4 dB (6.2%) |
  | whiterun_vista | 5.9% masked, 33.9 dB unmasked | 37.2 dB (0.3% px > 24) | 26.4 dB (11.8% px > 24) | 27.9 dB (12.3%) | 25.4 dB (14.2% px > 24) | 27.0 dB (15.1%) |
  | meadow_grass | 0.0% masked, 53.1 dB unmasked | 50.5 dB (0.0% px > 24) | 27.0 dB (4.6% px > 24) | 37.2 dB (0.9%) | 21.6 dB (11.6% px > 24) | 23.7 dB (9.6%) |
  | riverwood_overlook | 0.0% masked, 56.2 dB unmasked | 42.3 dB (0.1% px > 24) | 31.0 dB (2.4% px > 24) | 39.1 dB (0.5%) | 18.6 dB (30.5% px > 24) | 19.0 dB (34.6%) |
  | approach_peak | 0.0% masked, 48.7 dB unmasked | 41.4 dB (0.1% px > 24) | 26.2 dB (7.8% px > 24) | 33.6 dB (2.5%) | 25.3 dB (9.4% px > 24) | 31.5 dB (3.4%) |

  - The noise column compares two runs of the same build. Bridge and vista have animated content (NPCs, water,
    foliage, clouds); the other three poses are static apart from clouds.
  - At the bridge, the first-person body is masked (box 60-820 x 220-544). Its idle-animation phase differs from run
    to run.

  - What the eye sees:
    - m2: softer textures (720x408 upscaled). At the vista, the 3-4 cell terrain ring is drawn with terrain LOD, so
      the mid-distance plains are lighter and flatter (the largest m2 change). Small rock piles and props use
      coarser LOD levels.
    - m3: blurrier still (640x368), rock piles visibly coarser (mesh LOD 4 px), the terrain LOD ring nearer, and 2
      point lights. Bridge, approach_peak and meadow keep their layout and silhouettes.
    - m3 at riverwood_overlook is the largest loss. With the 3x3 refs grid, Riverwood (about 2 cells away) is drawn
      from LOD-block houses, which render dark and flat, as Whiterun already does at the vista in every profile. The
      snowy near mountainside becomes the darker terrain LOD.
    - Better-looking LOD-block buildings would make the 3x3 grid much cheaper visually (a separate task).
      `quality.txt` = `m3 detail=2` is the override for a look comparison on HARDWARE.
- **Decision.**
  - m1 stays the default and equals main.
  - m2 is ready for the HARDWARE A/B.
  - m3 is the best GPU-side 60 fps profile found. Its HARDWARE run settles the NM LOD 128 saving (matrix rows
    `nm_lod_64` / `nm_lod_128` / `q_m3_gfx`) and the CPU side.
  - `atsolid.osk` is already on the Vita (the 323cea4 log mounts it).
- **HARDWARE commands (for the lead; same build, back to back):**

  ```sh
  scripts/vita_auto.sh --no-matrix --tag m1
  scripts/vita_auto.sh --no-build --no-matrix --file quality.txt=m2 --tag m2
  scripts/vita_auto.sh --no-build --no-matrix --file quality.txt=m3 --tag m3
  scripts/vita_auto.sh --no-build --no-routes --tag m3_matrix \
    --file gpu_matrix.txt="variants res_720 res_640 pl_cap_2 meshlod_3 meshlod_4 nm_lod_32 nm_lod_64 nm_lod_128 q_m2_gfx q_m3_gfx governor baseline_end"
  # looks (capture mode), per profile P in m1 m2 m3 (and "m3 detail=2" at the overlook):
  scripts/vita_auto.sh --no-build --no-routes --no-matrix --file "capture.txt=16115 -47899 828 61.7 -5 12 81A" \
    --file "shots.txt=600 900" --file quality.txt=P --tag cap_approach_P
  scripts/vita_auto.sh --no-build --no-routes --no-matrix --file "capture.txt=17500 -53500 4600 30 -15 12 81A" \
    --file "shots.txt=600 900" --file quality.txt=P --tag cap_overlook_P
  ```

  - The route summaries' `quality` block holds GPU p95 vs budget and, for m2, the 2-frame pair p95.
  - The m3 shots also check the 640x368 geometry: are the panel's x and y scaled equally?

## 2026-12-09 — HARDWARE: whole-game open-world routes (m1) and native-resolution m2 / m3 (e982e56, GPU sampling ON)
- **Hypothesis.**
  - The whole-game data set (`ux0:data/opensk_full`, 3.9 GB) runs the open-world routes (`bench/routes_full`) at
    M1 with no allocation failures.
  - At native 960x544, m2 and m3 reach their pacing on triangle, draw and LOD levers alone.
- **Method.** `vita_auto.sh` default GPU sampling (period 1800; sampled frames run about 100 ms and trail hitches).
  Runs:
  - `engine_20261209_1459_e982e56_full_routes`
  - `engine_20261209_1503_e982e56_m2_native`
  - `engine_20261209_1507_e982e56_m3_native`
- **Measurement.** Frame avg / p50 / p95 in ms; hitches; CPU avg in ms.

  | route | m1 (full data) | m2 native | m3 native |
  |---|---|---|---|
  | solitude_approach | 33.90 / 33.37 / 33.43, 31 h, cpu 12.3 | | |
  | eastmarch_gallop | 33.92 / 33.37 / 33.41, 33 h, cpu 12.6 | | |
  | riften_city_flyover | 34.08 / 33.37 / 33.43, 28 h, cpu 11.0 | | |
  | riverwood_approach | | 26.72 / 27.43 / 39.60, 42 h | 18.25 / 16.68 / 33.36, 87 h |
  | riverwood_bridge_idle | | 26.70 / 32.77 / 43.58, 40 h | 17.80 / 16.68 / 28.72, 114 h |
  | riverwood_interior | | 25.60 / 33.33 / 33.41, 20 h | 17.14 / 16.68 / 22.29, 48 h |
  | riverwood_walk | | 26.26 / 23.00 / 35.83, 30 h | 17.46 / 16.68 / 17.20, 30 h |
  | riverwood_whiterun_flythrough | | 26.48 / 22.82 / 36.57, 59 h | 18.02 / 16.68 / 33.33, 92 h |
  | whiterun_city | | 26.77 / 26.38 / 43.75, 56 h | 19.70 / 16.68 / 33.39, 208 h |
  | whiterun_plains_vista | | 26.14 / 31.21 / 44.66, 31 h | 17.24 / 16.68 / 17.23, 40 h |

  - Full data: 0 GPU allocation failures on all 3 routes; 11 late frames on solitude_approach; a few
    `res: ... not found in any pak` warnings (3 keys).
- **Decision.**
  - Open world: the whole-game data streams and renders on HARDWARE. M1 pacing on these routes needs the sampling-off
    rerun, because sampling alone produces about 30 hitches per route (the same pattern as the slice before 152559b).
  - m2 (25 ms) misses by about 1.5 ms avg. Its p50 / p95 show missed alternating-vblank slots.
  - m3 is close on the average: walk and vista hold 16.7 ms at p95. City, bridge and flythrough drop to 33 ms frames.
  - Next:
    - sampling-off reruns on the audit-fix build (27f9cda / fd00261);
    - then GPU levers at native resolution (LOD cost: `lod_off` −4.6 ms on the bridge; point lights in interiors).

## 2026-12-09 — HARDWARE: M1 on the whole game, M2 met, M3 on 4 of 7 routes (d609c03 = audit fixes, GPU sampling OFF)
- **Hypothesis.** With GPU sampling off (`gfx_gpu_timing=99999`), the sampling-on runs above meet their pacing:
  - native-resolution m2 / m3;
  - the whole-game routes.
  This build carries audit fixes #1, #2, #13, #16 and #28. #2 restores the second half of each grass chunk's draws.
- **Method.** Runs:
  - `engine_20261209_1512_d609c03_m1_nosample_fix` (slice routes, m1)
  - `engine_20261209_1515_d609c03_full_nosample` (`bench/routes_full`, `ux0:data/opensk_full`, m1)
  - `engine_20261209_1519_d609c03_m2_nosample`
  - `engine_20261209_1524_d609c03_m3_nosample`
- **Measurement.** Frame avg / p95 / max (ms); hitches; for m2 the 2-frame pair p95 (alternating 16.7 / 33.3 flips).

  | route | m1 | m2 (pair p95) | m3 |
  |---|---|---|---|
  | riverwood_approach | 33.37 / 33.41 / 33.9, 0 h | 25.03, pair 25.45, 0 h | 17.10 / 16.73 / 33.4, 33 h |
  | riverwood_bridge_idle | 33.37 / 33.40 / 41.7, 0 h | 25.03, pair 25.04, 1 h | 16.68 / 16.72 / 22.0, 0 h |
  | riverwood_interior | 33.37 / 33.40 / 34.0, 0 h | 25.04, pair 25.04, 0 h | 16.68 / 16.72 / 17.2, 0 h |
  | riverwood_walk | 33.37 / 33.40 / 33.8, 0 h | 25.01, pair 25.04, 1 h | 16.68 / 16.72 / 17.2, 0 h |
  | riverwood_whiterun_flythrough | 33.37 / 33.40 / 38.7, 0 h | 25.05, pair 25.33, 1 h | 17.05 / 16.73 / 33.4, 36 h |
  | whiterun_city | 33.37 / 33.41 / 33.9, 0 h | 25.16, pair 25.29, 7 h | 18.71 / 33.37 / 33.4, 176 h |
  | whiterun_plains_vista | 33.37 / 33.40 / 33.9, 0 h | 25.04, pair 25.04, 0 h | 16.68 / 16.72 / 17.2, 0 h |
  | solitude_approach (full) | 33.37 / 33.41 / 33.9, 0 h | | |
  | eastmarch_gallop (full) | 33.37 / 33.40 / 34.0, 0 h | | |
  | riften_city_flyover (full) | 33.37 / 33.40 / 38.8, 0 h | | |
- **Decision.**
  - M1 is met on all 10 routes, including the 3 whole-game open-world routes. The audit-fix build (grass restored)
    did not regress.
  - M2 is met: pair p95 ≤ 25.5 ms on every route at native 960x544. whiterun_city keeps 7 hitches.
  - M3 is met on bridge, interior, walk and vista. Not yet on approach (33 h), flythrough (36 h) and city (176 h).
  - The m1 governor is still culling heavily for these results; the next section covers that and the pop-in it causes.

## 2026-12-09 — T-CPU60: game-thread CPU on the job workers (HOST + EMULATOR + PREDICTED; no hardware)

Branch `t3/reduce-game-thread-frame-time` (rebased on main 21bef56, includes the lead's audit fix #1). Goal: cut the
game thread's CPU frame time for M3 (60 fps = 16.7 ms) and give M2 / M1 headroom. Every change has an A/B switch
(INTERFACES "Game-thread CPU work on the job workers"). Labels:
- HOST = osk-sim on the dev Mac (mock GPU; CPU < 1 ms per frame, so the timings say nothing about the Vita).
- EMULATOR = Vita3K, muted (correctness; JIT timings, indicative only).
- PREDICTED = a model applied to the HARDWARE d609c03 sampling-off route CSVs, with thread scaling from the hwsim
  calibration run hw-20261208.

No HARDWARE numbers: the lead runs the commands under "HARDWARE commands".

### Hypothesis

- HARDWARE riverwood_approach m1 (152559b at the start of the task; d609c03 sampling off below):
  - cpu 16.58 / 22.24 ms (avg / p95);
  - submit prep (`sort_prep_us`: T-SPIKE passes A / B, block builds) 3,572 / 4,788 µs;
  - draw loop 4.02 ms, world update 3.59 ms, actors 1.85 ms (actor animation 0.13–0.37 ms of that).
  - The other two user cores are idle apart from the audio mixer (core 2) and stream IO (core 1). Before this task
    `osk_jobs_init` was never called.
- The prep passes are per item, independent and memory-latency bound (DRAM miss ~276 ns). hw-20261208 measures
  `randread_4mib` thread scaling of 1.66× with 2 threads and 2.30× with 3. So the prep should run ~2× faster spread
  over 3 cores.
- Thread hand-off costs: a cross-core semaphore wake is ~17 µs on HARDWARE. So a region uses one signal for all
  helpers, and the caller starts work at once instead of waiting for them. `sceKernelDelayThread` below ~100 µs sleeps ~390 µs, so a short sleep-based wait
  costs 0.4 ms (lead audit item b).
- No pipelining (0 frames of added latency): the prep does not need it. The draw loop itself (sceGxm calls, ~4 ms at
  m1) stays on the game thread. A render thread would be T-CPU60b; it is not recommended now (see PREDICTED).

### Implementation

- Job system started by both mains: 2 workers pinned to cores 1 / 2, game thread pinned to core 0. Switch `jobs.txt`
  (`<n> [nopin]`; host `OSK_JOBS`). `osk_jobs_wait` spins up to 2 ms before it sleeps.
- New parallel-for regions (`osk_jobs_par_begin` / `_end`): one atomic chunk counter, the caller runs chunks too, and
  late helpers return safely.
- Submit prep (`gfx_par_prep.txt`, default 1):
  - The per-item parts of passes A and B run in 32-item chunks.
  - The item-order parts stay serial on the game thread, in item order: hysteresis LOD cache, governor histogram /
    resolve / counters, block-run numbering, instancing keys, compaction. So the output is bit-identical.
  - The cached per-draw blocks are built by the workers while the game thread runs the radix sort and the terrain
    greedy order.
  - Value `2` runs the serial and the parallel prep every frame and compares them (digest of keys / order, governor
    state, LOD cache).
- Cached-block camera fix (`gfx_blk_fresh.txt`, default 1). Cached blocks used the previous frame's camera. Same bug
  as audit #1; one copy kept after the rebase.
- Bind filter (`gfx_bind_filter.txt`, default 1, audit items a / d):
  - bit 1 sets only the changed vertex / fragment program;
  - bit 2 keeps uniform-buffer bindings across program changes. Off by default: GXM persistence is unverified in
    Vita3K.
- Actor animation batches split by actors with work; the last batch runs inline (audit item c).
  - Fixed the skin heap leak (audit item c, actor.c): failed skin parses / loads kept `raw`, and eviction did not
    free it.
  - Palette caching for off-screen actors was not done: palettes live in the double-buffered frame allocator, and
    animation is ≤ 0.4 ms on HARDWARE.
- The governor cost model is untouched (audit note: refit only from HARDWARE data).
- New route columns: `jobs_workers`, `par_prep`, `par_mismatch`, `par_helper_chunks`, `par_wait_us`,
  `actor_anim_us`, `actor_update_us`.

### Test

- Host ctest 70/70 pass (new `core_jobs_test` region test: 400 regions, each item exactly once, also with no
  workers). check_no_gl OK. The Vita build has no new warnings.
- EMULATOR check mode (`--emu-file gfx_par_prep.txt=2`):
  - pre-rebase VPK, all 7 slice routes: 6,000 frames compared, 0 mismatches;
  - rebased VPK, approach + whiterun_city: 1,200 frames compared, 0 mismatches.
  - Workers ran 54–92 helper chunks per frame on exterior routes. Caller wait at region end was 4–21 µs per frame.
- EMULATOR images, window shots at 70 s (approach, overlook), PSNR:

  | route | defaults vs all off | defaults vs defaults (rerun) | all off vs rerun |
  |---|---|---|---|
  | approach | 39.1 dB | 39.4 dB | 53.7 dB |
  | overlook | 42.0 dB | 36.7 dB | 37.0 dB |

  The change is within the run-to-run noise of wall-clock shot timing. Draw and triangle counts match within
  streaming noise.
- HOST A/B, 7 slice routes, `OSK_JOBS=0` vs `2`, at m1 and `OSK_QUALITY=m3`:
  - Draws are identical (one route ±1). Triangles are identical or within LOD / streaming jitter (≤ 0.2%).
  - Hitches: 0–2 per route in both configs (HOST noise). HOST CPU stays < 1 ms per frame (m1 jobs 2: 0.24–0.64 ms
    avg).
  - The HOST submit is the mock (the parallel prep is Vita-only); only the actor batches run on HOST workers.
  - One m3 run (interior, jobs 2) was killed by another agent's `pkill -f engine/app/osk-sim` at the same second (its
    transcript). Four reruns completed (cpu 0.28–0.31 ms avg).

### Measurement (EMULATOR, indicative)

First pass: all 7 routes, defaults first, then all off. Means after 30 frames.

| route | prep µs off → on | sort µs off → on | cpu ms avg / p95, off → on |
|---|---|---|---|
| riverwood_approach | 1,186 → 834 | 1,279 → 1,023 | 4.81 / 6.48 → 5.56 / 9.23 |
| riverwood_bridge_idle | 1,315 → 779 | 1,459 → 1,013 | 5.77 / 7.86 → 6.47 / 11.54 |
| riverwood_interior | 374 → 297 | 399 → 338 | 2.45 / 4.27 → 2.87 / 4.15 |
| riverwood_walk | 1,309 → 537 | 1,461 → 679 | 6.66 / 8.12 → 5.05 / 7.45 |
| riverwood_whiterun_flythrough | 1,333 → 652 | 1,472 → 809 | 5.92 / 8.21 → 5.19 / 7.77 |
| whiterun_city | 1,154 → 614 | 1,232 → 723 | 5.98 / 7.91 → 5.42 / 7.81 |
| whiterun_plains_vista | 918 → 452 | 1,142 → 679 | 5.70 / 7.22 → 5.29 / 7.28 |

The first two routes were worse in total. The rerun below checks whether that is real: approach + bridge, rebased
VPK, order off, on, off, on:

| route | run | cpu ms avg / p95 | prep µs | sort µs | draw loop µs | actor update µs |
|---|---|---|---|---|---|---|
| approach | off 1 | 5.66 / 7.46 | 1,442 | 1,549 | 1,999 | 528 |
| approach | on 1 | 3.77 / 4.77 | 547 | 653 | 1,534 | 378 |
| approach | off 2 | 6.28 / 7.87 | 1,564 | 1,693 | 2,249 | 614 |
| approach | on 2 | 3.97 / 5.16 | 589 | 701 | 1,593 | 408 |
| bridge_idle | off 1 | 4.73 / 6.81 | 1,040 | 1,158 | 1,785 | 399 |
| bridge_idle | on 1 | 4.91 / 7.07 | 558 | 710 | 2,109 | 442 |
| bridge_idle | off 2 | 5.71 / 7.50 | 1,266 | 1,412 | 2,180 | 465 |
| bridge_idle | on 2 | 5.54 / 7.90 | 659 | 840 | 2,248 | 553 |

- The prep and sort saving is steady on every run: sort (incl. prep) −0.45 to −1.0 ms per frame on the exterior
  routes (interior −0.06), prep 1.4–2.7× faster.
- The emulator draw loop varies by ±0.4 ms between runs of the same config, so the total cpu on the bridge is
  within noise.
- The first-pass loss on approach / bridge did not repeat: it was run order / emulator noise.

### PREDICTED HARDWARE effect

Model (scratchpad `predict2.py`), applied frame by frame to the HARDWARE d609c03 sampling-off runs
(`engine_20261209_1512_d609c03_m1_nosample_fix`, `engine_20261209_1524_d609c03_m3_nosample`; means after 30 frames):
- The prep time minus the block builds splits into a serial part (7%, model parameter for the in-order finish) and a
  parallel part, which is divided by S.
  - S = 2.30 is the 3-thread `randread_4mib` scaling from hw-20261208; range 1.8–2.5.
  - Plus 130 µs per frame overhead: 2 regions, ~17 µs wakes, the tail wait.
- The block builds move under the sort (0.6 µs each, HARDWARE T-V3b estimate).
- The bind filter, wait spin and actor batches are not in the model (small; HARDWARE A/B decides).

| route | q | HARDWARE cpu avg / p95 | prep avg / p95 µs | PREDICTED saving avg / p95 (p95 at S 1.8–2.5) | PREDICTED cpu avg / p95 | frames with cpu > 16.7 ms, HARDWARE → PREDICTED |
|---|---|---|---|---|---|---|
| riverwood_approach | m1 | 16.58 / 22.24 | 3,572 / 4,788 | 1.87 / 2.47 (2.02–2.61) | 14.71 / 19.77 | 300 → 191 of 631 |
| riverwood_approach | m3 | 10.01 / 13.65 | 2,085 / 3,069 | 1.03 / 1.44 (1.14–1.52) | 8.98 / 12.21 | 2 → 0 of 1,291 |
| riverwood_bridge_idle | m1 | 13.97 / 14.77 | 2,939 / 3,008 | 1.55 / 1.56 (1.26–1.64) | 12.42 / 13.21 | 2 → 1 of 871 |
| riverwood_bridge_idle | m3 | 7.77 / 8.47 | 1,462 / 1,497 | 0.69 / 0.70 (0.55–0.74) | 7.07 / 7.77 | 0 → 0 |
| riverwood_interior | m1 | 5.04 / 6.40 | 658 / 1,014 | 0.22 / 0.30 (0.20–0.32) | 4.81 / 6.10 | 0 → 0 |
| riverwood_interior | m3 | 4.79 / 6.00 | 757 / 1,114 | 0.29 / 0.42 (0.32–0.45) | 4.50 / 5.58 | 0 → 0 |
| riverwood_walk | m1 | 13.13 / 17.20 | 2,515 / 3,415 | 1.30 / 1.72 (1.38–1.82) | 11.82 / 15.48 | 24 → 8 of 391 |
| riverwood_walk | m3 | 7.85 / 10.21 | 1,340 / 2,036 | 0.63 / 0.90 (0.72–0.95) | 7.22 / 9.31 | 0 → 0 |
| riverwood_whiterun_flythrough | m1 | 15.33 / 20.10 | 3,075 / 4,041 | 1.60 / 1.70 (1.42–1.79) | 13.73 / 18.41 | 244 → 107 of 781 |
| riverwood_whiterun_flythrough | m3 | 9.51 / 12.83 | 1,815 / 2,601 | 0.88 / 1.10 (0.86–1.17) | 8.63 / 11.73 | 0 → 0 |
| whiterun_city | m1 | 14.66 / 20.44 | 2,515 / 3,839 | 1.26 / 1.84 (1.59–1.88) | 13.40 / 18.60 | 173 → 107 of 691 |
| whiterun_city | m3 | 11.00 / 14.91 | 1,971 / 2,677 | 0.95 / 1.28 (0.97–1.37) | 10.05 / 13.63 | 51 → 43 of 1,411 |
| whiterun_plains_vista | m1 | 9.43 / 10.65 | 1,538 / 1,789 | 0.76 / 0.87 (0.70–0.92) | 8.66 / 9.78 | 0 → 0 |
| whiterun_plains_vista | m3 | 5.10 / 5.75 | 655 / 702 | 0.24 / 0.25 (0.19–0.27) | 4.86 / 5.50 | 0 → 0 |

What this means for the milestones (from the same HARDWARE runs):
- **The M3 misses on HARDWARE are GPU-bound, not game-thread-bound.** d609c03 m3 frames over 20 ms against the rest:

  | route | missed frames | cpu ms | gfx_wait ms | draws |
  |---|---|---|---|---|
  | approach | 34 | 12.2 | 20.4 | 563 |
  | approach, other frames | — | 10.0 | 6.6 | 494 |
  | flythrough | 37 | 10.7 | 22.1 | 635 |
  | city | 188 | 13.3 | 18.3 | 673 |

  - The game thread waits for the GPU even in on-time frames (6–7 ms).
  - So T-CPU60 alone is not expected to remove the m3 hitches on approach / flythrough / city. It cuts the m3 game
    thread by 0.7–1.4 ms p95 (approach 13.65 → 12.2), which is headroom, not frame rate.
  - The M3 lever is GPU cost per frame: draws, triangles, fill.
- m1 / m2: frames are paced at 33.3 / 25 ms and the CPU is not the limit there either (0 m1 hitches). The saving is
  CPU slack: 1.2–1.9 ms avg on the exterior routes. The governor (draw budget) or other work can spend it.
- The draw loop (~2.4 ms at m3, ~4 ms at m1) stays on the game thread. A render thread (T-CPU60b) would only pay off
  once the frame is CPU-bound. On this data it is not, so T-CPU60b is not recommended now.

### Decision

- Defaults ON:
  - `jobs.txt` 2;
  - `gfx_par_prep.txt` 1;
  - `gfx_blk_fresh.txt` 1 (correctness fix);
  - `gfx_bind_filter.txt` 1 (bit 1 only).
  - Reason: identical draw lists (check mode, 0 mismatches), no visible change, no HOST / EMULATOR regression on the
    rerun.
- Bit 2 of `gfx_bind_filter.txt` stays off until a HARDWARE image check.
- If HARDWARE shows a regression, `jobs.txt=0` restores the old single-thread behaviour, and `gfx_par_prep.txt=0`
  keeps the workers for actors only.

### HARDWARE commands (for the lead)

```
# 1. routes, new defaults vs everything off (same build), GPU sampling off for frame pacing
scripts/vita_auto.sh --no-matrix --file gfx_gpu_timing=99999 --tag cpu60
scripts/vita_auto.sh --no-build --no-matrix --file gfx_gpu_timing=99999 --file jobs.txt=0 --file gfx_par_prep.txt=0 \
    --file gfx_bind_filter.txt=0 --file gfx_blk_fresh.txt=0 --tag cpu60_off
# 2. the same at m3
scripts/vita_auto.sh --no-build --no-matrix --file quality.txt=m3 --file gfx_gpu_timing=99999 --tag cpu60_m3
scripts/vita_auto.sh --no-build --no-matrix --file quality.txt=m3 --file gfx_gpu_timing=99999 --file jobs.txt=0 \
    --file gfx_par_prep.txt=0 --file gfx_bind_filter.txt=0 --file gfx_blk_fresh.txt=0 --tag cpu60_m3_off
# 3. per-part A/B (each against run 1)
scripts/vita_auto.sh --no-build --no-matrix --file gfx_gpu_timing=99999 --file gfx_par_prep.txt=0 --tag cpu60_serialprep
scripts/vita_auto.sh --no-build --no-matrix --file gfx_gpu_timing=99999 --file jobs.txt="2 nopin" --tag cpu60_nopin
scripts/vita_auto.sh --no-build --no-matrix --file gfx_gpu_timing=99999 --file gfx_bind_filter.txt=0 --tag cpu60_bind0
# 4. correctness on hardware: route column par_mismatch must stay 0 (costs extra CPU, timings not usable)
scripts/vita_auto.sh --no-build --no-matrix --file gfx_par_prep.txt=2 --tag cpu60_check
# 5. UB persistence (bind filter bit 2): compare the matrix shots with run 1's build
scripts/vita_auto.sh --no-build --file gfx_bind_filter.txt=3 --tag cpu60_bind3
```

What to read:
- `cpu_ms`, `sort_prep_us`, `sort_us`, `draw_us`, `actors_ms` / `actor_update_us`;
- `par_helper_chunks` / `par_wait_us` (should be > 0 / small);
- 33 ms frames in the `gfx_gpu_timing=99999` runs.

## 2026-12-09 — T-QUEST2: natural quest progression beyond MQ101 (HOST + EMULATOR + PREDICTED; no hardware)

Branch t3/quest-natural-progression (base main 323cea4; rebased onto main 3ebabb5 before the intro work, the chain
re-checked after it: same counts). Data: `~/OpenSK-Vita-data-helgen` (read only). "Before" = the
base binary (main 323cea4) on the same data and the same quest list. The replay bot (`osk-quest-replay`) acts like a
player (walks, talks, picks dialogue answers, takes items, activates, stands in trigger volumes, waits game time). It
never sets a stage itself. A stage it cannot reach after 240 stalled frames is forced and counted.
Counts: `natural` (no forcing involved) / `d` (set by a dialogue answer the bot chose) / `forced`.

**Root causes found and fixed (engine; one bullet each = cause → fix).**
- Game-time timers did nothing (RegisterForSingleUpdateGameTime / RegisterForUpdateGameTime / Unregister unbound in
  30 quests) → script VM game-time timers driven by the quest clock (OnUpdateGameTime), saved in a new `TIMG` save
  section; `osk_quest_wait` (the player waits / sleeps).
- Quest blocking dialogue branches (DLBR flag 0x2: Hadvar/Ralof follow-ups, MQ102 Alvor/Gerdur, MS13 Lucan) never
  opened: the greeting always won → `osk_dialogue_begin` picks a valid blocking branch first (719 in Skyrim.esm).
- Interior cell load events were missing: scripted refs in an interior the player enters (MS13 Bleak Falls Barrow
  triggers, claw doors) never got OnCellLoad / OnLoad → time-sliced cell-load pass (1024 forms / 6 events per update);
  OnCellLoad also on on-demand attach.
- Item events: picking up an item only sent the story-manager AIPL event → `osk_quest_item_taken`: OnContainerChanged
  to the ref and its aliases, OnItemRemoved to the container, OnItemAdded to player aliases with an inventory filter
  (MS13 golden claw, MQ103 Dragonstone, Favor104 / Favor017 items). The app's pick-up and transfer paths call it.
- Location events: the player's OnLocationChange was never sent; IsInLocation unbound; GetInCurrentLoc /
  GetCurrentLocation used the editor location for NPCs that walked → OnLocationChange to the player's (alias) scripts,
  IsInLocation, an optional `location` world fn (app: soundscape cell table).
- Combat queries: IsInCombat / GetCombatState / HasLOS unbound → bound (HasLOS is an approximation: same space and
  within 4096 units, no geometry).
- Escorts and walkers cut straight across the map and missed the trigger volumes on the road (MQ102A chatter) → an
  optional navmesh `path` world fn for the quest AI's logical walkers (the replay supplies one, `bench/script/navpath.c`;
  the app does not: loaded actors already walk on the navmesh).
- Smaller fixes found while tracing MQ102A / MQ103 (see INTERFACES.md):
  - SetStage on a stopped run-once quest that already ran (MQ101 900, set by MQ102);
  - objective target doors (`OskQuestTarget.door`);
  - RelationshipRank and GetEditorLocation in conditions.

**Measurement 1: target quests, HOST (standalone runs, 400,000-frame cap; natural+d / forced, c = completed).**

| Quest | Before | After | Remaining forced stages (cause) |
|---|---|---|---|
| MQ101 | 82 / 0 (c1) | 89 / 0 (c1) | — |
| MQ102A | 6 / 11 (c1) | 8+3d / **0** (c0) | — (completion is set only on MQ102's quickstart path; the natural path ends at 200 without the flag) |
| MQ102 | 5 / 16 (c1) | 2+4d / **0** (c1) | — |
| MQ103 | 3 / 7 (c1) | 7 / 3 (c1) | standalone only: 8 / 100 / 180 are set by MQ102's fragments, which never ran. **0 forced in the chain** (below) |
| MS13 | 1 / 15 (c1) | 3+2d / **0** (c1) | — (stage 50, the claw door puzzle, is skipped: the bot walks past it, no collision) |
| MS14 | 2 / 16 (c1) | 2+4d / 10 (c1) | kills of specific vampires (25, 90, 120: combat), 2 timers after those, activate 95 / trigger 97 in the lair, dialogue 20 / 100 |
| MS11 | 4 / 16 (c1) | 4+7d / 9 (c1) | Windhelm night triggers 50 / 60, item 70, dialogue 76–90, kill Calixto 150 (combat), 105 / 200 |
| Favor104 | 2 / 3 (c1) | 2 / 3 (c1) | stage 0 → 10: the quest-giver's topic needs the story-manager start (dialogue) |
| Favor017 | 2 / 2 (c0) | 2 / 2 (c0) | same (dialogue at stage 0 and 10) |
| FavorJobsBeggars | 0 / 0 | 0 / 0 | has no stages (a dialogue-only favour quest) |
| FreeformRiverwood01 | 1 / 5 (c0) | 1 / 5 (c0) | stages 5 / 107 have no static setter; dialogue 110 / 120; timer / death 200 |

**Chain MQ101 → MQ102A → MQ102 → MQ103 (HOST, one world state, 600,000-frame cap).**

| Quest | Before (natural / forced) | After (natural+d / forced) |
|---|---|---|
| MQ101 | 82 / 0 (c1) | 89 / 0 (c1) |
| MQ102A | 4 / 9 (c1) | 11+4d / **0** (c0, see above) |
| MQ102 | 3 / 5 (c1) | 9+7d / **0** (c1) |
| MQ103 | 4 / 6 (c1) | 9+5d / **0** (c1; stage 100 has no setter and is skipped) |

Targets: MQ102A, MQ102, MQ103 (chain) and MS13 reach 0 forced. MS14 and MS11 do not; what blocks them:
- kills of named enemies: the replay's combat is abstract, so these need real player combat;
- night-time triggers and a lair activator that the bot does not find before the stall timer;
- dialogue whose conditions depend on those stages.
**Needs real player skill (not expected to be natural in the bot):** combat kills of named targets (MS14 25 / 90 / 120,
MS11 150, MQ105 shout targets 82–90 via OnMagicEffectApply), Shout demonstrations (MQ105 30 / 80), the MS13 claw
door puzzle (50, skipped).

**Measurement 2: census, HOST.** `bench/script/quest_census.py` (new) runs every startable quest whose EDID starts with
MQ, MS, DA, Favor, Freeform, CR, BQ, MGR, TGR or DBSideContract: 310 quests, 150,000-frame cap, 6 parallel jobs,
about 1 minute. Same list and settings for both builds.

| family | quests | completed before → after | completed with nothing forced before → after | forced stages before → after |
|---|---|---|---|---|
| MQ | 45 | 20 → 19 | 1 → 3 | 227 → 146 |
| MS | 41 | 17 → 18 | 0 → 4 | 234 → 91 |
| DA | 48 | 21 → 22 | 0 → 1 | 268 → 160 |
| Favor | 26 | 11 → 11 | 0 → 0 | 87 → 94 |
| Freeform | 79 | 30 → 30 | 1 → 6 | 239 → 147 |
| CR | 20 | 13 → 13 | 0 → 0 | 51 → 55 |
| BQ | 4 | 0 → 0 | 0 → 0 | 12 → 0 |
| MGR | 26 | 22 → 22 | 0 → 2 | 86 → 66 |
| TGR | 9 | 7 → 7 | 0 → 0 | 56 → 56 |
| DBSideContract | 12 | 12 → 12 | 0 → 0 | 48 → 48 |
| **all** | 310 | **153 → 154** | **2 → 16** | **1308 → 863** |

- Started: all 310 after (a quest counts as started when it ran any stage; 17 monitor quests run their startup stage
  and stop within 10 frames). Dialogue-chosen stages: 18 → 316.
- Completed with nothing forced (after): DA14Start, FreeformHeartwoodMill, FreeformIvarstead01, FreeformIvarstead02,
  FreeformRiften03, FreeformStonehillsA, FreeformWinterholdCollegeA, MGRAppOnmund01, MGRArniel02, MQ101, MQ102,
  MQ201RecoverGearMISC, MS04, MS07, MS12, MS13.
- 138 quests force fewer stages, 17 force more. Changes in completion:
  - now complete: DA10, MGRAppJzargo01, MQ201, MS08;
  - no longer complete: MQ102A (see above), MQ102B and MGR10 (now stop without completing; MGR10 with nothing forced).
- Known regressions (documented in docs/quest/README.md):
  - MQ105 14 → 28 forced: the remote talk to Arngeir now takes his blocking branch, and the Einarth teaching scene
    (0002F5BE) does not start. Base reached it through a forced stage 55. Root cause not found in this task.
  - MQ104 6 → 17: 14 of the 17 follow a dependency force of MQ103 stages (MQ104 standalone starts without MQ103 done).
    Before, these were counted as natural. Only 3 are forced outright.
  - BQ01–04 (12 → 0 forced): they now stop at once. BQScript.PlayerChangedLocation (OnLocationChange, newly sent)
    stops the quest when the player is not in Alias_Location, and the replay starts radiant bounty quests without the
    story-manager event that fills it. This is the game's own logic.

**First blocking cause (after; the setter kinds of the first forced stage of each quest that forces):**

| first blocking cause | quests | forced stages in them | examples |
|---|---|---|---|
| dialogue | 124 | 400 | DA01FIN 10, DA03 60, DA03Start 5, DA05_dunBloatedMansGrottoQST 40 |
| script function | 30 | 107 | CR01 10, CR02 10, CR03 10, CR04 10 |
| no static setter (quickstart / dynamic stage) | 24 | 74 | DA02KillObj 50, DA08 1, DA09 1, DA15WabbajackQST 20 |
| stage (another quest's fragment) | 22 | 89 | CRTwinsPostQuest 1, DA10HauntingController 10, DA11IntroScene 15, DA15Return 10 |
| item | 7 | 30 | DA02 1, DA04 30, FreeformMerryfairFarm 30, FreeformRiften14 40 |
| a quest it waits on stalled | 7 | 31 | DA07FIN 40, DA16SkullHandler 170, FreeformRiften20 25, MQ104 8 |
| trigger | 7 | 34 | DA07MuseumScenes 10, MQ304 180, MS01IntroWorldScene 10, MS02EscapeMadanachEnding 7 |
| activate | 5 | 16 | DA16 170, FreeformOldHroldanB 5, MS05_dunDeadMensRespiteQST 110, TGRBE 50 |
| scene | 4 | 13 | DA01 85, DA05 20, DA07intro 200, MQ306 100 |
| dialogue + stage | 4 | 32 | DA01Intro 10, MQ105 50, MQ202 180, MQ301 40 |
| death | 2 | 9 | DA10 70, MS08 199 |
| other mixes (item / location / combat / timer / scene + stage) | 13 | 30 | MQ204 110 (combat), MQ205 100 (timer), MQ102B 55 (location) |

Dialogue is still the main blocker: mostly quest-giver topics that need the story-manager start or a stage/variable
set elsewhere, and long conversations that the bot holds remotely without walking to the speaker.

**Top unbound Papyrus natives by quest impact (after; quests whose run hit the native / of them not completed or
forced):** GetActorOwner 33/27, GetFactionOwner 33/27, EquipItem 23/22, SetEssential 22/20, RemoveAllItems 22/21,
SetOutfit 20/18, IncrementStat 20/16, GetCrimeFaction 18/18, IsUnique 17/16, GetLevel 16/15,
SetNotShowOnStealthMeter 13/12, TeachWord 13/12.
Hit by every run (start-game quests): GetActorValuePercentage, HasSpell, OpenUserLog, RegisterForSleep,
RegisterForTrackedStatsEvent, FormList.AddForm / HasForm, GetPlayersLastRiddenHorse, ClearDestruction,
GetEditorLocation, SetDestroyed, SetMotionType, SetNoFavorAllowed.
Fixed in this task: RegisterFor(Single)UpdateGameTime / UnregisterForUpdateGameTime (30 quests before), the inventory
event filters (Add / Remove / RemoveAll on ObjectReference and ReferenceAlias), IsInLocation, IsInCombat,
GetCombatState, HasLOS. None of the remaining top natives decides a stage on its own: they are presentation /
bookkeeping calls next to the real blocker.

**Measurement 3: quest CPU, HOST (µs per frame).**
- Method: sequential runs, non-verbose, 3 per quest, base and new alternating; load average about 12 (other agents).
- As in T-QSPIKE, the main figure is the minimum per frame over the 3 runs (noise only adds time).
- Frame µs = the replay frame minus the replay's own navmesh queries (HOST tool work, `g_hook_us`).

| Quest | Before: per-frame min avg / p99 / max | After: single runs avg / p99 | After: per-frame min avg / p99 / max |
|---|---|---|---|
| MQ101 | 20.0 / 49 / 457 | 8.8–9.7 / 35–41 | 7.9 / 29 / 475 |
| MQ102A | 6.6 / 24 / 523 | 6.7–7.0 / 28–31 | 6.2 / 25 / 1,058 |
| MQ102 | 6.6 / 35 / 295 | 8.1–8.8 / 35–42 | 7.5 / 33 / 806 |
| MQ103 | 15.2 / 44 / 235 | 7.4–8.0 / 34–38 | 6.6 / 29 / 861 |
| MS13 | 15.3 / 47 / 238 | 6.6–7.1 / 33–35 | 6.2 / 29 / 787 |
| MS14 | 11.7 / 39 / 273 | 6.4–6.5 / 31–32 | 5.6 / 25 / 815 |
| MS11 | 14.3 / 44 / 618 | 6.7–6.9 / 31–33 | 5.9 / 24 / 818 |
| Favor104 | 32.1 / 79 / 242 | 7.4–7.7 / 35–38 | 6.5 / 28 / 746 |
| Favor017 | 37.6 / 111 / 217 | 7.7–7.8 / 36–39 | 6.7 / 30 / 787 |
| FavorJobsBeggars | 44.7 / 149 / 212 | 72.9–87.5 / 581–721 | 69.5 / 580 / 881 |
| FreeformRiverwood01 | 27.4 / 71 / 211 | 21.0–23.0 / 111–423 | 20.0 / 92 / 837 |
| DBSideContract04 | 29.6 / 78 / 211 | 8.1–8.5 / 40 | 7.3 / 34 / 861 |
| MQ301 | 7.9 / 36 / 1,541 | 6.5–6.7 / 29–31 | 5.7 / 23 / 863 |
| MQ302 | 8.3 / 27 / 1,591 | 9.1–9.2 / 32–33 | 8.0 / 25 / 1,538 |
| MQ105 | 7.3 / 24 / 795 | 6.3–6.6 / 26–29 | 5.7 / 22 / 829 |
| Chain (4 quests) | 16.6 / 44 / 457 | 7.4–7.6 / 29–31 | 6.6 / 23 / 564 |

- No frame over 2 ms in the per-frame minimum, for any quest. Worst: MQ302 1,538 µs (1,591 before, same frame).
- The new 750–1,060 µs maximum is in frames 0–4 of every quest. The replay now sends the player's start location, and
  the CLOC event starts WIChangeLocation01 / 02 / 03 / 04 / 08 and CRHoldExpansion (7 deferred starts per run). They
  start as T-QSPIKE deferred starts (longest slice 501–531 µs, at most 9 updates each), so the slicing still works. The app already sends CLOC when the
  player changes location.
- Single runs still show 1–3 quest updates over 2 ms at random frames and in random parts (scenes / AI / scripts),
  as base does under this load. They are not in the per-frame minimum.
- Navmesh queries (replay only): an unreachable goal flooded its whole navmesh component in A* (up to 124k
  triangles, ~8 ms per query). Connected components are now labelled at init, and those queries fail without a
  search: MQ101 1.45 M → 99 k expansions, same paths.
- FavorJobsBeggars' higher average (no stages: the bot keeps looking for a speaker every stall) is replay bot work
  inside the frame, not engine quest code.

**PREDICTED HARDWARE.** Not measured. Assuming the Vita CPU is 5–8× slower than HOST:
- frames 0–4 after a location change: ~0.5 ms is the wall-clock start slice (it stays 0.4–0.5 ms on Vita) and
  ~0.3–0.5 ms the rest (×5–8 → 1.5–4 ms), so 2–4.5 ms for a few frames after a CLOC that starts several quests;
- steady state: quest code avg 6–9 µs HOST → ~30–70 µs on Vita.
- The cell-load pass is bounded to 1024 bindings and 6 events per update. On-demand attaches can load a class
  payload synchronously, the existing "first use" hitch noted in docs/quest/README.md.
- What to watch on hardware: the app's `quest: updates N avg X us peak P us, over 1 ms N, over 2 ms N` shutdown line.

**Measurement 4: EMULATOR (correctness only; Vita3K speed is not a measurement).**
- Setup:
  - New Game with `intro.txt` = 540 s (the app plays the intro itself);
  - data: the helgen paks through a new ux0 folder `ux0:data/opensk_quest2/` (symlinks) and a `data_root.txt`;
  - `scripts/vita3k_run.sh`, muted;
  - window shots at fixed seconds.
- run1 (branch before the intro fixes, base 323cea4):
  - MQ101 0 → 160 in 519 s (stage 15 cart ride, 25, 37, 70, 82, 90, 100, 140, 160);
  - no app crash;
  - 257 "hits player" combat lines (NPCs attacking the prisoners on the cart: defect 1 below).
  - The runner's status reads "timeout", not pass: Vita3K's own `EXC_BAD_ACCESS ... write protected region was valid`
    lines (its page-protection handling, the same lines on every run) match the crash regex.
- run2 (rebased cb4450a: main's hostility fix and the ride directive / quest-walk fixes):
  - MQ101 0 → 160 in 519 s (15 at 80 s, 25, 37, 70, 82, 90, 100, 130, 160);
  - 0 "hits player" / "engages" lines;
  - no app crash;
  - shots (what the user sees):
    - 60 s: a single head and shoulders sticking out of the road beside the cart (defect 3);
    - 120 s: camera at road level, no cart drawn under the player (defect 4);
    - 200 s: Helgen gate;
    - 330 s: an NPC at point-blank range in front of the camera, in the courtyard scene;
    - 450 s and 520 s: the burning debris is flat orange and the ground has hard-edged dark blotches (defect 8).
- run3 (seat and cart-height fixes, 150 s: the cart ride only):
  - MQ101 0 → 15;
  - 0 "hits player" / "engages" lines;
  - shots at 50, 60, 75 and 125 s:
    - riders whole and above the road (Ralof, Lokir, Ulfric; four separate prisoners on the second cart);
    - no head in the road;
    - riders stand (defect 11), and no cart is drawn (defect 4).

**Intro playback quality (lead request: "beyond glitchy" in Vita3K).**
- Method:
  - HOST: `osk-sim --new-game --race-accept 5 --frames 150000 --fast` with `OSK_ACTOR_QTRACE` / `OSK_VEH_TRACE`
    (seat vs ground per rider, SetVehicle offsets) and the actor log's new walk / snap counters;
  - EMULATOR: run1–run3 shots;
  - missing data checked on HOST against the converted paks (same on both, so not Vita3K).
- Defects, each with its cause and its fix or owner:

| # | What the user sees | Cause | Fix / owner |
|---|---|---|---|
| 1 | NPCs attack the prisoners on the cart and everywhere | AIDT aggression >= 1 counted as hostile | main 80f6943 (lead): hostility only from an enemy faction reaction or Very Aggressive. run2: 0 hits, 0 engagements |
| 2 | Cart riders walk on the road after the cart, snap back, jitter | riders got "go to" directives toward a moving seat, re-planned every frame | fixed: the ride directive (kind 2) puts a rider on its seat every frame, heading turning with the cart |
| 3 | A head and shoulders stick out of the road; three prisoners in one body | MQ101 MoveTo's three of the second cart's prisoners to Ralof's marker on the first cart, then SetVehicle's them to the second cart (Skyrim seats them on cart furniture markers, which the engine lacks): one point 800 units from the cart, stacked; drivers attached mid-walk 130–150 units under the cart | fixed: a rider more than 400 units from its vehicle, or on another rider's seat, takes a free seat slot of the vehicle; seat heights outside -16..64 become 0 |
| 4 | The cart is not drawn under the riders; it stays where it started | the world module draws refs at their cell placement; a quest-moved non-actor ref (TetherToHorse cart, MoveTo / TranslateTo props) has no drawn transform | OPEN, world / renderer owner: a per-ref transform override in the draw lists (the quest already exposes `osk_quest_ref_moved`). Out of this task (rendering code) |
| 5 | Cart, riders and player sink 100–230 units into the road on the downhill to Helgen | the cart's height was the horse's height plus a fixed offset, 400 units ahead on a 1-in-3 slope | fixed: the cart takes the height of the horse's own path at the cart's distance (48-point trail). HOST: riders within ±35 units of the ground where it was probed (before: 75–230 under) |
| 6 | NPCs freeze short of their marks (Ralof), or slide back and forth | quest walks restarted every frame (minimum radius 32 < arrival 48), and unreachable goals were re-planned forever | fixed: arrival hysteresis (+64) and, after 2 failed attempts, placement at the goal only while unseen. HOST 150k frames: walks 163,930 → 684–698; snaps 82–91, all unseen, 0 seen |
| 7 | Alduin is not there | no dragon animation set in the data (13 sets; 2,476 placements without skeleton / clips) | data / anim converter owner |
| 8 | Burning planks flat bright orange; hard dark blotches on Helgen ground; no fire or smoke | rendering (material / effect shaders, decals) | gfx owner (T-M3); compare on hardware first |
| 9 | Stockade barricade missing; two textures missing | `stockadebarricade01.nif` skipped by the converter ("no static geometry"); textures 657a52ac0ed99cb9 and 3a4f8dabf6701fe5 in no pak (not FaceGen). Same on HOST, so not Vita3K | converter owner |
| 10 | Prisoners keep their own clothes and gear; heads don't track speakers | unbound natives used by the intro: SetOutfit, EquipItem, UnequipItem, RemoveAllItems, SetHeadTracking, Add / RemoveDependentAnimatedObjectReference, Game.SetSittingRotation, ActorBase.GetRace | quest owner, follow-up |
| 11 | Riders stand in the cart instead of sitting | no sitting clip for a rider (standing idle) | actor / anim owner, follow-up |

- HOST intro after the fixes (150k frames, new game to MQ101 160):
  - 0 hits, 0 engagements;
  - walks 684, snaps 82 (all unseen);
  - quest update peaks: three runs at load average 10–13 gave 2,788 / 4,401 / 1,517 µs (1, 3 and 0 updates over 2 ms);
    the run before the seat / trail changes gave 1,878 µs. The two changes add one SetVehicle-time loop and a 48-point
    walk per cart per frame. The peaks move between runs, so this is load noise, not the change; the replay per-frame
    minimum method is not available for osk-sim.

**Decision.**
- Keep:
  - the game-time timers, blocking branches, cell-load pass, item / location / combat events and natives;
  - the replay player model (setter use, target-directed dialogue, waits).
- Next:
  - quest-giver dialogue at stage 0 (the story-manager start conditions);
  - MQ105's Einarth scene start;
  - walking to the speaker before long conversations (an attempt in this task regressed the chain and was reverted);
  - FormList inventory filters;
  - exterior cell-load events.

## 2026-12-09 — HARDWARE: New Game intro (MQ101) on the Vita, whole-game data (bfa0073; before the T-QUEST2 merge)
- **Hypothesis.** The intro that EMULATOR reached stage 160 in plays through on HARDWARE.
- **Method.** `engine_20261209_1615_bfa0073_intro_full`:
  - data_root `ux0:data/opensk_full/` plus `quest_ai.osk` (helgen);
  - `intro.txt=620`, 30 shots (outside the repo), GPU sampling off, m1.
- **Measurement.**
  - MQ101 progression: stage 15 at frame 600, 20 at 4200, 52 at 7200 (execution scene `000CD68E` start), 100 at 12600,
    160 at 13800.
  - 0 `engages the player` lines (the 80f6943 hostility fix).
  - Arrival: solid at 4.6 s. The visual gate timed out at 8 s after solid (`arrival scene still streaming`), so the
    total was 12.7 s.
  - Pace: about 24 fps (600 frames per ~25 s).
  - Profile samples in Helgen:
    - frame_sim 15.6-25.8 ms (world 6.5-7.3, actors 4.5-7.1, quest 0.9-2.6);
    - gfx 10-42 ms.
  - 3 `not found in any pak` keys.
  - `voices_generic.osk` is not staged in `opensk_full`.
- **Visual defects (shots).** Handed to T-INTROVIS:
  - the cart is not drawn while it moves, and the player camera is at ground level;
  - many soldiers and prisoners have no armour or clothes;
  - uniform pale hair;
  - flat orange fire planks;
  - Alduin unskinned and screen-filling;
  - blotchy Helgen terrain.
- **Decision.**
  - The intro progresses on HARDWARE.
  - Look and speed are not acceptable:
    - visuals go to T-INTROVIS;
    - Helgen CPU (world 7 ms, actors 6 ms) is re-measured on the T-CPU60 build before acting.
## 2026-12-09 — T-LODHOLE: object LOD hidden per cell, no holes (HOST + EMULATOR + PREDICTED; no hardware)

Branch `t3/hide-lod-per-cell`. User report: "gaping holes" in the distance around detail-loaded areas. Labels:
- HOST = osk-sim on the dev Mac (mock GPU; counters exact, timings say nothing about the Vita).
- EMULATOR = Vita3K, muted (correctness and images only).
- PREDICTED = the hwcal / T-E6 cost model.

### Hypothesis

- `lod_block_covered()` hid a whole object LOD block (kind 1, .bto) once ANY of its cells was C_READY and drawn
  (`cell_detail_drawn`). An L4 block covers 4x4 cells. The detail area (wanted squares; T-W3 ring cells are not
  drawn) is never aligned to the 4-cell grid, so every block on its edge hid up to 15 cells with no detail: the holes.
- A cell also covered as soon as it was C_READY, while its meshes were still streaming (T-R2), so the LOD vanished
  before the detail could draw.
- Expected fix: a cell hides its LOD only when it is drawn AND its meshes are drawable or failed. Blocks with every
  cell covered stay hidden; blocks with some cells covered are drawn minus the covered cells.

### Implementation

- Design (A), chosen: a per-cell cut in the shader. Partly covered L4 blocks are drawn with program twins that
  discard the fragments of covered cells:
  - a 16-bit mask in `uCut`;
  - cell coordinates from two uDraw rows (`OSK_D_CUT`);
  - the test runs after the texture reads (no dependent reads).
- Why not (B), a converter split of the .bto blocks per cell:
  - every data set (slice, vita2 + meshes_lodblk, full) would need reconverting and restaging over USB;
  - a block would become up to 16 draws;
  - each meshopt LOD level would need per-cell index ranges.
  - (A) works on the existing paks and touches only the ~4–6 straddling blocks per frame.
- Cut draws go in the ALPHA_TEST pass (after opaque and terrain: on the SGX a discard draw costs hidden-surface
  removal). They are never instanced and never use the T-V3 block cache, and they keep parallel submit prep
  bit-identical. The cut flag is a per-item byte in pass A, and the twin swap happens in `item_prog_q`.
- Coverage (`lod_cover_update`, before `lod_update`): drawn + meshes settled (every mesh / batch resource drawable or
  failed). The flag stays set while the cell is drawn, so a later eviction never brings the LOD back. Tree LOD uses
  the same per-cell test.
- Fallbacks: partly covered L8+ blocks (rare; lod_select splits blocks near the camera) and submeshes with no cut
  twin (water) are drawn whole. That doubles geometry, never leaves a hole.
- Switch `lod_cell_hide.txt` / `OSK_LOD_CELL_HIDE`:
  - `1` default;
  - `0` = the old rule;
  - `2` = per cell, partly covered blocks drawn whole (GPU A/B control: the same geometry without the discard).
- Details: INTERFACES.md "Object LOD hidden per cell". Shader counts: docs/visual/SHADER_STATS.md.

### Test

- Host ctest 71/71 pass. New `test_gfx_lodcut`:
  - the shader's mask maths (one-hot row select + exp2 bit extract) vs a C mirror, for all 65,536 masks × 16 cells,
    at cell centres and edges, with exact exp2 and ±3 ulp exp2;
  - positions outside the block take the edge cell;
  - vertex rows accurate to 1.9e-6 cell;
  - `OskDrawItem` stays 32 B.
- check_no_gl OK. Vita build: no new warnings.

### Measurement

HOST (osk-sim, vita2 data, 4 slice routes, mode 0 = old rule vs mode 1 = new; mean per frame):

| route | lod_hole_cells 0 → 1 | lod_hidden 0 → 1 | lod_partial | cut draws | cut tris | triangles 0 → 1 | draws 0 → 1 |
|---|---|---|---|---|---|---|---|
| riverwood_approach | 42.1 → **0** | 9.0 → 5.4 | 3.6 | 5.2 (max 8) | 22.7k | 483.8k → 499.4k (+3.2%) | 813.7 → 814.8 |
| riverwood_walk | 39.1 → **0** | 10.0 → 7.0 | 3.0 | 1.0 (max 4) | 5.4k | 446.8k → 451.9k (+1.1%) | 704.5 → 704.3 |
| riverwood_whiterun_flythrough | 43.5 → **0** | 12.0 → 7.9 | 4.2 | 5.9 (max 11) | 24.2k | 422.7k → 442.2k (+4.6%) | 824.9 → 828.5 |
| whiterun_plains_vista | 39.0 → **0** | 13.0 → 9.0 | 4.0 | 5.8 | 19.8k | 417.9k → 437.7k (+4.7%) | 601.5 → 602.4 |

- `lod_hole_cells` counts the cells of hidden blocks with no detail drawn, so ~40 cells were holes on every frame of
  every route. Mode 1: 0 on every frame.
- The extra triangles are the LOD of those holes, i.e. geometry that should have been visible.
- Mode 2 has the same triangles as mode 1 (±0.1%) and 0 cut draws.
- The slice data (no meshes_lodblk) gives the same partial-block / cut counts (vista 4.0 / 5.8, approach 3.6 / 5.2)
  and 0 holes.
- CPU: world_ms / cpu_ms means unchanged (0.2 / 0.4–0.6 ms HOST); `lod_cover_update` is a loop over ≤ 72 cell slots.
- lod_cells_streaming: 0 mean, max 4–5 on the streaming routes. Those cells keep their LOD until their meshes are
  drawable.

EMULATOR: Vita3K with the dirty VPK built from fa3618f's tree; correctness only.

- Route counters (`bench_slice.sh vita3k whiterun_plains_vista riverwood_approach --emu-file gfx_par_prep.txt=2`,
  1,262 frames):
  - the same as HOST: vista lod_partial 4.0, cut draws 5.8; approach 3.57 / 5.21 (max 8); lod_hole_cells 0;
  - `lod_cut_gfx` (cut draws the renderer submitted, with the cut twin) equals the world's `lod_cut_draws` on every
    frame;
  - parallel prep check mode: `par_mismatch` 0 on every frame (bit-identical with cut draws present).
- Capture images (`vita3k_run.sh`, capture.txt + data_root.txt = opensk_vita2, `lod_cell_hide.txt` 0 vs 1, window
  shot at 105 s, after "capture: settled"). Not in the repository; in `~/OpenSK-Vita-shots/lodhole/`:
  - `village_high_mode{0,1}.png` + `_m0_m1_diff.png`: 12000 -50500 2500, yaw 55, pitch -8, toward Riverwood.
    - Mode 0: the cliff on the left and the mountain rock faces above the village are missing (the bare terrain
      shows through), and the house by the bridge is missing.
    - Mode 1: all drawn, no seams at the cut cell edges. 7.5% of the pixels differ.
  - `vista_mode{0,1}.png`, `vista_zoom_m0_m1.png`: the whiterun_plains_vista pose (24500 -30500 1600, yaw -40).
    Mode 0 is missing the watchtower and a farmhouse in the middle distance; mode 1 draws them.
  - `river_mode{0,1}.png` (21000 -44000 2500, yaw 40, down the river valley): small changes only (distant rocks and
    trees near the horizon).
  - `village_mode{0,1}.png`: 15000 -48500 900 is inside the trees (no usable view).
- Vita3K printed its usual `write protected region` access messages in every run, mode 0 and mode 1 alike; no app
  crash, and the app log reached the capture / route end.

PREDICTED GPU cost (mode 1 vs mode 0), per frame at m1:
- Vertex (T-E6 model):
  - ~20–24k tris more, about 18–22k transforms (ACMR 0.9) at 11.6–12.6 ns plus ~14 ns per triangle residual:
    about +0.5–0.6 ms.
  - This is the price of drawing the hole cells at all; mode 2 pays the same.
- Fragment:
  - The cut twins cost +14–17 USSE instr per pixel (lodmsn_cut_f 30 vs 13), on the pixels of ~5 distant L4
    blocks only.
  - Those blocks also lose early-depth rejection as discard draws. They are drawn after opaque and terrain, so most
    of their hidden pixels are rejected first.
  - Not modelled. The HARDWARE A/B mode 1 vs mode 2 measures exactly this part.
- Mode 0 (holes) stays available as `lod_cell_hide.txt=0` if HARDWARE shows a frame-time regression that matters
  more than the holes.

### Decision

- Merge with mode 1 as the default: zero hole cells on every HOST route, the old rule and the no-cut variant
  remain as A/B switches.
- HARDWARE to confirm: GPU frame time mode 1 vs 0 vs 2, and `par_mismatch` 0 with cut draws present.

### HARDWARE commands (for the lead)

```
# 1. new default (mode 1) on all slice routes + matrix
scripts/vita_auto.sh --tag lodhole
# 2. A/B on the same build: the old rule (holes) and per cell without the cut (discard cost)
scripts/vita_auto.sh --no-build --no-matrix --file lod_cell_hide.txt=0 --tag lodhole_m0
scripts/vita_auto.sh --no-build --no-matrix --file lod_cell_hide.txt=2 --tag lodhole_m2
# 3. parallel prep stays bit-identical with cut draws (par_mismatch must be 0; timings not usable)
scripts/vita_auto.sh --no-build --no-matrix --file gfx_par_prep.txt=2 --tag lodhole_parcheck
```

What to read:
- routes: `lod_hole_cells` (0 in modes 1 / 2), `lod_partial`, `lod_cut_draws` and `lod_cut_gfx` (equal);
- `gpu_us` (sampled frames), `gfx_wait_ms` and missed frames, mode 1 vs 0 vs 2 (1 − 2 = discard cost, 2 − 0 = cost of
  drawing the hole cells). GPU sampling is left on (the default) in these runs, because the GPU time is what is measured;
- matrix shots near Riverwood / the vista: no holes beyond the detail ring.

## 2026-12-09 — HARDWARE: T-CPU60 A/B, m2/m3 governor tries, m3 GPU attribution matrix (bfa0073, 123f60d)

All runs are on the Vita at native 960x544 and listed below with the command, so they can be repeated. Except for `cpu60_check`, every run has GPU sampling off (`--file gfx_gpu_timing=99999`).

**T-CPU60 on vs off (m1, 123f60d).** On is `cpu60`: `scripts/vita_auto.sh --ip <vita> --file gfx_gpu_timing=99999 --no-matrix --tag cpu60`. Off is `cpu60_off`: the same command with `--file jobs.txt=0 --file gfx_par_prep.txt=0 --file gfx_bind_filter.txt=0 --file gfx_blk_fresh.txt=0`. The game thread is 0.4–1.9 ms lower on every route. The frame rate is unchanged because m1 locks to 30 fps.

| route | CPU avg off → on (ms) | CPU p95 off → on (ms) | hitches |
|---|---|---|---|
| riverwood_approach | 17.34 → 15.06 | 23.67 → 21.05 | 0 / 0 |
| riverwood_bridge_idle | 14.72 → 12.90 | 15.54 → 13.73 | 0 / 0 |
| riverwood_interior | 5.12 → 4.75 | 6.52 → 6.04 | 0 / 0 |
| riverwood_walk | 14.49 → 12.82 | 20.18 → 17.90 | 0 / 0 |
| riverwood_whiterun_flythrough | 16.63 → 14.72 | 22.17 → 19.90 | 0 / 0 |
| whiterun_city | 15.10 → 13.35 | 21.14 → 18.52 | 0 / 0 |
| whiterun_plains_vista | 9.56 → 8.72 | 10.84 → 9.91 | 0 / 0 |

**Parallel-prep checker (`cpu60_check`).** This run used `--file gfx_par_prep.txt=2` with GPU sampling on. `par_mismatch` was 0 on all 7 routes (4,777 frames). Its frame times are not pacing data: the checked mode runs prep twice, and sampling was on.

**m3 with CPU60 (`cpu60_m3`, `--file quality.txt=m3`).** CPU averages are 4.4–9.8 ms, so the CPU fits 16.7 ms everywhere.

| route | fps | 1% low fps | hitches |
|---|---|---|---|
| bridge_idle | 59.94 | — | 0 |
| interior | 59.94 | — | 0 |
| walk | 59.94 | — | 0 |
| plains_vista | 59.94 | — | 0 |
| approach | 58.57 | 29.95 | 31 |
| flythrough | 58.64 | 29.95 | 36 |
| city | 53.65 | 29.88 | 169 |

The three failing routes are GPU-bound; see the matrix below.

**Governor tries, kept off (bfa0073).**
- `m2_gov28` (`--file quality.txt=m2 --file gov_budget.txt=28`): 4–19 real hitches on approach, flythrough and city.
- `m3_gov19` (`--file quality.txt=m3 --file gov_budget.txt=19`): city 52.86 fps with 193 hitches, worse than the unchanged m3 profile's 53.65 / 169 above.
- The m2 and m3 profiles stay unchanged.
- The m2 bridge_idle count of 599 is the old hitch-metric artifact that cb77f0b fixed.

**m3 GPU attribution matrix (`m3_matrix`, 123f60d).** Command: `--file quality.txt=m3 --no-routes` with the matrix on. Each pose shows the GPU time (ms) and, for each variant, how much GPU time that variant saved compared with the baseline.

| pose | baseline GPU | flat_frag | half-res viewport | statics_off | lod_off | actors_off | tree LOD off | terrain 1 layer | grass off |
|---|---|---|---|---|---|---|---|---|---|
| approach_peak (521 draws, 320k tris) | 21.63 | 8.58 | 5.07 | 7.92 | 3.39 | 2.45 | 0.21 | 1.19 | ~0 |
| bridge (428 draws, 274k tris) | 19.83 | 7.97 | 5.32 | 7.12 | 3.04 | 1.93 | — | — | — |
| city (665 draws, 332k tris) | 22.10 | 7.65 | 5.14 | 7.71 | 2.60 | 2.84 | 0.26 | 0.02 | -0.02 |
| flythrough_mid (243 draws, 199k tris) | 12.12 | 4.94 | 1.62 | 1.02 | 1.73 | 0.62 | 0.92 | 0.70 | 0.11 |

**Decision.**
- To reach 60 fps, the m3 GPU has to lose 3–5.5 ms in the town and city poses.
- Full-detail statics are the biggest single cost. Turning them off drops 118–158k triangles and over 100 fragment programs, and saves 7.1–7.9 ms.
- Of that saving, about 2.6 ms is vertex and HSR work and about 5 ms is fragment work. That is why statics cost more per triangle than object LOD: removing the LOD drops 142k triangles but saves only 3.4 ms.
- Grass, tree LOD and extra terrain layers are not worth pursuing.
- Next: a static-mesh distance LOD or simplification, plus cheaper static fragment programs at m3. Lower resolution is excluded.

## 2026-12-09 — HARDWARE: T-LODHOLE A/B (1474864 = c40d3d5 + vita_auto probe retry; GPU sampling off)

**Runs.** Each run is `scripts/vita_auto.sh --ip <vita> --file gfx_gpu_timing=99999 --no-matrix` plus the flag below.

| tag | flag | what it is |
|---|---|---|
| `lodhole` | — | mode 1, the default |
| `lodhole_m0` | `--file lod_cell_hide.txt=0` | old block-level hide |
| `lodhole_m2` | `--file lod_cell_hide.txt=2` | per-cell hide, no cut |
| `lodhole_m3` | `--file quality.txt=m3` | |
| `lodhole_parcheck` | `--file gfx_par_prep.txt=2` | sampling on |

**Holes and cuts.**
- `lod_hole_cells` (max per frame) is 27–79 with mode 0 and **0** with modes 1 and 2, on all 7 routes.
- `lod_cut_gfx == lod_cut_draws` on every route (mode 1: 440–5,406 cut draws per route).
- The parallel-prep checker found `par_mismatch` 0.

**Frame rate.** m1 mode 1 holds 29.97 fps with 0 hitches on 6 routes.
- **whiterun_city regressed:** 10 hitches with mode 1 and 8 with mode 2, against 0 with mode 0.
  - The hitch frames are at the same camera poses as mode 0, with the same draws and only +3 cut draws and +17–20k triangles (≈600k), yet they take **66–83 ms** (gfx_wait 50–66 ms). Mode 0 frames at the same poses take 33.4 ms.
  - Both hitch spots are poses where the partly covered L4 object-LOD blocks behind Whiterun, hidden as holes under mode 0, now draw across the screen.
  - The jump is far larger than the cost model (pred 42 ms), so the **hypothesis** is a parameter-buffer overflow (partial render; earlier E5 matrix: the 16 MB buffer overflowed at ~900k tris on the bridge).
  - Test queued: city with `gfx_param_buffer_mb` 24 and 32.
- **m3 with LODHOLE:** approach 56.64 fps / 77 hitches and flythrough 57.63 / 65, against 58.57 / 31 and 58.64 / 36 before. city 50.04 / 285, against 53.65 / 169. bridge_idle, interior, walk and plains_vista hold 59.94.

**Decision.** The holes are fixed on hardware. Mode 1 stays the default, pending the parameter-buffer test. The city spike must be removed before M1 counts as met again.

## 2026-12-09 — T-FLICKER: objects flashing on and off while flying (HOST; HARDWARE queued)

- **Symptom (user):** "when it flies over it, it flickers and flashes", seen on the flythrough.
- **Measured.** The same pattern shows in HARDWARE route CSVs from every build (bfa0073, 123f60d) and on HOST.
  - On riverwood_whiterun_flythrough, `visible_objects` alternated between ~950 and ~560 on consecutive frames, and `refs_fading` between 209 and 0.
  - That is 30 one-frame toggles of ≥20 objects. Every other route had 0–4.
- **Cause 1: drawing tied to speed.** `cell_detail_drawn` drew a ready cell's refs, and hid its object LOD, only while the cell was inside this frame's wanted squares.
  - One of those squares is the prediction square, placed at camera + velocity × 1.5 s.
  - The route's speed alternated each frame, so cells ahead flipped between full detail and object LOD every frame, restarting their fade-in.
  - In play, the same thing happens on every start, stop or sprint: cells ahead pop to LOD and back.
- **Cause 2: the route camera bounced.** Free-cam steering could only press up, down or fast as whole steps, so the camera bounced ~30 units vertically and alternated speed every frame.
- **Fix (a085fbd):**
  - A cell becomes drawn when it enters the wanted squares, and stays drawn until it leaves the keep region (`detail_radius + hysteresis` ∪ prediction), i.e. until it would be unloaded anyway.
  - The prediction uses a smoothed velocity (EMA 0.15 per update, clamped to 8192 u/s, reset on world open).
  - Recorded free-cam route frames place the camera exactly on the path. The approach still uses the sticks; `route_steer_legacy.txt` / `OSK_ROUTE_STEER_LEGACY=1` restores the old steering.
- **HOST results.** One-frame toggles on flythrough went from 30 to **0**; all 7 routes are at 0.

| route | draws avg (before → after) | draws max (before → after) |
|---|---|---|
| plains_vista | 604 → 637 | 704 → 824 |
| all other routes | within ±10 | within ±10 |

  The plains_vista rise comes from cells passed behind staying drawn. `lod_hole_cells` stays 0 and there are no new stream stalls. Host tests: 71/71.
- **New tool:** `route_shots.txt` takes screenshots on chosen route frames (files `shot_<50000+frame>.bmp`) for frame-by-frame checks on the Vita.

## 2026-12-09 — HARDWARE: T-FLICKER check, parameter-buffer test, m3 matrix with discard/texture/LOD knobs (a085fbd)

All runs below use `--file gfx_gpu_timing=99999`.

**T-FLICKER (`flicker`, all 7 routes, m1).**
- One-frame toggles of `visible_objects`, `refs_fading` and `draw_calls` are **0 on every route**. Before, flythrough had 30.
- Screenshot burst `fly_shots`: `OSK_ROUTES_DIR=<flythrough only>` with `--file "route_shots.txt=200 … 223"`, i.e. 24 consecutive frames over the old toggle zone. The images (outside the repo) show steady motion. The mean frame-to-frame difference is 22.6–25.2 with no spikes, and no objects appear or vanish.
- **Cost of the fix:** flythrough gets 14 hitches (30 frames at 50 ms, frames 94–153), against 0 on 1474864. Draws and triangles are within 1%, but more cells stay drawn behind the camera, so more L4 object-LOD blocks are partly covered: `lod_cells_covered` 30 → 40, `lod_partial` 3 → 7.
  - Those blocks are drawn with the discard cut program, which adds about 2 ms of GPU time on a route that sits at the 33 ms edge.
  - The same 30 late frames appear with the old stick steering (`fly_legacy`: `route_steer_legacy.txt=1`) and with the new placement (`fly_new`), so the camera driver is not the cause.
  - Fix in progress: T-LODRANGE, per-cell index ranges instead of the cut.
- whiterun_city: 7 hitches (the 600k-triangle spike, see below).

**Parameter buffer (`city_pb24`, `city_pb32`).** Command: `OSK_ROUTES_DIR=<whiterun_city only>` with `--file gfx_param_buffer_mb=24` (or 32).

| parameter buffer | whiterun_city hitches | 1% low |
|---|---|---|
| 16 MB | 7–10 | 13 fps |
| 24 MB | **0** | 29.80 fps |
| 32 MB | **0** | 29.80 fps |

- **Confirmed:** the 66–83 ms city frames are parameter-buffer overflows (partial renders).
- **Cost:** the buffer comes out of CDRAM. With 24 MB, osk_cdram2 shrinks from 12,288 to 4,096 KB. That is risky with the whole-game data (city GPU memory 91 of 94 MB), so the default stays 16 MB for now.
- The structural fix is to submit fewer triangles behind the city (T-LODRANGE draws only the uncovered cells).
- **Caveat:** the pb24 and pb32 runs were single-route cold starts.

**m3 GPU matrix 2 (`m3_matrix2`).** Command: `--file quality.txt=m3 --no-routes`, 18 variants, poses approach_peak / bridge / city. The token-limit fix 586c924 means every variant is now measured.

| pose | baseline GPU (ms) | discard_off | flat_frag | unlit + no point lights | statics_off | no_point_lights | meshlod_16 | meshlod_8 | tex_tiny | nm_lod_250 | mesh_lod_off |
|---|---|---|---|---|---|---|---|---|---|---|---|
| approach_peak | 22.53 | −8.19 | −8.48 | −6.25 | −5.00 | −1.06 | −1.22 | −0.72 | −1.01 | −0.39 | +3.35 |
| bridge | 22.72 | −7.79 | −7.94 | −6.02 | −5.58 | −1.75 | −1.17 | −0.43 | −0.76 | −0.24 | +3.95 |
| city | 24.97 | −6.81 | −7.80 | −6.33 | −2.84 | −1.74 | −0.75 | −0.31 | −0.36 | −1.04 | +2.06 |

- discard_off removes only ~170 draws and ~60k triangles.
- Terrain, water, sky, blended, occlusion and tex_lod_bias each cost ≤ 1.6 ms.
- **Decision:**
  - At 60 fps, alpha-tested (punch-through) geometry is the dominant GPU cost, about a third of the frame. Texture bandwidth is not.
  - Next is T-ATRIM: trim alpha-tested triangles to their opaque texels offline in oskc, to cut punch-through fragment area.
  - meshlod_16 (≈−1 ms) and no_point_lights (−1 to −1.75 ms) are small extra m3 knobs, to be decided after T-ATRIM.

## 2026-12-09 — T-LODRANGE: object LOD cell index ranges and delayed handoff (HOST + EMULATOR; no hardware run)

### Hypothesis

Submitting only uncovered cells of a partly replaced L4 object block avoids both the fragment cell-discard cost
and the covered cells' triangle/parameter-buffer cost. The existing cut submitted every triangle. Keeping the LOD
for 1.2 simulation seconds after full detail becomes drawable/drawn gives detail time to appear before its segment
is removed. The clean-room behaviour note supplied by the lead describes this timing; no original-game code was used.

### Implementation

- Mesh contract v1.9: optional `OSK_MESH_F_LODCELLS`, 17 absolute index offsets per submesh per level (base included),
  attached through `OskMeshLodTable.reserved[0]`. Base-only meshes work too. No existing on-disk section changed.
  Old paks use the existing cut; old readers draw whole lists. Contract and runtime API details: INTERFACES.md.
- Partition each **finished simplified level**, then cache-optimize each centroid cell. Chosen over per-cell
  simplification because it retains the exact existing topology, v1.5 error values and material seams, and introduces
  no simplification-border policy. Partition final quantized positions so exact boundary centroids match the actual
  stored geometry. Triangles crossing a boundary follow their centroid, without clipping or duplication.
- One compact world draw command per submesh carries a covered mask. After choosing mesh LOD, Vita/mock submit
  coalesce its uncovered cells into nonempty index runs and use the normal program and pass. Maximum 8 runs (16
  cells), merging over empty cells too; no world draw-list expansion. Excluded from instancing; shared cached
  draw blocks remain usable. The CPU mesh arena holds the small cell table; the existing GPU indices are reused.
- `lod_cell_hide.txt` / HOST `OSK_LOD_CELL_HIDE`: 0 pre-LODHOLE, 1 ranges with cut fallback, 2 partial blocks whole,
  **3 forced legacy cut on the same new pak**. Default 1. Existing cut shaders stay solely for fallback/A/B.
- Object handoff default 1.2 simulation seconds. `lod_object_delay.txt` / `OSK_LOD_OBJECT_DELAY=0` restores immediate
  handoff. A cell's timer resets when detail stops being drawn/ready; tree and terrain gates are unchanged.
- New actual-submit counters `lod_range_draws`, `lod_range_tris_skipped`; governor triangle accounting, HOST item
  triangle queries and vcache replay use the selected level's uncovered ranges. All draw producers initialize the
  new u16 mask; OskDrawItem grows from 32 to 40 bytes on Vita. No shader ABI change.
- `scripts/build_lodranges.sh NEW_DIR` refuses an existing destination and rebuilds only `meshes_lodblk.osk` (the
  mixed overlay also retains BTR entries and their mesh LOD levels). All other paks are symlinks to input paks.
  `scripts/check_lodranges.py` verifies stored centroid ownership and exact oriented-triangle permutations.

### Test

- HOST full ctest: **72/72 pass**. New exhaustive range test: 65,536 masks × 3 empty/nonempty-cell patterns;
  every covered index absent, every uncovered index present exactly once, monotone nonempty merged runs, ≤8 runs.
- Converter synthetic test covers negative origins, quantized centroids, base-only and simplified levels,
  malformed/overrun tables, old-format absence and exact per-level triangle permutations against legacy conversion.
- World streaming integration verifies pause (dt=0) does not expire the delay, no legacy fallback cut before
  1.2 simulation seconds, cut afterwards, and immediate A/B without elapsed simulation time.
- HOST: `scripts/bench_slice.sh host --no-build --data ~/OpenSK-Vita-data-lodrange/` on **all seven bench/routes**,
  four paced runs: `OSK_LOD_CELL_HIDE={3,1}` × `OSK_LOD_OBJECT_DELAY={1.2,0}`. Raw results:
  `build/bench/lodrange/{cut_delay,ranges_delay,cut_immediate,ranges_immediate}/`. Committed aggregate counters:
  `bench/host/lodrange_20261209.csv`. Four processes ran concurrently; fixed-dt counters are useful, HOST wall
  timings are deliberately not compared. Existing governor enabled (this base's m1: 38 ms / 8 px / LOD ×2).
- Additional mode 0/2 HOST vista smoke runs (fast, counts only): legacy whole-block hiding and partial-whole
  behaviour remain selectable. Both emit no range/cut draws; mode 0 retains its expected holes.
- Real rebuilt-data audit, against `--no-lod-cell-ranges` conversion with identical options:
  - slice: 143 L4 object meshes, 807 submesh-level tables, **1,911,925 encoded triangles checked**;
  - whole game: 588 meshes, 3,000 tables, **6,109,558 encoded triangles checked**;
  - every triangle assigned to its encoded centroid's clamped cell, every level an exact oriented-triangle
    permutation of legacy. Base vertex bytes unchanged. No removed, added or duplicate triangles in stored geometry;
    exhaustive run tests establish the covered cells are absent at submit.
- Vita build and `scripts/check_no_gl.sh`: pass. No use of the real Vita and no edits to vita_auto.sh.
- EMULATOR: paired `scripts/vita3k_run.sh --window-shot 105` captures at
  `12000 -50500 2500 55 -8 12 81A`, forced ranges / forced cut. Used a **private Vita3K filesystem** under
  `build/vita3k_lodrange/` because another agent owns the shared data_root.txt; no shared ux0 files were replaced.
  Both reached "capture: settled", rendered through frame 2700, and reported **0 parallel-prep mismatches** through
  2400 frames (gfx_par_prep.txt=2). The cliff faces and house near the partial-block boundary remain intact;
  no broad gaps, duplicated surfaces or block-sized seams appeared. Individual edge-straddling triangle ownership
  is the intentional difference from fragment clipping. Screenshots stay outside git:
  `build/bench/lodrange/emulator_{ranges,cut}/window_105s.png`.
  Both runners return 1 for the same pre-existing Vita3K write-protected-region notices at startup; app logs continue
  normally to the end. Do not interpret those notices as a clean emulator exit or any hardware performance result.

- Additional EMULATOR route `whiterun_plains_vista` (final runtime, 601 frames, private filesystem): route completed,
  actual range draws **12.10/frame**, skipped triangles **10,358/frame**, cell-cut draws 0, hole cells 0, draw-list
  overflow 0 and parallel-prep mismatches 0. Raw route counters in `build/bench/lodrange/emulator_route/`.

### Measurement

HOST, mean per recorded frame, same new overlay in all A/B runs. Each pair is **cut (mode 3) → ranges (mode 1)**.
The skipped column is covered triangles omitted at the selected mesh LOD, delayed / immediate.

| route | triangles, 1.2 s delay | draws, 1.2 s delay | triangles, immediate | draws, immediate | triangles skipped, delayed / immediate |
|---|---:|---:|---:|---:|---:|
| riverwood_approach | 510,620 → 503,641 | 838.2 → 844.6 | 509,634 → 503,293 | 838.3 → 844.3 | 8,232 / 8,521 |
| riverwood_bridge_idle | 511,071 → 502,725 | 811.0 → 814.0 | 511,071 → 502,622 | 811.0 → 814.0 | 8,346 / 8,449 |
| riverwood_interior | 60,120 → 60,117 | 263.8 → 263.8 | 60,122 → 60,146 | 263.8 → 263.8 | 0 / 0 |
| riverwood_walk | 452,277 → 449,493 | 705.7 → 707.5 | 451,577 → 450,274 | 704.4 → 707.1 | 1,797 / 1,425 |
| riverwood_whiterun_flythrough | 443,567 → 436,182 | 832.0 → 838.6 | 442,914 → 434,059 | 831.8 → 839.5 | 8,866 / 9,943 |
| whiterun_city | 473,542 → 458,442 | 778.3 → 779.6 | 473,373 → 459,037 | 777.8 → 779.9 | 16,931 / 17,134 |
| whiterun_plains_vista | 446,584 → 436,226 | 637.7 → 642.5 | 446,584 → 436,226 | 637.7 → 642.5 | 10,358 / 10,358 |

- `lod_hole_cells` **0 on every frame of every route in all four runs**; draw-list overflow 0. Range runs submit
  **0 cell-cut draws**. New range draws per frame (delayed): approach 9.7, bridge 9.0, interior 0, walk 2.5,
  flythrough 10.6, city 3.2, vista 12.1 (scene totals across multiple blocks/submeshes).
- Whole-frame triangle differences do not equal the skipped counter exactly: the governor spends some released
  budget on other detail, and asynchronous appearance/LOD switching has a small cold-run variance (including the
  unchanged interior). The stable vista difference is exactly the omitted 10,358 triangles/frame.
- Delayed handoff deliberately overlaps detail and object LOD for its 1.2 s transition; it does not introduce a
  permanently doubled segment. Counts for immediate handoff are shown separately above.
- Peak triangles, cut → ranges: approach **602,320 → 586,610**, flythrough **564,778 → 562,553**, city
  **647,610 → 630,404**. These are HOST submitted-triangle counts, not a measurement of GXM parameter-buffer
  pressure. The remaining city peak still needs the lead's hardware validation; no claim that every partial render
  is eliminated.
- Converter cost (HOST, 4 threads, 3 runs each, median wall seconds; measured while paced HOST routes ran):

| overlay | entries | old bytes → range bytes | added | old seconds → range seconds |
|---|---:|---:|---:|---:|
| slice | 668 | 92,745,182 → 92,800,670 | 55,488 (0.060%) | 0.535 → 0.574 (+0.039) |
| whole game | 3,778 | 261,288,793 → 261,496,793 | 208,000 (0.080%) | 1.568 → 1.625 (+0.057) |

Pure range records: 54,876 / 204,000 bytes; remaining increase is alignment/base-only descriptor padding.
The final overlays match the measured range outputs byte for byte (SHA-256):
- slice `1d4eefcfa80ff91c3ec2504298d1e733b2a7f0ab6060114dbd01ce4ec7ecd037`;
- full `5daa265057a99b9e1b23529d91e0d93fc476351b1d2ff4ffdb8ad0c61f66d2ad`.
New output directories (existing data never overwritten; Skyrim install read-only):
`~/OpenSK-Vita-data-lodrange/`, `~/OpenSK-Vita-data-full-lodrange/`. Nested `converter_cost_{legacy,ranges}`
folders hold only this task's A/B converter outputs. Never commit these paks, source game data or captures.

### Decision

Keep mode 1 ranges and 1.2 s handoff as the defaults. HOST establishes fewer submitted exterior triangles and zero
holes; EMULATOR establishes visual/counter correctness only. Old-pak fallback, mode 3 and delay 0 remain available.
**PREDICTED:** covered geometry consumes no vertex/parameter work and the explicit cell-discard path is gone for new
L4 blocks. GPU milliseconds and parameter-buffer overflow frequency require the lead's same-build HARDWARE A/B.

### HARDWARE commands (for the lead; not executed by this task)

After merging, build clean, then copy just the two rebuilt overlays over USB. This assumes the slice and full base
paks are already staged in `ux0:data/opensk/` and `ux0:data/opensk_full/`, respectively. Replace the mount path.

```sh
cmake --preset vita
cmake --build --preset vita
VITA_VOL=/Volumes/VITA
cp "$HOME/OpenSK-Vita-data-lodrange/meshes_lodblk.osk" "$VITA_VOL/data/opensk/meshes_lodblk.osk.part"
mv "$VITA_VOL/data/opensk/meshes_lodblk.osk.part" "$VITA_VOL/data/opensk/meshes_lodblk.osk"
cp "$HOME/OpenSK-Vita-data-full-lodrange/meshes_lodblk.osk" "$VITA_VOL/data/opensk_full/meshes_lodblk.osk.part"
mv "$VITA_VOL/data/opensk_full/meshes_lodblk.osk.part" "$VITA_VOL/data/opensk_full/meshes_lodblk.osk"
sync
```

Disconnect USB and close VitaShell. On the **same new pak** run cut/ranges and delayed/immediate variants. Default
bench/routes includes all seven routes; `data_root.txt` selects the slice/full pak set. GPU sampling is disabled for
frame pacing; optionally repeat with `gfx_gpu_timing=30` to attribute GPU cost. The script builds/deploys the clean
merged eboot and restores its temporary files. It has not been modified by this task.

```sh
for dataset in opensk opensk_full; do
  scripts/vita_auto.sh --no-matrix --file "data_root.txt=ux0:data/$dataset/" \
    --file lod_cell_hide.txt=3 --file lod_object_delay.txt=1.2 \
    --file gfx_gpu_timing=99999 --tag "lodrange_${dataset}_cut_delay"
  scripts/vita_auto.sh --no-build --no-matrix --file "data_root.txt=ux0:data/$dataset/" \
    --file lod_cell_hide.txt=1 --file lod_object_delay.txt=1.2 \
    --file gfx_gpu_timing=99999 --tag "lodrange_${dataset}_ranges_delay"
  scripts/vita_auto.sh --no-build --no-matrix --file "data_root.txt=ux0:data/$dataset/" \
    --file lod_cell_hide.txt=3 --file lod_object_delay.txt=0 \
    --file gfx_gpu_timing=99999 --tag "lodrange_${dataset}_cut_immediate"
  scripts/vita_auto.sh --no-build --no-matrix --file "data_root.txt=ux0:data/$dataset/" \
    --file lod_cell_hide.txt=1 --file lod_object_delay.txt=0 \
    --file gfx_gpu_timing=99999 --tag "lodrange_${dataset}_ranges_immediate"
done
# Optional whole-map routes, using the already uploaded whole-game overlay:
OSK_ROUTES_DIR=bench/routes_full scripts/vita_auto.sh --no-build --no-matrix \
  --file data_root.txt=ux0:data/opensk_full/ --file lod_cell_hide.txt=1 \
  --file lod_object_delay.txt=1.2 --file gfx_gpu_timing=99999 --tag lodrange_full_world
```

Compare frame pacing/partial renders (especially whiterun_city), `lod_range_draws`, `lod_range_tris_skipped`, zero
`lod_hole_cells` and `par_mismatch`, and visually inspect the detail boundary during the 1.2 s transition.

## 2026-12-09 — T-FADERANGE: Skyrim's per-object fade range as a distance cull (HOST)
- **Hypothesis.** The clean-room behaviour report says Skyrim draws an exterior object of bound radius r only out to
  M × max(1000, min(2048 (N − 1) − r, 10 r)), where N = 5 (uGridsToLoad) and M = 5 (fLODFadeOutMultObjects). Everything with
  r ≤ 100 is gone beyond 5000 units. We only culled below a 1 px projected radius, so we drew many refs the original does
  not draw. The frame-cost governor then had to cull them dynamically, which pops. Applying the original rule should cut
  draws and governor culls without moving away from the original look.
- **Implementation.** world.c: per visible exterior ref, skip it if dist > fade_range × 5 × max(1000, min(2048 × 2 ×
  detail_radius − r, 10 r)). Interiors are unchanged. Switch: `world_fade_range.txt` / `OSK_WORLD_FADE_RANGE`
  (0 = off, default 1 = cut at Skyrim's far end; Skyrim fades out from score < 0.3, i.e. 0.88 × far). New counter
  refs_culled_range. test_world_stream's brute-force reference applies the same rule (73/73).
- **Measurement (HOST, default quality, `bench_slice.sh host`; per-route means; gov_pred_ms is the governor's PREDICTED GPU ms).**

| route | fade_range | draws (p95) | tris mean | gov_pred mean / p95 | governor-culled draws |
|---|---|---|---|---|---|
| riverwood_approach | off | 833 (1038) | 560k | 42.10 / 51.91 | 342 |
| riverwood_approach | 1.0 | 795 (997) | 554k | 36.89 / 42.85 | 24 |
| riverwood_approach | 0.88 | 786 (975) | 552k | 36.33 / 41.65 | 15 |
| riverwood_walk | off | 698 (850) | 484k | 34.49 / 41.21 | 101 |
| riverwood_walk | 1.0 | 655 (793) | 468k | 31.72 / 37.22 | 8 |
| whiterun_city | off | 772 (1053) | 500k | 34.22 / 42.84 | 58 |
| whiterun_city | 1.0 | 749 (1019) | 494k | 32.89 / 39.12 | 14 |
| riverwood_whiterun_flythrough | off | 823 (1070) | 477k | 37.28 / 44.69 | 192 |
| riverwood_whiterun_flythrough | 1.0 | 744 (987) | 462k | 32.87 / 39.23 | 8 |

- **Decision.** Default on at 1.0, the conservative end: it never hides an object that Skyrim would still show partly
  faded. Governor culls drop 4–40×, so far less dynamic pop. Still open: HARDWARE A/B.
- **Follow-up (same day): range-entry fade + hysteresis.**
  - Per-SoA-entry state `range_in`: a ref leaves beyond the threshold and comes back only inside 0.97 × the threshold.
  - A ref that comes back into range scales in linearly over `range_fade_frames` (default 30; Skyrim ramps alpha over
    1.2 s). A ref judged for the first time (cell load, turning into view) is drawn at once.
  - HOST, all 7 routes: one-frame toggles of visible_objects / refs_fading / draw_calls are 0. Draws stay within 1%
    of the run without hysteresis.
## 2026-12-09 — T-INTROVIS: New Game intro (MQ101) visuals (HOST + EMULATOR + PREDICTED; no hardware)

Branch `t3/fix-intro-rendering` (57c1b97 … ff22a7d), not merged. Input: the lead's HARDWARE run
`bench/hardware/engine_20261209_1615_bfa0073_intro_full` (opensk_full + quest_ai). Screenshots stay outside the repo.

| # | Defect | Cause | Fix | Evidence | Status |
|---|---|---|---|---|---|
| 1 | Cart not drawn moving, camera on the ground, riders stand | moved non-actor refs drawn at their cell placement; cart height from the horse + offset | world.c moved-ref hook; spring-damped wagon follower (both axles on the horse's walked path, 4-wheel ground probes, critically damped height / pitch / roll / yaw); riders and player seated on the cart idles (IDLC table) | HOST 6000 intro frames, per-frame max before → after: z 65 → 5.8, yaw 0.78 → 0.0155 rad, xy 315 → 4.8, z accel 65.7 → 2.2 | fixed (HOST + EMULATOR) |
| 2 | Near-naked soldiers / prisoners | equip conflicts used ARMA slots (light cuirass ARMA lists calves → body dropped); New Game lost the item hooks so EquipItem / RemoveAllItems on the player did nothing | ARMO biped slots; natives EquipItem / UnequipItem / RemoveAllItems; hooks re-registered at New Game; new looks in overlay paks | HOST: MQ101 stage 0 strips the player (6 stacks) and equips the rags: body 5 iron → 4 rag meshes | fixed (HOST) |
| 3 | Pale blonde hair on everyone | `opensk_full` actor paks are pre-v1.6 (hair tint bytes 0,0,0 → no hair-tint program) | data only: the T-CHARS2 v1.6 paks (`~/OpenSK-Vita-data-chars2`, same as the vita2 set) | EMULATOR run (opensk_introvis = chars2 actor paks, window shots 100–230 s) framed only the cart rail: hair not verified | data fix (stage USB), unverified |
| 4 | Burning planks / rubble flat orange | glow-map lighting materials (SLSF2 Glow_Map) never sampled the glow map | litnm_glow_f / litnm_spec_glow_f / lit_glow_f: emissive = EMIT × glow (unit 2); A/B `ux0:data/opensk/gfx_glowmap_off` | HOST osk-view A/B (charred wood + embers vs flat orange); EMULATOR knob logged on / off | fixed (particles = T-PARTICLES) |
| 5 | Alduin brown blob, no animation | no dragon anim set; flying quest actor snapped along a navmesh walk | dragon anim set (hover / glide / flap / turns); flying quest actors chase their 3D quest position | HOST max move 274 units / 15 frames, path cart road → tower → away | fixed (HOST) |
| 6 | Helgen ground camouflage | terrain residency stall: the 4-aligned keep ring (≤ 256 cells ≈ 6.8 MB) outgrew the 5 MB terrain budget, nothing was evictable and the top-K issue slots stayed taken by blocked terrain, so meshes and texture upgrades never issued. The HelgenMud ground meshes (alpha-tested mud over an opaque stone layer of identical geometry) then drew the stone layer at a tail mip / the white default texture: flat light patches cut by the mud | terrain refs held for the wanted 12×12 region only (world.c); released cells stay in the LRU | HOST pool model (OSK_GPU_POOLS="80 32 12"): cells 197/256 → 144/144, pending 94–103 → 0, budget-stall frames 5097 → 116, pending meshes / texture upgrades from f7200: 33 / 11 → 0 / 0. EMULATOR: 197/256, pending 69–110, inflight 0 → 144/144, pending 0. HW log (before): pending 173, inflight 0, cells 41/256. osk-view `OSK_VIEW_WHITE_TEX=ratwaybwall01` reproduces the HW look | fixed (HW confirmation pending) |
| 7 | Stockade barricade + 2 textures missing | BSDamageStage nodes all hidden; "\x08ERR" / "\x08NOR" placeholder slots became keys | draw damage stage 0; placeholders = empty slot; meshes_fix.osk overlay | HOST: "not found in any pak" 3 → 0 | fixed |
| 8 | Heads don't track speakers | Actor.SetHeadTracking unbound | — | — | not done (low priority) |

**#6, ruled out (HOST osk-view at the HW camera of frames 9900–11700, 15168 −81435):**
- terrain triangle diagonal: a checkerboard diagonal (`OSK_VIEW_TERR_DIAG`) changes 0.04–0.06 % of pixels;
- terrain blend model: the clean-room model (raw VTXT opacities, base = 1 − sum unclamped; converter opt-in
  `OSKC_TERRAIN_BLEND=sum`) moves the Helgen quad weights by ≤ 0.02 and 4·10⁻⁶ of the pixels;
- quadrant indexing, layer slots, VCLR (absent = white), VNML, Dirt02 fallback match the notes;
- the mud cutout itself (texture alpha × vertex alpha > 54/255 over RatwayBWall01) is rendered as authored;
  its DXT5 alpha survives conversion at 512².

**Cost (PREDICTED):**
- #6: no per-frame cost (less terrain held);
- #4: one extra fetch on glow-mapped static draws only, plus 3 prewarmed programs (~4 ms each at init on HW);
- terrain_f: the `saturate` is gone (free);
- RESDUMP is HOST-only.
- Resolution stays 960×544.

**Changed paks (`~/OpenSK-Vita-data-introvis`):**

| Pak | Size (bytes) | Transfer |
|---|---|---|
| quest_ai.osk | 4,582,346 | WiFi |
| actor_records.osk | 1,565,847 | WiFi |
| actors_npc_fix.osk | 11,224,679 | WiFi |
| actors_npc_fix_tex.osk | 16,061,822 | WiFi |
| meshes_fix.osk | 424,208 | WiFi |
| chars2 actors_npc.osk | 192,640,348 | USB |
| chars2 actors_npc_tex.osk | 181,128,170 | USB |

`world_tamriel.osk` is unchanged; the opt-in sum-blend build is in `~/OpenSK-Vita-data-terrsum` and is not part of the fix.

**HARDWARE (lead):** stage the paks above into `ux0:data/opensk_full/`, then:
`scripts/vita_auto.sh --no-matrix --no-routes --file data_root.txt=ux0:data/opensk_full/ --file intro.txt=620 --file shots.txt="5100 5700 6300 6900 7500 9900 10500 12300 13500 14100 14700" --tag introvis`.
Check:
- `res … terr … (cells N/N) pending 0` once Helgen loads;
- `T-INTROVIS glow maps on`.
## T-MENUS — original menu art (2026-12-09)

**Hypothesis.** The existing OSKU HUD rasterization path can reproduce authored menu typography and artwork
without adding a vector renderer or per-frame IO to the Vita.

**Implementation.** Title/start is baked from startmenu.swf at MainStartAnim (zero-based frame 14) and the settled
MenuHolder fade (frame 19). The Bethesda logo and fixed arrow are rasterized; all eleven scrolling-list text
slots retain their authored transforms. Slot 5 uses 24-stage-pixel text (18 screen px), adjacent slots 20-stage-pixel
text with progressively smaller transforms. StartMenu.InitExtensions pins MenuHolder to the safe bottom right and the logo to the safe bottom left, then
subtracts 80 stage px from the logo y. The list is right-aligned near the bottom right; the logo is near
(10,471). These are observations from the movie, not an invented reference screenshot. The original background
3D dragon/smoke is outside this SWF. Existing four title actions use the same selection state and controls.

**Test — HOST.** Full suite with the new test: 72/72 passed (90.22 s). New `test_menus` synthesizes original test vectors,
font outlines and nested menu instances, writes and validates an OSKU file, checks transformed anchors,
navigation and missing/corrupt-file fallback. It uses no Bethesda assets. A real title bake also succeeds.

**Measurement — HOST.** Initial title-only menus.osk: 418,048 bytes; art 1024x64 RGBA, glyph atlas 512x272 A8,
13 sprites, five font sizes, 935 glyphs, 500 kerning pairs. Runtime only emits text/image quads. Images upload once
at startup; no allocations, file reads, SWF execution or vector rasterization occur in the draw path.

**Measurement — EMULATOR.** Verified in `~/OpenSK-Vita-shots/menus/title-final/window_60s.png` and
`window_80s.png` (muted runner). The runner reports startup EXC_BAD_ACCESS / write-protected-region markers
inside Vita3K (~21 s), while the app continues rendering through 86 s; a missing-art baseline is being checked.
Runtime log confirms 418,048 bytes loaded and both images
uploaded once. A preceding 20 s run captured only emulator startup and is not menu evidence. The successful
capture shows the logo at (10,471), arrow at (915,396) and selected text anchor (761.2,397.2), in 960x544 game
coordinates. Do not infer hardware frame time from Vita3K.

**Decision.** Keep the shared OSKU approach and optional presentation API. HARDWARE appearance and frame-time
validation remain the lead's responsibility; no hardware claim is made here.

### T-MENUS system tab continuation — HOST + EMULATOR (2026-12-09)

The WIP system bake builds on current main after documentation-only conflict resolution. Real-data bake:
`~/OpenSK-Vita-data-menus2/menus.osk`, 2,642,560 bytes, 59 sprites, 12 fonts, 2,244 glyphs, 1,170 kerning pairs;
art 1024x544 RGBA8, glyphs 512x728 A8. No runtime vector work or per-frame IO added.

HOST: full suite 74/74 (48.79 s, parallel); after adding system presentation/navigation regression coverage,
menu/save/inventory/HUD subset 5/5. Vita build + check_no_gl pass. Synthetic tests cover unchanged manual-slot
selection, empty-load rejection, settings actions and missing/corrupt art fallback without Bethesda data.

EMULATOR: `~/OpenSK-Vita-shots/menus/system-tour/window_28s.png` pause;
`window_36s.png` save (existing slot metadata); `window_44s.png` load; `window_52s.png` settings. Visually inspected:
authored frame/divider, category scale and position, font families, original checkbox and stepper art, bottom date.
The script returned 1 due to Vita3K access violations at ~23 s app uptime during background streaming; app log
and subsequent captures continue through all four screens. This is a correctness observation with an emulator
limitation, not a clean emulator/performance pass. Previous title work also reported this behaviour. No HARDWARE
run. Gaps: engine-specific category/settings labels, no save thumbnails, flat dark backing (no world blur), inactive
QUESTS/GENERAL STATS tabs; journal/map remain existing screens accessible from the preserved category actions.

### T-MENUS tween + static Skills — HOST + EMULATOR (2026-12-09)

**Implementation.** The same offline bake now reads tweenmenu.swf at frame 10 (fully expanded; endExpand at 11
already starts closing). It keeps the authored central compass, four highlighted direction spikes/arrows,
Skills/Magic/Items/Map text transforms, original glyphs/letter spacing and B-locked bottom bar. New screen and
shortcut state machines are portable C. SELECT tap opens on release, SELECT+L toggles free camera; hold inventory,
SELECT+SQUARE magic and START/system/save shortcuts remain. Items, Magic and Map route to existing implementations.
Skills is a static list of all 18 skills, level 15, zero progress; combat/magic have partial private skill values,
but there is no public complete player-skill/XP API. This is explicitly a placeholder, not a live skill readout or
constellation/perk screen. It reuses the journal frame, original fonts and empty level-meter tracks. Tween level/XP
is omitted. No new runtime file format, vectors, heap work or per-frame IO.

**HOST.** Full suite 74/74 (48.93 s, parallel), then the relevant five tests pass after the final layout/input cleanup.
New tests synthesize the tween movie, bake and load it, check selection art, all four destinations, back routing,
neutral CROSS, missing-art fallback, tap vs hold, camera/magic/START chords and suppression of a menu-close release.
Vita build + check_no_gl pass; bash -n scripts/vita_auto.sh passes. Original data remains read-only.

**HOST data.** Final combined file `~/OpenSK-Vita-data-menus3/menus.osk`: 3,678,720 bytes, 71 sprites, 13 fonts,
2,431 glyphs, 1,270 kerning pairs. RGBA atlas 1024x784 + A8 glyph atlas 512x824; image pixels total 3,633,152 bytes
(uploaded once, in main memory). Fits the 64 MB vita_auto WiFi upload limit. No HARDWARE measurement or run.

**EMULATOR.** `~/OpenSK-Vita-shots/menus/tween-tour/window_28s.png`: neutral tween;
`window_44s.png`: Items highlight; `window_52s.png`: the existing marker map. All visually inspected.
`~/OpenSK-Vita-shots/menus/tween-final/window_36s.png`: final static Skills list with its footer overlap corrected.
The first tween tour used --surface-sync; the repeated run used the default. Both still report Vita3K access
violations during first-frame background streaming, then keep rendering and switching screens. Runner status is 1,
not a clean pass. The new menu atlas loads/uploads successfully; no performance conclusion is drawn from Vita3K.

**Lead staging.** Use menus3 (supersedes menus2). CONTROLS.md documents bindings. docs/menus/README.md contains exact
HARDWARE commands. menus_demo.txt accepts tour / tween-tour (eight seconds per screen); all modes complete after
32 seconds following initialization via run_done.txt and honor autoexit.txt. The hardware runner recognizes this
self-ending trigger with --no-routes --no-matrix. Remove the trigger after isolated checks, then exercise real input
and existing save/settings behaviour on device. Optional inventory/magic/dialogue and other original-movie restyles,
world blur, save thumbnails, animated opening/closing and live skill/level data remain open in TASK_GRAPH.

EMULATOR completion-hook check: `~/OpenSK-Vita-shots/menus/tween-completion/` captures final Skills (36 s),
Items highlight (44 s), and existing map (52 s). Log reaches `auto: all benchmarks finished -> run_done.txt, exiting`
at app uptime 54.367 s (32 seconds after menu initialization); runner status is done-marker at 55 s, exit 1 solely
because it records the earlier Vita3K access violations. Temporary menus.osk / menus_demo.txt / autoexit.txt were
removed by the serialized runner before it released the lock. No real-Vita operations were performed.

## 2026-12-09 — T-BLOTCH: dark ground patches = object LOD kept under ready cells (HARDWARE diagnosis, fix HOST)
- **Symptom (user, HARDWARE):** dark, flat, hard-edged patches over the ground, worst in Whiterun.
- **Diagnosis (HARDWARE 7281dc5 `blotch_matrix`, new gpu_matrix `shots 1`):** two Whiterun poses (25198 −4189 −2662,
  yaw 26, pitch 9.5 / −20). The patches are gone in `lod_off` only; terrain_off, water_off, blended_off and
  discard_off leave them. `statics_off` shows object LOD ground under the whole loaded city. Route counters
  (fr_on_ranges, whiterun_city): lod_cells_streaming 10–11 all route long, lod_cells_covered 6. Riverwood: 25 / 0.
- **Cause.** T-LODHOLE hides a ready cell's object LOD only once every mesh the cell acquired is drawable or failed.
  Meshes of refs nobody looks at are never touched, so never loaded. These include refs disabled by an enable
  parent (Whiterun: 350), out of view, or beyond their fade range. Under the Vita's mesh budget those cells waited
  forever, and their LOD stayed drawn and poked through the detail.
- **Fix.**
  - Only a mesh that a visible ref waited on within the last 30 updates blocks the cover (mesh_wait_last).
  - The cover is judged from the third update after the cell became ready and drawn.
  - It is forced `lod_cover_timeout` (2 s of simulation) after that point. Skyrim suppresses an attached cell's BTO
    segments ~1.2 s after attachment, with no mesh-readiness test.
- **HOST:** 74/74 tests. All 7 routes: lod_hole_cells 0, toggles 0, draws within 1 draw. HOST loads every mesh, so it
  never had stuck cells; the HARDWARE recheck is pending.
## 2026-12-09 — T-QUEST3: story-manager starts, FormLists, quest-giver dialogue (HOST only; no emulator or hardware run)

Branch worktree-agent-a5d4f7826ddf073ad (base main e479d20). "Before" = the e479d20 binary. Data:
`~/OpenSK-Vita-data-quest3/`. Its `records.osk` was re-converted with the `FLST` table; the other paks are links to the
helgen / main data. The base binary ignores the new table, so both builds run on the same data. The replay bot never
sets a stage itself (see T-QUEST2). Labels: HOST everywhere.

**Root causes found and fixed (cause → fix).**
- GetEventData (CTDA 576) was decoded wrongly. Skyrim.esm packs the event member ("L2", "R1", "K1", ...) into the
  high u16 of param 1 and the test (0 GetIsID, 1 IsInList, 2 value, 3 HasKeyword) into the low u16. The old code read
  the member from the low bytes, so every story-manager node with an event-data test failed. Now both halves are
  read, and unknown tests return false.
- Fragments of forms that were not attached yet (INFO TIF, SCEN SF, PACK PF) ran on a bare instance with every
  property None. Fix: `run_fragment` attaches the form's VMAD scripts with their properties first. (script_vm.c,
  commit 8fdf206.)
- FormLists were missing. The converter now writes an `FLST` table: 733 lists, 4,169 entries. The runtime adds:
  - IsInList (372); GetItemCount and GetIsVoiceType that take a list;
  - GetEventData IsInList;
  - the FormList natives (HasForm, GetSize, GetAt, Find, AddForm, RemoveAddedForm, Revert), with AddForm stored in
    the quest KV store;
  - inventory event filters that name a list (T-QUEST2 gap).
- HasSameEditorLocAsRefAlias (181), IsInSameCurrentLocAsRefAlias (604) and IsInSameCurrentLocAsRef (603) ignored
  their keyword parameter. Fix: each location climbs to its first ancestor with that keyword before the comparison.
- Story-manager quest nodes started every eligible quest. With the event data fixed, one WETriggerScript SCPT event
  started 44 world encounters in one update (15.3 ms HOST in MS05). Fix: one quest per event, or MNAM with "num quests
  to run" (quest flag 0x4); "random" (node flag 0x1) tries the quests from a random one on; "do all before repeating"
  (quest flag 0x1) skips quests that already ran.
- A sync_io_real regression came out of this work. WITavern now starts and its scene lines read the clip header
  synchronously, even for lines nobody hears. Fix: unheard scene lines use only clip lengths already known
  (`osk_audio_clip_duration_cached`), else the text estimate.
- Replay bot (bench/script/replay.c):
  - A quest started only by a story-manager CLOC node is now started the game's way: the bot goes to the location
    the node chain tests (GetEventData L2), at its world marker. 30 quests start like this. `OSK_REPLAY_DIRECT_START=1`
    restores the old behaviour.
  - When the speaker the bot talks to offers a blocking branch, the bot takes its first choice (`OSK_NO_BLOCK_ANSWER=1`
    turns this off).
  - Walking counts as busy only while it makes progress, and a travelling quest actor only for a limited time.

**Census, HOST.** 310 quests, 150,000-frame cap, 6 jobs, same list and settings for both builds.

| family | quests | completed before → after | completed with nothing forced | forced stages |
|---|---|---|---|---|
| MQ | 45 | 18 → 19 | 3 → 3 | 145 → 142 |
| MS | 41 | 18 → 18 | 4 → 4 | 91 → 90 |
| DA | 48 | 22 → 22 | 1 → 2 | 160 → 151 |
| Favor | 26 | 11 → 12 | 0 → 0 | 94 → 69 |
| Freeform | 79 | 30 → 30 | 6 → 9 | 147 → 117 |
| CR | 20 | 13 → 13 | 0 → 0 | 55 → 55 |
| BQ | 4 | 0 → 0 | 0 → 0 | 0 → 0 |
| MGR | 26 | 22 → 21 | 2 → 1 | 66 → 65 |
| TGR | 9 | 7 → 7 | 0 → 0 | 56 → 48 |
| DBSideContract | 12 | 12 → 12 | 0 → 0 | 48 → 44 |
| **all** | 310 | **153 → 154** | **16 → 19** | **862 → 781** |

- Stages set by a dialogue answer: 315 → 378. The first blocking cause is still "dialogue" for 115 quests (330 forced
  stages); before, it was 124 quests (400).
- 51 quests force fewer stages, 86 stages in all.
- Worse:
  - DA07intro 1 → 2, DA16 6 → 7, MGRRogue 3 → 4, MQ106 2 → 3 and MS10MiscObjPointer 1 → 2 each force one stage more.
  - MGRAppOnmund01 was completed with nothing forced; it now runs to the frame cap, still with nothing forced. The cause
    is the blocking-branch answer: the next targets are remote, in Winterhold. A census without that rule
    (`OSK_NO_BLOCK_ANSWER=1`) forces 17 stages more over 14 quests and has 2 other quests worse. The rule is kept.
- Steps along the way (forced stages, all 310 quests):
  - fragment properties: 862 → 828;
  - event data + FLST: 820;
  - CLOC start + blocking answer + location keyword: 780;
  - final build: 781 (difference within run-to-run noise).
- **Rejected: exterior cell-load pass (target 3).** The hypothesis: exterior scripted refs in the 5 × 5 grid get
  OnCellLoad / OnLoad / OnCellAttach as interiors do. Measured: forced 782 → 797. CR08, DA03 6 → 11, MS03 1 → 5 and
  FreeformHeartwoodMill (0 → 3) got worse, and none got better. Census frame max rose to 16 ms because more WE
  triggers fired, before the quest-node fix. Reverted; the patch is not on the branch.

**Chain MQ101 → MQ102A → MQ102 → MQ103 (HOST, 600,000-frame cap):** 0 / 0 / 0 / 0 forced (gate held).
- MQ101: natural 87, was 89. The optional stages 368 / 490 are skipped. More radiant SCPT quests now start at new game,
  as in the game.
- MQ102A: 11 + 4d. MQ102: 9 + 7d. MQ103: 15 / 18 stages, completed.

**Quest CPU, HOST (µs per frame; 3 sequential runs per build, alternating; per-frame minimum).** Load average 8–15
(other agents). Frame µs = the replay frame minus the replay's own navmesh queries.

| Case | Before: min avg / p99 / max | After: min avg / p99 / max |
|---|---|---|
| Chain (4 quests) | 6.0 / 20 / 466 | 6.3 / 21 / 618 |
| Favor104 | 5.8 / 24 / 703 | 5.7 / 24 / 1,046 |
| MS05 | 5.2 / 20 / 706 | 5.4 / 21 / 634 |
| MS13 | 5.6 / 26 / 718 | 5.7 / 23 / 642 |
| FreeformRiverwood01 | 18.1 / 71 / 713 | 18.9 / 442 / 642 |
| MQ105 | 5.2 / 19 / 740 | 6.1 / 26 / 710 |
| DBSideContract04 | 6.8 / 32 / 713 | 7.9 / 33 / 645 |

- No frame is over 2 ms in the per-frame minimum, in any case. The maxima are in frame 0 (start-game init slice).
- In the single chain run the quest update peak was 1,563 µs, with 0 updates over 2 ms.
- The census frame max (parallel runs, noisy) is now ≤ 4.3 ms; the intermediate builds reached 16 ms. That was the
  44-quest WE start, fixed above.

**PREDICTED HARDWARE.** Not measured. The steady state stays at about 6–8 µs HOST, so roughly 30–60 µs on the Vita
(5–8× slower).

## 2026-12-09 — HARDWARE: T-PARTICLES cost, T-FADERANGE + T-LODRANGE A/B, governor budget 36
All runs: 7 default routes, m1, GPU sampling off (`gfx_gpu_timing=99999`).

**T-PARTICLES (e479d20; `ptc_on` vs `ptc_off`, particles.osk + particles_tex.osk uploaded):**
- Frame pacing is identical on and off on every route, and ptc_ring_fail is 0.
- Particle CPU is 0.32–0.88 ms per frame (city 0.88, bridge 0.81, walk 0.70; HOST predicted 0.02–0.03).
- GPU matrix `ptc_matrix`, m3, particles_off Δ: forge 0.00, inn −0.03, Whiterun gate −0.17, approach_peak −0.05 ms.
- Decision: keep on. The look is not yet confirmed on HARDWARE (no fire in frame in the route shots).

**T-FADERANGE / T-LODRANGE (6f3d090, slice meshes_lodblk.osk v1.9 uploaded over WiFi, 90.6 MB in about 7 min).**

| route | fade off, ranges | fade on, ranges | fade on, cut (lod_cell_hide 3) |
|---|---|---|---|
| riverwood_approach | 33.67 / 8 hitches | 33.47 / 3 | 33.64 / 3 |
| whiterun_city | 34.01 / 12 (max 83) | 33.57 / 4 | — |
| riverwood_whiterun_flythrough | 34.11 / 11 | 34.77 / 20 | 34.61 / 4 |
| riverwood_bridge_idle | 33.37 / 0 | **48.35 / 18** | 47.83 / 16 |

- The bridge regression comes from the fade range in both LOD modes.
- At budget 38 the governor reaches its target at cull 7.75 px. It never reaches the 8 px cap, so the LOD x2 lever
  stays off: lod_mult 1.0 vs 2.0, mesh_lod_tris_saved 227k vs 324k. The real GPU then lands just over 33.3 ms,
  which vsync rounds up to 50 ms frames.

**Governor budget sweep (7281dc5, fade on, ranges):**

| route | budget 37 | budget 36 |
|---|---|---|
| riverwood_approach | 4 hitches | 0 |
| whiterun_city | 3 | 2 |
| riverwood_whiterun_flythrough | 1 | 3 |
| riverwood_bridge_idle | 0 (525k tris) | 0 (498k tris) |
| walk / plains / interior | 0 | 0 |

- Decision: m1 gov_budget_ms 38 → 36 (osk_gov_defaults too).
- Against the fade-off baseline (31 hitches over the 7 routes), budget 36 has 5.

## 2026-12-09 — HARDWARE: T-BLOTCH confirmed; approach hitches from the new quest scene; governor budget 35
**T-BLOTCH (f747692, `blotchfix_matrix`):** at both Whiterun poses the normal render now matches `lod_off`, so the
dark patches are gone. On whiterun_city, lod_cells_streaming went from 10–11 to 0.0 and lod_cells_covered to 15.9.

**Approach regression (f747692 `main_routes`):** riverwood_approach had 75 hitches, all GPU-bound, on frames 556–660.
- The draws, tris, lights, LOD state and particle counts were the same as in fr_gov36, which had 0 hitches.
- The divergence starts at the start of the scene 0006C9C7 (WIChangeLocation02). T-QUEST3's story-manager fix now
  starts that quest.
- Sampled GPU time went from 24.9 to 31.9 ms in that section (`appr_gputime`), right at the 33.3 ms edge.
- New `gfx_dbg_flags.txt` (whole-run debug flags): skinned actors off (8), blended off (200) or particles.txt 0 each
  give 0 hitches. No single feature is broken; the scene's NPC and the particles push a frame that was already at
  its limit over the edge.
- Particles and skinned costs are not in the governor's draws/tris model.

**Governor budget 35 (9ed5a7d `main_gov35`, quality `m1 gov=35`):**
- Hitches over the 7 routes: approach 75 → 0, city 2, flythrough 1, others 0, so 3 in total.
- Draws change by at most −19 (the bridge), tris by up to −51k peak; the governor uses its LOD lever more.
- Decision: m1 budget 36 → 35. Follow-up: add particle fill and skinned-draw terms to the governor model so it sees
  these costs directly.
## 2026-12-09 — T-GLITCH2: visual glitch sweep, round 2 (HOST + EMULATOR; HARDWARE pending)
Views captured on the emulator: the run1 routes (riverwood_approach, walk, interior, whiterun_city), the New Game
intro, Whiterun Gildergreen and the market. HOST captures used osk-view and osk-sim draw dumps. Data was a fresh
combination in ~/OpenSK-Vita-data-glitch2 (symlinks: full + chars2 + introvis + particles2 + sky + lodblk + vita2 hud).
Shots are in ~/OpenSK-Vita-shots/glitch2/ and are not in the repo.

| defect | cause | fix | evidence | status |
|---|---|---|---|---|
| Townsfolk in the skin body (underwear, barefoot), e.g. Carlotta 0x13B99 | actor_records.osk was mounted only when no pak already had an 'ASCH' table. The whole-game records.osk carries ASCH, so the T-INTROVIS outfit records were never mounted. | actors.c mounts actor_records.osk whenever it is present (newest mount wins) | HOST market pose, 19 NPCs: skin bodies 5 → 0, bare feet 4 → 0. EMULATOR emu_npc2 vs emu_npc2_after (85 s): merchant dress | FIXED (a845b75) |
| "Completed: Riften Scripted Scene North Gate" / "…Ivarstead Scripted Scene Bridge" banners while walking | Scene / radiant helper quests with a FULL name but no objectives announced completion | quest_notes_poll announces "Completed" only for a quest that displayed an objective; a quest first seen already done is recorded silently | EMULATOR route4: 2 banner lines (emu_run1 61.9 s, 70.9 s) → 0 (emu_run2) | FIXED (5745a56) |
| Whiterun: intact and Civil War destroyed variants drawn on top of each other (scaffolds, trellis) | Enable-parent XMarkers outside the loaded cells (0x376E0, 0xFC8F1, 0xFC90B, 0xFC90C in 4,−2) were unknown, so the child kept its initial state | world_enable asks a new parent hook (osk_world_set_ref_parent_fn → osk_quest_ref_resolved_state, from the REFL table) when the parent is not in a ready cell | HOST Gildergreen pose, `OSK_QUALITY="m1 detail=1"`: enable-hidden 24 → 52, draws 689 → 629, tris 384,754 → 372,795. world_enable_test: new cases | FIXED (5745a56) |
| Inn fire drawn as hard-edged orange rectangles (full data) | ~/OpenSK-Vita-data-full meshes.osk (Dec 9 07:10) predates the T-FXANIM controllers and the T-GLITCH waterfall fix | Data only: whole-game meshes.osk rebuilt with the current osk-mesh into ~/OpenSK-Vita-data-glitch2-meshes (639,872,141 B, not relaid out) | EMULATOR emu_run1 vs emu_run2, 92 s: soft flames (fire_crop_ab.png) | FIXED (data); stage on HW |
| NPC faces dark grey next to a warm neck | Not a texture bug: every head texture resolves, with sane texel means (femalehead 75/62/57, facetint ~0.70, detail map 0.25 → ×1.0). The face front is lit by ambient only, which is the known T-CHARS2 note (cyan DALC, HDR sun scale not applied). | — (T-LIGHT / env follow-up) | EMULATOR emu_npc2_after: face 34/35/33, neck 112/93/80 | OPEN (lighting) |
| White dashes on Whiterun trellis / walkway beams | Sun-lit thin top faces, aliased with no AA; osk-view draws them too, and they persist after the enable fix | — (content + no MSAA) | HOST osk-view, EMULATOR | WON'T FIX |
| Gildergreen bare | Correct: the withered tree before the quest | — | — | NOT A BUG |
| Not investigated: intro cart view faces the side rail; Helgen tower very bright at 08:00; Whiterun terrain brightness seam; full-screen blurry foliage card when the free cam passes through a tree (tail mip) | — | — | EMULATOR emu_intro, emu_run1 56 s; HW 50326 | OPEN |

- **Frame cost.**
  - Fixes 1–2: none.
  - Fix 3: one REFL binary search per unresolved enable parent per re-evaluation (every 30 updates). Not
    measured; PREDICTED negligible.
  - Fix 3 removes draws where it applies (−60 draws / −12k tris at the HOST pose above).
- **HOST:** ctest 74/74.
- **HARDWARE (lead):** stage ~/OpenSK-Vita-data-glitch2-meshes/meshes.osk (ideally relaid out first with
  scripts/relayout_paks.sh), plus the introvis actor_records.osk / actors_npc_fix(_tex).osk if not already there.
  Then capture two poses:
  - market NPCs: `24385 -6900 -3290 180 -4 12 81A world=1A26F`
  - Gildergreen / trellis: `25198 -4189 -2662 26 9.5 12 81A world=1A26F`

## 2026-12-09 — HARDWARE: T-GLITCH2 check on the slice data (9514802)
- `glitch2_slice`:
  - Gildergreen shows one Civil War version and no dark patches.
  - The market NPC (Whiterun, 24385 −6900) was still in underwear: the slice set on the Vita lacked T-INTROVIS's
    outfit overlays.
- `outfits_slice`, after uploading T-INTROVIS actor_records.osk, actors_npc_fix.osk, actors_npc_fix_tex.osk and
  meshes_fix.osk over WiFi (~28 MB) into ux0:data/opensk/: the market NPC wears her dress and shoes.
- Still open:
  - The face reads dark grey: ambient-only face lighting (T-LIGHT / T-CHARS2).
  - The inn fire needs the rebuilt 640 MB meshes.osk (USB).

## 2026-12-09 — T-QUEST4: reference containers, starts-dead actors, rumours, walking to the speaker (HOST only)
No emulator or hardware run. Data: `~/OpenSK-Vita-data-quest4/` (records.osk regenerated: REFL keeps ACHR flag
0x200; NPCA list count 39,656 → 38,256 from an upstream converter change; the other paks are links).

**Census, HOST.** `bench/script/quest_census.py`, the same 310 quests, 150,000-frame cap, 6 jobs. Both builds ran on
quest4 data. Base = 373f809's parent (T-QUEST3 merge). On quest4 data it gives 781 forced, the same as quest3 data.

| family | quests | completed (base → after) | nothing forced | natural | dialogue | forced (base → after) |
|---|---|---|---|---|---|---|
| BQ | 4 | 0 → 0 | 0 → 0 | 4 → 4 | 0 → 0 | 0 → 0 |
| CR | 20 | 13 → 13 | 0 → 0 | 46 → 46 | 0 → 0 | 55 → 54 |
| DA | 48 | 22 → 22 | 2 → 3 | 87 → 94 | 63 → 64 | 151 → 140 |
| DBSideContract | 12 | 12 → 12 | 0 → 0 | 4 → 4 | 0 → 0 | 44 → 44 |
| Favor | 26 | 12 → 12 | 0 → 1 | 44 → 42 | 26 → 30 | 69 → 67 |
| Freeform | 79 | 30 → 30 | 9 → 10 | 39 → 38 | 111 → 122 | 117 → 103 |
| MGR | 26 | 21 → 22 | 1 → 2 | 15 → 17 | 21 → 25 | 65 → 59 |
| MQ | 45 | 19 → 19 | 3 → 3 | 260 → 261 | 73 → 69 | 142 → 140 |
| MS | 41 | 18 → 18 | 4 → 4 | 72 → 76 | 83 → 86 | 90 → 83 |
| TGR | 9 | 7 → 7 | 0 → 0 | 19 → 19 | 1 → 1 | 48 → 48 |
| **total** | 310 | 154 → 155 | 19 → 23 | | | **781 → 738** |

- 31 quests force fewer stages. One forces more: FreeformHeartwoodMill 0 → 2, because a replay shortcut was
  removed (see below).
- Now complete with nothing forced: DA07intro, Favor158, FreeformCaravansA, FreeformShipsDawnstar, MGRAppOnmund01.
- Large drops: FreeformRiverwood01 5 → 0, DA09 9 → 3, MGR01 / MGR20 3 → 1, FreeformWinterholdC / Riften14 2 → 0.
- Intermediate builds:
  - GetInContainer + rumours: 769 (with DA06, DA07, MGRArniel02 and MS13 worse);
  - + starts-dead, killing carriers, looting bodies: 742 (DA06 +1, MS13 +3);
  - + fighting neutral non-essential quest aliases that carry the item, looting right after the kill, a fight not
    counted as a stall: 738, with 0 regressions;
  - + walking to the speaker and progress through waypoints: 737;
  - + objective activation only in the bot's space: 738.
- Census noise: one census run had MQ302 at the frame cap. Run alone 3 times, it completes with 2 forced (the same as
  base). Quest starts are time-sliced in µs (T-QSPIKE), so parallel load can change the outcome.

**Blockers (115 dialogue-at-stage-0 quests from T-QUEST3, classified with `OSK_DIAG` + quest dialogue conditions):**
- 89 fail a line condition. Top functions:
  - GetVMQuestVariable 25: DarkBrotherhood contract sets 12, DialogueRiften pDia* 5, MGR;
  - items 12;
  - GetStage 9;
  - relationship 9;
  - GetStageDone 7;
  - GetInContainer 7 (implemented now);
  - GetIsAliasRef 5.
- 10 fail the quest's own dialogue conditions: College faction, MQ stage, skill ≥ 90.
- 9 lines have no fixed speaker (rumour / pointer). Handled now: rumours as one topic, speakers found by GetIsID or by
  the nearest actors.
- 4 have an empty speaker alias (Favor252 / 253 / 258 need the location from the quest that starts them).
- 2 belong to quests that are not running.
- Most of the rest are game prerequisites, not engine gaps.

**Root causes fixed:**
1. Quest items in containers were placed at the container's spot as loose refs. The bot took them from the ground
   (MS13's claw from the ground at Arvel; DA06's hammer at the giant). Now "create In" puts them in the inventory, and
   GetInContainer works.
2. Starts-dead actors (ACHR 0x200) counted as alive. Bodies could not be looted, and dead NPCs filled aliases and
   spoke.
3. Rumour topics were never offered.
4. The bot could not get an item from a living carrier, and stage forcing ran during its fights.
5. Dungeon walks were cut off by a straight-line progress test (MGRRogue never reached the wizard).
6. The objective activation reached through doors: a shortcut that set FreeformHeartwoodMill 30.

**Gates.**
- Chain MQ101 → MQ102A → MQ102 → MQ103 (600,000-frame cap): 0 / 0 / 0 / 0 forced, MQ103 completed. Checked after
  every increment.
- `ctest --preset host`: 74 / 74 pass.

**Quest CPU, HOST.** µs per frame; 3 sequential runs per build, alternating; minimum of the average / p99 / max.
Load average 6–7. The base column is the T-QUEST3 build on the same data.

| Case | Base: avg / p99 / max | After: avg / p99 / max |
|---|---|---|
| Chain (4 quests) | 8.3 / 33 / 751 | 8.7 / 37 / 698 |
| Favor104 | 7.0 / 33 / 945 | 7.2 / 35 / 993 |
| MS05 | 6.9 / 33 / 751 | 7.0 / 33 / 709 |
| MS13 | 7.0 / 33 / 647 | 7.3 / 34 / 657 |
| FreeformRiverwood01 | 22.4 / 449 / 839 | 12.0 / 61 / 693 |
| MQ105 | 7.5 / 36 / 782 | 7.5 / 33 / 712 |
| DBSideContract04 | 9.3 / 42 / 770 | 9.7 / 44 / 742 |

- An intermediate build was +1.5–1.7 µs/frame in every case: osk_q_ref_dead searched REFL for each of the 96 tracked
  actors every frame, the profile confirmed it, and the starts-dead hash set fixed it.
- Gate < 2 ms holds: no case is over 1 ms in the per-frame minimum.

**Targets not done or rejected (measured):**
- MQ105 Einarth scene: root cause found, not fixed (docs/quest/README.md Known gaps):
  - the census starts MQ105 without MQ104B's stages 5 / 10;
  - the objective marker door is the back door, so the bot never crosses trigger 000649bc (stage 20, which starts
    the scene). Fixing it needs navmesh path cost in door_marker.
  - MQ105 28 → 27 forced.
- Walking to every speaker, at any distance: 738 → 650 forced, but only because about 30 quests ran into the frame
  cap (walks of 131–518 s game time). Not used. Kept: same space, 600–4096 units (census unchanged).
- Exterior cell-load pass (`OSK_EXT_CELL_PASS=1`), re-measured: 737 → 750 forced, then 738 → 748 once the shortcut
  was removed. Worse: DA03 6 → 11, CR08 8 → 10, and CR09, FreeformRiften01 / 09, FreeformHeartwoodMill +1.
  - Causes: it removed replay shortcuts (HeartwoodMill), and unsupported exterior OnLoad scripts change world state.
    DA03 runs 796k instructions with 58 VM errors (instead of 3.7k with 1), and the shrine scene 0001CDBD no longer
    starts.
  - Off by default.
- T-QUEST3 regressions, after: MGRAppOnmund01 fixed (completes, 0 forced); DA07intro fixed (0); MGRRogue 4 → 3.
  - DA16 (7) is unchanged.
  - MQ106 (3) is unchanged: it waits on MQ105.
  - MS10MiscObjPointer (2) is unchanged: its line is gated on TG04EECHandler state, a game prerequisite.
- GetBribeSuccess / GetIntimidateSuccess / IsInFriendStateWithPlayer: not implemented. They gate on gold, level and
  favours, which the census cannot reach.

**PREDICTED HARDWARE.** Not measured. The steady-state quest cost is unchanged from T-QUEST3, about 7–10 µs HOST, so
roughly 40–80 µs on the Vita.

## 2026-12-09 — T-GOVPL: point-lit draws in the governor model, a point-light lever; O1 batching re-check (HARDWARE + HOST)
**Hypothesis:** the governor misses lit scenes because the point-light program variant is not in its cost model; the
approach scene NPC / particles are not the cause.

**Measurement 1, model fit (HARDWARE, 9514802 `all_gputime`, 7 routes, gfx_gpu_timing 6, 795 sampled frames).**
Residual of the old model (7.2 + 8.54 us/draw + 35.4 ns/tri) against sampled GPU time:

| route | max pl_draws | mean residual, old model (ms) | + 28 us x pl_draws (ms) |
|---|---|---|---|
| riverwood_interior | 302 | +3.06 | −1.65 |
| whiterun_city | 270 | −3.40 | −6.86 |
| riverwood_approach | 160 | −3.28 | −4.59 |
| riverwood_whiterun_flythrough | 125 | −4.07 | −4.24 |
| riverwood_bridge_idle | 31 | −5.48 | −6.22 |
| riverwood_walk | 48 | −4.95 | −5.12 |
| whiterun_plains_vista | 0 | −5.13 | −5.13 |

- Old model + pl term over all samples: offset −5.1 ms, 28 us per point-lit draw, rms 3.1 → 2.1 ms. Particle fill
  (ptc_est_px) adds nothing (its coefficient is negative / insignificant). A free fit gives 7.2 ms + 10.5 us/draw +
  20.6 ns/tri + 16 us/pl (rms 1.5 ms).
- Implementation (9a92d36, e2df9e6): OskGovConfig.pl_us = 28; point-light reach moved from prep pass B to pass A so
  osk_gov_add_pl sees it; histogram per-bin point-lit counts so dropping a lit item removes its pl cost; mock_submit
  mirrors it (mock_point_lit). 5th gfx_governor.txt field = pl_us.

**Measurement 2, routes (HARDWARE, no GPU sampling, m1, gov 35).** Hitches = frames > 40 ms.

| route | 9ed5a7d main_gov35 | 5776e58 + pl term | 5c3d721 + pl lever | 5c3d721 + lever, gov 37 |
|---|---|---|---|---|
| riverwood_approach | 0 | 0 | 0 | 0 |
| riverwood_bridge_idle | 1 | 1 (41.9 ms) | 1 (41.7 ms) | 1 (41.7 ms) |
| riverwood_whiterun_flythrough | 2 | 0 | 0 | 7 (frames 0–5) |
| whiterun_city | 2 | 3 (66 ms, frames 674–676) | **0** | 0 |
| walk / interior / plains | 0 | 0 | 0 | 0 |

- whiterun_city 672–677 with the pl term alone: cull 8 px, LOD x2, kept 45 ms model, 206 point-lit draws. Both
  levers were exhausted.
- Third lever (5c3d721): when cull_px = max_px, lod_mult = lod_max and kept > budget, eligible (static
  opaque / alpha-test) items under pl_px on screen draw without the point-light variant (sun + ambient). pl_px rises
  1 px per frame to 48. It is held 30 frames after each rise and is released first (0.25 px per frame). Route
  columns gov_pl_px / gov_pl_shed. test_gfx_governor covers it.
- The lever is engaged often: approach 444 of 661 frames (up to 45 items shed), city 601 of 721 (16), bridge 901 of
  901 (0 shed: no point lights there), flythrough 365 (0). Budget 37 does not reduce that and adds 7 start-up
  hitches on the flythrough, so budget 35 stays.
- **Decision:** keep the pl term and the lever (m1 budget 35). Over 7 routes there are 0 frames > 50 ms and 1 frame
  of 41.7 ms. Open: a visual check of shed items at the approach / city poses. The scenes the lever covers are
  GPU-bound at the 33 ms edge.

**O1 static batching re-check (HOST, 5c3d721, slice data, overlay r512s2 built into ~/OpenSK-Vita-data-batch,
109 MB).** With the overlay, draws rise: approach 766 → 916, bridge 754 → 803, walk 640 → 728, flythrough
713 → 844, plains 600 → 686, city 709 → 709. Tris rise 0–18 %. Batches bypass T-M2 instancing, per-ref mesh LOD,
the governor's size cull and the fade range, which together now remove more than batching merges. **Rejected
again; not uploaded.**

## 2026-12-09 — T-SKILLS: player skills, skill XP, character level (HOST only)
No emulator or hardware run. Data: `~/OpenSK-Vita-data-skills/` (records.osk regenerated with the new AVIF table,
25,997,684 B; menus.osk re-baked with the `tween_meter_full` sprite, 3,678,848 B; the other paks are links to
`~/OpenSK-Vita-data-quest4/`).

**What it does.** A single module (`engine/game/skills.c`, app glue `engine/app/app_skills.c`) holds the 18 skills,
their XP, the character level and its XP.
- Starting values are 15 plus the RACE skill boosts of the race chosen in the race menu (Nord by default).
- Magic, weapon / block, armour and sneak all read the skills from it.
- Per-skill curves come from AVIF AVSK, with built-in defaults that equal the converted values.
- Skill XP for the next level = improve mult × L^fSkillUseCurve + improve offset.
- A skill rising to L gives L × fXPPerSkillRank character XP (1 when the GMST is absent).
- The next character level needs fXPLevelUpBase + fXPLevelUpMult × L.

**Use events wired:**
- Melee hit on an NPC: the weapon skill (One-Handed / Two-Handed), base = weapon damage.
- Blocked hit: Block, base = damage blocked.
- Hit taken: Heavy Armor or Light Armor (majority of worn pieces), base = damage taken.
- Spell cast: the spell's school, base = base cost. Concentration spells pay per second of casting and are reported
  about once a second.
- Sneaking while undetected with an observer within 2048 units: Sneak, fSkillUsageSneakPerSecond (0.625) per
  second, reported about once a second.
- Papyrus: AdvanceSkill, IncrementSkill, IncrementSkillBy, Get/GetBase/Set/Force/Mod/DamageActorValue, GetLevel.
- Conditions: GetActorValue, GetBaseActorValue and GetLevel.

The hit-taken and block bases are assumptions; Skyrim's exact formulas were not checked.

**Converted values (HOST, from Skyrim.esm):** fSkillUseCurve 1.95, fXPLevelUpBase 75, fXPLevelUpMult 25,
fXPPerSkillRank absent (→ 1), fSkillUsageSneakPerSecond 0.625.

AVIF: 18 skills with AVSK; 131 AVIF rows have no AVSK.

| skill | use mult | improve mult / offset | skill | use mult | improve mult / offset |
|---|---|---|---|---|---|
| One-Handed | 6.3 | 2 / 0 | Lockpicking | 45 (+10) | 0.25 / 300 |
| Two-Handed | 5.95 | 2 / 0 | Sneak | 11.25 | 0.5 / 120 |
| Archery | 9.3 | 2 / 0 | Alchemy | 0.75 | 1.6 / 65 |
| Block | 8.1 | 2 / 0 | Speech | 0.36 | 2 / 0 |
| Smithing | 1 | 0.25 / 300 | Alteration | 3 | 2 / 0 |
| Heavy Armor | 3.8 | 2 / 0 | Conjuration | 2.1 | 2 / 0 |
| Light Armor | 4 | 2 / 0 | Destruction | 1.35 | 2 / 0 |
| Pickpocket | 8.1 | 0.25 / 250 | Illusion | 4.6 | 2 / 0 |
| Restoration | 2 | 2 / 0 | Enchanting | 900 | 1 / 170 |

**Tests, HOST.** `ctest --test-dir build/host`: **76/76 pass** (74 before, plus `test_game_skills` and
`test_skills_app`).
- `test_game_skills` covers:
  - starting values per race;
  - the curve against `pow()` for every skill;
  - character XP 100 / 325;
  - an iron sword (7 damage) giving 44.1 XP a hit;
  - Archery reaching 21 → level 2;
  - multi-level XP, the cap at 100;
  - a SKIL save round trip, an old save without the chunk, and corrupt chunks rejected.
- `test_skills_app` (125 checks) covers:
  - a synthetic quest fragment calling IncrementSkill / IncrementSkillBy / AdvanceSkill / SetActorValue /
    ModActorValue / GetActorValue / GetBaseActorValue / GetLevel;
  - GetActorValue / GetBaseActorValue conditions on the player and an NPC;
  - an app save / load round trip, and an old save giving the starting values;
  - real records.osk: the RACE boosts of five races, AVIF equal to the built-in table, the GMSTs.
- osk-sim (300 frames) logs `skills: 18/18 AVIF curves from records (AVSK), 3 GMSTs (curve 1.95, level xp 75 + 25 L),
  race 00013746: one-handed 20 block 20 …`. The save is 266,452 B. A `--load` of it logs
  `loaded SKIL (level 1, 0/100 xp, race 00013746)`.
- The Vita VPK builds (`OpenSKVita.vpk-vpk` target).
- The full vita tree still stops on the existing `bench/script/replay.c` `strcasestr` error (not from this change).

**Census, HOST.** GetActorValue / GetBaseActorValue conditions used to be unknown (pass). They are now evaluated.
`bench/script/quest_census.py`, 310 quests, 150,000-frame cap, 6 jobs, skills data:
- forced **738 → 737**;
- completed 155 → 155;
- completed with nothing forced 23 → 23;
- per family the same except TGR 48 → 47;
- no family is worse.

**CPU.**
- Not measured as a separate cost.
- Use events are event-driven.
- Per frame there is one revision compare (weapon / block skill refresh) and the sneak timer while sneaking.
- Concentration and sneak XP are batched, so a skill-up happens at most about once a second from those sources.

**Menu.** The Skills screen shows the real levels (green when buffed, red when lowered), filled progress meters, and
LEVEL N with the level meter in the tween bottom bar. The fill span of `tween_meter_full` was found by diffing frames
0 and 139 of LevelProgressBar: columns 17..150 of a 168×19 sprite at (370, 481). With an older menus.osk the menu
draws a rect meter. The "not available" hint is gone. No EMULATOR or HARDWARE capture yet.

**Gaps.**
- No perk menu or perk points.
- No skill uses for Archery, Smithing, Alchemy, Enchanting, Speech, Lockpicking or Pickpocket: those systems do not
  exist yet.
- Destruction XP is paid on cast, not on hit.
- Levelled lists still use level 1.

## 2026-12-09 — T-CHARS3: characters up close: face/neck seam, head tracking, hair tint (HOST + EMULATOR; HARDWARE pending)
Branch t3/fix-character-rendering-1. Data: ~/OpenSK-Vita-data-glitch2 (full + chars2 actor paks + introvis
overlays). The emulator used a private pak folder ux0:data/opensk_chars3 (symlinks) with `--temp-data`
data_root.txt and capture.txt at the market pose `24385 -6900 -3290 180 -4 12 81A world=1A26F`, with window shots at
104 s. Shots are in ~/OpenSK-Vita-shots/chars3/ and are not in the repo. Pixel means are taken from the
1920×1152 window shot.

| defect | cause | fix | evidence | status |
|---|---|---|---|---|
| Dark grey face above a bright, warm neck and collar (T-GLITCH2 market NPC Carlotta 0x1A675) | Not textures, normals, tint or a shader term: the head and body programs match Skyrim's FaceGen/SkinTint maths. With no shadows, the noon sun (×2.70 HDR scale) still lit every upward-facing part (neck base, collar, shoulders) of an NPC under her stall roof, while the vertical face, facing away from the sun, got ambient only. In Skyrim the shadow map puts the whole actor in shade. | Per-actor sun visibility: 2 collision rays toward the sun (head and chest) for visible exterior actors, every 6 frames (staggered), eased at 3/s. `OskDrawItem.sun_shade` makes gfx_submit bind a copy of the frame block with the sun scaled (15 levels, cached per frame). No shader change. A/B: `<pak folder>actor_sun_off` or `ux0:data/opensk/actor_sun_off.txt`; HOST: `OSK_ACTOR_SUN_OFF=1`. | HOST osk-sim market: 0x1A675 sun_vis 0.00 (hits 2); 3 of 19 NPCs shaded. EMULATOR A/B (`chars3_off` vs `chars3_on`): collar 136/112/96 → 36/34/30, face 40/39/37 → 31/32/30 (the seam ratio goes from 3.4× to 1.1×). | FIXED (0295107) |
| No head tracking (T-INTROVIS #8) | Only A1's yaw-only turn while talking or facing | Neck and head look-at with yaw and pitch: exact two-joint split (neck 40%, head the rest), 70° turn limit, a target beyond 110° is dropped, pitch +26° / −34°, speed-limited easing. Targets by priority: SetHeadTracking(false) (none) > script SetLookAt > combat target > dialogue partner > scene line addressee > bystanders look at a scene speaker > MODE_FACE > the player within 330 units in front, in 3–8 s attention phases. Papyrus Actor.SetHeadTracking / SetLookAt / ClearLookAt go through `OskQuestWorldFns.look_at`. Scene lines are drained from dialogue (`osk_dialogue_drain_scene_lines`) into `osk_actors_note_speech`. | HOST market: 0x1A675 look target 0x14 (player), w 1.00; stats `head_tracking`. EMULATOR: she turns to the camera. | DONE (7327dda) |
| Normal-mapped hair layers untinted: grey hair cap over the forehead, grey strands at the shoulders | abi_pair gave the hair tint only to the vertex-lit path; tangent-NM alpha-blended HAIR layers (shells, hairlines: 3,122 of 4,754 NPC hair materials) fell back to litnm_skin_v | New `litnm_skin_hair_v` / `_pl2_v` (inc_litnm_vert OSK_HAIR): the vertex colour becomes lerp(1, tint, vc.g), as in lit_skin_hair_v. A/B: `gfx_hairnm_off`. | EMULATOR `chars3_on` vs `chars3_hair`: forehead cap 41/40/37 → 12/11/10, shoulder strands 30/32/28 → 12/12/10 (emu_hair_ab.png) | FIXED (207d87b) |
| Hair untinted on the slice and full data (T-INTROVIS #3) | ~/OpenSK-Vita-data{,-full}/actors_npc.osk: 0 of 4,754 HAIR materials carry v1.6 tint bytes; chars2 has all 4,754. actor_records.osk in the slice and full sets has 56 B NPCA rows (no QNAM skin or HCLF hair colour); introvis has 64 B rows. | Data only: stage the paks listed below | `hairtint` / `npca` pak scans (HOST) | data fix (stage) |
| Beast races and 10 creature skeletons never spawn | No anim set for their skeleton .hkx: 1,407 placements rejected (falmer 297, draugr `skeletons.hkx` 200, frostbite spider 175, dwarven spider 169, skeever 154, unidentified 109, dwarven sphere 79, chaurus 64, Khajiit/Argonian `skeletonbeast.hkx` 41, hagraven 21) | — (converter: anims.osk + kSetDescs entries) | HOST osk-sim init log | OPEN |
| Shaded NPCs read dark and cyan-grey (face 31/32/30) | Ambient-only lighting under a roof; the DALC is cyan sky light (T-LIGHT) | — | EMULATOR | OPEN (T-LIGHT) |

- **Frame cost.**
  - Sun visibility:
    - CPU: 2 rays per visible exterior actor every 6 frames. HOST market: 438 rays in 300 frames (1.5 per frame).
      PREDICTED < 0.05 ms on the Vita.
    - GPU: no shader change. At most 15 cached 1 KiB frame-block copies plus a uniform-buffer rebind per shaded
      draw; 3 actors at the market. PREDICTED ≈ 0.
  - Head tracking: per looking actor, one target pick plus two subtree rotations (≤ 99 bones). PREDICTED < 0.01 ms
    each.
  - Hair: gxpstat shows litnm_skin_hair_v 107 vs litnm_skin_v 106 instructions, and _pl2_v 161 vs 155. The fragment
    program is unchanged. PREDICTED negligible (~1k hair vertices per head).
  - Not measured on HARDWARE yet.
- **Paks to stage** (slice ux0:data/opensk and full ux0:data/opensk_full):
  - ~/OpenSK-Vita-data-chars2/actors_npc.osk: 192,640,348 B.
  - ~/OpenSK-Vita-data-chars2/actors_npc_tex.osk: 181,128,170 B (facetint, detail and subsurface textures).
  - ~/OpenSK-Vita-data-introvis/actor_records.osk: 1,565,847 B.
  - ~/OpenSK-Vita-data-introvis/actors_npc_fix.osk (11,224,679 B) and actors_npc_fix_tex.osk (16,061,822 B).
  - The three introvis paks are already on the slice set (HARDWARE 9514802). The two chars2 paks need USB.
- **HARDWARE (lead):** pose file bench/matrix/chars3_matrix.txt (`shots 1`, market_npcs + market_face,
  variant actors_off).

  ```
  OSK_DATA=~/OpenSK-Vita-data-chars2 scripts/stage_vita_hw.sh /Volumes/<vita> --no-routes --pak actors_npc.osk --pak actors_npc_tex.osk
  scripts/vita_auto.sh --no-routes --file "gpu_matrix.txt=$(cat bench/matrix/chars3_matrix.txt)" --tag chars3
  scripts/vita_auto.sh --no-build --no-routes --file "gpu_matrix.txt=$(cat bench/matrix/chars3_matrix.txt)" \
      --file actor_sun_off.txt=1 --file gfx_hairnm_off=1 --tag chars3_off
  ```
- **HOST:** ctest 74/74. Vita build passes.

## 2026-12-09 — HARDWARE: menus tour, T-SKILLS screen, T-CHARS3 A/B, script-class fix, quest AI cost
**Menus (ae636c7 / fee5d55; `skills_tween`, `menus_tour`, `skills_screen2`; shots in ~/OpenSK-Vita-shots, not in the repo).**
- The tween, pause, load, settings and Skills screens draw with the menus.osk art.
- The Skills screen shows the Nord race boosts: Two-Handed 25; One-Handed, Block, Smithing, Light Armor and Speech 20;
  the rest 15. Level 1 with the level meter.
- Defect found and fixed (fee5d55): stray slivers in "TWO-HANDED" and "ALTERATION". Glyph quads sat at fractional x,
  so bilinear sampling crossed into the neighbouring atlas glyph. Glyph origins are now snapped to whole pixels;
  HARDWARE recapture is clean.
- Open: the map screen is the text placeholder grid ("NO LOCATIONS NEARBY"), not Skyrim's world map.

**T-CHARS3 (2de9efe; `chars3` vs `chars3_off` = actor_sun_off.txt + gfx_hairnm_off, chars2 actor paks uploaded
over WiFi, 365 MB in about 11 min).** At market_face the hair is tinted brown and the face matches the neck. With
both fixes off, the grey hair cap and bright collar come back. GPU matrix: actors cost 5.1 ms at market_npcs
(135 draws) and 4.6 ms at market_face. CDRAM is 92.6 of 94.2 MB at the market poses.

**Script classes lost on the Vita only (fixed 4fcca0f).** mgr01itemscript and qf_mgr02_000266f2 were requested
asynchronously, then needed synchronously while the read was in flight. load_class called osk_stream_cancel, which
flags an in-flight read; the callback then reported OSK_STREAM_CANCELLED (-100), and the class was marked missing
for good. The Mac's IO always finished first. New osk_stream_cancel_queued only removes a queued request; an
in-flight read finishes and is used. test_asset_pak_stream covers it. HARDWARE `classfix_routes`: no class
errors; 7 routes, 0 hitches (worst frame 44.0 ms, bridge).

**Quest CPU (HARDWARE 5c3d721 `quest4_routes` vs 2de9efe `chars3_routes`, bridge):** quest_ms p50 0.11 → 1.14 ms,
p99 0.57 → 4.07. The cause is the data, not the code: quest_ai.osk (quest AI packages, 4.5 MB) was missing on the
Vita before (`cannot open`) and is now staged. HOST, same data, old vs new code: quest p50 0.027–0.030 ms both;
without quest_ai.osk 0.002 ms. In the HOST sample, ref_enable_state is about half of the quest zone. The
game-thread average is now 15–18 ms on the outdoor routes, above the 16.7 ms an m3 (60 fps) frame allows. Queued
as CPU work for 60 fps.

## 2026-12-09 — HARDWARE: m3 (60 fps) state at native 960x544, fresh GPU attribution, T-ACTLOD
**m3 routes (d710b14, `m3_gputime`, quality m3, gfx_gpu_timing 6).** Sampled GPU p50 / p90 (ms): approach
19.1 / 21.3, bridge 21.0 / 21.4, interior 12.8 / 14.7, walk 15.7 / 18.4, flythrough 18.3 / 22.3, city 21.5 / 26.9,
plains 14.3 / 15.2. Game-thread CPU p50 5.5–11.5 ms (city p90 16.2). Outdoors the governor is fully engaged: cull
16 px, LOD x5, point-light lever 32–48 px. **The m3 GPU frame is 2–5 ms over 16.7 ms outdoors; CPU is not the
limit at m3.**

**m3 attribution (`m3_matrix3`, bench/matrix/m3_matrix3.txt; Δ ms vs baseline):**

| variant | approach_peak (21.93) | bridge (23.52) | city (23.02) |
|---|---|---|---|
| flat_frag | −8.30 | −8.09 | −7.74 |
| statics_off | −7.81 | −8.23 | −7.92 |
| discard_off | −7.10 | −6.52 | −4.27 |
| unlit_frag | −5.02 | −5.20 | −5.03 |
| no_normalmap | −2.57 | −4.26 | −5.20 |
| actors_off | −3.38 (79 draws, 46k tris) | −3.66 (85) | −3.90 (114) |
| lod_off | −3.15 | −3.04 | −2.76 |
| no_point_lights | −1.32 | −2.39 | −2.10 |
| blended_off | −0.42 | −0.74 | −1.72 |
| no_specular | −0.69 | −0.72 | −1.37 |
| terrain_off / sky_off / water_off | −0.70 / −0.36 / −0.15 | −0.60 / −0.56 / −0.07 | −0.41 / −0.55 / −1.04 |
| treelod_off / grass_off / particles_off | ≤ 0.23 | ≤ 0.14 | ≤ 0.23 |

- Actors are about 43 µs per draw (each skinned draw loads about a 3 KB bone palette into the default uniform
  buffer) versus about 10 µs per static draw.
- **T-ACTLOD (eef1276):** actors under 64 px tall skip their eye and translucent sub-draws. HARDWARE `actlod_on`
  vs `actlod_off` (actor_detail_px.txt 0), m3: −0.15 / −0.09 / −0.15 ms, −10 / −8 / −17 draws. Kept: there is no
  visible change at that size.
- nm_lod_250: −0.21 / −0.25 / −0.88 ms; meshlod_8: −0.74 / −0.56 / −0.43 ms. Small.
- **Conclusion:** no single lever closes the 2–5 ms m3 gap. Alpha-test discard is the largest (T-ATRIM trims only
  8–10 % of the cutout area, about 0.5 ms). Candidates to combine, each needing HARDWARE A/B:
  - actor mesh LOD / cheaper skinning (bone palette per draw), up to −1.5 ms;
  - coarser LOD blocks at m3, about −1 ms;
  - no specular at m3, −0.7 to −1.4 ms;
  - point-light cap 1, about −0.7 ms;
  - a cheaper cutout fragment path (per-vertex lit foliage at m3).

## 2026-12-09 — T-CHARS4: creature and beast-race animation, dragons (HOST only; HARDWARE pending)
Branch t3/add-creature-race-animations. Data: ~/OpenSK-Vita-data-chars4 (new paks below; every other pak is a symlink
to ~/OpenSK-Vita-data-skills, actors_npc_fix(_tex).osk to ~/OpenSK-Vita-data-introvis). All numbers are HOST
(osk-sim on the Mac) unless marked otherwise. No EMULATOR or HARDWARE runs were made.

**What changed.**
- One set table, `shared/include/osk/anim_sets.h` (45 rows), drives both `osk-anim builtin-list` (what to convert) and
  the engine's anim sets. Every skeleton the actor records use (41) has a set.
- Khajiit and Argonians use `skeletonbeast(_female).hkx`, an *extended* skeleton (`OSK_SKEL_F_EXTENDS`): the 99 human
  bones plus TailBone01..05 from skeletonbeast.nif, 104 bones. It plays the human clips; the tail follows its parent.
  The shared bones' NIF and HKX binds match exactly (0.000°, 0.000 units).
- Creature sets load on demand: asynchronous reads when the first actor of a skeleton spawns, freed 30 s after the
  last one despawns. Human and beast sets still load at init.
- actor_records: a levelled creature (LvlAnimalForestPredator → wolf / bear / sabre cat …) now gets the creature
  that its traits template picks for *that* placement (4,168 placements). Before, every placement of a base shared the
  first pick, so all forest predators were one species. AI packages still come from the placed base NPC
  (package_records). Creature skin ARMAs that include the head slot are kept (bear, falmer, draugr, giant bodies were
  being dropped), and a whole-body creature skin gives way to body armour only (draugr with only a helmet kept their
  body).
- Combat:
  - Predators attack: Skyrim's "Unaggressive + aggro radius + confidence ≥ Brave" (EncWolf: aggression 0, aggro
    flag, confidence 3). Deer, hares and goats stay passive (confidence 0).
  - Template chains follow TPLT 0x10 (AI data) and 0x04 (factions); before, the code wrongly used 0x02.
  - Race unarmed reach is in game units (wolf 64). Before, it was multiplied by fCombatDistance, so wolves "bit"
    from 9,024 units.
  - Actors spawned off-screen get one pose, and with it a combat capsule.
- Dragons: a scripted fight. Patrol circle → combat circle → hover breath (odd laps) or approach → land → on the
  ground, bite / ground breath / walk in → take off after 25 s or when the target is beyond 3,000 → repeat.
  - Death: the dragon falls if killed airborne (crash event), then plays the death clip. With the player within
    1,500 units after 2 s, the soul is absorbed: `dragonsouls`, a HUD message, and MQ104 stage 90 if MQ104 is running.
  - Breath: a 17° cone with 2,000 range, a tick every 0.25 s.
  - Anim events are sent to Papyrus registrations: DragonTakeoffEffect, DragonLandEffect, flightCrashLandStart.
  - The timings, radii and damage are [ASSUMED] (not taken from Skyrim's dragon behaviour graph).

**Placements per skeleton.** These come from the actor records: all worlds plus interiors, 10,512 placements. "Set
before" means main had an anim set for that skeleton. The clip columns come from the engine's set log
(`OSK_ACTOR_EAGER_SETS=1`, HOST). "topple" means there is no death clip: the actor tips over (Skyrim ragdolls
these). Walk and run speeds come from the clips' root motion. The dragon's walk and run are its flight clips.

| skeleton | races (placements) | all | Tamriel | interiors | set before | bones | idle | walk | run | turn | attack | stagger | death | clips KB |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| character/skeleton | Breton 384, BretonChild 1, BretonVampire 1, DA13Afflicted 21 … | 3663 | 1756 | 1444 | yes | 99 | 9.13 s | 82 u/s | yes 351 | yes | yes | yes | clip | 224 |
| female/skeleton_female | Breton 170, BretonChild 1, BretonChildVampire 1, BretonVampire 12 … | 1265 | 479 | 688 | yes | 99 | 9.13 s | 82 u/s | yes 351 | yes | yes | yes | clip | 98 (shared 5) |
| draugr/skeleton | Draugr 754, RigidSkeleton 108, SkeletonNecro 18 | 880 | 48 | 791 | yes | 84 | 9.53 s | 77 u/s | yes 339 | yes | yes | yes | clip | 93 |
| canine wolf/skeleton | C06WolfSpirit 4, Fox 376, Wolf 272 | 652 | 599 | 38 | yes | 50 | 4.40 s | 75 u/s | yes 563 | yes | yes | yes | clip | 86 |
| falmer/skeleton | Falmer 329 | 329 | 0 | 297 | **no** | 85 | 7.00 s | 100 u/s | yes 359 | yes | yes | yes | topple | 107 |
| deer/skeleton | Deer 164, Elk 143, WhiteStag 2 | 309 | 297 | 9 | yes | 42 | 3.33 s | 170 u/s | yes 833 | yes | yes | yes | topple | 61 |
| draugr/skeletons | Skeleton 286 | 286 | 82 | 200 | **no** | 84 | 9.53 s | 77 u/s | yes 339 | yes | yes | yes | clip | 5 (shared 8) |
| goat/skeleton | Goat 286 | 286 | 271 | 13 | yes | 56 | 3.33 s | 62 u/s | yes 360 | yes | yes | yes | topple | 112 |
| ambient/hare/skeleton | Hare 279 | 279 | 272 | 0 | yes | 32 | 6.67 s | 63 u/s | yes 200 | yes | no | no | topple | 29 |
| frostbitespider/skeleton | FrostbiteSpider 132, FrostbiteSpiderGiant 8, FrostbiteSpiderLarge 101 | 241 | 41 | 179 | **no** | 71 | 10.00 s | 85 u/s | yes 300 | yes | yes | yes | clip | 179 |
| bear/skeleton | BearBlack 71, BearBrown 106, BearSnow 63 | 240 | 219 | 13 | **no** | 76 | 3.00 s | 60 u/s | yes 638 | yes | yes | yes | clip | 92 |
| mudcrab/skeleton | Mudcrab 235 | 235 | 228 | 7 | yes | 40 | 6.67 s | 73 u/s | yes 146 | yes | yes | yes | topple | 100 |
| skeever/skeleton | Skeever 191, SkeeverWhite 7 | 198 | 42 | 150 | **no** | 68 | 2.00 s | 37 u/s | yes 488 | yes | yes | yes | topple | 96 |
| dwarvenspider/skeleton | DwarvenSpider 169 | 169 | 0 | 169 | **no** | 41 | 3.33 s | 100 u/s | yes 300 | yes | yes | yes | topple | 53 |
| sabrecat/skeleton | SabreCat 97, SabreCatSnowy 47 | 144 | 140 | 3 | **no** | 64 | 15.97 s | 113 u/s | yes 490 | yes | yes | yes | topple | 237 |
| troll/skeleton | TrollFrost 80, Troll 59 | 139 | 99 | 34 | yes | 56 | 3.00 s | 100 u/s | yes 270 | yes | yes | yes | topple | 103 |
| draugr/skeletonf | DraugrMagic 13, Draugr 113, Skeleton 1 | 127 | 5 | 109 | **no** | 84 | 9.53 s | 77 u/s | yes 339 | yes | yes | yes | clip | 5 (shared 8) |
| horker/skeleton | Horker 127 | 127 | 123 | 1 | **no** | 36 | 3.33 s | 33 u/s | yes 83 | yes | yes | yes | clip | 82 |
| slaughterfish/skeleton | Slaughterfish 103 | 103 | 95 | 7 | **no** | 32 | 10.00 s | 180 u/s | yes 360 | yes | yes | yes | topple | 161 |
| ambient/chicken/skeleton | Chicken 97 | 97 | 94 | 0 | yes | 33 | 6.67 s | 35 u/s | yes 252 | yes | no | no | topple | 72 |
| chaurus/skeleton | Chaurus 53, ChaurusReaper 30 | 83 | 11 | 66 | **no** | 37 | 6.67 s | 86 u/s | yes 350 | yes | yes | yes | clip | 119 |
| horse/skeleton | CartHorse 13, Horse 70 | 83 | 82 | 1 | yes | 53 | 4.00 s | 125 u/s | yes 455 | yes | yes | yes | topple | 117 |
| dwarvenspherecenturion/skeleton | DwarvenSphere 81 | 81 | 0 | 79 | **no** | 61 | 2.00 s | 192 u/s | yes 384 | yes | yes | yes | topple | 25 |
| icewraith/skeleton | IceWraith 61, MagicAnomaly 10 | 71 | 58 | 11 | **no** | 19 | 3.33 s | 320 u/s | yes 959 | no | yes | yes | topple | 54 |
| character/skeletonbeast | Argonian 23, Khajiit 39 | 62 | 19 | 35 | **no** | 104 | 9.13 s | 82 u/s | yes 351 | yes | yes | yes | clip | 7 (shared 8) |
| dragon/skeleton | Alduin 5, Dragon 53, UndeadDragon 1 | 59 | 49 | 2 | yes | 84 | 1.00 s | 1536 u/s | yes 4608 | yes | yes | yes | clip | 585 |
| giant/skeleton | C00GiantOutsideWhiterun 1, Giant 38 | 39 | 33 | 1 | **no** | 80 | 8.33 s | 62 u/s | yes 415 | yes | yes | yes | clip | 159 |
| hagraven/skeleton | Hagraven 34 | 34 | 12 | 21 | **no** | 84 | 8.13 s | 68 u/s | yes 116 | yes | yes | yes | topple | 277 |
| witchlight/skeleton | Witchlight 33 | 33 | 21 | 6 | **no** | 2 | 6.00 s | 80 u/s | no | no | yes | yes | topple | 6 |
| spriggan/skeleton | SprigganMatron 13, Spriggan 19 | 32 | 11 | 4 | **no** | 61 | 3.43 s | 65 u/s | yes 359 | yes | yes | yes | clip | 113 |
| female/skeletonbeast_female | Argonian 9, Khajiit 19 | 28 | 11 | 14 | **no** | 104 | 9.13 s | 82 u/s | yes 351 | yes | yes | yes | clip | 7 (shared 8) |
| mammoth/skeleton | Mammoth 23 | 23 | 23 | 0 | **no** | 49 | 5.00 s | 62 u/s | yes 400 | yes | yes | yes | clip | 163 |
| dwarvensteamcenturion/skeleton | DwarvenCenturion 20 | 20 | 0 | 15 | **no** | 25 | 0.33 s | 96 u/s | yes 192 | yes | yes | yes | clip | 50 |
| canine dog/skeleton | DA03BarbasDog 1, DogCompanion 2, Dog 12, MG07Dog 4 | 19 | 4 | 11 | yes | 50 | 4.40 s | 80 u/s | yes 563 | yes | yes | yes | clip | 43 (shared 6) |
| cow/skeleton | Cow 16 | 16 | 14 | 1 | yes | 44 | 7.33 s | 65 u/s | yes 525 | yes | yes | yes | clip | 82 |
| dragonpriest/skeleton | DragonPriest 14 | 14 | 2 | 9 | **no** | 82 | 4.00 s | 80 u/s | yes 300 | no | yes | yes | clip | 136 |
| atronachfrost/skeleton | AtronachFrost 11 | 11 | 3 | 6 | **no** | 20 | 3.33 s | 71 u/s | yes 325 | yes | yes | yes | topple | 45 |
| werewolfbeast/skeleton | WerewolfBeast 11 | 11 | 0 | 10 | **no** | 88 | 9.13 s | 70 u/s | yes 303 | no | yes | yes | clip | 160 |
| wisp/skeleton | Wisp 11 | 11 | 7 | 2 | **no** | 52 | 3.33 s | 80 u/s | yes 240 | yes | yes | yes | clip | 77 |
| atronachflame/skeleton | AtronachFlame 7 | 7 | 2 | 2 | **no** | 44 | 2.67 s | 112 u/s | yes 500 | yes | yes | yes | clip | 62 |
| atronachstorm/skeleton | AtronachStorm 6 | 6 | 0 | 4 | **no** | 33 | 3.00 s | 80 u/s | no | no | yes | yes | topple | 126 |

- 2,530 placements (960 of them in Tamriel) sit on the 27 skeletons that had no set on main. T-CHARS3 counted 1,407
  rejected placements with the old records, where levelled creatures collapsed onto one pick.
- **Engine census, Tamriel init (HOST):**
  - before (skills data): 5,252 placements, 41 sets, 2,425 without skeleton/clips, 731 scheduled, 3,873 KB.
  - after (chars4 data): 5,252 placements, 4 sets resident at init (337 KB), **0 without skeleton/clips**, 731
    scheduled, 3,035 KB.
- **Spawn checks (HOST, `OSK_ACTOR_DUMP`):**
  - Khajiit caravan at Windhelm: Ma'dran, Ma'jhad and Ra'zhinda on the 104-bone beast skeletons, meshes 5/5,
    0 unmapped bones.
  - Giant camp in Bleakwind Basin: 2 giants, 3 mammoths, a sabre cat, a wolf and a hare, all meshes 1/1, 0 unmapped.
  - South of Riverwood: 4 wolves, a deer and a hare.
  - Draugr 0xD8699 and 0x10DE94 south-west of Windhelm: meshes 2/2.
- **Wolves (HOST, `OSK_AUTOCOMBAT`, 11500 −52500):** 2 wolves engage, bite (4.1 damage taken), take hits and die
  with their death clip. The combat log shows "hostile 3", "kills 2".
- **Dragon, MQ104 Mirmulnir 0x5A6CA (HOST):** the ref is quest-disabled at game start, so it was enabled with
  `OSK_ACTOR_ENABLE=5A6CA`.
  - The full cycle was seen: circle, hover breath (2.3 damage per tick to the player), approach, land at 7766
    −37694, ground breath and bite, take off.
  - `OSK_NPC_HEALTH_MUL=0.1`: player hits killed it on the ground, the death clip played, and "soul absorbed"
    followed.
  - `OSK_ACTOR_KILL=5A6CA:400/500`: an airborne kill gives state 10 (fall), then crash, then dead.
  - MQ104 run (`OSK_QUEST_SET=2610C:10`, `OSK_AUTOCOMBAT`, `OSK_ACTOR_KILL=5A6CA:1000` while the dragon was on the
    ground in bite range of the player): state 9 → 11 (dead) → 12, "soul absorbed", "MQ104 stage 90 (dragon soul
    absorbed): set", then MQ104 objectives 30 completed and 40 ("Report back to Jarl Balgruuf") / 50 displayed.
  - DragonActorScript has 0 receivers (the script is not bound to placed refs in this engine), hence the C-side
    soul / stage-90 fallback.
  - The dragon set has 10/10 fight clips (ground idle and walk, land, takeoff, inhale and breath, hover inhale and
    breath, tail, air death).

**Memory.**
- New paks in ~/OpenSK-Vita-data-chars4:

  | pak | bytes | contents |
  |---|---|---|
  | anims_chars4.osk | 3,691,286 | 41 skeletons plus the creature and beast clips (osk-anim builtin-list "sets"). 219 clips, 393.8 s; worst body rotation error 2.12°. |
  | actor_records.osk | 1,546,007 | Regenerated by this branch's converter. Replaces the introvis 1,565,847 B pak: per-placement creature looks, creature skin bodies; ASCH/PACK the same as without the creature pick (1,273 scheduled actors, 1,777 packages). |
  | actors_chars4.osk | 8,463,797 | 41 creature skin meshes missing from actors/actors_npc/actors_npc_fix. |
  | actors_chars4_tex.osk | 7,667,342 | 42 textures, `--cap hero=512`; 28.8 MB uncapped. |
  | actors_chars4_static.osk | 245,087 | wisp, ebony warhammer, falmer longsword attachments. |

  Total 21.6 MB on ux0. The engine mounts all five optionally.
- Resident memory:
  - Init: 3,035 KB tracked in Tamriel, down from 3,873 KB, because creature sets are no longer loaded at init.
  - On demand, the clips and skeleton of each set while it is in use: dragon 585 KB, hagraven 277, sabre cat 237,
    frostbite spider 179, mammoth 163, werewolf 160, giant 159, wolf 86, hare 29 (full list in the table).
  - With every set loaded at once: 4,429 KB.
  - mem_main_used_kb, giant camp route: 46,238 → 46,823 KB (+585 KB).
- Static memory, Vita build (arm-vita-eabi-size, engine/actor/actor.c vs main):
  - .bss 119,940 → 203,372 B (+83 KB): MAX_SETS 16 → 48, clips per set 8 → 18, dragon fields.
  - .text 59,434 → 89,193 B (+30 KB).

**CPU (HOST, route CSVs, 601 frames, fixed views).** Routes (scratchpad, not committed): `free` mode with a fixed
waypoint, 20 s after an 8 s warm-up. Columns are actor_update_us and actor_anim_us.

| route | data | active / visible actors | actor_update_us mean (p95) | actor_anim_us mean (p95) |
|---|---|---|---|---|
| giant camp 700 2900 −5500 | skills | 8 / 2, creatures unanimated | 92 (107) | 0 (0) |
| giant camp | chars4 | 8 / 2–3 | 93 (121) | 4 (5) |
| wolves 11500 −52300 700 | skills | 6 / 2 | 92 (108) | 2 (4) |
| wolves | chars4, run 1 | 6 / 2 | 282 (503); max 3.6 ms, 5 frames over 1 ms | 6 (14) |
| wolves | chars4, runs 2 and 3 | 6 / 2–4 | 90 (108), 87 (105) | 2.4 |
| Khajiit caravan (beast skeletons) | chars4 | 12 / 6 | 66 (109) | 10 (13) |
| Whiterun market (humans, reference) | chars4 | 17 / 6 | 213 (554) | 38 (94) |

- Wolves run 1 was taken under a host load average of about 8. It did not reproduce in two reruns.
- Per actor, creatures and beast races cost the same as or less than humans: update ≈ 5–15 µs per active actor
  (market 12.5); anim ≈ 2.5–4 µs per animated actor (market 7.6).
- The dragon's extra per-frame work is the overlay clip sample plus 0–2 terrain-height queries and a breath cone test
  every 0.25 s. PREDICTED small; it was not isolated.

**Known limits.**
- The tail rides its parent bone in the bind pose: no tail sway clip.
- There is no ragdoll: 18 sets have no death clip and topple (11 of them new: falmer, skeever, dwarven spider, sabre cat, slaughterfish, dwarven sphere, ice wraith, hagraven, witchlight, frost and storm atronach).
- Werewolf, dragon priest, ice wraith, witchlight and storm atronach have no turn clip. Witchlight and storm
  atronach have no run clip.
- DragonActorScript / MQKillDragonScript are not bound to placed refs. The soul absorb and MQ104 stage 90 are done in
  C (app.c cb_dragon) instead.
- Outdoor dragons other than quest dragons stay disabled until their lair quest enables them, as in Skyrim. So the
  HARDWARE matrix has no dragon pose (on HOST it needs `OSK_ACTOR_ENABLE`).
- Dragon numbers are [ASSUMED]: 1,700 circle radius, 1,000 altitude, 900 u/s flight, breath 2,000 range / 17°,
  25 s on the ground.

**HARDWARE (lead).** bench/matrix/chars4_matrix.txt: `shots 1`, poses wolves / giant_camp / khajiit / draugr,
variant actors_off. HOST check of the poses: 4, 3, 6 and 3 target actors visible.

```
OSK_DATA=~/OpenSK-Vita-data-chars4 scripts/vita_auto.sh --no-routes \
    --pak anims_chars4.osk --pak actor_records.osk --pak actors_chars4.osk --pak actors_chars4_tex.osk \
    --pak actors_chars4_static.osk --file "gpu_matrix.txt=$(cat bench/matrix/chars4_matrix.txt)" --tag chars4
# routes as usual (actor_update_us / actor_anim_us columns), same paks already staged:
scripts/vita_auto.sh --no-build --no-matrix --tag chars4_routes
```

**HOST:** ctest 77/77 (new test_anim_chars4; test_quest gains the creature hostility rules). The Vita build passes.

## m3 frame pacing, base vs combo, and T-PARDBG (HARDWARE, 2026-12-09)

Routes at quality m3, GPU sampling off. Late = frame > 17.5 ms. Dirs: `bench/hardware/engine_20261209_2144_3d26f3c_m3_base`, `..._2149_3d26f3c_m3_combo`, `..._2156_56c0e0a_pardbg_check`, `..._2201_56c0e0a_m3_combo2`.

| route | m3 base | combo (serial prep, invalid) | combo2 (T-PARDBG) |
|---|---|---|---|
| riverwood_approach | 55/1321 | 28 | 20 |
| riverwood_bridge_idle | 29/1801 | 12 | 8 |
| riverwood_interior | 1/1321 | 1 | 1 |
| riverwood_walk | 0/841 | 1 | 1 |
| riverwood_whiterun_flythrough | 37/1621 | 41 | 33 |
| whiterun_city | 240/1441 (17%) | 261 | 189 (13%) |
| whiterun_plains_vista | 1/1201 | 1 | 1 |
| **total** | **363/9547 (3.8%)** | 345 | **253 (2.6%)** |

- Combo is `quality.txt=m3 pl=1 meshlod=8` plus `gfx_dbg_flags.txt=8000` (no specular). No run had a frame over 34 ms; the worst was 33.4.
- **Finding:** any `g_gfx.dbg` bit forced the serial submit prep. In the first combo run `par_prep` was 0, and city late frames became CPU-bound: cpu 17.7 ms, `sort_prep_us` 4.2 ms at 971 draws, `gfx_wait` 0.2 ms. Every earlier frame-pacing A/B that used a dbg flag was skewed the same way. The GPU-timed matrix runs are unaffected.
- **T-PARDBG (56c0e0a):** the remap is synced on the game thread. Workers only read it, and items whose variant was not built yet defer to the game thread. `gfx_par_prep.txt=2` gave 0 mismatches on all 7 routes (that mode runs both paths, so its pacing is not meaningful).
- **City remaining:** base late frames are GPU-bound (`gfx_wait` p50 19 ms). At the market end, `gov_kept_ms` is 35 ms with every lever at max, at 970 draws and 400 k tris. This is the T-NEON target.
- Next: promote no-specular from a dbg flag to a quality key once the T-NEON plan lands.
## 2026-12-09 — T-QUEST5: natural main-quest progression, words of power, shouts (HOST only)
No emulator or hardware run. Data: `~/OpenSK-Vita-data-quest5/` holds links only, with no new paks:
- records.osk comes from the skills data;
- navmesh.osk is the full-world navmesh (6,780 cell payloads), used by the replay bot on HOST.

Base = ae636c7 (T-SKILLS merge) on the same data.

**Census, HOST.** `bench/script/quest_census.py`, the same 310 quests, 150,000-frame cap, 5 jobs.

| family | quests | completed (base → after) | nothing forced | natural | dialogue | forced (base → after) |
|---|---|---|---|---|---|---|
| BQ | 4 | 0 → 0 | 0 → 0 | 4 → 4 | 0 → 0 | 0 → 0 |
| CR | 20 | 13 → 13 | 0 → 0 | 46 → 46 | 0 → 0 | 54 → 54 |
| DA | 48 | 22 → 22 | 3 → 2 | 93 → 100 | 63 → 66 | 142 → 132 |
| DBSideContract | 12 | 12 → 12 | 0 → 0 | 4 → 4 | 0 → 0 | 44 → 44 |
| Favor | 26 | 12 → 12 | 1 → 1 | 42 → 42 | 30 → 30 | 67 → 67 |
| Freeform | 79 | 30 → 30 | 10 → 11 | 38 → 43 | 122 → 125 | 103 → 89 |
| MGR | 26 | 22 → 22 | 2 → 2 | 17 → 17 | 25 → 25 | 59 → 59 |
| MQ | 45 | 19 → 19 | 3 → 3 | 261 → 293 | 73 → 79 | 141 → 117 |
| MS | 41 | 18 → 18 | 4 → 4 | 82 → 96 | 88 → 91 | 83 → 63 |
| TGR | 9 | 7 → 7 | 0 → 0 | 17 → 20 | 2 → 2 | 47 → 44 |
| **total** | 310 | 155 → 155 | 23 → 23 | | | **740 → 669** |

- 27 quests force fewer stages:
  - MQ105 28 → 11;
  - MS06Start 7 → 1;
  - FreeformRiften11 6 → 0;
  - MS14 9 → 4;
  - MQ201Malborn 6 → 2;
  - DA07 12 → 9;
  - DA10 10 → 7;
  - MQ201 5 → 2 (but now at the frame cap);
  - MQ104 16 → 17, but it now completes (it was at the frame cap).
- 5 quests force more:
  - DA07intro 0 → 1: not a real regression. Trigger 000b1403 (defaultSetStageOnEnter) lists Madena, Silus and the
    player (TriggerActor3 = 0x7). Before, ref scripts never got OnInit, so the target total stayed 0 and Madena
    walking in set stage 7 alone. Now all three must be inside, as in the game, and the bot is not there.
  - DA11IntroScene 1 → 2: also from ref OnInit. With OnInit switched off it goes back to 1. Not traced further.
  - MQ202 1 → 2: the extra stage is MQ203 30, forced because MQ202 waits on it (cold start). In the chain MQ202
    forces 1.
  - DA03 6 → 7: stage 75 has no static setter. Before, it was skipped; not root-caused.
  - MQ104 (above).
- Intermediate builds:
  - a1: 658, but with 7 quests at the frame cap. Logical walkers took multi-hop door routes, and MQ302's scenes timed
    out. Walkers went back to one hop.
  - a2: 689;
  - a3 (Activate fix): 676. Setters for any stage ahead made MS04 0 → 1 and DA15 2 → 4. Setters in another space were
    then limited to the next 3 stages, which gave a4 / final: 669.

**Main-quest chain, HOST.** `quest_census.py --chain MQ101,...,MQ305`, 8,000,000-frame cap, `--walk-speakers`. One
replay plays the whole main quest. The base binary takes only 4 `--then` segments, so its chain ends at MQ104. For
MQ105 onward the base column is the cold census (each quest started directly). Values are natural / dialogue /
forced.

| quest | base chain | base cold census | after chain | after cold census |
|---|---|---|---|---|
| MQ101 | 87 / 0 / 0 | 87 / 0 / 0 | 98 / 0 / 0 | 98 / 0 / 0 |
| MQ102A | 11 / 4 / 0 | 7 / 3 / 0 | 10 / 6 / 0 | 7 / 3 / 0 |
| MQ102 | 9 / 7 / 0 | 2 / 4 / 0 | 8 / 8 / 0 | 2 / 4 / 0 |
| MQ103 | 9 / 5 / 0 | 7 / 0 / 3 | 9 / 5 / 0 | 7 / 0 / 3 |
| MQ104 | 14 / 3 / 9 | 0 / 4 / 16 (frame cap) | 19 / 7 / **0** | 0 / 9 / 17 |
| MQ105 | — | 10 / 3 / 28 | 25 / 6 / 11 | 23 / 6 / 11 |
| MQ106 | — | 1 / 8 / 3 (frame cap) | 11 / 12 / 5 | 3 / 7 / 2 (frame cap) |
| MQ201 | — | 4 / 2 / 5 | 6 / 8 / 2 | 10 / 2 / 2 (frame cap) |
| MQ202 | — | 3 / 4 / 1 | 5 / 6 / 1 | 3 / 4 / 2 |
| MQ203 | — | 5 / 3 / 2 (frame cap) | 13 / 6 / 2 | 5 / 3 / 2 (frame cap) |
| MQ204 | — | 2 / 7 / 2 | 9 / 16 / 2 | 2 / 7 / 2 |
| MQ205 | — | 0 / 3 / 1 | 0 / 4 / 3 | 0 / 3 / 1 |
| MQ206 | — | 27 / 0 / 2 | 26 / 0 / 2 | 27 / 0 / 2 |
| MQ301 | — | 4 / 8 / 2 | 2 / 6 / 10 | 3 / 8 / 2 |
| MQ302 | — | 24 / 4 / 2 | 2 / 1 / 0 | 24 / 2 / 2 |
| MQ303 | — | 10 / 2 / 7 | 4 / 0 / 12 | 10 / 2 / 7 |
| MQ304 | — | 1 / 4 / 3 | 0 / 0 / 26 | 0 / 4 / 3 |
| MQ305 | — | 11 / 0 / 2 | 0 / 0 / 19 | 11 / 0 / 2 |

- The chain completes all 18 quests, with 95 stages forced in total. Two runs of the final build gave the same table.
- MQ101 → MQ104 now has 0 forced stages; the gate (MQ101 → MQ103 at 0 forced) holds.
- MQ104B is not a quest in Skyrim.esm (the census lists MQ101DragonAttack, MQ105Ustengrav and others, but no
  MQ104B).
- The chain is worse than the cold census from MQ301 onward. MQ301 waits on MQ302 (Season Unending), so MQ301's
  dialogue stalls and MQ302 / MQ303 are forced through the dependency. The bot never reaches Sovngarde, so MQ304 /
  MQ305 force almost every stage. The cold census starts each quest next to its speakers.
- MQ105 in the chain:
  - stage 90 is forced (Greybeard phantoms; see the targets not done below);
  - 10 'F' stages follow from MQ106 stage 20 being forced (MQ105 waits on it). The bot activates 0003fb03 at the
    Sleeping Giant, but the stage is not set.
  - Stages 15, 20 (Einarth's trigger, through the front doors), 82 / 85 (equip shout) and 100–140 (shouts, Whirlwind
    Sprint) are now natural.
- Frames, final chain: avg 7.8 µs, p99 23, max 4,352.
  - One earlier run of the same build had a single 90.9 ms frame. It did not come back on a re-run.
  - Quest-update peaks of 40–52 ms happen when the bot leaves an interior. They are the replay's navmesh path hook
    for logical walkers (`replay_path` → `osk_navpath_find`, sampled with `sample`). That is HOST tool work, left
    out of frame µs, and the same in a3.

**Root causes fixed: engine (would block a real player):**
1. **Words of power / shouts did not exist in quest state.** Added TeachWord / UnlockWord / IsWordUnlocked,
   AddSpell / RemoveSpell / HasSpell, AddShout / RemoveShout / EquipShout / GetEquippedShout / IsEquipped, and
   Spell.Cast, stored in the saved KV store. MQ104 100 and MQ105 82 / 85 / 100–140 now progress in the chain.
   MQ206 180 (Dragonrend) is not set in the chain, which goes 140 → 200.
2. **No magic events.** OnSpellCast, OnMagicEffectApply (target and its aliases) and OnObjectEquipped (shout) are
   sent:
   - from the app: magic hooks cast / effect and menu equip;
   - from the replay bot.

   The app's equipped shout uses the quest's unlocked words (0 words → no shout).
3. **ModObjectiveGlobal** only modded the global. It now completes or redisplays the objective and returns
   "reached" (MQ105's phantom count).
4. **Ref scripts never got OnInit.** DragonActorScript stayed in the empty state, so a dragon's death never absorbed
   its soul (MQ104 / MQ106). defaultOnEnter triggers counted 0 targets (see DA07intro above). The "use script"
   template flag is now honoured: Mirmulnir runs the dragon template's script.
5. **Activate(akActivator, true)** sent OnActivate, so DefaultNoFollowDoorScript and Activate called each other
   forever (DA16 / DBSideContract: 2.6 billion instructions in one replay). The default-processing-only form no
   longer sends OnActivate.
6. **Door graph.** `osk_quest_door_route` routes through up to 8 door hops (cached BFS over spaces). Logical walkers
   keep one hop: multi-hop walking made MQ302's scenes time out.
7. **Hostility / engagement:** template flags, alias factions and engaged actors, for quest fights (MQ104,
   MQ106).
8. **Natives:** GetActorValuePercentage, GetFlyingState, SetAllowFlying, Cell.IsInterior, GetWorldSpace,
   GetNthLinkedRef, Math.Abs / Floor / Ceiling / Sqrt / Pow.

**Root causes fixed: replay bot only (the bot played badly):**
- It picks the door by navmesh path cost. MQ105 now takes High Hrothgar's front doors, which the Einarth trigger
  needs.
- It shouts at a stall: it equips the first known shout and shouts at alias actors within 1500 units, at most 6
  times per shout per stage.
- `--walk-speakers` walks to every speaker (chain only); `--then` takes up to 24 segments; `--chain` mode in
  quest_census.py.
- Setters in another space are used only for the next 3 stages (MQ105 went to Ustengrav for stage 180 while at
  stage 30). A setter in the bot's own space is used past that only when the next 3 stages have none (MS04; MQ203
  in the chain).
- It fights actors that engage it.

**Gates.**
- Chain MQ101 → MQ103: 0 forced (MQ104 too).
- `ctest --test-dir build/host`: 76 / 76 pass. New tests:
  - quest_test: door BFS, templates / hostility, words / spells / equip events, save / load;
  - magic_test: cast / effect hooks, 0-word shout.
- `cmake --build build/vita` compiles (no strcasestr or other non-newlib calls).

**Quest CPU, HOST.** µs per frame; 3 alternating runs per build; minimum of the average / p99 / max. Load average
about 8 (other sessions running). Base = ae636c7.

| Case | Base: avg / p99 / max | After: avg / p99 / max |
|---|---|---|
| Chain MQ101 → MQ103 (600k frames) | 7.2 / 23 / 643 | 7.9 / 25 / 701 |
| MQ105 | 6.6 / 27 / 663 | 6.5 / 23 / 898 |
| Favor104 | 6.1 / 25 / 966 | 6.2 / 25 / 844 |
| MS05 | 5.9 / 22 / 663 | 6.1 / 23 / 662 |
| MS13 | 6.2 / 25 / 653 | 6.5 / 25 / 637 |

- Single quests are within 0.3 µs of base.
- The chain is +0.7 µs/frame. Both builds reach the same stages, but the after build simulates more:
  - logical moves +12%;
  - condition evaluations +7%;
  - Papyrus instructions +15% (OnInit now runs, and more packages);
  - 2 more objectives shown.

  The rise matches that extra work.

**Targets not done (measured):**
- MQ105 stage 90: the Greybeards summon phantoms (UseMagic packages with summon spells), and the player shouts them
  down. Summons are not modelled, and UseMagic spell inputs are not in quest_ai.osk. The rest of the path is in
  place: OnMagicEffectApply on the phantom alias, then IncrementPushTargetCount, then ModObjectiveGlobal. Stage 90
  stays forced.
- MQ106 dragonHitByShout: HasKeyword(MagicShout) on a magic effect. form_keywords does not read MGEF keywords.
- The app loads only Unrelenting Force. Whirlwind Sprint and Dragonrend exist only as quest state; the app cannot
  cast them.
- MQ301 → MQ305 in the chain (Season Unending dependency, Sovngarde travel) and MQ106 stage 20 (activation without
  the stage), as above.
- WE01 scene 0001DD0A ends and restarts every frame (also in base).

**PREDICTED HARDWARE.** Not measured. The steady-state quest cost is unchanged per unit of work (about 6–8 µs HOST),
so roughly 40–80 µs on the Vita. The app's new per-frame work is one shout-word resync every 30 frames (a KV lookup
per word).

## T-CHARS4 + T-QUEST5 on HARDWARE (build 6393348, 2026-12-09)

The 5 T-CHARS4 paks were uploaded with `--upload` (21.6 MB). Do not use `OSK_DATA=~/OpenSK-Vita-data-chars4 --pak`: its symlinked full-world paks differ from the Vita's slice set, and vita_auto then wants to upload 1.3 GB.

**Matrix:** `bench/hardware/engine_20261209_2212_6393348_chars4`. Shots are in ~/OpenSK-Vita-shots/ and not committed.

| pose | GPU ms | actors_off Δ | draws | CDRAM KB |
|---|---:|---:|---:|---:|
| wolves | 8.65 | −0.90 | 121 | 49,195 |
| giant_camp | 12.64 | −1.81 | 265 | 75,624 |
| khajiit | 9.44 | −3.88 (107 actor draws) | 162 | 90,961 |
| draugr | 8.37 | −1.48 | 107 | 91,199 |

- The log confirms creature anim sets load on demand: chicken, cow, dog, mudcrab, wolf, deer, hare, mammoth, giant and draugr (m/f).
- At init: 5,252 placements, 0 without a skeleton or clips.
- **Seen in the shots:**
  - Khajiit caravan: beast heads and tails render.
  - Giant camp: giants, mammoth and sabre cat present.
  - Wolf in the distance.
  - Skeleton-race draugr fine.
- **Defects:**
  1. One draugr renders in a twisted pose. Suspect the female draugr set (skeletonf.hkx, "8 clips shared" from the male set), i.e. clip sharing across skeletons.
  2. Outside the Riverwood–Whiterun slice, the terrain shows LOD-quality patches with hard edges. The Vita still holds the slice data set: world_tamriel.osk is 6.1 MB vs 11.0 MB for the full world, and textures/meshes are slice-only too. The full world needs a USB stage (scripts/stage_vita_hw.sh).

**Routes (m3, GPU sampling off), late > 17.5 ms:**

| route | late frames |
|---|---:|
| riverwood_approach | 39/1321 |
| riverwood_bridge_idle | 2/1801 |
| riverwood_interior | 1 |
| riverwood_walk | 0 |
| riverwood_whiterun_flythrough | 37 |
| whiterun_city | 231/1441 |
| whiterun_plains_vista | 1 |
| **total** | **311/9547 (3.3%)** |

- Before this build, at the m3 base, the total was 363.
- quest_ms p50 dropped from about 0.55 ms to 0.06–0.14 outdoors (0.5 in Riverwood interior and walk).
- No frame over 34 ms.
## 2026-12-09 — T-NEON: GPU-gap review, ARM NEON CPU skinning, actor point-light culling, fast_frag (HOST / PREDICTED; pending HARDWARE)

**Ranked plan to close the 2–5 ms m3 GPU gap at native 960×544 (PREDICTED from HARDWARE `m3_matrix3` attribution):**

| # | Optimization | PREDICTED GPU Δ (ms) | Visual impact | Status |
|---|---|---|---|---|
| 1 | Skinned-actor point-light sphere culling (`actor_pl_cull.txt` / `OSK_ACTOR_PL_CULL`) — `gfx_resource.c:775` forced `sphere[3] = -1` on all skinned draws, sending 79–114 draws/frame to `_pl2`/`_pl4` whenever any light is active | −0.8 to −1.5 (approach −0.8, bridge −1.4, city −1.1) | None (bit-identical) | **Implemented (default OFF)** |
| 2 | ARM NEON job-worker CPU skinning (`cpu_skin.txt` / `OSK_CPU_SKIN`) — skins non-MSN submeshes (exploiting `actors_npc.osk` 73.4% 1-bone / 17.6% 2-bone sparsity) into a 4.5 MiB uncached MAIN ring (0 B CDRAM) and draws with static `uDraw[8]` (`litnm_v` 34 vs 106 VS instr, 128 B vs 3,136 B UB) | −0.9 to −1.5 on top of #1 (approach −0.9, bridge −1.1, city −1.4) | None (<0.5 mm quant) | **Implemented (default OFF)** |
| 3 | Trimmed normal-map fragment twins (`fast_frag.txt` / `OSK_FAST_FRAG`) — drops per-pixel `normalize(nm*2-1)` (matching `lodmsn_f`) and `normalize(vHalfTS/SS)`: `litnm_f` 17→14 (temps 2→0), `litnm_spec_f` 23→19 (4→2), `litnm_pl2_f` 37→34 (4→2), `*_ss_f` 34→28 / 35→29 | −0.4 to −1.0 (approach −0.4, bridge −0.7, city −1.0) | Negligible | **Implemented (default OFF)** |
| 4 | Distant LOD block triangle reduction (`lod_off` is −2.76 to −3.15 ms; 163–202k tris/f) — separate `lodblk_lod_px` + tighter `m3` `lod_switch_cells` | −0.6 to −1.0 | Minimal (far horizon) | Plan |
| 5 | Single-light `_pl1` shader specialization + `foliage_nosoft_v` (45k/80k foliage verts at bridge lack `OSK_MAT_SOFT_LIGHT`; 55→46 VS instr) | −0.5 to −0.9 | None | Plan |
| 6 | Raise T-M2 instancing cap `inst_max_tris` 256→1024 + offline same-ref submesh merge | −0.3 to −0.5 | None | Plan |
| 7 | Distance-only specular drop (>1500 u) + governor alpha-test cost term (`at_us`) | −0.3 to −0.6 | Very low | Plan |
| 8 | NEON software occlusion against terrain + Whiterun city walls (not effective on pine foliage) | −0.4 to −0.8 (`city`), −0.2 (`bridge`), ~0 (`approach_peak`) | None | Plan |
| — | Opaque front-to-back sorting (rejected: TBDR HSR makes opaque order 0.0 ms and breaks state/instancing) | 0.0 / regression | — | Rejected |

**CPU hot spots (review):** `engine/quest/quest.c` `osk_q_refl` 8-entry memo thrashes across 96 AI actors / cell enable scans (`ref_enable_state` / `osk_quest_ref_disabled` = ~0.5 ms on Vita); `engine/world/world_enable.c` `we_update` rescans cells every 30 frames without a quest enable generation counter; `engine/anim/anim.c` `osk_anim_blend` and `osk_anim_skin_matrices` are scalar; `engine/world/cull.c` does two NEON→ARM `vget_lane_u64` transfers per visible 4-sphere group.

**HOST test & microbenchmark results (macOS arm64, AppleClang, `ctest --preset host` 77/77 pass):**
- `test_gfx_cpuskin` (HOST): NEON vs scalar reference **max_pos_diff = 0 LSB, max_nrm_diff = 0 LSB, max_tan_diff = 0 LSB**; ground-truth float32 skinning + `uDraw[8]` clip parity **max_pos_err = 0.0326 u (<0.5 mm even at ±1200 u giant scale), max_nrm_err = 0.0047**; `osk_actor_pl_sphere_hit` unit tests PASS.
- `test_gfx_cpuskin` microbenchmark (HOST, 40,000 verts, 73/18/7/2% 1/2/3/4-bone):
  - Normal-mapped (`tan=1`): NEON **243.7 µs (164.1 Mv/s)** vs scalar **491.3 µs (81.4 Mv/s)** (**2.02×**).
  - Lit-only (`tan=0`): NEON **153.9 µs (259.8 Mv/s)** vs scalar **317.6 µs (125.9 Mv/s)** (**2.06×**).
- `osk-sim` (`OSK_QUALITY=m3`, `OSK_ACTOR_PL_CULL=1 OSK_CPU_SKIN=1 OSK_FAST_FRAG=1`, 149 frames, HOST):
  - `approach_peak` (`plights 1`, 400 draws): `skinned 48.3/f`, `actor_pl_culled 48.3/f` (100%), `cpu_skin 29.2 draws / 14,221 verts / 459.9 µs/f`, `fast_frag 250.6/f` (62.7%).
  - `bridge` (`plights 1`, 348 draws): `skinned 38.0/f`, `actor_pl_culled 38.0/f` (100%), `cpu_skin 24.9 draws / 14,662 verts / 521.6 µs/f`, `fast_frag 189.8/f` (54.5%).
  - `city` (`plights 2`, 556 draws): `skinned 76.6/f`, `actor_pl_culled 76.6/f` (100%), `cpu_skin 45.4 draws / 20,925 verts / 558.7 µs/f`, `fast_frag 316.3/f` (56.9%).
- Vita cross-compile (`build/vita-neon`, `arm-vita-eabi-gcc 15.2.0` + `psp2cgc`, 109 GXP shaders): `OpenSKVita.vpk` compiled with zero warnings on all modified files; ARMv7 NEON codegen verified via `arm-vita-eabi-objdump`.
- Memory cost (all toggles OFF = **0 B**): `actor_pl_cull` = **0 B**; `fast_frag` = **0 B CDRAM** (+7 small embedded GXP blobs in executable `.rodata`); `cpu_skin` = **0 B CDRAM**, **4.50 MiB** dedicated `USER_RW_UNCACHE` GPU-mapped MAIN ring (`1,536 KiB × 3` frames, outside `GFX_POOL_MAIN`), plus ~2–5 MiB cached MAIN RAM (`malloc`) for live skinned meshes' bind-pose vertex copies + ~280 KiB BSS submit arrays.

**Pending HARDWARE A/B commands (not run here; run on retail Vita `192.168.5.146`):**
```sh
# Baseline (all T-NEON toggles default OFF)
scripts/vita_auto.sh --ip 192.168.5.146 --no-matrix --file gfx_gpu_timing=99999 --file "quality.txt=m3" --tag tneon_base
# 1. Skinned-actor point-light culling
scripts/vita_auto.sh --ip 192.168.5.146 --no-matrix --file gfx_gpu_timing=99999 --file "quality.txt=m3" --file actor_pl_cull.txt=1 --tag tneon_actor_pl
# 2. ARM NEON CPU skinning (best paired with actor_pl_cull, and standalone)
scripts/vita_auto.sh --ip 192.168.5.146 --no-matrix --file gfx_gpu_timing=99999 --file "quality.txt=m3" --file cpu_skin.txt=1 --tag tneon_cpuskin
# 3. Trimmed normal-map fragment shaders
scripts/vita_auto.sh --ip 192.168.5.146 --no-matrix --file gfx_gpu_timing=99999 --file "quality.txt=m3" --file fast_frag.txt=1 --tag tneon_fastfrag
# 4. All three combined
scripts/vita_auto.sh --ip 192.168.5.146 --no-matrix --file gfx_gpu_timing=99999 --file "quality.txt=m3" --file actor_pl_cull.txt=1 --file cpu_skin.txt=1 --file fast_frag.txt=1 --tag tneon_all
```



## T-DRAUGRF: twisted female draugr (HOST, 2026-12-09)

**Cause.** The female draugr set (skeletonf.hkx) plays 8 clips converted against the male draugr rig (skeletons.hkx). Both rigs have 84 bones, and `osk_anim_clip_matches` compared bone counts only. The tracks are stored by bone index, and 80 of the 84 indices differ between the two rigs. This was found on HOST by comparing the skeletons' name hash arrays. The other pairs that share clips match by name and parent, including the beast rigs' 99-bone human prefix.

**Fix:**
- `OskAnimClip` carries six track-index tables. `osk_anim_clip_remap` builds a per-(set, clip) remap from bone name, and requires the parent to match too, via the clip header's `skeleton_key`.
- Sampling reads through the tables. The common identical-order path has no extra cost; it uses in-place views.
- `osk_anim_clip_matches` now needs the source rig and rejects a different order when no remap exists.
- The source rig is read **asynchronously** whenever no ready set holds it (`set_request_source`). The first version read it on the game thread when a lazily loaded dog set was bound, and `sync_io_real` caught it.
- Remap memory is tracked per set.

**Tests.** `anim_runtime_test` adds a permuted-rig case. Host ctest: 78/78. The Vita build compiles.

**Pending HW check.** Matrix pose `draugr 126639 -5521 -10650 0 -10 12 81A world=3C` with `shots 1`.

## 2026-12-09 — T-GLITCH3: world map, intro cart riders, Helgen tower, Whiterun seam, foliage card (HOST + EMULATOR; HARDWARE pending)
Branch t3/fix-skyrim-visual-glitches. Data: ~/OpenSK-Vita-data-glitch3. New files: `map.osk` (2,100,352 B) and
`quest_ai.osk` (4,582,346 B, rebuilt with IDLC). `hud.osk` is a symlink to ~/OpenSK-Vita-data-hud/hud.osk, which has
117 sprites including the marker_* sprites. Every other pak is a symlink to ~/OpenSK-Vita-data-chars4. Screenshots are
in ~/OpenSK-Vita-shots/glitch3/, outside the repository. EMULATOR = Vita3K (muted, baseline variant only: debug
variants abort Vita3K's MoltenVK pipeline compile).

| # | Defect | Root cause | Fix | Verified |
|---|---|---|---|---|
| 1 | World map was a text placeholder | No map data or map renderer | `osk-map` bakes `map.osk` (OSKM v1, `shared/include/osk/map.h`) from LOD16 terrain diffuse plus a normal-map hillshade (Tamriel: 128x128 cells, 2048² BC1 swizzled, 256 units/texel), the XMRK map markers of the world and its child worlds (362), 16 player-arrow frames and a white square for panels. `engine/ui/ui_map.c` draws terrain, discovered markers (TRIANGLE: all), quest targets, the player arrow, hover labels and a control bar. Left stick / d-pad pan, right stick and L/R zoom, SQUARE recentres. Without map.osk the old text screen stays | HOST test_menus (synthetic map: anchors, arrow, pan, clamp, follow, fallback). EMULATOR: map.osk loaded in 1.4 ms, 301 markers from records, screen correct (north-up, arrow at Riverwood, marker icons, label) |
| 2 | Intro cart: only three prisoners, riders facing wrong | Lokir has SetVehicle + PlayIdle but no AI package, so he was never spawned or seated. The chars4 quest_ai.osk had no IDLC table (no seat idles). The fallback seat facing pointed forward, not across the benches. A female rider's body centre stayed at 0 when the clip was not loaded yet | Package-less riders get seat directives (`osk_quest_riders`); the fallback faces across the cart toward its centre line; the qi_body lookup retries; quest_ai.osk rebuilt with IDLC | HOST (osk-sim intro, `OSK_QG_TRACE`): four riders seated in seats a–d |
| 3 | Helgen tower interior too bright | The sun is unshadowed inside: interior statics of an exterior cell were lit by the full sun through the walls | `sun_enclosure_frame` (app.c): every 4 frames, collision rays up (3,000), toward the sun (4,000) and to the walls (1,200) decide whether the camera is enclosed; the statics inside fade to no sun (`sun_shade` per ref, world.c). A/B: `sun_enclosure_off.txt` | HOST osk-view (west wall mean 66 → 37). EMULATOR A/B pose tower_w: mean RGB 97,80,54 (off) → 26,27,17 (on) |
| 4 | Whiterun terrain seam | Not an engine defect. It is the authored edge of the opaque WRFieldGrass01 dirt mound (wrmainroadplains shape 40) against wrblacksmithbase | None. A converter colour-merge experiment had no visible effect and was reverted | HOST osk-view and EMULATOR pose wr_seam (19800,-7550,-3330, world 1A26F) show the same edge. Tamriel vista (24500,-30500,1600): no seams on HOST |
| 5 | Full-screen blurry foliage card | When the free camera passes through a tree crown, a leaf card at the near plane fills the screen | `OSK_TREE` vertex shaders multiply alpha by `saturate(w/48 - 16/48)`: transparent at 16 units, opaque from 64. osk-view mirrors it (`--no-tree-fade`) | HOST osk-view A/B (in_tree pose). EMULATOR after-shot: no full-screen card |

**Cost.** Nothing here was measured on HARDWARE.
- Foliage: one multiply-add per foliage vertex, no fragment change (PREDICTED: negligible).
- Sun enclosure: up to 6 collision raycasts every 4th frame, plus a per-ref shade only while enclosed (PREDICTED:
  negligible CPU, no GPU change).
- Map: 2 MB of main memory, loaded on the first map open (1.4 ms EMULATOR) and kept until exit. The map draws about
  60 UI quads only while the map screen is open.

**HOST:** ctest 77/77. Vita build (build/vita-glitch3) passes. check_no_gl OK.

**HARDWARE (lead).** The glitch3 paks go to ux0:data/opensk/ (6.3 MB plus hud.osk 1.6 MB over WiFi).
```
# map screen (menus_demo map-all: all markers shown) + tower / tree poses + screenshots
OSK_DATA=~/OpenSK-Vita-data-glitch3 scripts/vita_auto.sh --no-routes --pak map.osk --pak quest_ai.osk --pak hud.osk \
    --file "gpu_matrix.txt=$(cat bench/matrix/glitch3_matrix.txt)" --tag glitch3
OSK_DATA=~/OpenSK-Vita-data-glitch3 scripts/vita_auto.sh --no-build --no-matrix --no-routes \
    --file menus_demo.txt=map-all --file shots.txt="300 600 900" --tag glitch3_map
# tower A/B: the same matrix with the enclosure off
scripts/vita_auto.sh --no-build --no-routes --file "gpu_matrix.txt=$(cat bench/matrix/glitch3_matrix.txt)" \
    --file sun_enclosure_off.txt=1 --tag glitch3_encl_off
# intro cart: four seated riders (shots during the cart ride)
scripts/vita_auto.sh --no-build --no-matrix --no-routes --file intro.txt=300 \
    --file shots.txt="3000 4200 5100 5700 6300" --tag glitch3_cart
```

## 2026-12-10 — T-QUEST6: the whole main quest in the app, remaining shouts, skill-use XP (HOST only)
No emulator or hardware run. Data: `~/OpenSK-Vita-data-quest6/` holds links only, with no new paks and no converter change.
What changed: docs/quest/README.md "T-QUEST6".

**Main-quest chain, HOST.** `bench/script/quest_census.py --chain MQ101,…,MQ305` (osk-quest-replay, --walk-speakers,
one save carried through all 18 quests). Branch tip 6418956 merged with main d6bd4b5 (T-CHARS4 / T-GLITCH3 / T-NEON /
T-DRAUGRF), lead run.

| quest | natural | dialogue | forced | final stage | completed |
|---|---|---|---|---|---|
| MQ101 | 98 | 0 | 0 | 1000 | 1 |
| MQ102A | 10 | 5 | 0 | 200 | 0 |
| MQ102 | 8 | 6 | 0 | 200 | 1 |
| MQ103 | 12 | 1 | 0 | 200 | 1 |
| MQ104 | 19 | 7 | 0 | 200 | 1 |
| MQ105 | 38 | 6 | 0 | 300 | 1 |
| MQ106 | 13 | 12 | 2 | 200 | 1 |
| MQ201 | 6 | 8 | 2 | 250 | 1 |
| MQ202 | 5 | 6 | 1 | 300 | 1 |
| MQ203 | 13 | 6 | 2 | 300 | 1 |
| MQ204 | 5 | 14 | 2 | 220 | 1 |
| MQ205 | 0 | 3 | 3 | 100 | 1 |
| MQ206 | 26 | 0 | 2 | 240 | 1 |
| MQ301 | 4 | 7 | 2 | 240 | 1 |
| MQ302 | 0 | 2 | 2 | 340 | 1 |
| MQ303 | 13 | 3 | 0 | 300 | 1 |
| MQ304 | 16 | 5 | 0 | 300 | 1 |
| MQ305 | 12 | 0 | 0 | 300 | 1 |

- Forced in the chain: **95 (T-QUEST5) → 30 (branch, agent chain a8) → 18 (merged with main)**. MQ101 → MQ105 and
  MQ303 → MQ305 force nothing; MQ305 (Alduin in Sovngarde) completes. MQ102A is the alternative opening that MQ102
  replaces, so it ends at 200 without completing, as in the game.
- Still forced: MQ106 2, MQ201 2, MQ202 1, MQ203 2, MQ204 2, MQ205 3, MQ206 2, MQ301 2, MQ302 2.
- Quest frame cost in the chain (HOST, M-class Mac, not Vita): avg 9.1 µs, p99 30 µs, max 5.7 ms (one-off script
  loads). The script class table grows 1024 → 4096 entries: +96 KB on the Vita (PREDICTED from the entry size).
- ctest 78/78 after the merge; the Vita build compiles. No HARDWARE playthrough yet.

## 2026-12-10 — T-NEON toggles on HARDWARE: per-toggle and pairwise A/B, new defaults
Build d6bd4b5, m3, gpu_matrix poses bridge / city / market (`samples 16`, `passes 2`, `variants no_specular`), pass 0
baseline, gpu_us median / cpu_submit_ms mean. Folders bench/hardware/engine_20261210_07*_tn4_* and *_tn5_*.

| toggles | bridge GPU | city GPU | market GPU | bridge CPU | city CPU | market CPU |
|---|---|---|---|---|---|---|
| none | 19.98 | 21.52 | 26.49 | 3.55 | 4.78 | 7.41 |
| actor_pl_cull | 19.12 | 20.70 | 24.66 | 3.59 | 4.85 | 7.42 |
| cpu_skin | 19.89 | 21.57 | 26.63 | 3.58 | 4.81 | 7.41 |
| fast_frag | 19.64 | 20.87 | 26.35 | 3.96 | 5.42 | 8.24 |
| cpu_skin + fast_frag | 19.54 | 20.92 | 26.39 | 3.99 | 5.43 | 8.29 |
| cpu_skin + actor_pl_cull | 18.57 | 20.15 | 23.66 | 12.74 | 16.35 | 29.53 |
| actor_pl_cull + fast_frag | **18.44** | **19.77** | **24.72** | 3.98 | 5.46 | 8.33 |

- cpu_skin only takes non-point-lit skinned draws, so on its own it finds almost nothing. With actor_pl_cull the actors
  lose their point-light programs, become eligible, and the kernel costs +9 to +22 ms CPU. The Vita's own self-test:
  NEON 1,714 µs vs scalar 1,281 µs per 1,024 vertices (0.60 Mverts/s), both far too slow. It stays OFF; T-NEON2 is
  looking at the kernel.
- An earlier run (engine_20261210_0719_d6bd4b5_tn3_allon_stale, see its NOTE.txt) had all three ON by accident:
  trigger files left on the Vita by an interrupted run.
- Visual check at 21:00 (bench/hardware/engine_20261210_07*_plc_vis_*): market poses off vs actor_pl_cull: 2.7-5.4 % of
  pixels differ, max 34/255, ≤ 0.02 % by more than 15; the amplified difference is sky / cloud motion and actor
  animation phase, no lighting change on actors. fast_frag adds max 38/255. The off-run city shot was truncated in
  transfer, so city was not compared. Night GPU: market_n 24.50 → 23.31 (pl_cull) → 22.91 (both).
- **Decision:** actor_pl_cull and fast_frag default ON from f9ca2ff (`0` in the file or env turns them off); cpu_skin
  default OFF.

## 2026-12-10 — T-NEON2: LOD blocks, single-light shaders, instancing, specular distance, NEON occlusion, CPU work (HOST / PREDICTED; HARDWARE pending)

Branch t3/neon2-performance-optimizations, merged with main 2523e64. Every item is behind its own default-OFF toggle
(`<name>.txt` in the data root or ux0:data/opensk, `OSK_<NAME>`). HOST ctest 80/80. Vita build OK (build/vita-neon2).
**Default OFF = main:** HOST mock submit at two Whiterun poses (market and gate) has identical draws, tris, texture
binds, program changes and governor prediction to main 2523e64. (The only difference is a HOST stats counter: skinned
draws whose point light the governor sheds are now counted as not lit.)

HOST mock submit, m3, market pose (26400 -1700 -1950, yaw 200, pitch -5, world 1A26F), 300 frames. The PREDICTED
column uses the governor's HARDWARE-fitted model (8.54 us/draw + 35.4 ns/tri), unless noted.

| toggle | HOST change vs off (662 draws / 402k tris) | PREDICTED GPU at market | visual risk |
|---|---|---|---|
| `lodblk_opt` | LOD tris 165.3k → 128.6k, LOD draws 59 → 50 | −1.4 ms | LOD blocks and cell handoff pop nearer (px 12, cells 1 / 2.5 / 6) |
| `inst_merge` | −5 draws (instancing cap 256 → 1024 tris) | ~0 | none (same triangles) |
| `pl1_spec` | 14.5 point-lit draws/f with actor_pl_cull ON, all eligible for the single-light programs | ≤ −0.2 ms day, more at night / interiors | none intended (same light, same maths) |
| `foliage_nosoft` | 1.9 of 22.5 foliage draws/f have no soft light | ~0 | none (exact when soft light is 0) |
| `spec_dist` | 151 of 175 specular draws/f dropped beyond 1500 u | up to −0.75 ms (bound: the HARDWARE no_specular variant, −0.87 ms) | distant specular highlights gone |
| `gov_at` | governor model +18 us per alpha-tested draw (market prediction 26.6 → 30.5 ms), so it sheds earlier | none on its own | more governor culling in foliage |
| `occ_neon` | 37 fewer draws, −13.8k tris net (74 static draws hidden, part of them already culled by the governor) | −1.0 ms GPU, **+0.5 to +0.9 ms game-thread CPU** (HOST world build +0.1 ms, A9 ×5–10) | possible small pops through narrow gaps |
| `actor_far_cull` | −55 draws, −32.1k tris: NPCs projected under 14 px tall (full-detail bodies, no actor LOD) | −1.6 ms | low: tiny distant NPCs shrink out between 17.5 and 14 px |
| `cpu_opt` | NEON anim blend+model+skin 916 → 517 ns/char (HOST); single-transfer cull; 256-entry refl cache; world_enable gen gate | CPU only, tens to hundreds of us | none (bit-exact or tested tolerance) |

**occ_neon oracle (HOST, full-resolution ground truth, 10 % of frames):** market yaw 200: 74 of 605 static draws culled,
**0 false culls**; gate 19855,-7423 yaw 20: 168 of 545; market yaw 20: 34 of 370; yaw 290: 11 of 292; 22000,-4000: 27 of
646 (previous occluder table), all 0 false culls. Actor occlusion uses the same buffer but is not covered by the oracle.
Occluder table: `osk-occmesh --max-tris 48` → 443 meshes, 800 KB, at `~/OpenSK-Vita-data-neon2/hw/occmesh.osk`
(not committed; made from the user's game data).

**New shader variants, GXP instruction counts (HOST, gxpstat, static):** lit_pl4_v 96 → lit_pl1_v 51 (lit_v 30);
foliage_pl4 138 → pl1 89; foliage_v 60 → nosoft 50; lit_skin_pl4 155 → pl1 101; litnm_pl2_v 91 → pl1 57;
litnm_skin_pl2 155 → pl1 128; litnm_skin_msn_pl2 160 → pl1 122; litnm_pl2_f 37 → pl1 25 (fast_f 34 → 23).

### cpu_skin: why it is slow, and what changed
HARDWARE d6bd4b5: NEON 1.68 us/vertex vs scalar 1.25 us/vertex. The flags are fine (-O2 -mfpu=neon -mcpu=cortex-a9),
and the selftime wrote to cached memory, so uncached writes are not the main cause. From the disassembly, both kernels
stall the A9's NEON pipeline on every vertex. v1 stored blended vectors to the stack and read them back with ARM
loads, and did its length guards with float compares. VitaSDK GCC 15 compiles `vcgtq_f32` / `vcltq_f32` to a
per-lane vcmpe.f32 + vmrs, because ARMv7 NEON isn't IEEE without -ffast-math. The scalar kernel does the same with
VFP compares. The v2 kernel (`osk_cpuskin_submesh`) processes 2 vertices per iteration, with 0 vmrs and 0 NEON→ARM
moves, shared rsqrte + 2 Newton steps, integer-compare guards, copysign rounding, and 48-byte `vst1q_u8` stores.
Its output is **bit-identical to v1** (HOST memcmp test). PREDICTED: 0.25–0.35 us/vertex, about 5× faster but still
above the 0.1 us target, so **cpu_skin stays default OFF**. The boot selftime now logs v2 (cached and uncached ring), v1
and scalar us/vertex, and every 300 frames a T-NEON line logs the live cpu_skin us/vertex.

### Found in review
- Inherited (T-NEON2 WIP): cpu_skin and inst_merge merge runs could cross into the next T-ALPHA segment (items drawn
  twice); pl1_spec would move a single light into a pl2 program that never read lights 2–3 (changed the image); a 1 KB
  frame allocation per shaded single-light draw; occ_neon held ~150 KB of bss and grew every cell heap while OFF. All
  fixed.
- Main: the default cull kernel (`cull.c`) has 24 vmrs for the same compiler reason; the fix (`core/neon_cmp.h`, real
  `vcgt.f32`) is only used behind `cpu_opt`, so it is a candidate to promote. The draw sort key keeps only 7 bits of the
  program index, and the new twins push the program count past 128, so programs can share a sort bucket (more
  program changes, never wrong draws).
- Main: fast_frag (now default ON) ran `strstr(fname, "_fast_f")` per draw for a stats counter; it is now a flag.
  PREDICTED 0.1–0.2 ms of the measured +0.4 to +0.8 ms CPU submit; the rest is unexplained.

### Memory (default OFF)
0 B CDRAM. Main RAM bss ~+95 KB: program table 256 → 384 (+48 KB), per-draw arrays `s_at` / `s_nospec` (+32 KB), occ_neon
candidate lists (+10 KB), new twin tables and registry (~+5 KB). With occ_neon ON: +800 KB occluder table and ~150 KB of
buffers, main-RAM heap.

## 2026-12-10 — T-LIGHTSETS: point lights chosen per draw instead of per camera (HOST / EMULATOR / PREDICTED; HARDWARE pending)

- **Hypothesis:** the lamp pop-in left after T-LIGHTFADE comes from the choice itself: the frame binds only the 2 (m3) /
  4 (m1) lights nearest the CAMERA, so a wall loses its lamp when the camera walks towards another one. If each draw takes
  the lights nearest to ITSELF, a still surface keeps its lamps wherever the camera goes.
- **Implementation** (toggle `light_sets.txt` / `OSK_LIGHT_SETS`: `1 [cap]`, or `2` = every draw per vertex; **default OFF**;
  OFF = main's code path):
  - app: up to 16 lights whose sphere is in view (13 world, within 3072 units of their radius, faded over the last 1229; 3
    kept for magic lights) in `OskFrameView.light_set`. A light that comes into or leaves the view does so at once; only
    one that loses its slot to another fades.
  - `gfx/gfx_lightset.h` (shared with osk-sim): per draw, a NEON sphere test of all the lights and the best 4, in prep pass
    A on the job workers. Four, not 2, because every point-light program already evaluates all 4 slots: same GPU cost.
    More than 4 lights reach 0.07% of the lit draws on riverwood_interior and none elsewhere, so nothing is folded into
    ambient. Equal sets share one 1 KB frame-block copy.
  - `gfx/gfx_lightbox.h`: **most "lit" draws were not lit.** At the Whiterun market lamp spheres met the bounding spheres of
    71 draws but the triangles of only 12 (HOST, exact test). Submeshes over 160 units, and LAND quadrants, get 16 boxes
    around their triangles, built once on a worker, and a lamp must reach one.
  - **per-vertex light instead of no light** (`litnm*_plv_v`): all 4 lights per vertex, added to vAmb, drawn with the UNLIT
    fragment program. Only the `cap` (8) draws with the largest lit patch on screen stay per pixel when the governor has
    nothing left to shed, 4 x that within budget, and only patches over 48 px; the two crossfade. No lamp goes out under load
    any more (the old pl_px lever dropped it in one frame); the lever now only moves the cap.
  - **terrain** (`terrain_pl4_v` + the unchanged `terrain_f` / `terrainN_f`): LAND quadrants a lamp reaches, per vertex. Water
    is left out: its programs stay as they are.
- **Shader cost** (gxpstat, primary instructions; psp2cgc -O3). The new programs add none per pixel:

  | draw | fragment | vertex |
  |---|---|---|
  | litnm unlit | 12 (litnm_fast) | 37 |
  | litnm per pixel, today | **32** (litnm_pl2_fast) | 91 |
  | litnm per vertex, new | **12** (litnm_fast) | 111 |
  | actor skin unlit / per pixel / per vertex (tint_ss) | 26 / 53 / **26** | 154 / 198 / 218 |
  | terrain unlit / lit, 1-5 layers | 5-12 / **5-12** (same programs) | 36 / 105 |

- **Test:** ctest 82/82, Vita build OK. EMULATOR (Vita3K), routes whiterun_city and riverwood_interior with
  `gfx_par_prep.txt` 2: 0 of 4,200 frames each differ between serial and parallel prep. A Riverwood night pose, OFF against
  ON: the ground at the lamp turns warm, and the bench and grindstone, unlit OFF, are lit. Vita3K's two "write protected
  region" messages also appear with the toggle off.
- **Measurement (HOST, osk-sim, `OSK_QUALITY=m3`, OpenSK-Vita-data-full3).** "pixel cover" = projected triangles of the
  per-pixel lit draws as a share of the screen, overdraw counted (an upper bound): what the 20 extra instructions run on.
  "near switches" = a still draw's lamp light came on or went out while that lamp was within 1500 units.

  | route (avg) | per pixel OFF -> ON | pixel cover OFF -> ON | per vertex OFF -> ON | terrain | near switches |
  |---|---|---|---|---|---|
  | whiterun_city | 18.5 -> 6.5 | 0.306 -> **0.164** | 8.0 -> 32.7 | 0 | 79 -> **0** |
  | riverwood_interior | 61.3 -> 28.7 | 1.159 -> **1.106** | 10.8 -> 206.7 | 0 | 183 -> **41** (a) |
  | riverwood_approach | 8.0 -> 3.8 | 0.182 -> **0.138** | 4.4 -> 22.4 | 1.8 | 32 -> **0** |
  | flythrough | 2.2 -> 2.4 | 0.095 -> **0.083** | 0.9 -> 2.1 | 0.2 | 25 -> **0** |
  | riverwood_walk | 1.4 -> 0 | 0.070 -> **0** | 0.8 -> 0 | 0 | 1 -> **0** |

  (a) not pops: objects 6-12 px in radius whose lamp light fades with their size as the camera walks.
  Further lamps fade in at about 3,000 units (75 such draws on whiterun_city) over 1,200 units of walking.

  | pose, 21:00 | per pixel OFF -> ON | pixel cover OFF -> ON | per vertex OFF -> ON |
  |---|---|---|---|
  | Whiterun market | 6 -> 8 | 0.000 -> **0.085** | 0 -> 9 |
  | Whiterun market_back | 7 -> 0 | 0.517 -> **0** | 1 -> 2 |
  | Whiterun gate | 8 -> 8 | 0.417 -> **0.210** | 5 -> 10 |
  | Whiterun npc (24385 -6900) | 52 -> 19 | 0.884 -> **0.352** | 24 -> 63 |
  | Riverwood bridge | 4 -> 0 (lamp behind the camera) | 0.495 -> **0** | 3 -> 0 |

  The market is the one place that costs more pixels: today its lit draws cover almost nothing there. `light_sets.txt` = `2` removes even that.
  Frame-block copies: 4 a frame in Whiterun (max 22), 22 indoors (max 50, limit 64). Draw calls (lit draws are not instanced):
  whiterun_city 541 -> 546, approach 463 -> 471, interior 226 -> 288.
- **Memory, toggle on:** +192 KB GPU main pool (frame ring), ~+350 KB heap (boxes + build scratch), +29 prewarmed
  programs. Always: ~186 KB BSS (per-item arrays, frame-copy table). 0 B CDRAM.
- **Risks to check on HARDWARE:** (1) **interiors**: 3 x more lit draws, now nearly all vertex work, 62 more draw calls and 22
  frame copies: no estimate, measure it. (2) submit CPU: not measured. (3) per-vertex lamp light on large, coarse walls
  is blotchier than per pixel; a larger cap trades that back.
- **Seen on the way (EMULATOR):** with `render_thread.txt` 1 the `gfx_par_prep.txt` 2 check reports 4-5 differing frames at
  load (frames 90-94), with light_sets 0 as well as 1; 0 without the render thread. Not checked on plain main.
- **Decision:** stay default OFF until the Vita A/B. If interiors hold 60 fps, turn it on with the default cap.

  ```
  # 1. GPU cost, one run: baseline = light sets, light_sets_off = main
  scripts/vita_auto.sh --no-routes --file quality.txt=m3 --file light_sets.txt=1 \
    --file "gpu_matrix.txt=$(cat bench/matrix/lightsets_matrix.txt)" --tag lightsets_matrix
  # 2. routes (frame time, hitches, pl_draws): main, then light sets
  scripts/vita_auto.sh --no-build --no-matrix --file quality.txt=m3 --tag lightsets_off
  scripts/vita_auto.sh --no-build --no-matrix --file quality.txt=m3 --file light_sets.txt=1 --tag lightsets_on
  # 3. only if 2 drops frames: no per-pixel lamp light at all
  scripts/vita_auto.sh --no-build --no-matrix --file quality.txt=m3 --file light_sets.txt=2 --tag lightsets_vertex
  ```

## 2026-12-10 — T-QUEST7: the main quest with no forced stages (HOST only)
No emulator or hardware run. Data: `~/OpenSK-Vita-data-quest7/` = links to quest6 + a new records.osk (XLOC, XAPR,
larger REFL, legacy INFO flags). What changed: docs/quest/README.md "T-QUEST7". Baseline: main e8121db with quest6 data.

**Main-quest chain, HOST.** `bench/script/quest_census.py --chain MQ101,…,MQ305`, old and new binary back to back.
Each cell is natural / dialogue / forced stages.

| quest | before | after |
|---|---|---|
| MQ101 | 98 / 0 / 0 | 98 / 0 / 0 |
| MQ102A | 10 / 5 / 0 | 10 / 5 / 0 |
| MQ102 | 8 / 6 / 0 | 8 / 6 / 0 |
| MQ103 | 12 / 1 / 0 | 12 / 1 / 0 |
| MQ104 | 19 / 7 / 0 | 19 / 7 / 0 |
| MQ105 | 38 / 6 / 0 | 36 / 8 / 0 |
| MQ106 | 13 / 12 / 2 | 18 / 12 / 0 |
| MQ201 | 6 / 8 / 2 | 7 / 11 / 0 |
| MQ202 | 5 / 6 / 1 | 6 / 6 / 0 |
| MQ203 | 13 / 6 / 2 | 18 / 5 / 0 |
| MQ204 | 5 / 14 / 2 | 21 / 11 / 0 |
| MQ205 | 0 / 3 / 3 | 1 / 4 / 0 |
| MQ206 | 26 / 0 / 2 | 28 / 0 / 0 |
| MQ301 | 4 / 7 / 2 | 6 / 8 / 0 |
| MQ302 | 0 / 2 / 2 | 18 / 14 / 0 |
| MQ303 | 15 / 1 / 0 | 14 / 2 / 0 |
| MQ304 | 15 / 6 / 0 | 15 / 5 / 0 |
| MQ305 | 12 / 0 / 0 | 13 / 0 / 0 |
| **forced** | **18** | **0** |

- Every quest completes except MQ102A, the alternative opening that MQ102 replaces (as in the game). Two full runs of
  the new build in a row force 0.

**Census, HOST** (310 quests, each started cold, 150,000-frame cap), before → after:

| family | completed | forced |
|---|---|---|
| BQ | 0 → 0 | 0 → 0 |
| CR | 13 → 13 | 54 → 54 |
| DA | 22 → 21 | 131 → 123 |
| DBSideContract | 12 → 12 | 44 → 37 |
| Favor | 12 → 12 | 66 → 66 |
| Freeform | 30 → 30 | 89 → 89 |
| MGR | 22 → 22 | 59 → 56 |
| MQ | 18 → 15 | 125 → 109 |
| MS | 18 → 18 | 68 → 63 |
| TGR | 7 → 7 | 44 → 44 |
| **all** | **154 → 150** | **680 → 641** |

- The 4 lost completions are the frame cap plus one real change. Quests now wait (scenes up to 300 s) and walk where
  the bot forced before. With a 600,000-frame cap on both binaries: DA 22 → 22, MS 18 → 18, MQ 22 → 21 completed;
  forced DA 131 → 126, MQ 137 → 125, MS 68 → 64.
- Worse, all replay artefacts: MQPaarthurnax (not completed: the bot waits longer, so the quest shuts itself down at
  150 first; forced 5 → 4), MQ201Malborn (forced 2 → 4: the bot uses up its three tries per topic), DA08RumorPointer
  (1 → 2: the bot works on DA08 first), CR04 (5 → 6: another radiant quest starts first).

**Quest CPU, HOST** (M-class Mac, not Vita; load average 10–34).

| run | build | frame µs avg / p50 / p99 / max | updates µs avg | update peak ms |
|---|---|---|---|---|
| whole chain | before | 10.2 / 8 / 37 / 3639 | 9.3 | 56.0 |
| whole chain | after | 10.7 / 8 / 39 / 9243 | 9.6 | 58.4 |
| MQ101–MQ103, 3 runs | before | 10.2–10.5 / 8 / 35–38 / 2055–3653 | 9.0–9.3 | 55.3–55.6 |
| MQ101–MQ103, 3 runs | after | 10.2–11.1 / 8 / 34–44 / 704–1287 | 8.9–9.8 | 53.7–58.0 |

- About +5 % on the average (within run-to-run noise on this machine); the median is unchanged. The alias / load scan
  grows most (9.3 → 9.5–11.8 µs per run). The chain maximum varies between runs of the same build (after: 4.8, 9.2,
  27.2 ms; before: 3.6, 3.8 ms). The 56 ms update peak is the quest start, the same before and after.
- The Vita cost (0.06–0.14 ms outdoors) was not measured again. HARDWARE pending.

**Memory, PREDICTED** (Vita main memory, no CDRAM): about **+118 KB**. records.osk 25,997,684 → 26,107,054 B
(+109,370 B, mostly XAPR 70,544, REFL +22,368, XLOC 16,320); OskQuestSys +7,768 B; two more shouts +3,296 B.

ctest 78/78. The Vita build compiles (build/vita-q7). No HARDWARE playthrough yet.

## 2026-12-10 — Whiterun at 60 fps: CPU options, render thread, shader folding (HARDWARE hw9 / hw10)

Data: full3 on the Vita (`data_root.txt` = opensk_full), quality m3, 960x544. "Late" = frames over 17.5 ms of the game
loop; "hitch" = the summary's hitches (a dropped display interval or worse).

**hw9 (4d3ff47): CPU options.** Folders engine_20261210_08*_hw9_*.

| run | whiterun_city late | city hitch | city CPU avg / p95 ms | approach late |
|---|---|---|---|---|
| base | 206 / 1441 | - | 13.25 / 18.34 | 85 / 1321 |
| cpu_opt 1 | 115 / 1441 | - | 12.45 / 16.68 | 70 / 1321 |
| cpu_opt + actor_far_cull + spec_dist + pl1_spec | 38 / 1441 | 12 | 12.41 / 16.00 | 31 / 1321 |

refs_pending averages 0-1.2 and incomplete_ms peaks at 132-420 on every route (the stale texture tails and the mount
limit were the slow pop-in). Decision: cpu_opt default ON.

**hw10 (54d7d80): render thread (T-RT).** Submit of frame N overlaps the simulation and draw list of frame N+1.

| run | city hitch / avg ms / CPU avg | approach hitch | flythrough hitch |
|---|---|---|---|
| base | 76 / 17.56 / 12.36 | 42 | 37 |
| render_thread 1 | 65 / 17.44 / 7.21 | 24 | 28 |
| render_thread 1 + bind_filter 3 + actor_far_cull + spec_dist | 29 / 17.02 / 7.13 | 17 | 28 |

- CPU per frame falls by about 40 % (the longer of the two threads). What is left of the city drops is GPU time: in
  frames 360-600 every fifth or sixth flip is missed with 9-26 ms of waiting per frame.
- The loop's frame time jitters more with the render thread (18-22 ms followed by 12-14 ms) without dropping a frame,
  so "late" no longer means dropped. New counter `flips_missed` (route CSV) counts dropped display intervals in the
  display callback. The world now steps by whole vblanks, so that jitter cannot show as uneven motion.
- tex_mip_nearest: market 21.86 -> 21.55, market_back 18.36 -> 18.17, gate 22.54 -> 22.36 ms GPU. Small: stays a knob.
- Decision: actor_far_cull (14 px) and spec_dist (1500 u) default ON.

**Shader folding (HOST instruction counts; HARDWARE pending).** The colour grade is alpha*c + u*luma(c) + b; its affine
part now travels in the vertex fog output. Instructions: lit_f 7 -> 5, lit_at_f 11 -> 10, terrain_f 15 -> 12,
terrain1_f 8 -> 5, litnm_f 17 -> 15, litnm_fast_f 14 -> 12, lodmsn_f 13 -> 11; vertex programs +2 to +6.

**Rejected: BC3 -> BC1 for textures with constant alpha** (memory review). The scan of textures.osk and actors_npc_tex.osk
finds 8 such textures, about 1.5 MB on disk: Skyrim already ships opaque textures as DXT1.

## 2026-12-10 — T-ACORE: opaque core of cutout triangles (HOST gate: stopped) + the stale atsolid.osk (HARDWARE logs)

**Hypothesis:** cutting alpha-tested triangles into an opaque core (solid texels with a margin) and an alpha-tested rim
saves 5.4 ms per screen of punch-through (PT) fragments. Gate from the lead: stop if it is under ~0.7 ms at every pose.

**Method (HOST):** `osk-view --acore-gate` (new; `--acore-foliage`, `--acore-margin N`, `--acore-mips N`). 960x544,
full4 paks, atsolid.osk rebuilt (below), hour 12, radius 2 cells, mesh LOD 4 px (m3), front-to-back bands.
- A fragment is core when every mip-0 texel within 2 texels and the next two mips (±1 texel) times the opacity pass the
  alpha reference + 2/255. "Grid 8" requires its whole 8x8-texel cell to be core (geometry that can be cut); "texel" is
  the ideal.
- Two passes per pose: the cores are drawn first with depth, then the PT fragments still passing are counted, so PT
  fragments hidden behind cores are in the saving.
- "Net" subtracts 8.5 us per extra draw and 11 ns per triangle (one more per source triangle) and keeps only the
  submeshes that pay at that pose: an oracle, an offline choice cannot beat it.

| pose | cutout PT now (screens) | all materials, grid 8: saved screens / ms / net ms | all, texel ideal: ms | plain lit only, grid 8: saved screens / ms / net ms |
|---|---|---|---|---|
| riverwood_bridge | 0.823 | 0.085 / 0.46 / 0.28 | 0.80 | 0.009 / 0.05 / 0.02 |
| approach_peak | 1.448 | 0.093 / 0.50 / 0.34 | 1.09 | 0.007 / 0.04 / 0.00 |
| riverwood_overlook | 0.458 | 0.006 / 0.03 / 0.00 | 0.19 | 0.000 / 0.00 / 0.00 |
| whiterun_vista | 0.767 | 0.000 / 0.00 / 0.00 | 0.30 | 0.000 / 0.00 / 0.00 |
| market | 0.641 | 0.059 / 0.32 / 0.17 | 0.54 | 0.044 / 0.24 / 0.14 |
| market_back | 0.042 | 0.026 / 0.14 / 0.11 | 0.15 | 0.003 / 0.02 / 0.00 |
| gate | 0.482 | 0.142 / 0.77 / 0.62 | 0.86 | 0.124 / 0.67 / 0.58 |
| city | 0.186 | 0.086 / 0.46 / 0.37 | 0.52 | 0.061 / 0.33 / 0.28 |

(ms PREDICTED at 5.4 ms/screen. Tree LOD cards and grass, up to 0.80 screens, are not meshes.osk geometry and have no core.)

- "Plain lit only" is what could be built without changing the look. Two-sided alpha-tested materials (the inn and smith
  roofs, 0.11 screens at two poses) use class FOLIAGE: foliage_v sways their vertices with a position phase (new cut
  vertices would move differently) and dissolves them within 64 units of the camera, which an opaque core cannot do.
- mesh LOD 2 / 16 px change the plain-lit result by at most 0.04 ms. Grid 8 with a 1-texel margin, mip 0 only and all
  materials: at most 0.81 ms (gate).
- Why: 58 % of the bridge's PT fragments are transparent, the solid rest is mostly pine, shrub and flower needles a few
  texels wide, and the solid walkways / thatch are already whole-material opaque (at_solid).
- **Decision: stop.** Net <= 0.62 ms at one pose (<= 0.58 ms in the safe form), <= 0.37 ms elsewhere, ~0 at the vistas.
  No converter change, no new mesh pak.

### The at_solid table is stale on the whole-game paks: at_solid is OFF on the Vita

- **Evidence (HARDWARE logs):** "at-solid draws" is 0 at market / market_back / gate in hw10_mbase and hw11_mfold
  (54d7d80, 50f6f32); it was 20 / 24 / 10 / 22 (approach_peak / bridge / city / market) in tneon_mbase (1f18c1b, slice paks).
- **Cause:** `~/OpenSK-Vita-data-full4/atsolid.osk` is the slice table of T-ALPHA (hw_vita2). Entries carry the mesh pak
  offset + size, and 0 of its 286 entries match full4 (251 moved or changed, 35 not there). The runtime drops such
  entries silently. Every relayout makes the table stale again.
- **Fix:**
  - `~/OpenSK-Vita-data-acore/atsolid.osk`: 365 meshes / 394 materials, 365 of 365 match full4 (8,904 B).
  - `scripts/relayout_paks.sh` (so build_data_full.sh too) now rebuilds it with the paks.
  - `resource.c` logs one error line at the first stale entry (checked with HOST osk-sim: full4's table logs it, the new
    one does not).
  - `osk-view --atsolid` ignores stale entries like the Vita, and says how many.
- **PT fragments, stale table -> new table (HOST, screens):** bridge 1.097 -> 0.823, approach_peak 1.598 -> 1.448, gate
  0.515 -> 0.482, overlook 0.481 -> 0.458, market 0.656 -> 0.641, city 0.193 -> 0.186, vista and market_back 0.
- **PREDICTED saving over what the Vita draws today:**
  - mode 1 (same image as today): bridge 1.5, approach_peak 0.8, gate 0.2, overlook 0.1, market 0.1 ms.
  - mode 2 (the default, Skyrim's normal maps back on walkways / thatch): 0.6 / 0.8 ms less at approach_peak / bridge
    (HARDWARE tneon_mbase, baseline vs at_solid_1: 20.98 vs 20.37, 21.65 vs 20.83 ms), so about 0.2 / 0.7 ms.
- **Correction to the T-ALPHA matrix of 2026-12-09 (5d2bc9a):** "the predicted 1.5 ms did not materialise" is not a
  measurement of the idea. That run drew 1 at-solid draw at the bridge (its log; later runs 24), so the table was almost
  entirely stale there too. tneon_mbase is no clean A/B either: `talpha_off` also turns nm_lod and the bands off.

**Test:** ctest 81/81 (HOST). No EMULATOR or HARDWARE run. HARDWARE A/B: copy the new table over
`ux0:data/opensk_full/atsolid.osk`, then run the bridge and approach_peak with `gfx_at_solid.txt` 0 / 1 / 2. Valid only if
the log's "at-solid draws" is > 0 and there is no "atsolid.osk does not match" line (then the Vita's meshes.osk is not
full4's: rebuild with `osk-view --data DIR --mesh-overlay DIR/meshes_lodblk.osk --atsolid-scan OUT/atsolid.osk`).

## 2026-12-10 — Render thread becomes the default; closed-loop governor; combat regression (HARDWARE hw11 / hw12)

Data: full3 on the Vita, quality m3, 960x544. "missed" = `flips_missed`: vblanks on which the panel showed the old frame
(display callback). It replaces "frames over 25 ms", which counts game-loop jitter the display queue absorbs.

| route | hw11_base missed / cpu ms | hw11_rt missed / cpu ms | hw12_rt_auto missed / cpu ms |
|---|---:|---:|---:|
| riverwood_approach | 31 / 12.44 | 14 / 7.46 | 14 / 7.49 |
| riverwood_bridge_idle | 2 / 13.05 | 0 / 7.82 | 0 / 7.84 |
| riverwood_interior | 0 / 5.56 | 0 / 3.72 | 0 / 3.70 |
| riverwood_walk | 1 / 11.01 | 0 / 7.66 | 1 / 7.66 |
| riverwood_whiterun_flythrough | 30 / 11.85 | 20 / 7.17 | 20 / 7.19 |
| whiterun_city | 79 / 15.16 | 36 / 9.71 | 37 / 9.65 |
| whiterun_plains_vista | 0 / 7.84 | 0 / 5.34 | 0 / 5.34 |
| eastmarch_gallop / riften_city_flyover / solitude_approach | — | — | 0 / 0 / 0 |

- **Render thread: default ON** (`render_thread.txt` "0" = off). It drops fewer or equal frames on every route.
- **A race found first (EMULATOR).** With `render_thread` 1 and `gfx_par_prep` 2 the serial / parallel check reported 565
  mismatched frames in the city route, all while the camera moved. Cause: the scale-in matrices (T-S1 / T-FADERANGE) and
  the quest-moved refs' matrices sat in pools that the next world build overwrites while the render thread reads them, so
  an object could be drawn for a frame with another object's matrix. Both are double-buffered now: 0 mismatches in 1200 frames.
- **City CPU regression 12.4 -> 15.2 ms** (hw10 -> hw11): the 64-entry combatant table was full of actors that had left, so
  actors in view were registered again every frame, and T-QUEST7 made registration expensive. Fixed (25aa81a).
- **Closed-loop governor (`gov_auto`): no effect yet.** It stayed saturated (16 px, LOD x5) on routes that drop nothing.
  The "late" threshold of 3 ms was a guess; `flip_late_us` and `gov_budget_ms` are now route CSV columns to set it from data.
- The misses left in the city are GPU: the CPU waits 24-27 ms in those frames, one miss every 10-30 frames = 17-18.5 ms of GPU.

## 2026-12-10 — T-SNOW: snow on rocks, walls and roofs (HOST + EMULATOR; HARDWARE pending)

**Hypothesis:** the missing snow is Skyrim's STAT DNAM field (max angle + MATO form), which the converter ignored. Its single
pass is "replace the diffuse colour where the surface faces up", so it needs no second pass and no second texture.

**Data (HOST).** 2,069 STATs name a MATO (confirmed). Their 35,643 refs are 24,573 exterior + 11,070 interior, so "35,643
exterior" was the total. Snow is 1,044 of those STATs; the rest are ice (757), Falmer glow (210), sulfur (56), moss (2), not done.

**Implementation**
- `osk-snow` writes `snow.osk` (10,045 B: 1,044 STATs, 97 angle / material pairs). No other pak changes.
- `parse_cell` looks the STAT up; `OskDrawItem.snow` carries the parameter index (in padding, still 40 B on the Vita).
- The renderer swaps the program of such a draw for a snow twin. Draws without snow keep their program: all 134 other
  GXPs equal lead/render-thread's byte for byte apart from the 4-byte build id.
- Normal-mapped draws weigh the snow per pixel with the mapped normal; they drop specular, which pays for it. Per-vertex lit
  draws blend in the vertex program; their fragment program is unchanged. Per-pixel lamp draws use a per-vertex weight (the
  per-pixel one costs 4-6 instructions there).
- `snow.txt` "0" = off. No `snow.osk` = as before.

**Cost (HOST, psp2cgc + gxpstat.py, USSE instructions primary; texture fetches unchanged everywhere)**

| draw | fragment before -> after | vertex before -> after |
|---|---|---|
| lit (no normal map, or far) | 5 -> 5 (at: 10 -> 10) | 35 -> 42 (instanced 35 -> 42) |
| normal map | 15 -> 18 | 37 -> 44 (instanced 40 -> 45) |
| normal map, fast_frag | 12 -> 15 | same |
| normal map + specular | 21 -> 18 | 52 -> 44 (instanced 48 -> 45) |
| normal map + specular, fast_frag | 17 -> 15 | same |
| 1 lamp per pixel | 23 -> 25 (fast 21 -> 24) | 60 -> 67 |
| 2 lamps per pixel | 35 -> 37 (fast 32 -> 34) | 91 -> 99 |
| lamps per vertex | 15 -> 18 (fast 12 -> 15) | 111 -> 123 (lit_pl1 57 -> 60, lit_pl4 105 -> 110) |

2,115 of the 2,831 snow submeshes are specular, so most near snow draws get cheaper while specular is on.

**Candidates compared (osk-view):** A, per-vertex blend everywhere: near objects turn to flat plastic. B, additive: blown out.
C, luminance threshold: noisy. D, per-pixel with the mapped normal: chosen near, with A far. A colour per material would cost
+4 instead of +3; the snow materials differ by at most 15 %, so the shaders use one literal colour. A second (snow) texture is
not needed: it would add one fetch to every snow pixel.

**One deliberate difference:** 233 STATs with large angles (Windhelm's walls: 120 degrees) put full snow on vertical walls in the
original formula. Without a normal map at distance those walls became flat grey, so the converter caps the weight of a
vertical face at 0.25 (`kMaxBias`, tools/oskc/main_snow.cpp).

**Test**
- osk-view on / off at Winterhold (2), Dawnstar, Windhelm (2), Bleak Falls Barrow, High Hrothgar: roofs, rocks, floors and ledges
  are snowy. `~/OpenSK-Vita-shots/snow/before_after.png`.
- Whiterun city and gate: pixel-identical. Riverwood: 2.8 % and 0.5 % of the pixels differ, all on mountain rocks above the village
  that carry the snow material; the village itself is identical.
- EMULATOR: Winterhold on / off, Dawnstar at night with point lights: all twins are created, the image matches osk-view.
- ctest 83/83 (HOST). One earlier full run failed `test_asset_resource` once; it passed 7 of 7 alone, 12 parallel
  copies and the next full run. Vita build: no warning from a snow shader.

**Memory:** 10 KB table + 2 KB ramps, 32 KB per-draw bytes, 16 KB GXP, 1 byte per ref in cells that have snow.

**Not done:** distant object LOD (.bto) has no snow, so a rock can change at the LOD switch; glow-mapped (55 submeshes), blended
and batched draws stay bare; flat floors and roofs are one colour up close (as the original single pass).

**Decision:** default ON (within the budget of 3 fragment instructions, no fetch). HARDWARE A/B for the lead:
`bench/matrix/snow_matrix.txt` (baseline = on, `snow_off`), whole-game paks:

    scripts/vita_auto.sh --no-routes --upload ~/OpenSK-Vita-data-snow/snow.osk --file quality.txt=m3 \
      --file data_root.txt=ux0:data/opensk_full/ --file "gpu_matrix.txt=$(cat bench/matrix/snow_matrix.txt)" --tag snow_matrix

## 2026-12-10 — T-ACTORLOD: reduced-detail levels for skinned meshes (HOST + EMULATOR; HARDWARE pending)

**Hypothesis:** people cost 3.8 / 2.0 / 1.3 ms GPU at street / market / gate (HARDWARE, 89c3bf6) because every person is drawn at
4-6 thousand triangles whatever the size on screen.

**What the triangles are (HOST, m3, whole-game paks, 12:00).** Street: 169 skinned draws, 97,753 triangles. By share: FaceGen head
skin 18.7k, clothes 14.4k, FaceGen hair 12.8k, armour with normal map 11.9k, hands / bare skin 11.5k, alpha-tested armour 9.5k,
cow 4.2k, the rest small. Nearly all people there are under about 80 px tall.
- **Drawn but never seen:** the inside of the mouth, at every distance (11 draws, 2.1k triangles at street). Dropped from level 1 on.
- FaceGen heads arrive as 2-3 draws of one material; their bone palettes agree in 3,710 of 5,139 extra pieces, so a level draws
  them as one.
- **The poses also draw the player's own body**, about 3,200 units above the camera and out of view: 24 draws, 15.2k triangles at
  all three poses (an artefact of the free camera, not in play). Both counts are given below.

**Implementation**
- `osk-actorlod` writes a sidecar, `actorlod.osk`: no actor pak changes. 2,217 of 2,245 skinned meshes get levels,
  **12,953,674 B** (6.0 % of their 212.8 MB). Opaque + alpha-tested triangles 6.32M -> 1.45M (level 1) -> 0.86M (level 2). It
  checks every index it writes (0 failures).
- Simplification: meshopt on position + normal + texture coordinate + bone weights; every border vertex outside hair is locked (neck,
  wrist and armour seams); hair is simplified per card and keeps at least 80 % of its area or stays full; eyes, brows and blended
  pieces are untouched. Errors 0.8 / 2.5 units, heads x1.5.
- A level is index data behind the mesh in the same allocation, read async after the mesh. Selection per draw = `osk_meshlod_select`,
  without history (actor matrices are new each frame, so the history key never matched) and without the governor's multiplier (x5
  in m3, which would reach people near the camera).
- With cpu_skin on, a draw at level >= 1 uses the GPU-skinned program: few triangles are left, CPU skinning would still transform
  every vertex.

**Skinned draws / triangles at the matrix poses (HOST, m3)**

| pose | off | 1 px | 1.5 px | off, without the player | 1 px, without the player |
|---|---|---|---|---|---|
| street | 169 / 97,753 | 133 / 17,372 | 130 / 15,106 | 145 / 82,522 | 112 / 14,384 |
| market | 79 / 49,578 | 63 / 9,420 | 62 / 8,236 | 55 / 34,347 | 42 / 6,244 |
| gate | 54 / 30,497 | 44 / 6,125 | 44 / 6,125 | 30 / 15,266 | 23 / 3,137 |

Whole frame, governor on: street 280,771 -> 200,390, market 281,320 -> 241,162, gate 253,644 -> 229,272 triangles.

**Routes, average per frame, whole frame (HOST, m3, governor off)**

| route | draws off -> 1 px | triangles off -> 1 px (1.5 px) |
|---|---|---|
| whiterun_city | 638 -> 618 | 336,091 -> 289,964 (288,049) |
| whiterun_city, governor on | 572 -> 552 | 273,483 -> 226,959 |
| riverwood_approach | 554 -> 545 | 308,458 -> 280,942 (280,561) |
| riverwood_bridge_idle | 393 -> 385 | 280,099 -> 256,735 (255,199) |
| riverwood_whiterun_flythrough | 513 -> 508 | 280,694 -> 263,450 (263,847) |
| whiterun_plains_vista | 307 -> 304 | 246,224 -> 235,392 (235,392) |
| riverwood_walk | 373 -> 372 | 236,641 -> 230,762 (229,453) |
| riverwood_interior | 200 -> 200 | 55,184 -> 52,236 (49,130) |

**Memory (HOST):** whiterun_city peak mesh memory 36,665 -> 36,978 KB (+0.31 MB); the largest rise on any route is +0.51 MB
(flythrough). The whole pak is never loaded. Off = nothing mounted, no change.

**PREDICTED GPU saving at 1 px** (24-39 ns per skinned triangle: the HARDWARE people rows over the HOST counts, with and without
8.5 us per draw taken out first): street 1.9-3.1 ms, market 1.0-1.6 ms, gate 0.6-1.0 ms. The player artefact is part of that;
without it, as in play: 1.6-2.7, 0.7-1.1, 0.3-0.5 ms. The real saving can be lower, because a level shares fewer vertices between
triangles and the pixel cost stays.

**Images (EMULATOR, muted, Whiterun, off / on):** near (330 units): 1.5 px leaves the person at full detail. Level 2 forced there
(100 px): no crack, hair whole, the feet and the collar visibly simpler. Middle (about 650 units) and far (street pose): no
difference seen by eye; people move between runs, so no pixel compare. cpu_skin 1 + `gfx_par_prep.txt` 2 with levels on: 6,600
frames, 0 parallel-prep mismatches. Every run, off included, ended with the emulator's usual access-violation line (exit 1).

**Tests:** ctest 84/84 (HOST), Vita build, check_no_gl. New `test_asset_actorlod`: wrong key / stale / truncated / malformed entries
change nothing; level by distance; residency incl. stale, missing, cut entries and releases during either read; osk-actorlod on a
synthetic figure (border kept, hair area and cards kept, blended piece untouched, pieces merged).

**Decision:** default OFF (`actor_lod.txt` = px). 1 px already gives 97 % of the triangles 1.5 px saves, so 1 px is the candidate.

    scripts/vita_auto.sh --no-routes --upload ~/OpenSK-Vita-data-actorlod/actorlod.osk --file quality.txt=m3 \
      --file data_root.txt=ux0:data/opensk_full/ --file actor_lod.txt=1 \
      --file "gpu_matrix.txt=$(cat bench/matrix/actorlod_matrix.txt)" --tag actorlod_matrix

## 2026-12-10 — T-QUEST8: the faction questlines (HOST only)
No emulator or hardware run. Data: `~/OpenSK-Vita-data-quest8/` = links plus a new quest_ai.osk. What changed:
docs/quest/README.md "T-QUEST8". Baseline: c3825b3 with quest7 data.

**Questline chains, HOST.** `bench/script/quest_census.py --walk-speakers --chain …`, 4,000,000-frame cap. Forced stages:

| line | before | after | completed after |
|---|---|---|---|
| Companions C00, C01, C03..C06 | 13 | 0 | all |
| College MG01..MG08 | 12 | 0 | all |
| Thieves Guild TG00..TG09 | 23 | 0 | all |
| TGTQ01..TGTQ04 (after TG00..TG02) | 10 | 3 | all |
| Dark Brotherhood DB01Misc..DB11 | 51 | 0 | all |
| Civil War, Imperial (CW00A, CW01A, CW02A, CW03) | 9 | 0 | all but CW00A |
| Civil War, Sons (CW00B, CW01B, CW02B, CW03) | 8 | 0 | all but CW00B |
| Daedric quests, 15 lines (level 30, 1,500,000-frame cap) | 82 | 11 | all 15 (their DA* quests) |
| **main quest MQ101..MQ305** | **0** | **0** | all but MQ102A |

- The "after" runs of the Civil War start with MQ101..MQ104 (the war waits for the dragon at the watchtower); the
  "before" runs did not. CW00A / CW00B have no "complete quest" stage in the game data; their last stage is reached. C02 has no
  starter in the game data and is left out. MQ102A is the opening that MQ102 replaces.
- The three TGTQ stages are stage 10, set by another quest's stage in play; the chain starts these quests directly.
- Daedric, forced before → after: DA01 1 → 0, DA02 10 → 5, DA03 9 → 0, DA04 4 → 1, DA05 7 → 0, DA06 3 → 0, DA07 8 → 0,
  DA08 9 → 3, DA09 2 → 0, DA10 7 → 0, DA11 7 → 1, DA13 9 → 0, DA14 0 → 0, DA15 2 → 1, DA16 4 → 0. What is left: no
  sacrificed follower (DA02), no perk to take blood (DA04 50), no pickpocketing (DA08 40), no second message-box button
  (DA11 70), the Wabbajack tasks (DA15 150), two stages that nothing in the game sets (DA08 1 and 51).

Each cell is natural / dialogue / forced stages:

| quest | before | after | | quest | before | after |
|---|---|---|---|---|---|---|
| C00 | 3 / 2 / 2 | 6 / 2 / 0 | | TG06 | 1 / 6 / 4 | 4 / 6 / 0 |
| C01 | 0 / 1 / 4 | 2 / 4 / 0 | | TG07 | 3 / 6 / 3 | 4 / 6 / 0 |
| C03 | 2 / 4 / 1 | 2 / 4 / 0 | | TG08A | 8 / 5 / 4 | 12 / 5 / 0 |
| C04 | 0 / 2 / 2 | 1 / 2 / 0 | | TG08B | 6 / 3 / 1 | 8 / 4 / 0 |
| C05 | 1 / 2 / 1 | 2 / 2 / 0 | | TG09 | 5 / 3 / 1 | 6 / 3 / 0 |
| C06 | 6 / 5 / 2 | 7 / 6 / 0 | | DB01Misc | 0 / 4 / 1 | 0 / 4 / 0 |
| MG01 | 1 / 3 / 4 | 3 / 3 / 0 | | DB01 | 1 / 2 / 1 | 2 / 2 / 0 |
| MG02 | 3 / 5 / 2 | 4 / 6 / 0 | | DB02 | 1 / 1 / 5 | 2 / 3 / 0 |
| MG03 | 1 / 5 / 1 | 2 / 5 / 0 | | DB03 | 0 / 2 / 8 | 2 / 5 / 0 |
| MG04 | 1 / 5 / 3 | 2 / 7 / 0 | | DB04 | 0 / 3 / 5 | 2 / 5 / 0 |
| MG05 | 3 / 2 / 1 | 2 / 4 / 0 | | DB05 | 0 / 1 / 2 | 1 / 2 / 0 |
| mg06 | 6 / 5 / 1 | 6 / 7 / 0 | | DB06 | 1 / 2 / 3 | 0 / 4 / 0 |
| MG07 | 4 / 4 / 0 | 4 / 4 / 0 | | DB07 | 2 / 4 / 4 | 3 / 8 / 0 |
| MG08 | 2 / 3 / 1 | 3 / 3 / 0 | | DB08 | 0 / 3 / 5 | 3 / 5 / 0 |
| TG00 | 1 / 3 / 2 | 2 / 4 / 0 | | DB09 | 3 / 4 / 4 | 5 / 6 / 0 |
| TG01 | 1 / 6 / 1 | 2 / 6 / 0 | | DB10 | 9 / 2 / 6 | 15 / 2 / 0 |
| TG02 | 2 / 5 / 2 | 4 / 5 / 0 | | DB11 | 2 / 5 / 7 | 6 / 5 / 0 |
| TG03 | 4 / 6 / 0 | 5 / 7 / 0 | | CW01A | 2 / 2 / 0 | 3 / 2 / 0 |
| TG04 | 3 / 8 / 1 | 3 / 8 / 0 | | CW02A | 15 / 5 / 2 | 28 / 4 / 0 |
| TG05 | 2 / 3 / 4 | 4 / 3 / 0 | | CW01B | 1 / 4 / 0 | 1 / 4 / 0 |

A replay is not bit-for-bit repeatable over engine versions: a change in timing sends the simulated player another way.
Forced counts are from one run of the final build; the main-quest chain ran several times while the build was made,
and each stage it forced was followed to its cause and fixed.

**Quest CPU, HOST** (M-class Mac, not Vita; heavily loaded, load average 30–630). MQ101 + MQ102 + MQ103, 400,000 frames,
the old and the new build at the same time, three times (before the last story-event and scene fixes):

| | before | after |
|---|---|---|
| quest updates, µs a frame avg | 16.0 / 20.6 / 17.6 | 22.3 / 25.6 / 22.4 |
| frame µs avg | 17.9 / 23.0 / 19.6 | 24.6 / 28.2 / 24.5 |
| frame µs p50 | 9 / 10 / 9 | 11 / 12 / 11 |
| frame µs p99 | 94 / 136 / 109 | 129 / 181 / 145 |
| updates over 2 ms (of 400,000) | 137 / 252 / 168 | 217 / 265 / 200 |

About +5 µs a frame (+24–39 %). Part of it is work that did not happen before: more scenes and packages of the same
quests run. One case is far cheaper: the Companions chain went from 739 to 15 µs a frame (a button that activated
itself over and over). Vita cost, PREDICTED: 0.1–0.2 ms a frame, inside the 1 ms budget; not measured.

**Memory:** quest state 835 → 885 KB (+50 KB), spell index 12.8 KB, quest_ai.osk 4,582,346 → 4,702,860 bytes (+120.5 KB).
The VM heap is unchanged (6,144 KB).

**Tests:** ctest 84/84 (HOST), Vita build. New cases in test_quest, test_dialogue and test_script_pex_vm: restart of a
quest, alias events, self-activation, IsChild, perks, race keywords, a loop that yields, None and numbers, hours until
reset, scenes that end their quest, a scene of a stopped quest, story events and event aliases.

## 2026-12-10 — T-LODSNOW + T-LODLIGHT: distant scenery like the original (HOST + EMULATOR; HARDWARE pending)

**What was wrong**
1. The normal maps of the distant objects (.bto) are tangent-space. The converter marked them model-space, so every distant rock
   was lit as if it faced the same way.
2. The converter merged the game's snow shapes (`objsnow`, `objsnowHD`) with the bare ones, so distant rocks had no snow.
3. Terrain LOD lacked the original's noise factor (x 0.5475 on average) and the normal's part in the ambient light.
4. Tree LOD was lit like near foliage: 2.33 instead of the 1.2 measured in the real game at noon.

**Pictures (EMULATOR, clear weather 81A, 12 h; mean RGB of matched regions).** Before = `lod_snow.txt` 0 + `lod_light.txt` 0.

| region (market12 unless noted) | real | before | after |
|---|---|---|---|
| trees and slope, left | 98,127,131 | 126,148,147 | 108,129,134 |
| trees, darkest quarter | 83,111,113 | 110,131,131 | 94,115,117 |
| LOD ground | 98,123,126 | 120,139,137 | 105,124,127 |
| snow patch on the terrain | 127,155,161 | 173,193,194 | 136,157,163 |
| middle rock | 116,147,157 | 115,138,149 | 125,148,158 |
| mountain, right | 151,186,199 | 155,182,194 | 166,193,206 |
| mountain, far left | 138,174,187 | 143,170,182 | 159,186,198 |
| start12: mountain | 143,173,185 | 114,137,147 | 137,161,172 |
| start12: mountain top | 144,177,190 | 131,156,168 | 161,187,199 |

RMS difference from the real picture over the distant part (16-pixel blocks): market12 23.4 -> 9.7, start12 35.4 -> 23.0.
Part of the rest is the mist over the mountains in the real picture, which we do not draw. `~/OpenSK-Vita-shots/distant/`.

**Deliberate difference:** level 8 blocks use the HD shapes' snow rule (`OSK_LODSNOW_AS_HD`). We draw level 8 from 5 cells on; the
reference (High settings) still draws level 4 with HD shapes there. With the plain rule start12's mountain was a smooth white.

**Cost:** docs/visual/SHADER_STATS.md. Distant snowy rocks 11 instructions and 2 textures per pixel, as before (vertex 33 -> 56);
bare ones 11 -> 5 and 2 -> 1; terrain LOD 11 -> 12. PREDICTED: about neutral. HARDWARE not measured. `lod_snow.txt` 2 is the
cheaper form (5 instructions, 1 texture; smooth snow).

**Memory:** `lodsnow.osk` 29,360 B, resident. **Tests:** ctest 85/85 (HOST), Vita build.

## 2026-12-17 — Issue #4 branch vs main (HARDWARE A/B, same card data)

Builds: main `4b846108` and `issue4/fx-alduin` `a20f5999` (effect models, spell art, dragon perches, character fixes, lip
jaw, menu flicker, terrain single-light shader removed). Both ran on the same card with the issue #4 paks (records,
particles, particles_tex, magicfx, magicfx_tex, atsolid, menu_meshes, actors_npc with jaws, voices). Main reads them too
(no format version changes). Runs: `vita_usb.py run`, muted. Folders: bench/hardware/engine_20261217_1847_*_issue4_routes_full,
_1900_*_MAIN_4b846108_routes_full, _1857_*_issue4_intro_perf, _1910_*_MAIN_4b846108_intro_perf.

routes_full (frame time is held at 16.68 ms by vsync on both; CPU per frame is the comparison):

| route | build | p99 ms | CPU mean ms | CPU p95 ms | draws | k tris | hitches |
|---|---|---|---|---|---|---|---|
| eastmarch_gallop | main | 19.61 | 6.18 | 10.79 | 153 | 85.1 | 0 |
| eastmarch_gallop | branch | 19.51 | 6.25 | 10.87 | 154 | 85.1 | 0 |
| riften_city_flyover | main | 18.59 | 8.30 | 11.71 | 374 | 145.9 | 0 |
| riften_city_flyover | branch | 18.79 | 8.32 | 11.61 | 377 | 148.2 | 0 |
| solitude_approach | main | 19.93 | 5.87 | 8.87 | 116 | 60.0 | 0 |
| solitude_approach | branch | 19.83 | 6.02 | 9.29 | 116 | 59.9 | 0 |

Intro (intro.txt 600 s, fps per 2400 frames from the `intro: frame` lines; same stages at the same frames on both):
every segment within 0.4 fps of main; the dragon attack (frames 21600-26400) 57.7/57.8 main, 57.5/57.4 branch. Whole
cutscene 57.3 vs 57.2 fps; after it 59.0 vs 58.9 fps, frames over 25 ms 260 vs 275. Verdict: no regression beyond run noise.

Notes: a BMP screenshot stalls its frame for about 3.4 s, so runs with many shots.txt frames are not timing runs. The
jaw-enabled actors_npc.osk makes the old actorlod.osk stale for a mesh (full detail); rebuild it with the actors
(`convert_all.py --only actorlod --redo actorlod`).

### 2026-12-17 — governor near-camera protection (`8365f793`, HARDWARE)

The frame-cost governor no longer drops, shrinks or coarsens anything within 1500 units of the camera (issue #4 pop-in).
Same card data as above (actorlod.osk rebuilt). Folders: bench/hardware/engine_20261217_1943_8365f793_issue4_govnear_routes_full,
_1953_8365f793_issue4_govnear_intro_perf2.

| route | build | p99 ms | CPU mean ms | CPU p95 ms | draws | k tris | hitches |
|---|---|---|---|---|---|---|---|
| eastmarch_gallop | main | 19.61 | 6.18 | 10.79 | 153 | 85.1 | 0 |
| eastmarch_gallop | near | 19.66 | 6.24 | 10.99 | 154 | 85.1 | 0 |
| riften_city_flyover | main | 18.59 | 8.30 | 11.71 | 374 | 145.9 | 0 |
| riften_city_flyover | near | 18.88 | 8.38 | 11.70 | 366 | 139.4 | 0 |
| solitude_approach | main | 19.93 | 5.87 | 8.87 | 116 | 60.0 | 0 |
| solitude_approach | near | 19.87 | 5.86 | 9.05 | 116 | 60.0 | 0 |

Intro (intro_bench totals): cutscene 57.7 fps (main 57.3, branch before 57.2), frames over 25 ms 297 (main 484); after the
cutscene 58.8 fps (main 59.0, branch before 58.9), over 25 ms 310 (main 260). Verdict: no regression beyond run noise.
