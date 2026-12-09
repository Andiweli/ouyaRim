# Benchmark summary (/Users/jwalr/OpenSK-Vita/bench/hardware/engine_20261209_1621_bfa0073_m2_gov28/summary)

| route | label | frames | avg ms | p50 | p95 | p99 | 1% low | 0.1% low | cpu avg | cpu p95 | draws | tris | prog | tex chg | mesh/tex/terr MB | late req | alloc fail | hitches | unsampled avg / p99 / max | unsampled hitches |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| riverwood_approach | HARDWARE | 881 | 25.09 | 24.73 | 33.39 | 33.42 | 40.02 | 50.05 | 15.078 | 20.619 | 751 | 362914 | 191 | 490 | 36.9/50.4/2.7 | 10 | 0 | 4 | 25.09 / 33.42 / 50.05 | 4 |
| riverwood_bridge_idle | HARDWARE | 1201 | 25.02 | 17.63 | 33.40 | 33.41 | 34.17 | 37.86 | 13.241 | 14.122 | 756 | 372467 | 176 | 694 | 32.6/50.4/2.7 | 0 | 0 | 599 | 25.02 / 33.41 / 41.78 | 599 |
| riverwood_interior | HARDWARE | 597 | 25.04 | 33.30 | 33.40 | 33.41 | 33.56 | 33.87 | 5.181 | 6.439 | 293 | 61189 | 37 | 144 | 16.6/52.0/2.7 | 0 | 0 | 0 | 25.04 / 33.41 / 33.87 | 0 |
| riverwood_walk | HARDWARE | 561 | 25.04 | 27.93 | 33.40 | 33.41 | 33.57 | 33.88 | 13.300 | 18.262 | 678 | 347746 | 154 | 548 | 32.8/51.6/2.7 | 0 | 0 | 0 | 25.04 / 33.41 / 33.88 | 0 |
| riverwood_whiterun_flythrough | HARDWARE | 1081 | 25.19 | 24.03 | 33.40 | 43.93 | 48.52 | 50.07 | 14.804 | 19.961 | 770 | 333014 | 218 | 612 | 33.6/52.0/3.7 | 2 | 0 | 12 | 25.19 / 43.93 / 50.08 | 12 |
| whiterun_city | HARDWARE | 961 | 25.36 | 27.10 | 33.40 | 47.89 | 48.49 | 49.21 | 14.043 | 19.397 | 748 | 364522 | 155 | 456 | 40.2/44.7/0.4 | 0 | 0 | 19 | 25.36 / 47.89 / 49.21 | 19 |
| whiterun_plains_vista | HARDWARE | 801 | 25.04 | 33.30 | 33.39 | 33.40 | 33.57 | 33.94 | 7.921 | 9.135 | 480 | 314649 | 111 | 339 | 26.8/30.9/2.4 | 0 | 0 | 0 | 25.04 / 33.40 / 33.94 | 0 |

Unsampled = without the GPU timing sample frames (gfx_gpu_timing drains the GPU: ~130 ms each on HARDWARE). Use the unsampled columns for frame pacing on runs with GPU timing on.

HOST = mock GPU on the dev Mac (CPU zones/counters only). EMULATOR = Vita3K (correctness/counters only). PREDICTED = hwsim, provisional. Only HARDWARE rows are Vita performance.
