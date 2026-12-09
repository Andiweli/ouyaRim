# Benchmark summary (/Users/jwalr/OpenSK-Vita/bench/hardware/engine_20261209_1410_152559b_m1_nosample2/summary)

| route | label | frames | avg ms | p50 | p95 | p99 | 1% low | 0.1% low | cpu avg | cpu p95 | draws | tris | prog | tex chg | mesh/tex/terr MB | late req | alloc fail | hitches | unsampled avg / p99 / max | unsampled hitches |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| riverwood_approach | HARDWARE | 661 | 33.37 | 33.37 | 33.41 | 33.43 | 33.57 | 33.93 | 15.959 | 21.416 | 795 | 491655 | 183 | 529 | 31.8/49.6/2.7 | 9 | 0 | 0 | 33.37 / 33.43 / 33.93 | 0 |
| riverwood_bridge_idle | HARDWARE | 901 | 33.37 | 33.37 | 33.40 | 33.41 | 34.16 | 39.86 | 13.558 | 14.428 | 812 | 503676 | 170 | 682 | 31.8/50.1/2.7 | 0 | 0 | 0 | 33.37 / 33.41 / 39.86 | 0 |
| riverwood_interior | HARDWARE | 661 | 33.37 | 33.37 | 33.40 | 33.41 | 33.55 | 33.90 | 5.066 | 6.553 | 259 | 58301 | 31 | 138 | 20.1/52.0/2.7 | 0 | 0 | 0 | 33.37 / 33.41 / 33.90 | 0 |
| riverwood_walk | HARDWARE | 421 | 33.37 | 33.37 | 33.40 | 33.41 | 33.50 | 33.88 | 12.936 | 16.791 | 694 | 446202 | 150 | 541 | 30.9/52.0/2.7 | 0 | 0 | 0 | 33.37 / 33.41 / 33.88 | 0 |
| riverwood_whiterun_flythrough | HARDWARE | 811 | 33.37 | 33.37 | 33.41 | 33.42 | 34.12 | 38.61 | 14.707 | 19.780 | 785 | 419293 | 220 | 627 | 31.0/53.7/4.3 | 1 | 0 | 0 | 33.37 / 33.42 / 38.61 | 0 |
| whiterun_plains_vista | HARDWARE | 601 | 33.37 | 33.37 | 33.40 | 33.41 | 33.57 | 33.97 | 9.183 | 10.302 | 613 | 453070 | 97 | 562 | 28.6/52.0/4.3 | 0 | 0 | 0 | 33.37 / 33.41 / 33.97 | 0 |

Unsampled = without the GPU timing sample frames (gfx_gpu_timing drains the GPU: ~130 ms each on HARDWARE). Use the unsampled columns for frame pacing on runs with GPU timing on.

HOST = mock GPU on the dev Mac (CPU zones/counters only). EMULATOR = Vita3K (correctness/counters only). PREDICTED = hwsim, provisional. Only HARDWARE rows are Vita performance.
