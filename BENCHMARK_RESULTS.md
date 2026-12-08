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
