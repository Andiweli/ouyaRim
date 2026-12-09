# Benchmark summary (/Users/jwalr/OpenSK-Vita/bench/hardware/engine_20261209_1700_1474864_lodhole/summary)

| route | label | frames | avg ms | p50 | p95 | p99 | 1% low | 0.1% low | cpu avg | cpu p95 | draws | tris | prog | tex chg | mesh/tex/terr MB | late req | alloc fail | hitches | unsampled avg / p99 / max | unsampled hitches |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| riverwood_approach | HARDWARE | 661 | 33.37 | 33.37 | 33.41 | 33.43 | 33.57 | 33.90 | 15.281 | 21.404 | 868 | 501911 | 206 | 566 | 39.0/46.8/2.7 | 7 | 0 | 0 | 33.37 / 33.43 / 33.90 | 0 |
| riverwood_bridge_idle | HARDWARE | 901 | 33.37 | 33.37 | 33.40 | 33.42 | 34.35 | 41.77 | 13.041 | 13.911 | 871 | 504511 | 190 | 718 | 35.2/47.6/2.7 | 0 | 0 | 0 | 33.37 / 33.42 / 41.77 | 0 |
| riverwood_interior | HARDWARE | 661 | 33.37 | 33.37 | 33.40 | 33.41 | 33.55 | 33.94 | 4.726 | 5.978 | 262 | 59967 | 33 | 150 | 17.9/52.1/2.7 | 0 | 0 | 0 | 33.37 / 33.41 / 33.94 | 0 |
| riverwood_walk | HARDWARE | 421 | 33.37 | 33.37 | 33.40 | 33.41 | 33.51 | 33.86 | 12.909 | 17.751 | 755 | 454108 | 175 | 558 | 35.8/49.2/2.7 | 0 | 0 | 0 | 33.37 / 33.41 / 33.86 | 0 |
| riverwood_whiterun_flythrough | HARDWARE | 811 | 33.37 | 33.37 | 33.41 | 33.44 | 33.60 | 33.93 | 14.884 | 20.084 | 868 | 443161 | 244 | 664 | 36.8/51.6/4.3 | 5 | 0 | 0 | 33.37 / 33.44 / 33.93 | 0 |
| whiterun_city | HARDWARE | 721 | 33.95 | 33.37 | 33.41 | 66.73 | 77.17 | 83.47 | 13.707 | 18.707 | 810 | 475379 | 166 | 496 | 41.1/43.9/0.4 | 0 | 0 | 10 | 33.95 / 66.73 / 83.47 | 10 |
| whiterun_plains_vista | HARDWARE | 601 | 33.37 | 33.37 | 33.40 | 33.43 | 33.57 | 33.94 | 8.816 | 10.079 | 622 | 437691 | 107 | 585 | 27.2/31.5/3.6 | 0 | 0 | 0 | 33.37 / 33.43 / 33.94 | 0 |

Unsampled = without the GPU timing sample frames (gfx_gpu_timing drains the GPU: ~130 ms each on HARDWARE). Use the unsampled columns for frame pacing on runs with GPU timing on.

HOST = mock GPU on the dev Mac (CPU zones/counters only). EMULATOR = Vita3K (correctness/counters only). PREDICTED = hwsim, provisional. Only HARDWARE rows are Vita performance.
