# Benchmark summary (/Users/jwalr/OpenSK-Vita/bench/hardware/engine_20261209_1414_152559b_m1_nosample_oldgov/summary)

| route | label | frames | avg ms | p50 | p95 | p99 | 1% low | 0.1% low | cpu avg | cpu p95 | draws | tris | prog | tex chg | mesh/tex/terr MB | late req | alloc fail | hitches | unsampled avg / p99 / max | unsampled hitches |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| riverwood_approach | HARDWARE | 661 | 33.37 | 33.37 | 33.40 | 33.44 | 33.59 | 33.90 | 16.956 | 23.357 | 863 | 519160 | 200 | 549 | 31.8/49.2/2.7 | 10 | 0 | 0 | 33.37 / 33.44 / 33.90 | 0 |
| riverwood_bridge_idle | HARDWARE | 901 | 33.37 | 33.37 | 33.40 | 33.41 | 34.11 | 39.37 | 13.714 | 14.502 | 814 | 499897 | 178 | 692 | 31.8/49.7/2.7 | 0 | 0 | 0 | 33.37 / 33.41 / 39.37 | 0 |
| riverwood_interior | HARDWARE | 661 | 33.37 | 33.37 | 33.40 | 33.41 | 33.55 | 33.92 | 5.079 | 6.640 | 259 | 58253 | 30 | 138 | 21.9/52.0/2.7 | 0 | 0 | 0 | 33.37 / 33.41 / 33.92 | 0 |
| riverwood_walk | HARDWARE | 421 | 33.37 | 33.37 | 33.40 | 33.42 | 33.52 | 33.89 | 13.526 | 17.831 | 732 | 457877 | 160 | 552 | 31.0/52.0/2.7 | 0 | 0 | 0 | 33.37 / 33.42 / 33.89 | 0 |
| riverwood_whiterun_flythrough | HARDWARE | 811 | 34.31 | 33.37 | 50.02 | 50.07 | 57.48 | 66.75 | 15.496 | 20.976 | 843 | 443462 | 237 | 644 | 31.0/53.7/4.3 | 1 | 0 | 20 | 34.31 / 50.07 / 66.75 | 20 |
| whiterun_plains_vista | HARDWARE | 601 | 33.37 | 33.37 | 33.40 | 33.41 | 33.55 | 33.92 | 9.225 | 10.433 | 613 | 453070 | 97 | 555 | 28.6/52.0/4.3 | 0 | 0 | 0 | 33.37 / 33.41 / 33.92 | 0 |

Unsampled = without the GPU timing sample frames (gfx_gpu_timing drains the GPU: ~130 ms each on HARDWARE). Use the unsampled columns for frame pacing on runs with GPU timing on.

HOST = mock GPU on the dev Mac (CPU zones/counters only). EMULATOR = Vita3K (correctness/counters only). PREDICTED = hwsim, provisional. Only HARDWARE rows are Vita performance.
