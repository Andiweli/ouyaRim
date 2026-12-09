# Benchmark summary (/Users/jwalr/OpenSK-Vita/bench/hardware/engine_20261209_1542_d609c03_gov_38_8_2/summary)

| route | label | frames | avg ms | p50 | p95 | p99 | 1% low | 0.1% low | cpu avg | cpu p95 | draws | tris | prog | tex chg | mesh/tex/terr MB | late req | alloc fail | hitches | unsampled avg / p99 / max | unsampled hitches |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| riverwood_approach | HARDWARE | 661 | 33.37 | 33.37 | 33.41 | 33.44 | 33.58 | 33.95 | 17.229 | 23.204 | 865 | 482173 | 206 | 559 | 37.4/47.4/2.7 | 11 | 0 | 0 | 33.37 / 33.44 / 33.95 | 0 |
| riverwood_bridge_idle | HARDWARE | 901 | 33.37 | 33.37 | 33.40 | 33.42 | 34.36 | 41.83 | 14.375 | 15.188 | 868 | 477124 | 199 | 712 | 34.1/48.6/2.7 | 0 | 0 | 0 | 33.37 / 33.42 / 41.83 | 0 |
| riverwood_interior | HARDWARE | 661 | 33.37 | 33.37 | 33.40 | 33.41 | 33.56 | 33.92 | 5.110 | 6.683 | 259 | 58336 | 33 | 145 | 17.9/52.2/2.7 | 0 | 0 | 0 | 33.37 / 33.41 / 33.92 | 0 |
| riverwood_walk | HARDWARE | 421 | 33.37 | 33.37 | 33.40 | 33.41 | 33.49 | 33.83 | 14.133 | 19.686 | 756 | 449673 | 178 | 554 | 34.9/50.3/2.7 | 0 | 0 | 0 | 33.37 / 33.41 / 33.83 | 0 |
| riverwood_whiterun_flythrough | HARDWARE | 811 | 33.37 | 33.37 | 33.41 | 33.42 | 34.10 | 38.60 | 16.049 | 21.429 | 865 | 422951 | 243 | 659 | 35.5/52.0/4.3 | 5 | 0 | 0 | 33.37 / 33.42 / 38.60 | 0 |
| whiterun_city | HARDWARE | 721 | 33.37 | 33.37 | 33.41 | 33.42 | 33.67 | 34.32 | 15.262 | 20.938 | 811 | 458235 | 167 | 493 | 39.9/44.4/0.4 | 0 | 0 | 0 | 33.37 / 33.42 / 34.32 | 0 |
| whiterun_plains_vista | HARDWARE | 601 | 33.37 | 33.37 | 33.40 | 33.41 | 33.55 | 33.89 | 9.401 | 10.818 | 624 | 418048 | 109 | 575 | 26.6/31.4/3.6 | 0 | 0 | 0 | 33.37 / 33.41 / 33.89 | 0 |

Unsampled = without the GPU timing sample frames (gfx_gpu_timing drains the GPU: ~130 ms each on HARDWARE). Use the unsampled columns for frame pacing on runs with GPU timing on.

HOST = mock GPU on the dev Mac (CPU zones/counters only). EMULATOR = Vita3K (correctness/counters only). PREDICTED = hwsim, provisional. Only HARDWARE rows are Vita performance.
