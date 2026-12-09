# Benchmark summary (/Users/jwalr/OpenSK-Vita/bench/hardware/engine_20261209_1307_21c5a8c_talpha_on/summary)

| route | label | frames | avg ms | p50 | p95 | p99 | 1% low | 0.1% low | cpu avg | cpu p95 | draws | tris | prog | tex chg | mesh/tex/terr MB | late req | alloc fail | hitches | unsampled avg / p99 / max | unsampled hitches |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| riverwood_approach | HARDWARE | 661 | 35.34 | 33.37 | 49.48 | 107.32 | 111.19 | 113.29 | 17.252 | 23.620 | 863 | 519206 | 204 | 549 | 31.8/49.1/2.7 | 8 | 0 | 28 | 32.91 / 50.05 / 66.76 | 6 |
| riverwood_bridge_idle | HARDWARE | 901 | 34.53 | 33.37 | 33.42 | 101.70 | 101.82 | 102.08 | 13.898 | 14.828 | 814 | 499832 | 177 | 691 | 31.8/49.7/2.7 | 0 | 0 | 30 | 32.23 / 33.46 / 48.08 | 0 |
| riverwood_interior | HARDWARE | 661 | 33.77 | 33.37 | 33.42 | 88.30 | 88.78 | 89.55 | 5.121 | 6.557 | 259 | 58332 | 31 | 138 | 22.4/52.0/2.7 | 0 | 0 | 22 | 31.97 / 33.43 / 33.90 | 0 |
| riverwood_walk | HARDWARE | 421 | 34.44 | 33.37 | 33.44 | 101.26 | 103.17 | 105.26 | 13.767 | 17.895 | 732 | 457962 | 159 | 551 | 31.0/52.0/2.7 | 0 | 0 | 14 | 32.20 / 38.55 / 47.46 | 0 |
| riverwood_whiterun_flythrough | HARDWARE | 811 | 37.54 | 33.37 | 50.09 | 104.84 | 119.33 | 139.90 | 15.818 | 21.153 | 843 | 443356 | 236 | 643 | 31.0/53.6/4.3 | 1 | 0 | 65 | 35.21 / 50.11 / 72.04 | 40 |
| whiterun_plains_vista | HARDWARE | 601 | 34.37 | 33.37 | 46.29 | 98.46 | 98.78 | 99.25 | 9.404 | 10.754 | 613 | 453070 | 95 | 562 | 28.6/52.0/4.3 | 0 | 0 | 23 | 32.20 / 48.65 / 50.08 | 3 |

Unsampled = without the GPU timing sample frames (gfx_gpu_timing drains the GPU: ~130 ms each on HARDWARE). Use the unsampled columns for frame pacing on runs with GPU timing on.

HOST = mock GPU on the dev Mac (CPU zones/counters only). EMULATOR = Vita3K (correctness/counters only). PREDICTED = hwsim, provisional. Only HARDWARE rows are Vita performance.
