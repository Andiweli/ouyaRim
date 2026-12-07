# Benchmark results

Format per experiment: **Hypothesis → Implementation → Test → Measurement → Decision**, with device,
build hash, scene, and raw data path (bench/results/*.json).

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
