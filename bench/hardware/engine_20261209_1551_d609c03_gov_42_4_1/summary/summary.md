# Benchmark summary (/Users/jwalr/OpenSK-Vita/bench/hardware/engine_20261209_1551_d609c03_gov_42_4_1/summary)

| route | label | frames | avg ms | p50 | p95 | p99 | 1% low | 0.1% low | cpu avg | cpu p95 | draws | tris | prog | tex chg | mesh/tex/terr MB | late req | alloc fail | hitches | unsampled avg / p99 / max | unsampled hitches |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| riverwood_approach | HARDWARE | 661 | 37.35 | 33.37 | 66.73 | 66.77 | 76.29 | 83.44 | 18.504 | 26.450 | 951 | 517794 | 212 | 574 | 37.4/47.4/2.7 | 15 | 0 | 70 | 37.35 / 66.77 / 83.44 | 70 |
| riverwood_bridge_idle | HARDWARE | 901 | 33.37 | 33.37 | 33.40 | 33.41 | 34.34 | 41.73 | 14.392 | 15.253 | 864 | 479197 | 198 | 718 | 34.1/48.6/2.7 | 0 | 0 | 0 | 33.37 / 33.41 / 41.73 | 0 |
| riverwood_interior | HARDWARE | 661 | 33.37 | 33.37 | 33.40 | 33.41 | 33.55 | 33.93 | 5.108 | 6.629 | 259 | 58392 | 32 | 145 | 17.9/52.0/2.7 | 0 | 0 | 0 | 33.37 / 33.41 / 33.93 | 0 |
| riverwood_walk | HARDWARE | 421 | 33.37 | 33.37 | 33.40 | 33.41 | 33.52 | 33.92 | 14.270 | 19.750 | 771 | 459526 | 176 | 561 | 34.9/50.3/2.7 | 0 | 0 | 0 | 33.37 / 33.41 / 33.92 | 0 |
| riverwood_whiterun_flythrough | HARDWARE | 811 | 36.14 | 33.37 | 50.05 | 50.12 | 64.90 | 66.79 | 16.565 | 22.012 | 910 | 454090 | 247 | 672 | 35.4/52.0/4.3 | 3 | 0 | 54 | 36.14 / 50.12 / 66.79 | 54 |
| whiterun_city | HARDWARE | 721 | 34.92 | 33.37 | 33.41 | 83.42 | 83.44 | 83.46 | 16.070 | 27.004 | 832 | 467867 | 172 | 507 | 39.9/44.4/0.4 | 0 | 0 | 26 | 34.92 / 83.42 / 83.46 | 26 |
| whiterun_plains_vista | HARDWARE | 601 | 33.37 | 33.37 | 33.40 | 33.41 | 33.56 | 33.94 | 9.337 | 10.712 | 621 | 421005 | 102 | 571 | 26.6/31.2/3.6 | 0 | 0 | 0 | 33.37 / 33.41 / 33.94 | 0 |

Unsampled = without the GPU timing sample frames (gfx_gpu_timing drains the GPU: ~130 ms each on HARDWARE). Use the unsampled columns for frame pacing on runs with GPU timing on.

HOST = mock GPU on the dev Mac (CPU zones/counters only). EMULATOR = Vita3K (correctness/counters only). PREDICTED = hwsim, provisional. Only HARDWARE rows are Vita performance.
