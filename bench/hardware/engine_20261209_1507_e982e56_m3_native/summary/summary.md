# Benchmark summary (/Users/jwalr/OpenSK-Vita/bench/hardware/engine_20261209_1507_e982e56_m3_native/summary)

| route | label | frames | avg ms | p50 | p95 | p99 | 1% low | 0.1% low | cpu avg | cpu p95 | draws | tris | prog | tex chg | mesh/tex/terr MB | late req | alloc fail | hitches | unsampled avg / p99 / max | unsampled hitches |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| riverwood_approach | HARDWARE | 1321 | 18.25 | 16.68 | 33.36 | 58.20 | 62.28 | 71.71 | 9.949 | 13.542 | 495 | 232530 | 125 | 366 | 31.1/46.5/1.0 | 15 | 0 | 87 | 16.86 / 33.37 / 33.40 | 43 |
| riverwood_bridge_idle | HARDWARE | 1801 | 17.80 | 16.68 | 28.72 | 54.87 | 54.92 | 55.00 | 7.758 | 8.424 | 362 | 201819 | 95 | 290 | 31.1/47.1/1.0 | 0 | 0 | 114 | 16.52 / 28.88 / 29.42 | 54 |
| riverwood_interior | HARDWARE | 1321 | 17.14 | 16.68 | 22.29 | 49.24 | 50.00 | 51.54 | 4.782 | 6.011 | 223 | 52545 | 42 | 119 | 21.9/52.0/1.0 | 0 | 0 | 48 | 16.05 / 23.65 / 26.80 | 4 |
| riverwood_walk | HARDWARE | 841 | 17.46 | 16.68 | 17.20 | 54.36 | 56.02 | 57.52 | 8.003 | 10.647 | 363 | 192937 | 92 | 271 | 26.1/52.0/1.0 | 0 | 0 | 30 | 16.22 / 22.80 / 25.54 | 2 |
| riverwood_whiterun_flythrough | HARDWARE | 1621 | 18.02 | 16.68 | 33.33 | 57.94 | 63.83 | 80.35 | 9.446 | 12.607 | 516 | 227975 | 146 | 452 | 30.2/52.0/4.0 | 0 | 0 | 92 | 16.66 / 33.37 / 33.41 | 37 |
| whiterun_city | HARDWARE | 1441 | 19.70 | 16.68 | 33.39 | 62.86 | 69.96 | 81.58 | 10.936 | 14.502 | 600 | 274585 | 120 | 412 | 33.2/52.4/0.4 | 7 | 0 | 208 | 18.26 / 33.40 / 33.42 | 160 |
| whiterun_plains_vista | HARDWARE | 1201 | 17.24 | 16.68 | 17.23 | 50.05 | 50.48 | 50.98 | 5.084 | 5.753 | 289 | 234254 | 45 | 271 | 17.6/26.6/2.4 | 0 | 0 | 40 | 16.11 / 22.65 / 23.36 | 0 |

Unsampled = without the GPU timing sample frames (gfx_gpu_timing drains the GPU: ~130 ms each on HARDWARE). Use the unsampled columns for frame pacing on runs with GPU timing on.

HOST = mock GPU on the dev Mac (CPU zones/counters only). EMULATOR = Vita3K (correctness/counters only). PREDICTED = hwsim, provisional. Only HARDWARE rows are Vita performance.
