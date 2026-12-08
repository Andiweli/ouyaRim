# Benchmark summary (/Users/jwalr/OpenSK-Vita/bench/hardware/engine_20261208_2059_c79ae2a_tv3/summary)

| route | label | frames | avg ms | p50 | p95 | p99 | 1% low | 0.1% low | cpu avg | cpu p95 | draws | tris | prog | tex chg | mesh/tex/terr MB | late req | alloc fail | hitches | unsampled avg / p99 / max | unsampled hitches |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| riverwood_approach | HARDWARE | 661 | 39.04 | 33.37 | 70.70 | 110.90 | 125.89 | 154.68 | 21.540 | 60.226 | 1504 | 504383 | 35 | 510 | 26.5/45.3/2.7 | 5 | 0 | 94 | 36.58 / 71.09 / 71.98 | 73 |
| riverwood_bridge_idle | HARDWARE | 901 | 34.50 | 33.37 | 33.41 | 101.02 | 101.14 | 101.22 | 12.890 | 13.531 | 1140 | 468665 | 36 | 635 | 26.5/46.3/2.7 | 0 | 0 | 30 | 32.22 / 33.41 / 46.21 | 0 |
| riverwood_interior | HARDWARE | 661 | 33.72 | 33.37 | 33.40 | 84.21 | 84.72 | 85.34 | 4.439 | 5.649 | 269 | 58471 | 19 | 129 | 24.6/52.0/2.7 | 0 | 0 | 22 | 32.01 / 33.41 / 33.85 | 0 |
| riverwood_walk | HARDWARE | 421 | 35.35 | 33.37 | 50.05 | 102.85 | 103.99 | 105.28 | 12.826 | 16.745 | 1146 | 440680 | 26 | 495 | 23.7/52.0/2.7 | 0 | 0 | 26 | 33.17 / 50.05 / 50.08 | 12 |
| riverwood_whiterun_flythrough | HARDWARE | 811 | 36.66 | 33.37 | 50.08 | 108.67 | 119.69 | 140.82 | 16.613 | 32.787 | 1444 | 412540 | 85 | 620 | 28.4/52.0/4.3 | 0 | 0 | 56 | 34.31 / 53.70 / 70.34 | 38 |
| whiterun_plains_vista | HARDWARE | 601 | 34.09 | 33.37 | 33.41 | 95.45 | 95.97 | 96.61 | 8.429 | 9.526 | 736 | 380347 | 34 | 525 | 25.1/52.0/4.3 | 0 | 0 | 21 | 32.03 / 47.96 / 50.06 | 1 |

Unsampled = without the GPU timing sample frames (gfx_gpu_timing drains the GPU: ~130 ms each on HARDWARE). Use the unsampled columns for frame pacing on runs with GPU timing on.

HOST = mock GPU on the dev Mac (CPU zones/counters only). EMULATOR = Vita3K (correctness/counters only). PREDICTED = hwsim, provisional. Only HARDWARE rows are Vita performance.
