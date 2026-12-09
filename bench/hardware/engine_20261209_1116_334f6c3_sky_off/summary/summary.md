# Benchmark summary (/Users/jwalr/OpenSK-Vita/bench/hardware/engine_20261209_1116_334f6c3_sky_off/summary)

| route | label | frames | avg ms | p50 | p95 | p99 | 1% low | 0.1% low | cpu avg | cpu p95 | draws | tris | prog | tex chg | mesh/tex/terr MB | late req | alloc fail | hitches | unsampled avg / p99 / max | unsampled hitches |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| riverwood_approach | HARDWARE | 661 | 35.08 | 33.37 | 43.48 | 105.49 | 109.19 | 111.17 | 16.110 | 22.369 | 811 | 519615 | 179 | 500 | 31.8/48.5/2.7 | 14 | 0 | 25 | 32.70 / 48.88 / 66.77 | 3 |
| riverwood_bridge_idle | HARDWARE | 901 | 34.50 | 33.37 | 33.41 | 100.23 | 100.32 | 100.50 | 12.992 | 13.903 | 760 | 498983 | 157 | 645 | 31.8/49.1/2.7 | 0 | 0 | 30 | 32.24 / 33.41 / 47.32 | 0 |
| riverwood_interior | HARDWARE | 661 | 33.72 | 33.37 | 33.40 | 84.45 | 84.82 | 85.35 | 4.903 | 6.406 | 259 | 58279 | 28 | 133 | 25.2/52.0/2.7 | 0 | 0 | 22 | 32.01 / 33.41 / 33.90 | 0 |
| riverwood_walk | HARDWARE | 421 | 34.44 | 33.37 | 37.32 | 99.67 | 102.11 | 103.88 | 12.875 | 16.672 | 681 | 457020 | 147 | 507 | 31.0/52.0/2.7 | 0 | 0 | 15 | 32.26 / 41.31 / 50.08 | 1 |
| riverwood_whiterun_flythrough | HARDWARE | 811 | 36.39 | 33.37 | 50.08 | 103.36 | 112.10 | 125.20 | 14.817 | 20.038 | 799 | 442737 | 223 | 612 | 31.0/53.4/4.3 | 1 | 0 | 54 | 34.15 / 55.32 / 66.77 | 37 |
| whiterun_plains_vista | HARDWARE | 601 | 34.20 | 33.37 | 33.92 | 95.99 | 96.38 | 96.64 | 8.812 | 10.157 | 588 | 452164 | 84 | 541 | 28.6/52.0/4.3 | 0 | 0 | 22 | 32.12 / 49.95 / 50.08 | 2 |

Unsampled = without the GPU timing sample frames (gfx_gpu_timing drains the GPU: ~130 ms each on HARDWARE). Use the unsampled columns for frame pacing on runs with GPU timing on.

HOST = mock GPU on the dev Mac (CPU zones/counters only). EMULATOR = Vita3K (correctness/counters only). PREDICTED = hwsim, provisional. Only HARDWARE rows are Vita performance.
