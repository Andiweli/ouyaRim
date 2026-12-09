# Benchmark summary (/Users/jwalr/OpenSK-Vita/bench/hardware/engine_20261209_1344_f0efd3c_gov_default2/summary)

| route | label | frames | avg ms | p50 | p95 | p99 | 1% low | 0.1% low | cpu avg | cpu p95 | draws | tris | prog | tex chg | mesh/tex/terr MB | late req | alloc fail | hitches | unsampled avg / p99 / max | unsampled hitches |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| riverwood_approach | HARDWARE | 661 | 35.19 | 33.37 | 45.18 | 107.12 | 111.00 | 113.11 | 17.070 | 23.481 | 863 | 519685 | 198 | 549 | 31.8/49.6/2.7 | 9 | 0 | 25 | 32.76 / 49.63 / 52.90 | 3 |
| riverwood_bridge_idle | HARDWARE | 901 | 34.53 | 33.37 | 33.43 | 101.65 | 101.75 | 101.90 | 13.840 | 14.679 | 814 | 499865 | 175 | 699 | 31.8/50.2/2.7 | 0 | 0 | 30 | 32.23 / 33.46 / 48.02 | 0 |
| riverwood_interior | HARDWARE | 661 | 33.80 | 33.37 | 33.42 | 88.12 | 88.62 | 89.32 | 5.140 | 6.733 | 259 | 58249 | 30 | 138 | 19.8/52.0/2.7 | 0 | 0 | 22 | 32.00 / 33.43 / 33.97 | 0 |
| riverwood_walk | HARDWARE | 421 | 34.55 | 33.37 | 38.48 | 101.22 | 103.19 | 104.96 | 13.708 | 17.542 | 731 | 457925 | 160 | 550 | 30.9/52.0/2.7 | 0 | 0 | 15 | 32.33 / 45.64 / 50.05 | 1 |
| riverwood_whiterun_flythrough | HARDWARE | 811 | 37.42 | 33.37 | 50.10 | 105.40 | 121.01 | 143.61 | 15.648 | 20.980 | 842 | 443635 | 238 | 645 | 31.0/53.6/4.3 | 1 | 0 | 61 | 35.06 / 66.71 / 66.76 | 36 |
| whiterun_plains_vista | HARDWARE | 601 | 34.37 | 33.37 | 46.23 | 98.26 | 98.77 | 99.25 | 9.376 | 10.684 | 613 | 453070 | 99 | 562 | 28.6/51.8/4.3 | 0 | 0 | 22 | 32.20 / 47.87 / 50.07 | 2 |

Unsampled = without the GPU timing sample frames (gfx_gpu_timing drains the GPU: ~130 ms each on HARDWARE). Use the unsampled columns for frame pacing on runs with GPU timing on.

HOST = mock GPU on the dev Mac (CPU zones/counters only). EMULATOR = Vita3K (correctness/counters only). PREDICTED = hwsim, provisional. Only HARDWARE rows are Vita performance.
