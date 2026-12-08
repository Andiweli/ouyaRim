# Benchmark summary (/Users/jwalr/OpenSK-Vita/bench/hardware/engine_20261208_1937_7c9bef2_full1/summary)

| route | label | frames | avg ms | p50 | p95 | p99 | 1% low | 0.1% low | cpu avg | cpu p95 | draws | tris | prog | tex chg | mesh/tex/terr MB | late req | alloc fail | hitches | unsampled avg / p99 / max | unsampled hitches |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| riverwood_approach | HARDWARE | 661 | 45.73 | 40.69 | 72.14 | 125.02 | 148.26 | 182.41 | 24.063 | 65.727 | 1580 | 562961 | 37 | 520 | 26.1/45.8/2.7 | 0 | 0 | 107 | 43.10 / 76.12 / 86.38 | 89 |
| riverwood_bridge_idle | HARDWARE | 901 | 39.64 | 33.37 | 50.08 | 117.19 | 129.58 | 133.85 | 16.965 | 20.620 | 1794 | 652452 | 44 | 699 | 26.1/46.8/2.7 | 0 | 0 | 77 | 36.84 / 50.09 / 50.12 | 47 |
| riverwood_interior | HARDWARE | 661 | 33.72 | 33.37 | 33.40 | 84.42 | 84.94 | 86.03 | 4.374 | 5.525 | 269 | 65283 | 19 | 129 | 23.8/52.0/2.7 | 0 | 0 | 22 | 32.01 / 33.40 / 33.90 | 0 |
| riverwood_walk | HARDWARE | 421 | 37.57 | 33.37 | 50.09 | 105.99 | 116.21 | 136.26 | 12.027 | 16.820 | 1146 | 478416 | 26 | 496 | 23.7/52.0/2.7 | 0 | 0 | 51 | 35.28 / 66.73 / 66.77 | 37 |
| riverwood_whiterun_flythrough | HARDWARE | 811 | 37.81 | 33.37 | 50.09 | 113.47 | 126.54 | 139.73 | 17.452 | 39.039 | 1492 | 471803 | 88 | 627 | 28.4/52.0/4.3 | 0 | 0 | 60 | 35.38 / 53.63 / 72.32 | 37 |
| whiterun_plains_vista | HARDWARE | 601 | 43.05 | 33.42 | 54.24 | 132.42 | 135.98 | 140.33 | 23.661 | 51.018 | 1736 | 487814 | 46 | 649 | 24.2/52.0/4.3 | 0 | 0 | 149 | 40.48 / 66.73 / 76.75 | 130 |

Unsampled = without the GPU timing sample frames (gfx_gpu_timing drains the GPU: ~130 ms each on HARDWARE). Use the unsampled columns for frame pacing on runs with GPU timing on.

HOST = mock GPU on the dev Mac (CPU zones/counters only). EMULATOR = Vita3K (correctness/counters only). PREDICTED = hwsim, provisional. Only HARDWARE rows are Vita performance.
