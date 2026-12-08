# Benchmark summary (/Users/jwalr/OpenSK-Vita/bench/hardware/engine_20261209_0820_bc90a18_main_hudquest/summary)

| route | label | frames | avg ms | p50 | p95 | p99 | 1% low | 0.1% low | cpu avg | cpu p95 | draws | tris | prog | tex chg | mesh/tex/terr MB | late req | alloc fail | hitches | unsampled avg / p99 / max | unsampled hitches |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| riverwood_approach | HARDWARE | 661 | 34.88 | 33.37 | 36.65 | 106.99 | 110.48 | 112.78 | 15.891 | 22.443 | 1304 | 467814 | 34 | 483 | 26.5/45.3/2.7 | 1 | 0 | 22 | 32.47 / 41.40 / 47.09 | 0 |
| riverwood_bridge_idle | HARDWARE | 901 | 34.50 | 33.37 | 33.41 | 101.07 | 101.16 | 101.37 | 13.681 | 14.393 | 1140 | 469041 | 36 | 637 | 26.5/46.3/2.7 | 0 | 0 | 30 | 32.21 / 33.41 / 45.65 | 0 |
| riverwood_interior | HARDWARE | 661 | 33.59 | 33.37 | 33.40 | 83.70 | 84.32 | 85.97 | 4.620 | 6.068 | 269 | 58303 | 19 | 129 | 24.3/52.0/2.7 | 0 | 0 | 22 | 31.90 / 33.41 / 33.86 | 0 |
| riverwood_walk | HARDWARE | 421 | 34.32 | 33.37 | 33.41 | 101.39 | 101.79 | 102.35 | 13.283 | 17.259 | 1051 | 415640 | 27 | 493 | 23.6/52.0/2.7 | 0 | 0 | 14 | 32.16 / 33.93 / 42.87 | 0 |
| riverwood_whiterun_flythrough | HARDWARE | 811 | 34.93 | 33.37 | 50.05 | 101.64 | 104.17 | 110.18 | 15.407 | 20.595 | 1297 | 371935 | 84 | 600 | 28.1/52.2/4.3 | 0 | 0 | 40 | 32.74 / 50.06 / 50.74 | 13 |
| whiterun_plains_vista | HARDWARE | 601 | 34.03 | 33.37 | 33.41 | 95.01 | 95.49 | 96.14 | 8.851 | 10.070 | 736 | 380347 | 33 | 530 | 24.9/51.9/4.3 | 0 | 0 | 22 | 31.99 / 33.87 / 50.05 | 2 |

Unsampled = without the GPU timing sample frames (gfx_gpu_timing drains the GPU: ~130 ms each on HARDWARE). Use the unsampled columns for frame pacing on runs with GPU timing on.

HOST = mock GPU on the dev Mac (CPU zones/counters only). EMULATOR = Vita3K (correctness/counters only). PREDICTED = hwsim, provisional. Only HARDWARE rows are Vita performance.
