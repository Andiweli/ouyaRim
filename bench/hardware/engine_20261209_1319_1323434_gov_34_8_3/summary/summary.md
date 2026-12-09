# Benchmark summary (/Users/jwalr/OpenSK-Vita/bench/hardware/engine_20261209_1319_1323434_gov_34_8_3/summary)

| route | label | frames | avg ms | p50 | p95 | p99 | 1% low | 0.1% low | cpu avg | cpu p95 | draws | tris | prog | tex chg | mesh/tex/terr MB | late req | alloc fail | hitches | unsampled avg / p99 / max | unsampled hitches |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| riverwood_approach | HARDWARE | 661 | 35.09 | 33.37 | 43.02 | 106.39 | 109.29 | 110.75 | 16.758 | 22.656 | 832 | 504855 | 196 | 542 | 31.8/49.1/2.7 | 8 | 0 | 24 | 32.68 / 48.46 / 54.75 | 2 |
| riverwood_bridge_idle | HARDWARE | 901 | 34.53 | 33.37 | 33.45 | 101.70 | 101.75 | 101.89 | 13.721 | 14.607 | 814 | 505246 | 169 | 690 | 31.8/49.6/2.7 | 0 | 0 | 30 | 32.23 / 33.50 / 48.52 | 0 |
| riverwood_interior | HARDWARE | 661 | 33.80 | 33.37 | 33.42 | 88.25 | 88.66 | 89.48 | 5.117 | 6.667 | 259 | 58410 | 30 | 138 | 22.0/52.0/2.7 | 0 | 0 | 22 | 31.99 / 33.43 / 33.91 | 0 |
| riverwood_walk | HARDWARE | 421 | 34.40 | 33.37 | 33.90 | 100.22 | 102.41 | 104.79 | 13.468 | 17.336 | 709 | 443592 | 159 | 547 | 30.9/52.0/2.7 | 0 | 0 | 14 | 32.19 / 39.05 / 46.11 | 0 |
| riverwood_whiterun_flythrough | HARDWARE | 811 | 35.81 | 33.37 | 50.06 | 103.03 | 109.76 | 128.64 | 15.370 | 20.683 | 816 | 430278 | 228 | 636 | 31.0/53.6/4.3 | 1 | 0 | 49 | 33.55 / 50.08 / 50.10 | 22 |
| whiterun_plains_vista | HARDWARE | 601 | 34.37 | 33.37 | 46.12 | 98.49 | 98.83 | 99.09 | 9.376 | 10.629 | 613 | 453070 | 98 | 563 | 28.6/52.0/4.3 | 0 | 0 | 21 | 32.20 / 48.92 / 50.07 | 1 |

Unsampled = without the GPU timing sample frames (gfx_gpu_timing drains the GPU: ~130 ms each on HARDWARE). Use the unsampled columns for frame pacing on runs with GPU timing on.

HOST = mock GPU on the dev Mac (CPU zones/counters only). EMULATOR = Vita3K (correctness/counters only). PREDICTED = hwsim, provisional. Only HARDWARE rows are Vita performance.
