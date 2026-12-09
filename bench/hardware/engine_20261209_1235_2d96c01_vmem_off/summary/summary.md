# Benchmark summary (/Users/jwalr/OpenSK-Vita/bench/hardware/engine_20261209_1235_2d96c01_vmem_off/summary)

| route | label | frames | avg ms | p50 | p95 | p99 | 1% low | 0.1% low | cpu avg | cpu p95 | draws | tris | prog | tex chg | mesh/tex/terr MB | late req | alloc fail | hitches | unsampled avg / p99 / max | unsampled hitches |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| riverwood_approach | HARDWARE | 661 | 36.69 | 33.37 | 50.09 | 106.60 | 115.10 | 145.06 | 16.236 | 22.414 | 834 | 519541 | 183 | 507 | 31.7/48.3/2.7 | 10 | 0 | 52 | 34.27 / 55.92 / 66.73 | 31 |
| riverwood_bridge_idle | HARDWARE | 901 | 34.53 | 33.37 | 33.42 | 101.03 | 101.17 | 101.50 | 13.033 | 13.883 | 779 | 499878 | 159 | 650 | 29.8/49.1/2.7 | 0 | 0 | 30 | 32.25 / 33.47 / 50.01 | 0 |
| riverwood_interior | HARDWARE | 661 | 33.74 | 33.37 | 33.42 | 87.84 | 88.62 | 89.25 | 4.940 | 6.384 | 259 | 58446 | 28 | 133 | 17.7/50.0/2.7 | 0 | 0 | 22 | 31.97 / 33.45 / 33.96 | 0 |
| riverwood_walk | HARDWARE | 421 | 34.63 | 33.37 | 44.20 | 100.45 | 102.67 | 105.43 | 12.922 | 16.797 | 700 | 457932 | 150 | 513 | 29.4/50.0/2.7 | 0 | 0 | 15 | 32.42 / 48.53 / 50.10 | 1 |
| riverwood_whiterun_flythrough | HARDWARE | 811 | 37.77 | 33.37 | 50.09 | 105.72 | 123.77 | 143.28 | 15.077 | 20.370 | 819 | 443670 | 220 | 617 | 30.1/50.8/4.3 | 1 | 0 | 61 | 35.40 / 55.39 / 66.76 | 36 |
| whiterun_plains_vista | HARDWARE | 601 | 34.39 | 33.37 | 47.43 | 98.59 | 98.86 | 99.00 | 8.923 | 10.080 | 607 | 453070 | 88 | 546 | 29.0/49.8/4.3 | 0 | 0 | 23 | 32.22 / 50.03 / 50.08 | 3 |

Unsampled = without the GPU timing sample frames (gfx_gpu_timing drains the GPU: ~130 ms each on HARDWARE). Use the unsampled columns for frame pacing on runs with GPU timing on.

HOST = mock GPU on the dev Mac (CPU zones/counters only). EMULATOR = Vita3K (correctness/counters only). PREDICTED = hwsim, provisional. Only HARDWARE rows are Vita performance.
