# Benchmark summary (/Users/jwalr/OpenSK-Vita/bench/hardware/engine_20261209_1120_334f6c3_sky_on/summary)

| route | label | frames | avg ms | p50 | p95 | p99 | 1% low | 0.1% low | cpu avg | cpu p95 | draws | tris | prog | tex chg | mesh/tex/terr MB | late req | alloc fail | hitches | unsampled avg / p99 / max | unsampled hitches |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| riverwood_approach | HARDWARE | 661 | 35.35 | 33.37 | 50.05 | 105.76 | 109.75 | 111.56 | 16.244 | 22.489 | 831 | 519759 | 177 | 504 | 31.8/49.0/2.7 | 9 | 0 | 31 | 32.96 / 50.05 / 66.70 | 10 |
| riverwood_bridge_idle | HARDWARE | 901 | 34.52 | 33.37 | 33.41 | 100.56 | 100.62 | 100.69 | 13.074 | 13.942 | 779 | 499918 | 157 | 638 | 31.8/49.6/2.7 | 0 | 0 | 30 | 32.25 / 33.42 / 50.03 | 0 |
| riverwood_interior | HARDWARE | 661 | 33.72 | 33.37 | 33.41 | 84.42 | 84.93 | 85.71 | 4.907 | 6.385 | 259 | 58211 | 28 | 133 | 22.0/52.0/2.7 | 0 | 0 | 22 | 32.01 / 33.41 / 33.93 | 0 |
| riverwood_walk | HARDWARE | 421 | 34.59 | 33.37 | 41.37 | 100.05 | 102.37 | 103.81 | 12.956 | 16.682 | 699 | 457674 | 147 | 508 | 30.9/52.0/2.7 | 0 | 0 | 16 | 32.41 / 49.17 / 50.08 | 2 |
| riverwood_whiterun_flythrough | HARDWARE | 811 | 36.70 | 33.37 | 50.09 | 104.27 | 116.11 | 142.11 | 14.938 | 20.047 | 819 | 443502 | 222 | 614 | 31.0/53.6/4.3 | 1 | 0 | 69 | 34.40 / 50.10 / 66.73 | 42 |
| whiterun_plains_vista | HARDWARE | 601 | 34.26 | 33.37 | 47.74 | 96.78 | 97.10 | 97.58 | 8.918 | 10.255 | 607 | 453070 | 84 | 547 | 28.6/52.0/4.3 | 0 | 0 | 21 | 32.16 / 49.37 / 50.05 | 1 |

Unsampled = without the GPU timing sample frames (gfx_gpu_timing drains the GPU: ~130 ms each on HARDWARE). Use the unsampled columns for frame pacing on runs with GPU timing on.

HOST = mock GPU on the dev Mac (CPU zones/counters only). EMULATOR = Vita3K (correctness/counters only). PREDICTED = hwsim, provisional. Only HARDWARE rows are Vita performance.
