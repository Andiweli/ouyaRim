# Benchmark summary (/Users/jwalr/OpenSK-Vita/bench/hardware/engine_20261209_1340_f0efd3c_gov_31_16_5/summary)

| route | label | frames | avg ms | p50 | p95 | p99 | 1% low | 0.1% low | cpu avg | cpu p95 | draws | tris | prog | tex chg | mesh/tex/terr MB | late req | alloc fail | hitches | unsampled avg / p99 / max | unsampled hitches |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| riverwood_approach | HARDWARE | 661 | 34.80 | 33.37 | 40.20 | 103.60 | 105.40 | 106.87 | 15.586 | 20.864 | 744 | 460857 | 171 | 514 | 31.8/50.2/2.7 | 12 | 0 | 22 | 32.49 / 42.47 / 47.16 | 0 |
| riverwood_bridge_idle | HARDWARE | 901 | 34.50 | 33.37 | 40.77 | 98.98 | 99.10 | 99.50 | 12.936 | 13.881 | 713 | 446200 | 160 | 667 | 31.8/50.7/2.7 | 0 | 0 | 30 | 32.28 / 40.95 / 48.58 | 0 |
| riverwood_interior | HARDWARE | 661 | 33.77 | 33.37 | 33.42 | 88.02 | 88.49 | 89.03 | 5.052 | 6.326 | 248 | 57107 | 30 | 134 | 19.2/52.0/2.7 | 0 | 0 | 22 | 31.98 / 33.45 / 33.94 | 0 |
| riverwood_walk | HARDWARE | 421 | 34.32 | 33.37 | 37.73 | 97.64 | 99.98 | 102.36 | 12.757 | 16.217 | 645 | 407798 | 142 | 532 | 30.8/52.0/2.7 | 0 | 0 | 14 | 32.17 / 41.19 / 48.87 | 0 |
| riverwood_whiterun_flythrough | HARDWARE | 811 | 34.62 | 33.37 | 42.10 | 100.22 | 102.71 | 107.83 | 14.415 | 19.253 | 737 | 400140 | 198 | 612 | 31.0/53.6/4.3 | 1 | 0 | 29 | 32.44 / 49.40 / 50.05 | 2 |
| whiterun_plains_vista | HARDWARE | 601 | 34.42 | 33.37 | 47.83 | 97.97 | 98.43 | 98.76 | 9.178 | 10.295 | 593 | 448173 | 89 | 553 | 28.6/51.9/4.3 | 0 | 0 | 25 | 32.26 / 50.03 / 50.07 | 5 |

Unsampled = without the GPU timing sample frames (gfx_gpu_timing drains the GPU: ~130 ms each on HARDWARE). Use the unsampled columns for frame pacing on runs with GPU timing on.

HOST = mock GPU on the dev Mac (CPU zones/counters only). EMULATOR = Vita3K (correctness/counters only). PREDICTED = hwsim, provisional. Only HARDWARE rows are Vita performance.
