# Benchmark summary (/Users/jwalr/OpenSK-Vita/bench/hardware/engine_20261209_1039_217be1e_merged_main/summary)

| route | label | frames | avg ms | p50 | p95 | p99 | 1% low | 0.1% low | cpu avg | cpu p95 | draws | tris | prog | tex chg | mesh/tex/terr MB | late req | alloc fail | hitches | unsampled avg / p99 / max | unsampled hitches |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| riverwood_approach | HARDWARE | 661 | 35.68 | 33.37 | 50.05 | 105.58 | 109.36 | 111.24 | 15.960 | 22.299 | 812 | 519294 | 178 | 501 | 31.8/49.8/2.7 | 9 | 0 | 37 | 33.32 / 50.08 / 66.74 | 15 |
| riverwood_bridge_idle | HARDWARE | 901 | 34.50 | 33.37 | 33.41 | 100.48 | 100.58 | 100.89 | 12.831 | 13.664 | 768 | 501167 | 163 | 645 | 31.8/50.8/2.7 | 0 | 0 | 30 | 32.24 / 33.42 / 47.22 | 0 |
| riverwood_interior | HARDWARE | 661 | 33.72 | 33.37 | 33.40 | 84.46 | 85.03 | 85.54 | 4.878 | 6.390 | 259 | 58302 | 28 | 133 | 21.7/52.0/2.7 | 0 | 0 | 22 | 32.01 / 33.41 / 33.97 | 0 |
| riverwood_walk | HARDWARE | 421 | 34.48 | 33.37 | 40.28 | 99.41 | 101.39 | 103.46 | 12.693 | 16.390 | 681 | 457479 | 145 | 507 | 30.9/52.0/2.7 | 0 | 0 | 14 | 32.31 / 42.10 / 50.05 | 0 |
| riverwood_whiterun_flythrough | HARDWARE | 811 | 36.58 | 33.37 | 50.08 | 102.93 | 115.42 | 134.89 | 14.642 | 19.808 | 798 | 442449 | 220 | 612 | 31.0/53.9/4.3 | 0 | 0 | 73 | 34.30 / 50.09 / 66.73 | 46 |
| whiterun_plains_vista | HARDWARE | 601 | 34.17 | 33.37 | 33.89 | 95.67 | 96.46 | 96.72 | 8.749 | 10.070 | 588 | 452164 | 87 | 540 | 29.0/51.9/4.3 | 0 | 0 | 20 | 32.10 / 49.75 / 50.04 | 0 |

Unsampled = without the GPU timing sample frames (gfx_gpu_timing drains the GPU: ~130 ms each on HARDWARE). Use the unsampled columns for frame pacing on runs with GPU timing on.

HOST = mock GPU on the dev Mac (CPU zones/counters only). EMULATOR = Vita3K (correctness/counters only). PREDICTED = hwsim, provisional. Only HARDWARE rows are Vita performance.
