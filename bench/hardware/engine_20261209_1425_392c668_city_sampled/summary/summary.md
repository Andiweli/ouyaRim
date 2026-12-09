# Benchmark summary (/Users/jwalr/OpenSK-Vita/bench/hardware/engine_20261209_1425_392c668_city_sampled/summary)

| route | label | frames | avg ms | p50 | p95 | p99 | 1% low | 0.1% low | cpu avg | cpu p95 | draws | tris | prog | tex chg | mesh/tex/terr MB | late req | alloc fail | hitches | unsampled avg / p99 / max | unsampled hitches |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| riverwood_approach | HARDWARE | 661 | 34.92 | 33.37 | 40.96 | 105.97 | 106.86 | 107.58 | 15.985 | 21.302 | 796 | 491469 | 180 | 526 | 31.8/49.6/2.7 | 11 | 0 | 26 | 32.57 / 43.53 / 50.08 | 4 |
| riverwood_bridge_idle | HARDWARE | 901 | 34.53 | 33.37 | 33.41 | 101.35 | 101.39 | 101.49 | 13.551 | 14.367 | 812 | 506956 | 177 | 680 | 31.8/50.1/2.7 | 0 | 0 | 30 | 32.24 / 33.41 / 49.70 | 0 |
| riverwood_interior | HARDWARE | 661 | 33.72 | 33.37 | 33.40 | 84.45 | 84.98 | 85.63 | 5.041 | 6.588 | 259 | 58360 | 31 | 138 | 19.8/52.0/2.7 | 0 | 0 | 22 | 32.01 / 33.41 / 33.90 | 0 |
| riverwood_walk | HARDWARE | 421 | 34.40 | 33.37 | 39.32 | 98.36 | 101.03 | 103.73 | 12.925 | 16.581 | 694 | 445939 | 150 | 533 | 30.9/52.0/2.7 | 0 | 0 | 14 | 32.24 / 42.14 / 47.67 | 0 |
| riverwood_whiterun_flythrough | HARDWARE | 811 | 34.68 | 33.37 | 40.76 | 101.11 | 105.41 | 123.29 | 14.772 | 19.735 | 784 | 419714 | 216 | 624 | 31.0/53.7/4.3 | 1 | 0 | 32 | 32.46 / 50.02 / 50.09 | 5 |
| whiterun_city | HARDWARE | 721 | 34.53 | 33.37 | 33.41 | 102.23 | 105.73 | 110.18 | 13.415 | 18.430 | 751 | 454860 | 141 | 440 | 35.6/48.3/0.4 | 0 | 0 | 25 | 32.21 / 33.43 / 35.75 | 0 |
| whiterun_plains_vista | HARDWARE | 601 | 34.23 | 33.37 | 47.18 | 96.47 | 96.86 | 97.29 | 9.227 | 10.618 | 614 | 449128 | 105 | 567 | 21.9/31.4/3.6 | 0 | 0 | 20 | 32.14 / 48.79 / 50.04 | 0 |

Unsampled = without the GPU timing sample frames (gfx_gpu_timing drains the GPU: ~130 ms each on HARDWARE). Use the unsampled columns for frame pacing on runs with GPU timing on.

HOST = mock GPU on the dev Mac (CPU zones/counters only). EMULATOR = Vita3K (correctness/counters only). PREDICTED = hwsim, provisional. Only HARDWARE rows are Vita performance.
