# Benchmark summary (/Users/jwalr/OpenSK-Vita/bench/hardware/engine_20261208_1747_bd4ebda_repro/summary)

| route | label | frames | avg ms | p50 | p95 | p99 | 1% low | 0.1% low | cpu avg | cpu p95 | draws | tris | prog | tex chg | mesh/tex/terr MB | late req | alloc fail | hitches | unsampled avg / p99 / max | unsampled hitches |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| riverwood_approach | HARDWARE | 661 | 45.25 | 42.68 | 66.74 | 136.88 | 141.02 | 150.38 | 22.120 | 41.948 | 1580 | 624861 | 37 | 532 | 28.4/47.5/2.7 | 5 | 0 | 46 | 42.41 / 66.76 / 83.44 | 24 |
| riverwood_bridge_idle | HARDWARE | 901 | 41.74 | 33.40 | 50.09 | 136.10 | 136.23 | 136.74 | 16.893 | 20.506 | 1813 | 716500 | 44 | 708 | 28.4/48.5/2.7 | 0 | 0 | 39 | 38.85 / 50.09 / 60.14 | 68 |
| riverwood_interior | HARDWARE | 661 | 33.70 | 33.37 | 33.40 | 84.49 | 84.82 | 85.39 | 4.328 | 5.526 | 269 | 65208 | 19 | 129 | 20.4/52.0/2.7 | 0 | 0 | 22 | 31.98 / 33.41 / 33.85 | 0 |
| riverwood_walk | HARDWARE | 421 | 40.54 | 33.37 | 66.73 | 115.83 | 130.72 | 140.35 | 12.066 | 16.924 | 1166 | 547586 | 26 | 512 | 25.4/52.0/2.7 | 0 | 0 | 49 | 38.05 / 66.74 / 66.77 | 36 |
| riverwood_whiterun_flythrough | HARDWARE | 811 | 37.99 | 33.37 | 50.09 | 116.19 | 127.10 | 136.99 | 17.888 | 40.020 | 1502 | 505029 | 87 | 637 | 29.7/52.0/4.3 | 2 | 0 | 60 | 35.52 / 58.10 / 66.78 | 35 |
| whiterun_plains_vista | HARDWARE | 601 | 40.86 | 35.89 | 58.78 | 115.19 | 133.84 | 142.44 | 23.610 | 51.091 | 1757 | 520712 | 46 | 663 | 25.9/51.9/4.3 | 0 | 0 | 38 | 38.30 / 64.41 / 68.31 | 18 |

Unsampled = without the GPU timing sample frames (gfx_gpu_timing drains the GPU: ~130 ms each on HARDWARE). Use the unsampled columns for frame pacing on runs with GPU timing on.

HOST = mock GPU on the dev Mac (CPU zones/counters only). EMULATOR = Vita3K (correctness/counters only). PREDICTED = hwsim, provisional. Only HARDWARE rows are Vita performance.
