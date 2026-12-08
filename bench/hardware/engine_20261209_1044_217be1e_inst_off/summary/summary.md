# Benchmark summary (/Users/jwalr/OpenSK-Vita/bench/hardware/engine_20261209_1044_217be1e_inst_off/summary)

| route | label | frames | avg ms | p50 | p95 | p99 | 1% low | 0.1% low | cpu avg | cpu p95 | draws | tris | prog | tex chg | mesh/tex/terr MB | late req | alloc fail | hitches | unsampled avg / p99 / max | unsampled hitches |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| riverwood_approach | HARDWARE | 661 | 35.26 | 33.37 | 50.06 | 106.93 | 110.17 | 112.44 | 16.799 | 23.426 | 1298 | 519103 | 36 | 501 | 31.8/49.7/2.7 | 15 | 0 | 34 | 32.87 / 53.33 / 59.03 | 12 |
| riverwood_bridge_idle | HARDWARE | 901 | 34.50 | 33.37 | 33.41 | 100.39 | 100.51 | 100.73 | 13.019 | 13.787 | 1062 | 498960 | 35 | 643 | 31.8/50.7/2.7 | 0 | 0 | 30 | 32.24 / 33.41 / 47.64 | 0 |
| riverwood_interior | HARDWARE | 661 | 33.72 | 33.37 | 33.41 | 84.52 | 84.98 | 86.17 | 4.873 | 6.272 | 269 | 58203 | 21 | 133 | 21.9/52.0/2.7 | 0 | 0 | 22 | 32.01 / 33.41 / 33.93 | 0 |
| riverwood_walk | HARDWARE | 421 | 34.59 | 33.37 | 41.03 | 100.65 | 102.31 | 103.93 | 13.013 | 16.940 | 1056 | 457237 | 24 | 507 | 30.9/52.0/2.7 | 0 | 0 | 17 | 32.41 / 50.00 / 50.10 | 3 |
| riverwood_whiterun_flythrough | HARDWARE | 811 | 35.86 | 33.37 | 50.06 | 104.18 | 110.18 | 121.26 | 15.152 | 20.455 | 1276 | 442636 | 84 | 612 | 31.0/53.8/4.3 | 0 | 0 | 56 | 33.60 / 50.08 / 66.75 | 29 |
| whiterun_plains_vista | HARDWARE | 601 | 34.20 | 33.37 | 33.89 | 95.73 | 96.04 | 96.39 | 8.843 | 10.169 | 753 | 452164 | 36 | 544 | 28.6/52.0/4.3 | 0 | 0 | 23 | 32.13 / 49.73 / 50.08 | 3 |

Unsampled = without the GPU timing sample frames (gfx_gpu_timing drains the GPU: ~130 ms each on HARDWARE). Use the unsampled columns for frame pacing on runs with GPU timing on.

HOST = mock GPU on the dev Mac (CPU zones/counters only). EMULATOR = Vita3K (correctness/counters only). PREDICTED = hwsim, provisional. Only HARDWARE rows are Vita performance.
