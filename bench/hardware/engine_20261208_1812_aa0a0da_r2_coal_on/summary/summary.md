# Benchmark summary (/Users/jwalr/OpenSK-Vita/bench/hardware/engine_20261208_1812_aa0a0da_r2_coal_on/summary)

| route | label | frames | avg ms | p50 | p95 | p99 | 1% low | 0.1% low | cpu avg | cpu p95 | draws | tris | prog | tex chg | mesh/tex/terr MB | late req | alloc fail | hitches | unsampled avg / p99 / max | unsampled hitches |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| riverwood_approach | HARDWARE | 661 | 45.35 | 40.81 | 67.62 | 134.98 | 156.60 | 182.92 | 23.754 | 59.393 | 1569 | 561415 | 37 | 519 | 26.5/46.7/2.7 | 1 | 0 | 97 | 42.60 / 73.15 / 83.42 | 79 |
| riverwood_bridge_idle | HARDWARE | 901 | 39.48 | 33.37 | 51.37 | 116.46 | 129.57 | 133.06 | 16.514 | 20.255 | 1794 | 650848 | 44 | 697 | 26.5/47.7/2.7 | 0 | 0 | 117 | 36.69 / 51.64 / 58.08 | 94 |
| riverwood_interior | HARDWARE | 661 | 33.74 | 33.37 | 33.40 | 84.46 | 85.02 | 86.59 | 4.290 | 5.412 | 269 | 65285 | 19 | 129 | 21.1/52.0/2.7 | 0 | 0 | 22 | 32.03 / 33.41 / 33.87 | 0 |
| riverwood_walk | HARDWARE | 421 | 37.13 | 33.37 | 50.08 | 105.79 | 111.84 | 119.97 | 11.395 | 14.966 | 1146 | 478967 | 26 | 496 | 23.7/52.0/2.7 | 0 | 0 | 38 | 34.88 / 50.09 / 66.73 | 34 |
| riverwood_whiterun_flythrough | HARDWARE | 811 | 37.77 | 33.37 | 50.08 | 113.04 | 123.36 | 139.94 | 17.186 | 38.923 | 1490 | 471732 | 88 | 628 | 27.9/52.0/4.3 | 3 | 0 | 55 | 35.37 / 50.10 / 80.96 | 28 |
| whiterun_plains_vista | HARDWARE | 601 | 42.58 | 33.40 | 59.22 | 130.21 | 136.95 | 140.39 | 23.097 | 50.609 | 1736 | 487811 | 46 | 651 | 24.2/51.9/4.3 | 0 | 0 | 147 | 39.99 / 62.28 / 66.77 | 127 |

Unsampled = without the GPU timing sample frames (gfx_gpu_timing drains the GPU: ~130 ms each on HARDWARE). Use the unsampled columns for frame pacing on runs with GPU timing on.

HOST = mock GPU on the dev Mac (CPU zones/counters only). EMULATOR = Vita3K (correctness/counters only). PREDICTED = hwsim, provisional. Only HARDWARE rows are Vita performance.
