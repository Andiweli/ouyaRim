# Benchmark summary (/Users/jwalr/OpenSK-Vita/bench/hardware/engine_20261209_1337_f0efd3c_gov_31_12_4/summary)

| route | label | frames | avg ms | p50 | p95 | p99 | 1% low | 0.1% low | cpu avg | cpu p95 | draws | tris | prog | tex chg | mesh/tex/terr MB | late req | alloc fail | hitches | unsampled avg / p99 / max | unsampled hitches |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| riverwood_approach | HARDWARE | 661 | 34.84 | 33.37 | 39.93 | 104.30 | 106.93 | 108.06 | 16.017 | 21.599 | 772 | 470607 | 183 | 522 | 31.8/49.0/2.7 | 9 | 0 | 24 | 32.50 / 41.26 / 50.05 | 2 |
| riverwood_bridge_idle | HARDWARE | 901 | 34.50 | 33.37 | 39.57 | 99.44 | 99.47 | 99.53 | 13.272 | 14.297 | 738 | 447163 | 166 | 678 | 31.8/49.6/2.7 | 0 | 0 | 30 | 32.27 / 39.79 / 47.27 | 0 |
| riverwood_interior | HARDWARE | 661 | 33.80 | 33.37 | 33.42 | 88.22 | 88.54 | 89.06 | 5.095 | 6.454 | 251 | 57330 | 29 | 134 | 21.9/52.0/2.7 | 0 | 0 | 22 | 31.99 / 33.42 / 33.91 | 0 |
| riverwood_walk | HARDWARE | 421 | 34.36 | 33.37 | 37.46 | 98.55 | 100.08 | 101.92 | 13.038 | 16.775 | 658 | 411885 | 145 | 538 | 31.0/52.0/2.7 | 0 | 0 | 14 | 32.20 / 40.60 / 48.11 | 0 |
| riverwood_whiterun_flythrough | HARDWARE | 811 | 34.74 | 33.37 | 46.86 | 101.29 | 103.97 | 109.20 | 14.780 | 19.838 | 762 | 406104 | 212 | 622 | 31.0/53.6/4.3 | 1 | 0 | 32 | 32.54 / 50.02 / 50.09 | 5 |
| whiterun_plains_vista | HARDWARE | 601 | 34.37 | 33.37 | 47.31 | 98.04 | 98.35 | 98.92 | 9.218 | 10.397 | 598 | 445436 | 92 | 552 | 28.6/52.0/4.3 | 0 | 0 | 23 | 32.20 / 49.53 / 50.08 | 3 |

Unsampled = without the GPU timing sample frames (gfx_gpu_timing drains the GPU: ~130 ms each on HARDWARE). Use the unsampled columns for frame pacing on runs with GPU timing on.

HOST = mock GPU on the dev Mac (CPU zones/counters only). EMULATOR = Vita3K (correctness/counters only). PREDICTED = hwsim, provisional. Only HARDWARE rows are Vita performance.
