# Benchmark summary (/Users/jwalr/OpenSK-Vita/bench/hardware/engine_20261209_1128_a3f6637_light/summary)

| route | label | frames | avg ms | p50 | p95 | p99 | 1% low | 0.1% low | cpu avg | cpu p95 | draws | tris | prog | tex chg | mesh/tex/terr MB | late req | alloc fail | hitches | unsampled avg / p99 / max | unsampled hitches |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| riverwood_approach | HARDWARE | 661 | 36.11 | 33.37 | 50.08 | 105.57 | 114.29 | 144.97 | 16.026 | 22.345 | 831 | 519563 | 181 | 503 | 31.8/50.2/2.7 | 7 | 0 | 43 | 33.70 / 54.06 / 66.73 | 21 |
| riverwood_bridge_idle | HARDWARE | 901 | 34.50 | 33.37 | 33.41 | 100.38 | 100.52 | 100.78 | 12.861 | 13.746 | 779 | 499897 | 164 | 649 | 31.8/50.8/2.7 | 0 | 0 | 30 | 32.24 / 33.42 / 47.31 | 0 |
| riverwood_interior | HARDWARE | 661 | 33.70 | 33.37 | 33.40 | 84.25 | 84.66 | 85.39 | 4.848 | 6.272 | 259 | 58249 | 28 | 133 | 19.2/52.0/2.7 | 0 | 0 | 22 | 31.99 / 33.41 / 33.87 | 0 |
| riverwood_walk | HARDWARE | 421 | 34.59 | 33.37 | 42.04 | 99.97 | 102.27 | 103.86 | 12.755 | 16.480 | 699 | 458029 | 148 | 509 | 30.9/52.0/2.7 | 0 | 0 | 15 | 32.42 / 49.49 / 50.08 | 1 |
| riverwood_whiterun_flythrough | HARDWARE | 811 | 36.72 | 33.37 | 50.08 | 103.74 | 115.82 | 148.99 | 14.719 | 19.914 | 819 | 443367 | 219 | 615 | 31.0/53.6/4.3 | 1 | 0 | 62 | 34.43 / 50.09 / 66.75 | 47 |
| whiterun_plains_vista | HARDWARE | 601 | 34.23 | 33.37 | 47.39 | 96.58 | 97.23 | 97.56 | 8.781 | 10.020 | 607 | 453070 | 84 | 546 | 28.6/51.9/4.3 | 0 | 0 | 21 | 32.13 / 49.34 / 50.08 | 1 |

Unsampled = without the GPU timing sample frames (gfx_gpu_timing drains the GPU: ~130 ms each on HARDWARE). Use the unsampled columns for frame pacing on runs with GPU timing on.

HOST = mock GPU on the dev Mac (CPU zones/counters only). EMULATOR = Vita3K (correctness/counters only). PREDICTED = hwsim, provisional. Only HARDWARE rows are Vita performance.
