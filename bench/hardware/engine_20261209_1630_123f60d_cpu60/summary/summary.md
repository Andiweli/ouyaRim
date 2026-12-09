# Benchmark summary (/Users/jwalr/OpenSK-Vita/bench/hardware/engine_20261209_1630_123f60d_cpu60/summary)

| route | label | frames | avg ms | p50 | p95 | p99 | 1% low | 0.1% low | cpu avg | cpu p95 | draws | tris | prog | tex chg | mesh/tex/terr MB | late req | alloc fail | hitches | unsampled avg / p99 / max | unsampled hitches |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| riverwood_approach | HARDWARE | 661 | 33.37 | 33.37 | 33.41 | 33.44 | 33.59 | 33.95 | 15.064 | 21.048 | 867 | 485745 | 205 | 565 | 37.8/47.5/2.7 | 7 | 0 | 0 | 33.37 / 33.44 / 33.95 | 0 |
| riverwood_bridge_idle | HARDWARE | 901 | 33.37 | 33.37 | 33.40 | 33.42 | 34.33 | 41.58 | 12.900 | 13.727 | 864 | 476623 | 189 | 714 | 34.1/48.7/2.7 | 0 | 0 | 0 | 33.37 / 33.42 / 41.58 | 0 |
| riverwood_interior | HARDWARE | 661 | 33.37 | 33.37 | 33.40 | 33.41 | 33.54 | 33.85 | 4.751 | 6.041 | 263 | 60017 | 33 | 150 | 17.8/52.1/2.7 | 0 | 0 | 0 | 33.37 / 33.41 / 33.85 | 0 |
| riverwood_walk | HARDWARE | 421 | 33.37 | 33.37 | 33.41 | 33.42 | 33.52 | 33.93 | 12.821 | 17.898 | 755 | 448741 | 177 | 557 | 34.9/50.3/2.7 | 0 | 0 | 0 | 33.37 / 33.42 / 33.93 | 0 |
| riverwood_whiterun_flythrough | HARDWARE | 811 | 33.37 | 33.37 | 33.41 | 33.44 | 33.62 | 34.00 | 14.725 | 19.902 | 864 | 422684 | 243 | 659 | 35.4/52.0/4.3 | 5 | 0 | 0 | 33.37 / 33.44 / 34.00 | 0 |
| whiterun_city | HARDWARE | 721 | 33.37 | 33.37 | 33.41 | 33.43 | 34.15 | 38.62 | 13.348 | 18.525 | 809 | 457569 | 162 | 491 | 40.2/44.5/0.4 | 0 | 0 | 0 | 33.37 / 33.43 / 38.62 | 0 |
| whiterun_plains_vista | HARDWARE | 601 | 33.37 | 33.37 | 33.40 | 33.41 | 33.55 | 33.89 | 8.716 | 9.912 | 620 | 417439 | 103 | 571 | 26.6/31.2/3.6 | 0 | 0 | 0 | 33.37 / 33.41 / 33.89 | 0 |

Unsampled = without the GPU timing sample frames (gfx_gpu_timing drains the GPU: ~130 ms each on HARDWARE). Use the unsampled columns for frame pacing on runs with GPU timing on.

HOST = mock GPU on the dev Mac (CPU zones/counters only). EMULATOR = Vita3K (correctness/counters only). PREDICTED = hwsim, provisional. Only HARDWARE rows are Vita performance.
