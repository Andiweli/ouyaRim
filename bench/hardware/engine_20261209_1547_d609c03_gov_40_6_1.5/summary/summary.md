# Benchmark summary (/Users/jwalr/OpenSK-Vita/bench/hardware/engine_20261209_1547_d609c03_gov_40_6_1.5/summary)

| route | label | frames | avg ms | p50 | p95 | p99 | 1% low | 0.1% low | cpu avg | cpu p95 | draws | tris | prog | tex chg | mesh/tex/terr MB | late req | alloc fail | hitches | unsampled avg / p99 / max | unsampled hitches |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| riverwood_approach | HARDWARE | 661 | 33.37 | 33.37 | 33.41 | 33.42 | 33.59 | 33.99 | 17.614 | 23.963 | 894 | 499478 | 214 | 567 | 37.4/47.3/2.7 | 14 | 0 | 0 | 33.37 / 33.42 / 33.99 | 0 |
| riverwood_bridge_idle | HARDWARE | 901 | 33.37 | 33.37 | 33.40 | 33.41 | 34.36 | 41.84 | 14.369 | 15.141 | 864 | 479932 | 198 | 713 | 34.1/48.6/2.7 | 0 | 0 | 0 | 33.37 / 33.41 / 41.84 | 0 |
| riverwood_interior | HARDWARE | 661 | 33.37 | 33.37 | 33.40 | 33.41 | 33.54 | 33.88 | 5.126 | 6.759 | 259 | 58319 | 32 | 145 | 17.9/52.1/2.7 | 0 | 0 | 0 | 33.37 / 33.41 / 33.88 | 0 |
| riverwood_walk | HARDWARE | 421 | 33.37 | 33.37 | 33.40 | 33.41 | 33.51 | 33.88 | 14.230 | 19.266 | 765 | 456358 | 178 | 561 | 34.9/50.5/2.7 | 0 | 0 | 0 | 33.37 / 33.41 / 33.88 | 0 |
| riverwood_whiterun_flythrough | HARDWARE | 811 | 35.88 | 33.37 | 50.05 | 50.08 | 55.63 | 66.73 | 16.329 | 21.808 | 887 | 439631 | 241 | 665 | 35.4/52.0/4.3 | 5 | 0 | 41 | 35.88 / 50.08 / 66.73 | 41 |
| whiterun_city | HARDWARE | 721 | 33.37 | 33.37 | 33.40 | 33.42 | 33.56 | 34.00 | 15.314 | 20.978 | 824 | 464286 | 172 | 502 | 39.9/44.5/0.4 | 0 | 0 | 0 | 33.37 / 33.42 / 34.00 | 0 |
| whiterun_plains_vista | HARDWARE | 601 | 33.37 | 33.37 | 33.40 | 33.41 | 33.57 | 33.95 | 9.400 | 10.752 | 621 | 421005 | 102 | 571 | 26.6/30.9/3.6 | 0 | 0 | 0 | 33.37 / 33.41 / 33.95 | 0 |

Unsampled = without the GPU timing sample frames (gfx_gpu_timing drains the GPU: ~130 ms each on HARDWARE). Use the unsampled columns for frame pacing on runs with GPU timing on.

HOST = mock GPU on the dev Mac (CPU zones/counters only). EMULATOR = Vita3K (correctness/counters only). PREDICTED = hwsim, provisional. Only HARDWARE rows are Vita performance.
