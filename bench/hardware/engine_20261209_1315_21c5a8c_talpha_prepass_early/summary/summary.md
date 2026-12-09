# Benchmark summary (/Users/jwalr/OpenSK-Vita/bench/hardware/engine_20261209_1315_21c5a8c_talpha_prepass_early/summary)

| route | label | frames | avg ms | p50 | p95 | p99 | 1% low | 0.1% low | cpu avg | cpu p95 | draws | tris | prog | tex chg | mesh/tex/terr MB | late req | alloc fail | hitches | unsampled avg / p99 / max | unsampled hitches |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| riverwood_approach | HARDWARE | 661 | 46.37 | 50.00 | 66.77 | 139.99 | 155.25 | 183.69 | 19.231 | 28.819 | 1145 | 618880 | 287 | 628 | 31.8/50.8/2.7 | 7 | 0 | 30 | 43.44 / 83.36 / 83.44 | 8 |
| riverwood_bridge_idle | HARDWARE | 901 | 59.48 | 66.68 | 66.77 | 159.33 | 159.53 | 159.99 | 14.936 | 16.014 | 1048 | 584142 | 248 | 777 | 31.5/51.3/2.7 | 0 | 0 | 30 | 56.05 / 66.77 / 74.10 | 0 |
| riverwood_interior | HARDWARE | 661 | 33.80 | 33.37 | 33.42 | 89.28 | 89.67 | 90.40 | 5.302 | 6.736 | 301 | 63659 | 37 | 158 | 18.5/52.0/2.7 | 0 | 0 | 22 | 31.96 / 33.43 / 33.88 | 0 |
| riverwood_walk | HARDWARE | 421 | 43.63 | 38.66 | 66.73 | 138.15 | 147.13 | 159.89 | 14.634 | 18.825 | 941 | 532007 | 242 | 619 | 30.7/52.0/2.7 | 0 | 0 | 34 | 40.89 / 66.76 / 66.79 | 21 |
| riverwood_whiterun_flythrough | HARDWARE | 811 | 40.38 | 33.39 | 50.11 | 132.50 | 139.63 | 162.77 | 16.724 | 22.245 | 1034 | 503896 | 295 | 710 | 31.0/53.8/4.3 | 1 | 0 | 48 | 37.76 / 66.70 / 66.81 | 28 |
| whiterun_plains_vista | HARDWARE | 601 | 37.92 | 33.37 | 50.08 | 101.26 | 117.25 | 134.13 | 9.998 | 11.473 | 774 | 516412 | 126 | 606 | 28.6/51.9/4.3 | 0 | 0 | 35 | 35.61 / 50.08 / 50.10 | 17 |

Unsampled = without the GPU timing sample frames (gfx_gpu_timing drains the GPU: ~130 ms each on HARDWARE). Use the unsampled columns for frame pacing on runs with GPU timing on.

HOST = mock GPU on the dev Mac (CPU zones/counters only). EMULATOR = Vita3K (correctness/counters only). PREDICTED = hwsim, provisional. Only HARDWARE rows are Vita performance.
