# Benchmark summary (/Users/jwalr/OpenSK-Vita/bench/hardware/engine_20261209_1327_1323434_gov_default/summary)

| route | label | frames | avg ms | p50 | p95 | p99 | 1% low | 0.1% low | cpu avg | cpu p95 | draws | tris | prog | tex chg | mesh/tex/terr MB | late req | alloc fail | hitches | unsampled avg / p99 / max | unsampled hitches |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| riverwood_approach | HARDWARE | 661 | 35.18 | 33.37 | 46.93 | 107.47 | 110.91 | 113.57 | 17.089 | 23.624 | 862 | 520144 | 198 | 546 | 31.8/49.3/2.7 | 14 | 0 | 27 | 32.76 / 50.02 / 52.93 | 5 |
| riverwood_bridge_idle | HARDWARE | 901 | 34.53 | 33.37 | 33.42 | 101.97 | 102.07 | 102.16 | 13.893 | 14.818 | 821 | 502166 | 173 | 688 | 31.8/49.9/2.7 | 0 | 0 | 30 | 32.22 / 33.45 / 47.91 | 0 |
| riverwood_interior | HARDWARE | 661 | 33.80 | 33.37 | 33.42 | 88.04 | 88.53 | 89.49 | 5.101 | 6.673 | 259 | 58279 | 30 | 138 | 21.7/52.0/2.7 | 0 | 0 | 22 | 32.00 / 33.44 / 33.90 | 0 |
| riverwood_walk | HARDWARE | 421 | 34.52 | 33.37 | 37.37 | 101.24 | 103.17 | 105.73 | 13.663 | 17.564 | 732 | 457864 | 166 | 549 | 30.9/52.0/2.7 | 0 | 0 | 14 | 32.29 / 43.99 / 50.05 | 0 |
| riverwood_whiterun_flythrough | HARDWARE | 811 | 37.40 | 33.37 | 50.09 | 105.49 | 121.61 | 144.04 | 15.658 | 20.838 | 844 | 443340 | 237 | 643 | 31.0/53.6/4.3 | 1 | 0 | 56 | 35.03 / 53.29 / 66.77 | 37 |
| whiterun_plains_vista | HARDWARE | 601 | 34.39 | 33.37 | 46.52 | 98.46 | 98.75 | 99.02 | 9.347 | 10.579 | 613 | 453070 | 95 | 562 | 28.6/51.9/4.3 | 0 | 0 | 24 | 32.22 / 50.03 / 50.09 | 4 |

Unsampled = without the GPU timing sample frames (gfx_gpu_timing drains the GPU: ~130 ms each on HARDWARE). Use the unsampled columns for frame pacing on runs with GPU timing on.

HOST = mock GPU on the dev Mac (CPU zones/counters only). EMULATOR = Vita3K (correctness/counters only). PREDICTED = hwsim, provisional. Only HARDWARE rows are Vita performance.
