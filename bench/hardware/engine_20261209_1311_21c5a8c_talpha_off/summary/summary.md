# Benchmark summary (/Users/jwalr/OpenSK-Vita/bench/hardware/engine_20261209_1311_21c5a8c_talpha_off/summary)

| route | label | frames | avg ms | p50 | p95 | p99 | 1% low | 0.1% low | cpu avg | cpu p95 | draws | tris | prog | tex chg | mesh/tex/terr MB | late req | alloc fail | hitches | unsampled avg / p99 / max | unsampled hitches |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| riverwood_approach | HARDWARE | 661 | 35.98 | 33.37 | 50.08 | 107.49 | 116.00 | 146.22 | 16.836 | 23.286 | 832 | 519413 | 180 | 505 | 31.8/49.1/2.7 | 9 | 0 | 45 | 33.52 / 50.09 / 66.73 | 23 |
| riverwood_bridge_idle | HARDWARE | 901 | 34.53 | 33.37 | 33.43 | 101.85 | 101.91 | 101.99 | 13.576 | 14.435 | 787 | 502162 | 163 | 646 | 31.8/49.6/2.7 | 0 | 0 | 30 | 32.22 / 33.44 / 48.56 | 0 |
| riverwood_interior | HARDWARE | 661 | 33.77 | 33.37 | 33.42 | 88.07 | 88.71 | 89.32 | 5.077 | 6.599 | 259 | 58331 | 28 | 133 | 22.4/52.0/2.7 | 0 | 0 | 22 | 31.98 / 33.43 / 33.91 | 0 |
| riverwood_walk | HARDWARE | 421 | 34.55 | 33.37 | 38.85 | 101.08 | 102.78 | 104.86 | 13.378 | 17.133 | 699 | 457817 | 145 | 507 | 30.9/52.0/2.7 | 0 | 0 | 16 | 32.33 / 46.03 / 50.10 | 2 |
| riverwood_whiterun_flythrough | HARDWARE | 811 | 37.07 | 33.37 | 50.08 | 105.21 | 120.81 | 160.14 | 15.483 | 20.764 | 818 | 443271 | 224 | 613 | 31.0/53.6/4.3 | 1 | 0 | 62 | 34.70 / 50.09 / 66.73 | 37 |
| whiterun_plains_vista | HARDWARE | 601 | 34.34 | 33.37 | 46.34 | 98.52 | 98.86 | 99.14 | 9.244 | 10.590 | 607 | 453070 | 88 | 544 | 28.6/51.8/4.3 | 0 | 0 | 23 | 32.16 / 48.29 / 50.08 | 3 |

Unsampled = without the GPU timing sample frames (gfx_gpu_timing drains the GPU: ~130 ms each on HARDWARE). Use the unsampled columns for frame pacing on runs with GPU timing on.

HOST = mock GPU on the dev Mac (CPU zones/counters only). EMULATOR = Vita3K (correctness/counters only). PREDICTED = hwsim, provisional. Only HARDWARE rows are Vita performance.
