# Benchmark summary (/Users/jwalr/OpenSK-Vita/bench/hardware/engine_20261208_2050_bea8a8c_w3_keepring/summary)

| route | label | frames | avg ms | p50 | p95 | p99 | 1% low | 0.1% low | cpu avg | cpu p95 | draws | tris | prog | tex chg | mesh/tex/terr MB | late req | alloc fail | hitches | unsampled avg / p99 / max | unsampled hitches |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| riverwood_approach | HARDWARE | 661 | 40.81 | 33.37 | 69.62 | 111.08 | 136.80 | 166.54 | 23.016 | 60.281 | 1578 | 514283 | 37 | 520 | 26.5/45.4/2.7 | 3 | 0 | 154 | 38.26 / 70.01 / 75.97 | 132 |
| riverwood_bridge_idle | HARDWARE | 901 | 38.22 | 33.37 | 50.92 | 114.84 | 126.30 | 131.59 | 17.023 | 21.461 | 1794 | 596871 | 44 | 693 | 26.5/46.3/2.7 | 0 | 0 | 94 | 35.46 / 51.43 / 58.51 | 64 |
| riverwood_interior | HARDWARE | 661 | 33.70 | 33.37 | 33.40 | 84.34 | 84.74 | 85.50 | 4.382 | 5.601 | 269 | 58538 | 19 | 129 | 24.8/52.0/2.7 | 0 | 0 | 22 | 31.99 / 33.41 / 33.91 | 0 |
| riverwood_walk | HARDWARE | 421 | 36.30 | 33.37 | 50.08 | 102.81 | 107.12 | 118.31 | 11.725 | 15.545 | 1146 | 440760 | 26 | 496 | 23.7/52.0/2.7 | 0 | 0 | 36 | 34.10 / 50.08 / 66.73 | 22 |
| riverwood_whiterun_flythrough | HARDWARE | 811 | 37.93 | 33.37 | 66.73 | 109.19 | 129.82 | 175.22 | 17.248 | 36.524 | 1491 | 419731 | 87 | 627 | 28.6/52.0/4.3 | 1 | 0 | 74 | 35.50 / 66.73 / 91.71 | 47 |
| whiterun_plains_vista | HARDWARE | 601 | 39.42 | 33.37 | 53.44 | 107.63 | 125.34 | 141.09 | 20.687 | 51.627 | 1736 | 461956 | 46 | 649 | 24.8/51.9/4.3 | 0 | 0 | 81 | 36.97 / 54.03 / 62.35 | 62 |

Unsampled = without the GPU timing sample frames (gfx_gpu_timing drains the GPU: ~130 ms each on HARDWARE). Use the unsampled columns for frame pacing on runs with GPU timing on.

HOST = mock GPU on the dev Mac (CPU zones/counters only). EMULATOR = Vita3K (correctness/counters only). PREDICTED = hwsim, provisional. Only HARDWARE rows are Vita performance.
