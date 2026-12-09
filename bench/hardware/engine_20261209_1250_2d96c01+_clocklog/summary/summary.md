# Benchmark summary (/Users/jwalr/OpenSK-Vita/bench/hardware/engine_20261209_1250_2d96c01+_clocklog/summary)

| route | label | frames | avg ms | p50 | p95 | p99 | 1% low | 0.1% low | cpu avg | cpu p95 | draws | tris | prog | tex chg | mesh/tex/terr MB | late req | alloc fail | hitches | unsampled avg / p99 / max | unsampled hitches |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| riverwood_approach | HARDWARE | 661 | 35.50 | 33.37 | 50.05 | 106.52 | 110.35 | 112.42 | 16.263 | 22.536 | 831 | 519765 | 183 | 507 | 31.8/49.1/2.7 | 9 | 0 | 36 | 33.10 / 50.09 / 66.73 | 15 |
| riverwood_bridge_idle | HARDWARE | 901 | 34.53 | 33.37 | 33.43 | 101.23 | 101.29 | 101.39 | 13.085 | 13.912 | 787 | 502122 | 161 | 653 | 31.8/49.7/2.7 | 0 | 0 | 30 | 32.25 / 33.50 / 50.05 | 0 |
| riverwood_interior | HARDWARE | 661 | 33.77 | 33.37 | 33.42 | 88.15 | 88.74 | 89.56 | 4.959 | 6.412 | 259 | 58339 | 27 | 133 | 22.4/52.0/2.7 | 0 | 0 | 22 | 31.98 / 33.42 / 33.94 | 0 |
| riverwood_walk | HARDWARE | 421 | 34.52 | 33.37 | 40.39 | 100.40 | 102.78 | 104.29 | 12.966 | 16.785 | 699 | 458034 | 145 | 512 | 31.0/52.0/2.7 | 0 | 0 | 14 | 32.30 / 46.33 / 50.04 | 0 |
| riverwood_whiterun_flythrough | HARDWARE | 811 | 37.34 | 33.37 | 50.08 | 104.53 | 118.42 | 142.76 | 14.984 | 20.431 | 818 | 443413 | 224 | 617 | 31.0/53.6/4.3 | 1 | 0 | 62 | 35.02 / 50.09 / 66.73 | 39 |
| whiterun_plains_vista | HARDWARE | 601 | 34.37 | 33.37 | 47.22 | 98.29 | 98.83 | 99.31 | 8.928 | 10.141 | 607 | 453070 | 90 | 545 | 28.6/51.9/4.3 | 0 | 0 | 23 | 32.20 / 50.04 / 50.10 | 3 |

Unsampled = without the GPU timing sample frames (gfx_gpu_timing drains the GPU: ~130 ms each on HARDWARE). Use the unsampled columns for frame pacing on runs with GPU timing on.

HOST = mock GPU on the dev Mac (CPU zones/counters only). EMULATOR = Vita3K (correctness/counters only). PREDICTED = hwsim, provisional. Only HARDWARE rows are Vita performance.
