# Benchmark summary (/Users/jwalr/OpenSK-Vita/bench/hardware/engine_20261208_1946_7c9bef2_full2/summary)

| route | label | frames | avg ms | p50 | p95 | p99 | 1% low | 0.1% low | cpu avg | cpu p95 | draws | tris | prog | tex chg | mesh/tex/terr MB | late req | alloc fail | hitches | unsampled avg / p99 / max | unsampled hitches |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| riverwood_approach | HARDWARE | 661 | 46.06 | 40.88 | 74.60 | 125.08 | 149.91 | 166.17 | 24.508 | 66.958 | 1579 | 562670 | 37 | 521 | 26.1/45.2/2.7 | 1 | 0 | 112 | 43.41 / 76.87 / 83.42 | 95 |
| riverwood_bridge_idle | HARDWARE | 901 | 39.88 | 33.37 | 50.08 | 133.68 | 133.82 | 134.03 | 16.976 | 20.786 | 1794 | 651695 | 44 | 696 | 26.1/46.2/2.7 | 0 | 0 | 91 | 36.84 / 50.09 / 50.09 | 68 |
| riverwood_interior | HARDWARE | 661 | 33.72 | 33.37 | 33.40 | 84.23 | 84.80 | 85.70 | 4.361 | 5.516 | 269 | 65304 | 19 | 129 | 24.6/52.0/2.7 | 0 | 0 | 22 | 32.01 / 33.41 / 33.85 | 0 |
| riverwood_walk | HARDWARE | 421 | 37.69 | 33.37 | 50.09 | 105.73 | 116.33 | 137.04 | 12.089 | 17.491 | 1146 | 478322 | 26 | 498 | 23.7/52.0/2.7 | 0 | 0 | 40 | 35.40 / 66.73 / 66.76 | 36 |
| riverwood_whiterun_flythrough | HARDWARE | 811 | 37.81 | 33.37 | 50.09 | 114.23 | 128.59 | 156.84 | 17.274 | 38.913 | 1491 | 471344 | 87 | 627 | 28.5/52.0/4.3 | 0 | 0 | 62 | 35.35 / 53.32 / 66.74 | 35 |
| whiterun_plains_vista | HARDWARE | 601 | 42.11 | 33.40 | 66.20 | 129.13 | 136.45 | 141.02 | 23.720 | 51.232 | 1736 | 487814 | 46 | 648 | 23.6/51.9/4.3 | 0 | 0 | 162 | 39.53 / 66.73 / 66.77 | 142 |

Unsampled = without the GPU timing sample frames (gfx_gpu_timing drains the GPU: ~130 ms each on HARDWARE). Use the unsampled columns for frame pacing on runs with GPU timing on.

HOST = mock GPU on the dev Mac (CPU zones/counters only). EMULATOR = Vita3K (correctness/counters only). PREDICTED = hwsim, provisional. Only HARDWARE rows are Vita performance.
