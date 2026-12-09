# Benchmark summary (/Users/jwalr/OpenSK-Vita/bench/hardware/engine_20261209_1239_2d96c01+_ui_cdram/summary)

| route | label | frames | avg ms | p50 | p95 | p99 | 1% low | 0.1% low | cpu avg | cpu p95 | draws | tris | prog | tex chg | mesh/tex/terr MB | late req | alloc fail | hitches | unsampled avg / p99 / max | unsampled hitches |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| riverwood_approach | HARDWARE | 661 | 35.39 | 33.37 | 50.05 | 106.67 | 109.89 | 112.17 | 16.192 | 22.359 | 831 | 519471 | 180 | 502 | 31.8/49.4/2.7 | 11 | 0 | 31 | 32.99 / 50.06 / 66.72 | 9 |
| riverwood_bridge_idle | HARDWARE | 901 | 34.53 | 33.37 | 33.42 | 101.12 | 101.19 | 101.30 | 12.987 | 13.865 | 787 | 502163 | 166 | 647 | 31.8/50.0/2.7 | 0 | 0 | 31 | 32.25 / 33.45 / 50.05 | 1 |
| riverwood_interior | HARDWARE | 661 | 33.77 | 33.37 | 33.43 | 88.07 | 88.61 | 89.41 | 4.931 | 6.415 | 259 | 58275 | 28 | 133 | 21.9/52.0/2.7 | 0 | 0 | 22 | 31.98 / 33.45 / 33.93 | 0 |
| riverwood_walk | HARDWARE | 421 | 34.59 | 33.37 | 43.72 | 100.45 | 102.89 | 104.46 | 12.869 | 16.432 | 699 | 458204 | 147 | 508 | 30.8/52.0/2.7 | 0 | 0 | 17 | 32.38 / 46.78 / 50.08 | 3 |
| riverwood_whiterun_flythrough | HARDWARE | 811 | 37.42 | 33.37 | 50.08 | 104.69 | 121.71 | 143.20 | 14.939 | 20.159 | 818 | 443394 | 222 | 615 | 31.0/53.7/4.3 | 1 | 0 | 55 | 35.07 / 50.09 / 66.76 | 28 |
| whiterun_plains_vista | HARDWARE | 601 | 34.37 | 33.37 | 47.22 | 98.35 | 98.88 | 99.34 | 8.892 | 10.193 | 607 | 453070 | 85 | 547 | 28.6/51.9/4.3 | 0 | 0 | 24 | 32.20 / 49.68 / 50.07 | 4 |

Unsampled = without the GPU timing sample frames (gfx_gpu_timing drains the GPU: ~130 ms each on HARDWARE). Use the unsampled columns for frame pacing on runs with GPU timing on.

HOST = mock GPU on the dev Mac (CPU zones/counters only). EMULATOR = Vita3K (correctness/counters only). PREDICTED = hwsim, provisional. Only HARDWARE rows are Vita performance.
