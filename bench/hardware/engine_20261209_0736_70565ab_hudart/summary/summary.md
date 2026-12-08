# Benchmark summary (/Users/jwalr/OpenSK-Vita/bench/hardware/engine_20261209_0736_70565ab_hudart/summary)

| route | label | frames | avg ms | p50 | p95 | p99 | 1% low | 0.1% low | cpu avg | cpu p95 | draws | tris | prog | tex chg | mesh/tex/terr MB | late req | alloc fail | hitches | unsampled avg / p99 / max | unsampled hitches |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| riverwood_approach | HARDWARE | 661 | 39.32 | 33.37 | 70.08 | 111.17 | 134.63 | 166.31 | 22.013 | 61.464 | 1504 | 503930 | 34 | 510 | 26.5/45.3/2.7 | 7 | 0 | 104 | 36.78 / 70.76 / 71.37 | 82 |
| riverwood_bridge_idle | HARDWARE | 901 | 34.50 | 33.37 | 33.41 | 100.59 | 100.67 | 100.85 | 13.055 | 13.778 | 1140 | 470541 | 36 | 634 | 26.5/46.3/2.7 | 0 | 0 | 30 | 32.23 / 33.41 / 47.23 | 0 |
| riverwood_interior | HARDWARE | 661 | 33.53 | 33.37 | 33.40 | 83.34 | 84.04 | 85.85 | 4.481 | 5.813 | 269 | 58473 | 19 | 129 | 24.8/52.0/2.7 | 0 | 0 | 22 | 31.84 / 33.41 / 33.92 | 0 |
| riverwood_walk | HARDWARE | 421 | 35.15 | 33.37 | 50.05 | 103.13 | 103.84 | 104.61 | 12.979 | 16.793 | 1146 | 440524 | 26 | 495 | 23.7/52.0/2.7 | 0 | 0 | 27 | 32.98 / 50.05 / 50.08 | 13 |
| riverwood_whiterun_flythrough | HARDWARE | 811 | 36.91 | 33.37 | 50.09 | 108.37 | 123.74 | 139.96 | 16.690 | 32.901 | 1444 | 412966 | 84 | 620 | 28.3/52.0/4.3 | 0 | 0 | 66 | 34.54 / 53.17 / 66.74 | 43 |
| whiterun_plains_vista | HARDWARE | 601 | 33.98 | 33.37 | 33.40 | 94.75 | 95.10 | 95.59 | 8.513 | 9.729 | 736 | 380347 | 33 | 524 | 25.1/52.0/4.3 | 0 | 0 | 21 | 31.95 / 33.42 / 50.06 | 1 |

Unsampled = without the GPU timing sample frames (gfx_gpu_timing drains the GPU: ~130 ms each on HARDWARE). Use the unsampled columns for frame pacing on runs with GPU timing on.

HOST = mock GPU on the dev Mac (CPU zones/counters only). EMULATOR = Vita3K (correctness/counters only). PREDICTED = hwsim, provisional. Only HARDWARE rows are Vita performance.
