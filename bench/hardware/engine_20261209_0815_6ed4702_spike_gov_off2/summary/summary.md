# Benchmark summary (/Users/jwalr/OpenSK-Vita/bench/hardware/engine_20261209_0815_6ed4702_spike_gov_off2/summary)

| route | label | frames | avg ms | p50 | p95 | p99 | 1% low | 0.1% low | cpu avg | cpu p95 | draws | tris | prog | tex chg | mesh/tex/terr MB | late req | alloc fail | hitches | unsampled avg / p99 / max | unsampled hitches |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| riverwood_approach | HARDWARE | 661 | 38.44 | 33.37 | 60.22 | 111.77 | 133.37 | 161.88 | 21.391 | 55.232 | 1506 | 504537 | 34 | 511 | 26.5/45.2/2.7 | 5 | 0 | 89 | 35.87 / 63.26 / 66.77 | 67 |
| riverwood_bridge_idle | HARDWARE | 901 | 34.50 | 33.37 | 33.41 | 100.89 | 101.02 | 101.14 | 13.504 | 14.254 | 1140 | 469219 | 36 | 633 | 26.5/46.2/2.7 | 0 | 0 | 30 | 32.22 / 33.41 / 45.75 | 0 |
| riverwood_interior | HARDWARE | 661 | 33.57 | 33.37 | 33.40 | 83.84 | 84.25 | 84.73 | 4.547 | 5.995 | 269 | 58326 | 19 | 129 | 24.6/52.0/2.7 | 0 | 0 | 22 | 31.88 / 33.40 / 33.93 | 0 |
| riverwood_walk | HARDWARE | 421 | 35.39 | 33.37 | 50.05 | 102.92 | 107.29 | 118.36 | 13.541 | 17.727 | 1149 | 441219 | 27 | 497 | 23.7/51.9/2.7 | 0 | 0 | 24 | 33.16 / 50.05 / 50.09 | 10 |
| riverwood_whiterun_flythrough | HARDWARE | 811 | 36.25 | 33.37 | 50.07 | 106.84 | 115.49 | 123.88 | 16.770 | 26.208 | 1444 | 413604 | 84 | 620 | 28.4/52.3/4.3 | 0 | 0 | 63 | 33.96 / 50.08 / 54.41 | 36 |
| whiterun_plains_vista | HARDWARE | 601 | 34.03 | 33.37 | 33.41 | 94.91 | 95.25 | 95.50 | 8.738 | 9.829 | 736 | 380347 | 33 | 525 | 24.6/52.0/4.3 | 0 | 0 | 21 | 32.00 / 33.87 / 50.06 | 1 |

Unsampled = without the GPU timing sample frames (gfx_gpu_timing drains the GPU: ~130 ms each on HARDWARE). Use the unsampled columns for frame pacing on runs with GPU timing on.

HOST = mock GPU on the dev Mac (CPU zones/counters only). EMULATOR = Vita3K (correctness/counters only). PREDICTED = hwsim, provisional. Only HARDWARE rows are Vita performance.
