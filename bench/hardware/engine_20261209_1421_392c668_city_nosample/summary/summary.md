# Benchmark summary (/Users/jwalr/OpenSK-Vita/bench/hardware/engine_20261209_1421_392c668_city_nosample/summary)

| route | label | frames | avg ms | p50 | p95 | p99 | 1% low | 0.1% low | cpu avg | cpu p95 | draws | tris | prog | tex chg | mesh/tex/terr MB | late req | alloc fail | hitches | unsampled avg / p99 / max | unsampled hitches |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| riverwood_approach | HARDWARE | 661 | 33.37 | 33.37 | 33.41 | 33.42 | 33.58 | 34.00 | 16.021 | 21.311 | 794 | 490539 | 181 | 525 | 31.8/49.1/2.7 | 10 | 0 | 0 | 33.37 / 33.42 / 34.00 | 0 |
| riverwood_bridge_idle | HARDWARE | 901 | 33.37 | 33.37 | 33.40 | 33.41 | 34.14 | 39.72 | 13.655 | 14.445 | 819 | 504918 | 171 | 674 | 31.8/49.7/2.7 | 0 | 0 | 0 | 33.37 / 33.41 / 39.72 | 0 |
| riverwood_interior | HARDWARE | 661 | 33.37 | 33.37 | 33.40 | 33.41 | 33.55 | 33.89 | 5.067 | 6.666 | 259 | 58316 | 29 | 138 | 21.9/52.0/2.7 | 0 | 0 | 0 | 33.37 / 33.41 / 33.89 | 0 |
| riverwood_walk | HARDWARE | 421 | 33.37 | 33.37 | 33.40 | 33.41 | 33.50 | 33.87 | 12.971 | 16.729 | 695 | 445753 | 152 | 534 | 31.0/52.0/2.7 | 0 | 0 | 0 | 33.37 / 33.41 / 33.87 | 0 |
| riverwood_whiterun_flythrough | HARDWARE | 811 | 33.37 | 33.37 | 33.41 | 33.43 | 34.13 | 38.73 | 14.770 | 19.912 | 785 | 419430 | 218 | 623 | 31.0/53.7/4.3 | 1 | 0 | 0 | 33.37 / 33.43 / 38.73 | 0 |
| whiterun_city | HARDWARE | 721 | 33.37 | 33.37 | 33.40 | 33.42 | 33.55 | 33.91 | 13.388 | 18.529 | 752 | 454887 | 141 | 440 | 35.6/48.3/0.4 | 0 | 0 | 0 | 33.37 / 33.42 / 33.91 | 0 |
| whiterun_plains_vista | HARDWARE | 601 | 33.37 | 33.37 | 33.40 | 33.41 | 33.56 | 33.92 | 9.273 | 10.635 | 614 | 448522 | 108 | 568 | 21.9/31.2/3.6 | 0 | 0 | 0 | 33.37 / 33.41 / 33.92 | 0 |

Unsampled = without the GPU timing sample frames (gfx_gpu_timing drains the GPU: ~130 ms each on HARDWARE). Use the unsampled columns for frame pacing on runs with GPU timing on.

HOST = mock GPU on the dev Mac (CPU zones/counters only). EMULATOR = Vita3K (correctness/counters only). PREDICTED = hwsim, provisional. Only HARDWARE rows are Vita performance.
