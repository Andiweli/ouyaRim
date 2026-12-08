# Performance baseline

Rules: identical scene + settings per comparison; record device (real Vita model / Vita3K build), clocks,
build hash. Vita3K figures are labelled EMULATOR and never used for perf decisions. HOST figures (osk-sim,
mock GPU, Apple M4 Pro) measure our CPU code on a desktop; they catch regressions, they do not predict the
Vita.

**Hardware baseline: none yet.** No real Vita has run the routes. Stored baselines
(`bench/baselines/*.json`) are HOST and EMULATOR only and are labelled inside each file.

## Benchmark routes (P0, 2026-12-08)

`bench/routes/*.route` (format: bench/routes/README.md), played back by `engine/app/route.c` in both
executables; results per route: `frames.csv` (one row per frame) + `summary.json` (bench/host/README.md
schema + label, 0.1% low, CPU percentiles, late stream requests, allocation failures, residency peaks).

```sh
scripts/bench_slice.sh host   [route...] [--compare] [--update-baseline]   # HOST (osk-sim)
scripts/bench_slice.sh vita3k [route...] [--compare] [--update-baseline]   # EMULATOR (Vita3K, ~2.5 min)
scripts/bench_slice.sh hwsim  [route...]                                   # PREDICTED (needs hwsim-run)
scripts/bench_slice.sh import DIR                                          # HARDWARE files copied off a Vita
scripts/ci.sh --bench                                                      # optional CI step (host vs baseline)
```

`hwsim` calls Agent V's `hwsim-run` (`/Users/jwalr/Vita3K-hwsim/hwsim/tools/hwsim-run` or `$HWSIM_RUN`), which
installs into the fork's portable file system and has no data option: link the paks into
`<Vita3K-hwsim>/build-release/bin/portable/fs/ux0/data/opensk/` first (the script exits 3 with that hint
otherwise). Route files then carry `PREDICTED` (marker `bench_predicted`); hwsim's own whole-run summary lands
in `<out>/hwsim/`. No PREDICTED run has been taken yet.

Compare thresholds: `bench/baselines/thresholds_host.json` (frame times are 30 Hz sleep pacing on the host:
informational; CPU zones loose because other agents share the machine; counters tight) and
`thresholds_emulator.json` (timings informational, counters tight). `bench_compare.py` refuses to compare
runs with different labels.

The baseline numbers and how they were taken are in BENCHMARK_RESULTS.md ("Benchmark routes: first HOST +
EMULATOR baseline").

## Benchmarking on a real Vita

What you need: a Vita with HENkaku/Enso (taiHEN), VitaShell, the converted paks already in
`ux0:data/opensk/` (see HANDOFF.md; never commit or redistribute them), and a Mac/PC on the same Wi-Fi or a
USB cable.

1. **Build and install.** `cmake --preset vita && cmake --build --preset vita`, then copy
   `build/vita/engine/app/OpenSKVita.vpk` to the Vita (VitaShell: SELECT starts the FTP server; or USB
   mode) and install it from VitaShell. Note the commit: `git rev-parse --short HEAD`.
2. **Queue the routes.** On the Mac: `cat bench/routes/*.route > route.txt` (or a single route file), copy
   it to `ux0:data/opensk/route.txt`. Make sure `ux0:data/opensk/bench_emulator` and `bench_predicted` do
   **not** exist on the Vita (they mark emulator runs).
3. **Run.** Charge or plug in the Vita, close other apps, start OpenSK Vita and do not touch the
   controls. The routes auto-run one after another (warm-up included: about 2.5 minutes for the full set);
   the screen keeps the normal HUD. `ux0:data/opensk/log.txt` gets one `route: <name> [HARDWARE] ...` line
   per route and `route: all done` at the end; after that the game is interactive. Quit from the PS button.
4. **Collect.** Copy `ux0:data/opensk/bench_*_frames.csv`, `bench_*_summary.json` and `log.txt` to a folder
   on the Mac (VitaShell FTP: `ftp://<vita-ip>:1337/ux0:/data/opensk/`, or USB).
5. **Summarise and compare.** `scripts/bench_slice.sh import <folder>` writes `build/bench/<time>-import/`
   with `summary.md`. Check every summary says `"label": "HARDWARE"` (it is `UNVERIFIED` if the Vita has no
   taiHEN config: then the run cannot be trusted as hardware). Compare two hardware runs (for example two
   commits) with `bench/host/bench_compare.py A/<route>/summary.json B/<route>/summary.json`. Do **not**
   compare against the HOST/EMULATOR baselines (the tool refuses different labels).
6. **Record.** Add an entry to BENCHMARK_RESULTS.md (Hypothesis → Implementation → Test → Measurement →
   Decision) with the Vita model (PCH-1000/2000, PS TV), firmware, clocks (the app sets 444/222/222 MHz),
   build hash, battery/charging state, and the raw folder. Delete `route.txt` from the Vita afterwards, or
   the routes run again on the next launch.

**GPU attribution matrix (T-E5).** In the same launch, put an empty `ux0:data/opensk/gpu_matrix.txt` next to
`route.txt`. After the routes the app measures 25 renderer variants at 4 fixed poses (~8-12 more minutes; status line
at the top left; done when the HUD returns). Bring back `gpu_matrix.csv`, `gpu_matrix_meta.json` and `log.txt` too, run
`scripts/gpu_matrix_report.py <folder>`, and delete `gpu_matrix.txt` afterwards. Details and config:
docs/perf/E5_GPU_MATRIX.md.

Variance: run each route set at least twice and report both; with vsync at 30 Hz, `frame_ms` is quantised
to 33.3 ms multiples, so watch the CPU zones, `gpu_us`, the 1%/0.1% lows and the hitch count.
