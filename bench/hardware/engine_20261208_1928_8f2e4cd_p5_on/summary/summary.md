# Benchmark summary (/Users/jwalr/OpenSK-Vita/bench/hardware/engine_20261208_1928_8f2e4cd_p5_on/summary)

| route | label | frames | avg ms | p50 | p95 | p99 | 1% low | 0.1% low | cpu avg | cpu p95 | draws | tris | prog | tex chg | mesh/tex/terr MB | late req | alloc fail | hitches | unsampled avg / p99 / max | unsampled hitches |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| riverwood_approach | HARDWARE | 661 | 45.78 | 40.57 | 70.36 | 124.75 | 149.35 | 182.66 | 24.119 | 65.799 | 1580 | 562424 | 37 | 521 | 26.1/45.2/2.7 | 0 | 0 | 106 | 43.14 / 74.26 / 86.15 | 103 |
| riverwood_bridge_idle | HARDWARE | 901 | 39.50 | 33.37 | 50.08 | 133.24 | 133.41 | 133.70 | 17.031 | 20.334 | 1794 | 649381 | 44 | 704 | 26.1/46.2/2.7 | 0 | 0 | 95 | 36.35 / 50.09 / 50.35 | 65 |
| riverwood_interior | HARDWARE | 661 | 33.72 | 33.37 | 33.40 | 84.49 | 84.93 | 85.70 | 4.356 | 5.526 | 269 | 65265 | 19 | 129 | 24.6/52.0/2.7 | 0 | 0 | 22 | 32.01 / 33.41 / 33.85 | 0 |
| riverwood_walk | HARDWARE | 421 | 37.45 | 33.37 | 50.09 | 108.55 | 114.69 | 120.17 | 11.808 | 15.770 | 1146 | 478581 | 26 | 496 | 23.7/52.0/2.7 | 0 | 0 | 37 | 35.16 / 50.09 / 66.73 | 31 |
| riverwood_whiterun_flythrough | HARDWARE | 811 | 37.54 | 33.37 | 50.08 | 113.69 | 123.27 | 139.65 | 17.306 | 38.623 | 1492 | 471883 | 88 | 627 | 28.3/52.0/4.3 | 0 | 0 | 49 | 35.13 / 50.08 / 66.73 | 29 |
| whiterun_plains_vista | HARDWARE | 601 | 42.89 | 33.40 | 66.73 | 127.34 | 133.83 | 142.35 | 24.079 | 51.356 | 1736 | 487814 | 46 | 650 | 23.6/51.9/4.3 | 0 | 0 | 172 | 40.41 / 66.74 / 66.79 | 152 |

Unsampled = without the GPU timing sample frames (gfx_gpu_timing drains the GPU: ~130 ms each on HARDWARE). Use the unsampled columns for frame pacing on runs with GPU timing on.

HOST = mock GPU on the dev Mac (CPU zones/counters only). EMULATOR = Vita3K (correctness/counters only). PREDICTED = hwsim, provisional. Only HARDWARE rows are Vita performance.
