# Benchmark summary (/Users/jwalr/OpenSK-Vita/bench/hardware/engine_20261209_1443_b9c58fd_vita2_sampled/summary)

| route | label | frames | avg ms | p50 | p95 | p99 | 1% low | 0.1% low | cpu avg | cpu p95 | draws | tris | prog | tex chg | mesh/tex/terr MB | late req | alloc fail | hitches | unsampled avg / p99 / max | unsampled hitches |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| riverwood_approach | HARDWARE | 661 | 34.97 | 33.37 | 42.93 | 105.03 | 106.18 | 107.28 | 16.350 | 21.630 | 805 | 439413 | 190 | 541 | 37.4/47.9/2.7 | 10 | 0 | 25 | 32.64 / 49.99 / 50.08 | 3 |
| riverwood_bridge_idle | HARDWARE | 901 | 34.50 | 33.37 | 33.41 | 100.81 | 101.02 | 101.17 | 14.023 | 15.562 | 832 | 473540 | 181 | 700 | 34.7/48.2/2.7 | 0 | 0 | 30 | 32.22 / 33.41 / 44.98 | 0 |
| riverwood_interior | HARDWARE | 661 | 33.70 | 33.37 | 33.40 | 84.57 | 85.23 | 86.39 | 5.095 | 6.675 | 259 | 58323 | 32 | 145 | 17.9/52.0/2.7 | 0 | 0 | 22 | 31.98 / 33.40 / 33.96 | 0 |
| riverwood_walk | HARDWARE | 421 | 34.48 | 33.37 | 38.76 | 99.70 | 101.99 | 104.05 | 13.515 | 18.113 | 717 | 430118 | 155 | 547 | 34.9/50.3/2.7 | 0 | 0 | 15 | 32.30 / 40.39 / 50.06 | 1 |
| riverwood_whiterun_flythrough | HARDWARE | 811 | 34.46 | 33.37 | 33.69 | 101.00 | 103.19 | 108.00 | 15.336 | 20.050 | 807 | 382197 | 225 | 640 | 35.5/52.0/4.3 | 1 | 0 | 27 | 32.25 / 37.61 / 45.44 | 0 |
| whiterun_city | HARDWARE | 721 | 34.57 | 33.37 | 40.11 | 102.20 | 105.64 | 110.07 | 14.562 | 19.665 | 768 | 437237 | 155 | 466 | 40.0/44.7/0.4 | 0 | 0 | 24 | 32.34 / 44.57 / 48.06 | 0 |
| whiterun_plains_vista | HARDWARE | 601 | 34.20 | 33.37 | 33.88 | 95.61 | 96.19 | 96.78 | 9.336 | 10.744 | 614 | 407630 | 111 | 573 | 26.6/30.6/3.6 | 0 | 0 | 20 | 32.13 / 48.78 / 50.00 | 0 |

Unsampled = without the GPU timing sample frames (gfx_gpu_timing drains the GPU: ~130 ms each on HARDWARE). Use the unsampled columns for frame pacing on runs with GPU timing on.

HOST = mock GPU on the dev Mac (CPU zones/counters only). EMULATOR = Vita3K (correctness/counters only). PREDICTED = hwsim, provisional. Only HARDWARE rows are Vita performance.
