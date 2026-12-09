# Benchmark summary (/Users/jwalr/OpenSK-Vita/bench/hardware/engine_20261209_1231_2d96c01_vmem/summary)

| route | label | frames | avg ms | p50 | p95 | p99 | 1% low | 0.1% low | cpu avg | cpu p95 | draws | tris | prog | tex chg | mesh/tex/terr MB | late req | alloc fail | hitches | unsampled avg / p99 / max | unsampled hitches |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| riverwood_approach | HARDWARE | 661 | 35.73 | 33.37 | 50.06 | 106.75 | 110.36 | 112.18 | 16.215 | 22.335 | 831 | 519819 | 183 | 507 | 31.8/49.1/2.7 | 7 | 0 | 37 | 33.33 / 50.08 / 55.85 | 15 |
| riverwood_bridge_idle | HARDWARE | 901 | 34.53 | 33.37 | 33.42 | 101.26 | 101.35 | 101.60 | 13.057 | 13.862 | 788 | 502153 | 164 | 652 | 31.8/49.6/2.7 | 0 | 0 | 30 | 32.24 / 33.44 / 50.05 | 0 |
| riverwood_interior | HARDWARE | 661 | 33.77 | 33.37 | 33.43 | 88.12 | 88.62 | 89.63 | 4.943 | 6.387 | 259 | 58307 | 27 | 133 | 21.9/52.0/2.7 | 0 | 0 | 22 | 31.99 / 33.45 / 33.88 | 0 |
| riverwood_walk | HARDWARE | 421 | 34.63 | 33.37 | 45.62 | 100.41 | 102.53 | 104.83 | 12.955 | 16.689 | 699 | 458281 | 146 | 513 | 30.9/52.0/2.7 | 0 | 0 | 14 | 32.43 / 49.73 / 50.03 | 0 |
| riverwood_whiterun_flythrough | HARDWARE | 811 | 37.60 | 33.37 | 50.09 | 105.14 | 122.74 | 143.33 | 14.977 | 20.306 | 818 | 443502 | 220 | 616 | 31.0/53.6/4.3 | 1 | 0 | 66 | 35.24 / 55.40 / 66.70 | 39 |
| whiterun_plains_vista | HARDWARE | 601 | 34.34 | 33.37 | 46.81 | 98.58 | 98.96 | 99.21 | 8.947 | 10.265 | 607 | 453070 | 87 | 548 | 28.6/52.0/4.3 | 0 | 0 | 22 | 32.16 / 48.95 / 50.09 | 2 |

Unsampled = without the GPU timing sample frames (gfx_gpu_timing drains the GPU: ~130 ms each on HARDWARE). Use the unsampled columns for frame pacing on runs with GPU timing on.

HOST = mock GPU on the dev Mac (CPU zones/counters only). EMULATOR = Vita3K (correctness/counters only). PREDICTED = hwsim, provisional. Only HARDWARE rows are Vita performance.
