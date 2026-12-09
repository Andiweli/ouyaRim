# Benchmark summary (/Users/jwalr/OpenSK-Vita/bench/hardware/engine_20261209_1646_123f60d_cpu60_check/summary)

| route | label | frames | avg ms | p50 | p95 | p99 | 1% low | 0.1% low | cpu avg | cpu p95 | draws | tris | prog | tex chg | mesh/tex/terr MB | late req | alloc fail | hitches | unsampled avg / p99 / max | unsampled hitches |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| riverwood_approach | HARDWARE | 661 | 35.45 | 33.37 | 35.06 | 114.74 | 116.19 | 117.92 | 23.228 | 30.763 | 867 | 485395 | 207 | 565 | 37.8/47.5/2.7 | 7 | 0 | 23 | 32.73 / 36.57 / 46.10 | 0 |
| riverwood_bridge_idle | HARDWARE | 901 | 35.03 | 33.37 | 35.22 | 107.07 | 107.30 | 107.82 | 20.200 | 21.320 | 861 | 477396 | 193 | 717 | 34.1/48.8/2.7 | 0 | 0 | 30 | 32.56 / 35.68 / 41.75 | 0 |
| riverwood_interior | HARDWARE | 661 | 33.80 | 33.37 | 33.41 | 85.64 | 86.61 | 88.41 | 6.138 | 8.213 | 263 | 60015 | 33 | 150 | 17.9/52.3/2.7 | 0 | 0 | 22 | 32.04 / 33.42 / 33.90 | 0 |
| riverwood_walk | HARDWARE | 421 | 34.71 | 33.37 | 33.43 | 109.08 | 109.94 | 111.78 | 19.541 | 27.021 | 756 | 449445 | 177 | 558 | 34.9/50.2/2.7 | 0 | 0 | 14 | 32.33 / 33.46 / 36.64 | 0 |
| riverwood_whiterun_flythrough | HARDWARE | 811 | 34.97 | 33.37 | 33.44 | 110.39 | 112.87 | 116.73 | 22.238 | 28.583 | 865 | 422846 | 241 | 659 | 35.5/52.0/4.3 | 4 | 0 | 27 | 32.50 / 33.70 / 43.49 | 0 |
| whiterun_city | HARDWARE | 721 | 34.89 | 33.37 | 35.44 | 109.19 | 112.63 | 118.95 | 18.812 | 25.657 | 809 | 458688 | 169 | 492 | 40.2/44.9/0.4 | 0 | 0 | 24 | 32.50 / 41.15 / 45.48 | 0 |
| whiterun_plains_vista | HARDWARE | 601 | 34.37 | 33.37 | 37.38 | 99.50 | 99.94 | 100.42 | 12.619 | 14.467 | 620 | 417439 | 103 | 571 | 26.6/30.6/3.6 | 0 | 0 | 20 | 32.19 / 41.14 / 45.28 | 0 |

Unsampled = without the GPU timing sample frames (gfx_gpu_timing drains the GPU: ~130 ms each on HARDWARE). Use the unsampled columns for frame pacing on runs with GPU timing on.

HOST = mock GPU on the dev Mac (CPU zones/counters only). EMULATOR = Vita3K (correctness/counters only). PREDICTED = hwsim, provisional. Only HARDWARE rows are Vita performance.
