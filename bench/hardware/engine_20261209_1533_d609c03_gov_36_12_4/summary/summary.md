# Benchmark summary (/Users/jwalr/OpenSK-Vita/bench/hardware/engine_20261209_1533_d609c03_gov_36_12_4/summary)

| route | label | frames | avg ms | p50 | p95 | p99 | 1% low | 0.1% low | cpu avg | cpu p95 | draws | tris | prog | tex chg | mesh/tex/terr MB | late req | alloc fail | hitches | unsampled avg / p99 / max | unsampled hitches |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| riverwood_approach | HARDWARE | 661 | 33.37 | 33.37 | 33.41 | 33.42 | 33.58 | 33.99 | 16.633 | 22.226 | 823 | 454963 | 194 | 544 | 37.4/47.4/2.7 | 13 | 0 | 0 | 33.37 / 33.42 / 33.99 | 0 |
| riverwood_bridge_idle | HARDWARE | 901 | 33.37 | 33.37 | 33.40 | 33.41 | 34.34 | 41.73 | 14.392 | 15.236 | 869 | 475181 | 200 | 708 | 34.1/48.6/2.7 | 0 | 0 | 0 | 33.37 / 33.41 / 41.73 | 0 |
| riverwood_interior | HARDWARE | 661 | 33.37 | 33.37 | 33.40 | 33.42 | 33.55 | 33.87 | 5.111 | 6.650 | 259 | 58354 | 32 | 145 | 17.9/52.3/2.7 | 0 | 0 | 0 | 33.37 / 33.42 / 33.87 | 0 |
| riverwood_walk | HARDWARE | 421 | 33.37 | 33.37 | 33.40 | 33.41 | 33.52 | 33.92 | 13.746 | 19.292 | 738 | 447644 | 167 | 546 | 34.9/50.3/2.7 | 0 | 0 | 0 | 33.37 / 33.41 / 33.92 | 0 |
| riverwood_whiterun_flythrough | HARDWARE | 811 | 33.37 | 33.37 | 33.40 | 33.42 | 34.12 | 38.58 | 15.473 | 20.370 | 829 | 399435 | 227 | 645 | 35.4/52.0/4.3 | 4 | 0 | 0 | 33.37 / 33.42 / 38.58 | 0 |
| whiterun_city | HARDWARE | 721 | 33.37 | 33.37 | 33.41 | 33.42 | 33.56 | 33.98 | 15.177 | 21.133 | 793 | 452247 | 161 | 482 | 40.0/44.3/0.4 | 0 | 0 | 0 | 33.37 / 33.42 / 33.98 | 0 |
| whiterun_plains_vista | HARDWARE | 601 | 33.37 | 33.37 | 33.40 | 33.41 | 33.55 | 33.88 | 9.304 | 10.607 | 625 | 416048 | 109 | 573 | 26.6/31.7/3.6 | 0 | 0 | 0 | 33.37 / 33.41 / 33.88 | 0 |

Unsampled = without the GPU timing sample frames (gfx_gpu_timing drains the GPU: ~130 ms each on HARDWARE). Use the unsampled columns for frame pacing on runs with GPU timing on.

HOST = mock GPU on the dev Mac (CPU zones/counters only). EMULATOR = Vita3K (correctness/counters only). PREDICTED = hwsim, provisional. Only HARDWARE rows are Vita performance.
