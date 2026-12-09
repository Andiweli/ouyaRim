# Benchmark summary (/Users/jwalr/OpenSK-Vita/bench/hardware/engine_20261209_1459_e982e56_full_routes/summary)

| route | label | frames | avg ms | p50 | p95 | p99 | 1% low | 0.1% low | cpu avg | cpu p95 | draws | tris | prog | tex chg | mesh/tex/terr MB | late req | alloc fail | hitches | unsampled avg / p99 / max | unsampled hitches |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| eastmarch_gallop | HARDWARE | 991 | 33.92 | 33.37 | 33.41 | 89.48 | 91.60 | 94.01 | 12.595 | 18.186 | 460 | 298688 | 92 | 366 | 31.0/50.8/5.0 | 0 | 0 | 33 | 32.07 / 33.44 / 44.98 | 0 |
| riften_city_flyover | HARDWARE | 841 | 34.08 | 33.37 | 33.43 | 95.81 | 99.87 | 104.23 | 11.002 | 17.054 | 575 | 310344 | 92 | 339 | 28.7/48.8/0.7 | 0 | 0 | 28 | 32.12 / 33.87 / 46.26 | 0 |
| solitude_approach | HARDWARE | 931 | 33.90 | 33.37 | 33.43 | 93.44 | 95.18 | 97.31 | 12.310 | 19.157 | 393 | 306622 | 61 | 388 | 35.6/48.9/5.0 | 11 | 0 | 31 | 32.05 / 33.90 / 45.02 | 0 |

Unsampled = without the GPU timing sample frames (gfx_gpu_timing drains the GPU: ~130 ms each on HARDWARE). Use the unsampled columns for frame pacing on runs with GPU timing on.

HOST = mock GPU on the dev Mac (CPU zones/counters only). EMULATOR = Vita3K (correctness/counters only). PREDICTED = hwsim, provisional. Only HARDWARE rows are Vita performance.
