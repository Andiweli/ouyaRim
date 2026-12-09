# Benchmark summary (/Users/jwalr/OpenSK-Vita/bench/hardware/engine_20261209_1537_d609c03_gov_36_8_2/summary)

| route | label | frames | avg ms | p50 | p95 | p99 | 1% low | 0.1% low | cpu avg | cpu p95 | draws | tris | prog | tex chg | mesh/tex/terr MB | late req | alloc fail | hitches | unsampled avg / p99 / max | unsampled hitches |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| riverwood_approach | HARDWARE | 661 | 33.37 | 33.37 | 33.41 | 33.43 | 33.57 | 33.89 | 17.199 | 23.171 | 858 | 473286 | 208 | 559 | 37.4/47.6/2.7 | 11 | 0 | 0 | 33.37 / 33.43 / 33.89 | 0 |
| riverwood_bridge_idle | HARDWARE | 901 | 33.37 | 33.37 | 33.40 | 33.41 | 34.35 | 41.78 | 14.414 | 15.318 | 862 | 478610 | 200 | 713 | 34.1/48.8/2.7 | 0 | 0 | 0 | 33.37 / 33.41 / 41.78 | 0 |
| riverwood_interior | HARDWARE | 661 | 33.37 | 33.37 | 33.40 | 33.41 | 33.54 | 33.89 | 5.128 | 6.567 | 259 | 58405 | 32 | 145 | 17.9/52.0/2.7 | 0 | 0 | 0 | 33.37 / 33.41 / 33.89 | 0 |
| riverwood_walk | HARDWARE | 421 | 33.37 | 33.37 | 33.40 | 33.41 | 33.52 | 33.90 | 13.927 | 19.455 | 745 | 442605 | 170 | 553 | 34.9/50.3/2.7 | 0 | 0 | 0 | 33.37 / 33.41 / 33.90 | 0 |
| riverwood_whiterun_flythrough | HARDWARE | 811 | 33.37 | 33.37 | 33.41 | 33.43 | 34.12 | 38.60 | 16.069 | 21.250 | 856 | 414983 | 236 | 657 | 35.5/52.0/4.3 | 5 | 0 | 0 | 33.37 / 33.43 / 38.60 | 0 |
| whiterun_city | HARDWARE | 721 | 33.37 | 33.37 | 33.40 | 33.42 | 33.55 | 33.96 | 15.096 | 20.451 | 801 | 450663 | 165 | 486 | 39.9/44.4/0.4 | 0 | 0 | 0 | 33.37 / 33.42 / 33.96 | 0 |
| whiterun_plains_vista | HARDWARE | 601 | 33.37 | 33.37 | 33.40 | 33.41 | 33.56 | 33.96 | 9.382 | 10.680 | 625 | 417522 | 108 | 569 | 26.6/30.9/3.6 | 0 | 0 | 0 | 33.37 / 33.41 / 33.96 | 0 |

Unsampled = without the GPU timing sample frames (gfx_gpu_timing drains the GPU: ~130 ms each on HARDWARE). Use the unsampled columns for frame pacing on runs with GPU timing on.

HOST = mock GPU on the dev Mac (CPU zones/counters only). EMULATOR = Vita3K (correctness/counters only). PREDICTED = hwsim, provisional. Only HARDWARE rows are Vita performance.
