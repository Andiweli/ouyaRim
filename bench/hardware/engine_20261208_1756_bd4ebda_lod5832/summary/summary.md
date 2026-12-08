# Benchmark summary (/Users/jwalr/OpenSK-Vita/bench/hardware/engine_20261208_1756_bd4ebda_lod5832/summary)

| route | label | frames | avg ms | p50 | p95 | p99 | 1% low | 0.1% low | cpu avg | cpu p95 | draws | tris | prog | tex chg | mesh/tex/terr MB | late req | alloc fail | hitches | unsampled avg / p99 / max | unsampled hitches |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| riverwood_approach | HARDWARE | 661 | 45.18 | 40.22 | 69.15 | 133.83 | 151.44 | 166.64 | 23.778 | 61.312 | 1563 | 561456 | 37 | 519 | 26.7/46.7/2.7 | 1 | 0 | 108 | 42.48 / 72.86 / 83.42 | 98 |
| riverwood_bridge_idle | HARDWARE | 901 | 39.50 | 33.37 | 50.88 | 116.57 | 118.32 | 133.07 | 16.573 | 20.167 | 1794 | 655490 | 44 | 695 | 26.7/47.7/2.7 | 0 | 0 | 113 | 36.83 / 51.03 / 58.06 | 83 |
| riverwood_interior | HARDWARE | 661 | 33.72 | 33.37 | 33.40 | 84.33 | 85.05 | 86.60 | 4.326 | 5.502 | 269 | 65345 | 19 | 129 | 21.3/52.0/2.7 | 0 | 0 | 22 | 32.01 / 33.41 / 33.85 | 0 |
| riverwood_walk | HARDWARE | 421 | 38.36 | 33.37 | 50.09 | 109.13 | 119.41 | 136.53 | 11.808 | 16.622 | 1146 | 478394 | 26 | 497 | 23.6/52.0/2.7 | 0 | 0 | 50 | 36.06 / 66.73 / 66.76 | 36 |
| riverwood_whiterun_flythrough | HARDWARE | 811 | 37.62 | 33.37 | 50.08 | 112.65 | 125.23 | 139.63 | 17.162 | 38.911 | 1489 | 471293 | 87 | 628 | 28.0/52.0/4.3 | 2 | 0 | 51 | 35.20 / 50.09 / 67.69 | 27 |
| whiterun_plains_vista | HARDWARE | 601 | 41.94 | 33.40 | 53.13 | 125.66 | 134.39 | 139.92 | 22.937 | 50.645 | 1736 | 487811 | 46 | 648 | 24.4/52.0/4.3 | 0 | 0 | 124 | 39.37 / 58.53 / 66.73 | 105 |

Unsampled = without the GPU timing sample frames (gfx_gpu_timing drains the GPU: ~130 ms each on HARDWARE). Use the unsampled columns for frame pacing on runs with GPU timing on.

HOST = mock GPU on the dev Mac (CPU zones/counters only). EMULATOR = Vita3K (correctness/counters only). PREDICTED = hwsim, provisional. Only HARDWARE rows are Vita performance.
