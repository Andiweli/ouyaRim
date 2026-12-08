# Host benchmark tooling

## Comparing two runs

```sh
bench/host/bench_compare.py BASELINE CANDIDATE [--skip 120] [--thresholds limits.json]
bench/host/bench_compare.py --self-test          # also run by ctest (infra_bench_compare)
```

Each side is a `.json`, a `.csv`, or a folder with one of each (for example a
`scripts/vita3k_run.sh` results folder). Exit status: `0` no regression, `1` regression,
`2` unusable input.

When both files exist the CSV wins: it covers every recorded frame, while the JSON `window` covers
only the last 600. `--skip` drops warm-up frames (CSV only).

**Only compare runs of the same scene, build type and machine.** Vita3K timings are not performance
evidence; use them only to check that the pipeline works and that counters such as draw calls match.

## Route benchmarks

`scripts/bench_slice.sh {host|vita3k|hwsim|import}` runs `bench/routes/*.route` and writes one folder
per route (`frames.csv`, `summary.json`, `meta.json`); `--compare` checks against
`bench/baselines/<route>.<host|emulator>.json` with `bench/baselines/thresholds_<host|emulator>.json`.
Route files carry a `"label"` (HOST / EMULATOR / PREDICTED / HARDWARE / UNVERIFIED): runs with
different labels are refused unless `--allow-label-mismatch`. Route summaries add `low01_ms`
(0.1% low: mean of the slowest 0.1% of frames, at least one) and a `cpu` block (`cpu_p95_ms`,
`cpu_p99_ms` are compared); the CSV columns `t_s`, `cam_*` and `track_err` describe the run and are
ignored. Column list: bench/routes/README.md.

## File formats

These are what `osk_prof_export_csv` / `osk_prof_export_json` write (`engine/core/profile.c`, core
agent). The tool recomputes frame statistics with the same definitions: median of the two middle
values; p95/p99 by nearest rank; 1% low = mean of the slowest 1% of frames (at least one); hitch =
frame over 1.5 × median. Checked on the host against the profiler at commit `765117d`.

### CSV, one row per frame

```
frame,frame_ms,cpu_ms,hitch,<zone>_ms...,<counter>...
```

Any column ending in `_ms` other than `frame_ms` and `cpu_ms` is read as a CPU zone.

### JSON summary

```json
{
  "total_frames": 1800, "total_hitches": 3,
  "window": {"frames": 600, "avg_ms": 33.4, "median_ms": 33.3, "p95_ms": 34.1, "p99_ms": 41.0,
             "min_ms": 32.9, "max_ms": 55.2, "low1_ms": 44.8, "avg_fps": 29.9, "low1_fps": 22.3,
             "hitches": 2},
  "history_frames": 1800,
  "zones":    {"cull": {"avg_ms": 1.2, "max_ms": 3.0}},
  "counters": {"draw_calls": {"avg": 420, "max": 610}}
}
```

(The numbers above are illustrative, not measurements.)

## Counter names the tool understands

The app should publish these with `osk_prof_counter` every frame:

| Counter | Meaning | Rule |
|---|---|---|
| `draw_calls` | `OskRenderStats.draw_calls` | fail on +10% and +5 |
| `triangles` | `OskRenderStats.triangles` | fail on +10% and +5000 |
| `visible_objects` | `OskRenderStats.visible_objects` | warn on change (different scene?) |
| `tex_resident_kb` | resident texture memory | fail on +5% and +1 MiB |
| `gpu_mem_used_kb` | `OskRenderStats.gpu_mem_used_kb` | fail on +5% and +1 MiB |
| `mem_main_used_kb` | main-memory budget use | fail on +5% and +1 MiB |
| `stream_read_kb` | KiB read this frame; reported as `stream_kib_s` | warn on ±20% |
| `stream_stalls` | streaming stalls this frame (routes: requests completing >= 256 ms late) | fail on +0.002 per frame (average) |
| `program_changes`, `texture_changes` | `OskRenderStats` state changes | fail on +10% and +5 / +10 |
| `mesh_resident_kb`, `terrain_resident_kb` | residency per type | fail on +5% and +1 MiB / +512 KiB |
| `alloc_failures`, `res_failures` | route counters (bench/routes/README.md) | fail on +0.002 per frame |

Other counters are listed and only warned about. A counter or zone present on one side only is a
warning, so read the warnings: a metric that disappears cannot fail.

## Default thresholds

A metric fails only when it worsens by more than **both** its relative and absolute limit.

| Metric | Relative | Absolute |
|---|---|---|
| `avg_ms`, `median_ms` | 5% | 0.5 ms |
| `p95_ms` | 7% | 1 ms |
| `p99_ms`, `low1_ms` | 10% | 2 ms |
| `cpu_ms` | 7% | 0.5 ms |
| each zone | 10% | 0.3 ms |
| `hitches_per_1000` | any | 1 |

Override any of them with `--thresholds`, e.g. `{"zone:cull": {"rel": 0.25, "abs": 1.0}}`.

## `vita3k_smoke/`

A standalone VPK (title `OSKG00001`) for testing the Vita3K runner:

```sh
cmake -S bench/host/vita3k_smoke -B build/vita3k_smoke && cmake --build build/vita3k_smoke
scripts/vita3k_run.sh --vpk build/vita3k_smoke/smoke.vpk --done-marker 'smoke: done'
```

It crashes or hangs on request if `ux0:data/opensk/smoke_crash` or `smoke_hang` exists. Delete the
control file afterwards.
