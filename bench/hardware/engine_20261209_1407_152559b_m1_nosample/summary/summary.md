# Benchmark summary (/Users/jwalr/OpenSK-Vita/bench/hardware/engine_20261209_1407_152559b_m1_nosample/summary)

| route | label | frames | avg ms | p50 | p95 | p99 | 1% low | 0.1% low | cpu avg | cpu p95 | draws | tris | prog | tex chg | mesh/tex/terr MB | late req | alloc fail | hitches | unsampled avg / p99 / max | unsampled hitches |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| riverwood_approach | HARDWARE | 661 | 33.37 | 33.37 | 33.41 | 33.45 | 33.62 | 34.01 | 16.209 | 21.807 | 794 | 491379 | 182 | 525 | 31.8/50.1/2.7 | 12 | 0 | 0 | 33.37 / 33.45 / 34.01 | 0 |
| riverwood_bridge_idle | HARDWARE | 901 | 33.37 | 33.37 | 33.40 | 33.43 | 34.22 | 40.18 | 13.731 | 14.550 | 809 | 504479 | 176 | 676 | 31.8/50.7/2.7 | 0 | 0 | 0 | 33.37 / 33.43 / 40.18 | 0 |
| riverwood_interior | HARDWARE | 661 | 33.37 | 33.37 | 33.40 | 33.43 | 33.58 | 33.89 | 5.127 | 6.515 | 259 | 58366 | 30 | 138 | 19.7/52.0/2.7 | 0 | 0 | 0 | 33.37 / 33.43 / 33.89 | 0 |
| riverwood_walk | HARDWARE | 421 | 33.37 | 33.37 | 33.40 | 33.41 | 33.52 | 33.91 | 12.991 | 16.559 | 695 | 445868 | 148 | 537 | 30.9/52.0/2.7 | 0 | 0 | 0 | 33.37 / 33.41 / 33.91 | 0 |
| riverwood_whiterun_flythrough | HARDWARE | 811 | 33.37 | 33.37 | 33.41 | 33.43 | 34.14 | 38.72 | 14.754 | 19.748 | 785 | 419422 | 217 | 627 | 31.0/53.8/4.3 | 1 | 0 | 0 | 33.37 / 33.43 / 38.72 | 0 |
| whiterun_plains_vista | HARDWARE | 601 | 33.37 | 33.37 | 33.40 | 33.42 | 33.56 | 33.92 | 9.361 | 10.840 | 613 | 453070 | 99 | 563 | 28.6/51.9/4.3 | 0 | 0 | 0 | 33.37 / 33.42 / 33.92 | 0 |

Unsampled = without the GPU timing sample frames (gfx_gpu_timing drains the GPU: ~130 ms each on HARDWARE). Use the unsampled columns for frame pacing on runs with GPU timing on.

HOST = mock GPU on the dev Mac (CPU zones/counters only). EMULATOR = Vita3K (correctness/counters only). PREDICTED = hwsim, provisional. Only HARDWARE rows are Vita performance.
