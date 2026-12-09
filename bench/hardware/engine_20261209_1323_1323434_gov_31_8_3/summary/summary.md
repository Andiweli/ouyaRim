# Benchmark summary (/Users/jwalr/OpenSK-Vita/bench/hardware/engine_20261209_1323_1323434_gov_31_8_3/summary)

| route | label | frames | avg ms | p50 | p95 | p99 | 1% low | 0.1% low | cpu avg | cpu p95 | draws | tris | prog | tex chg | mesh/tex/terr MB | late req | alloc fail | hitches | unsampled avg / p99 / max | unsampled hitches |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| riverwood_approach | HARDWARE | 661 | 35.07 | 33.37 | 42.42 | 105.48 | 109.25 | 110.77 | 16.618 | 22.764 | 808 | 486682 | 196 | 539 | 31.8/49.0/2.7 | 9 | 0 | 25 | 32.69 / 49.50 / 53.94 | 3 |
| riverwood_bridge_idle | HARDWARE | 901 | 34.53 | 33.37 | 33.42 | 100.30 | 100.42 | 100.75 | 13.691 | 14.506 | 762 | 460416 | 171 | 685 | 31.8/49.6/2.7 | 0 | 0 | 30 | 32.28 / 33.48 / 49.73 | 0 |
| riverwood_interior | HARDWARE | 661 | 33.82 | 33.37 | 33.42 | 88.08 | 88.63 | 89.20 | 5.114 | 6.594 | 259 | 57905 | 31 | 137 | 22.0/52.0/2.7 | 0 | 0 | 22 | 32.02 / 33.44 / 33.88 | 0 |
| riverwood_walk | HARDWARE | 421 | 34.36 | 33.37 | 33.48 | 99.99 | 101.39 | 103.33 | 13.490 | 17.294 | 691 | 428697 | 160 | 547 | 30.9/52.0/2.7 | 0 | 0 | 14 | 32.16 / 37.90 / 46.58 | 0 |
| riverwood_whiterun_flythrough | HARDWARE | 811 | 35.57 | 33.37 | 50.05 | 102.99 | 109.67 | 141.96 | 15.274 | 20.405 | 799 | 417879 | 226 | 633 | 31.0/53.6/4.3 | 1 | 0 | 43 | 33.31 / 50.05 / 50.09 | 16 |
| whiterun_plains_vista | HARDWARE | 601 | 34.37 | 33.37 | 47.31 | 97.73 | 98.14 | 98.58 | 9.301 | 10.495 | 600 | 443508 | 93 | 556 | 28.6/52.0/4.3 | 0 | 0 | 23 | 32.21 / 49.46 / 50.08 | 3 |

Unsampled = without the GPU timing sample frames (gfx_gpu_timing drains the GPU: ~130 ms each on HARDWARE). Use the unsampled columns for frame pacing on runs with GPU timing on.

HOST = mock GPU on the dev Mac (CPU zones/counters only). EMULATOR = Vita3K (correctness/counters only). PREDICTED = hwsim, provisional. Only HARDWARE rows are Vita performance.
