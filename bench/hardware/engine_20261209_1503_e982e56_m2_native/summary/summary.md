# Benchmark summary (/Users/jwalr/OpenSK-Vita/bench/hardware/engine_20261209_1503_e982e56_m2_native/summary)

| route | label | frames | avg ms | p50 | p95 | p99 | 1% low | 0.1% low | cpu avg | cpu p95 | draws | tris | prog | tex chg | mesh/tex/terr MB | late req | alloc fail | hitches | unsampled avg / p99 / max | unsampled hitches |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| riverwood_approach | HARDWARE | 881 | 26.72 | 27.43 | 39.60 | 82.19 | 84.11 | 85.45 | 14.641 | 19.486 | 696 | 335332 | 182 | 478 | 36.9/50.4/2.7 | 23 | 0 | 42 | 24.86 / 44.27 / 47.88 | 373 |
| riverwood_bridge_idle | HARDWARE | 1201 | 26.70 | 32.77 | 43.58 | 79.76 | 80.01 | 80.52 | 12.868 | 13.893 | 721 | 354876 | 162 | 689 | 32.6/50.3/2.7 | 0 | 0 | 40 | 24.88 / 43.74 / 44.37 | 561 |
| riverwood_interior | HARDWARE | 597 | 25.60 | 33.33 | 33.41 | 68.18 | 68.52 | 69.11 | 5.099 | 6.180 | 262 | 58007 | 35 | 137 | 17.9/52.0/2.7 | 0 | 0 | 20 | 24.15 / 33.87 / 42.84 | 279 |
| riverwood_walk | HARDWARE | 561 | 26.26 | 23.00 | 35.83 | 80.05 | 80.44 | 81.41 | 12.711 | 16.590 | 634 | 316292 | 141 | 540 | 32.8/51.6/2.7 | 0 | 0 | 30 | 24.59 / 38.08 / 42.11 | 258 |
| riverwood_whiterun_flythrough | HARDWARE | 1081 | 26.48 | 22.82 | 36.57 | 82.23 | 84.37 | 87.96 | 14.017 | 18.658 | 711 | 306620 | 201 | 596 | 33.6/52.0/3.7 | 2 | 0 | 59 | 24.69 / 39.38 / 51.12 | 490 |
| whiterun_city | HARDWARE | 961 | 26.77 | 26.38 | 43.75 | 83.23 | 86.89 | 90.68 | 13.888 | 18.799 | 715 | 335871 | 143 | 444 | 40.2/44.6/0.4 | 0 | 0 | 56 | 24.92 / 46.59 / 49.93 | 447 |
| whiterun_plains_vista | HARDWARE | 801 | 26.14 | 31.21 | 44.66 | 72.89 | 73.68 | 74.72 | 7.742 | 8.969 | 458 | 308495 | 100 | 338 | 28.6/32.1/2.4 | 0 | 0 | 31 | 24.53 / 45.54 / 47.74 | 374 |

Unsampled = without the GPU timing sample frames (gfx_gpu_timing drains the GPU: ~130 ms each on HARDWARE). Use the unsampled columns for frame pacing on runs with GPU timing on.

HOST = mock GPU on the dev Mac (CPU zones/counters only). EMULATOR = Vita3K (correctness/counters only). PREDICTED = hwsim, provisional. Only HARDWARE rows are Vita performance.
