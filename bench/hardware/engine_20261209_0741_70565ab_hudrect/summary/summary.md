# Benchmark summary (/Users/jwalr/OpenSK-Vita/bench/hardware/engine_20261209_0741_70565ab_hudrect/summary)

| route | label | frames | avg ms | p50 | p95 | p99 | 1% low | 0.1% low | cpu avg | cpu p95 | draws | tris | prog | tex chg | mesh/tex/terr MB | late req | alloc fail | hitches | unsampled avg / p99 / max | unsampled hitches |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| riverwood_approach | HARDWARE | 661 | 38.62 | 33.37 | 69.57 | 110.49 | 132.17 | 166.25 | 21.365 | 60.052 | 1504 | 503890 | 34 | 510 | 26.5/45.0/2.7 | 7 | 0 | 88 | 36.08 / 70.14 / 71.23 | 66 |
| riverwood_bridge_idle | HARDWARE | 901 | 34.50 | 33.37 | 33.40 | 100.62 | 100.73 | 100.86 | 13.080 | 13.707 | 1140 | 468959 | 36 | 636 | 26.5/46.0/2.7 | 0 | 0 | 30 | 32.23 / 33.41 / 46.28 | 0 |
| riverwood_interior | HARDWARE | 661 | 33.59 | 33.37 | 33.41 | 83.50 | 84.04 | 84.95 | 4.504 | 5.756 | 269 | 58365 | 19 | 129 | 25.0/52.0/2.7 | 0 | 0 | 22 | 31.91 / 33.41 / 33.94 | 0 |
| riverwood_walk | HARDWARE | 421 | 35.15 | 33.37 | 50.05 | 102.61 | 106.47 | 117.56 | 13.042 | 17.074 | 1146 | 440606 | 26 | 496 | 23.7/52.0/2.7 | 0 | 0 | 23 | 32.94 / 50.05 / 50.09 | 9 |
| riverwood_whiterun_flythrough | HARDWARE | 811 | 36.19 | 33.37 | 50.06 | 106.47 | 116.38 | 140.34 | 16.400 | 25.597 | 1444 | 412332 | 84 | 621 | 28.4/52.0/4.3 | 0 | 0 | 55 | 33.88 / 50.08 / 66.73 | 28 |
| whiterun_plains_vista | HARDWARE | 601 | 33.98 | 33.37 | 33.41 | 94.75 | 95.25 | 95.71 | 8.550 | 9.599 | 736 | 380347 | 33 | 528 | 25.1/51.9/4.3 | 0 | 0 | 20 | 31.94 / 33.42 / 50.05 | 0 |

Unsampled = without the GPU timing sample frames (gfx_gpu_timing drains the GPU: ~130 ms each on HARDWARE). Use the unsampled columns for frame pacing on runs with GPU timing on.

HOST = mock GPU on the dev Mac (CPU zones/counters only). EMULATOR = Vita3K (correctness/counters only). PREDICTED = hwsim, provisional. Only HARDWARE rows are Vita performance.
