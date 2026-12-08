# Benchmark summary (/Users/jwalr/OpenSK-Vita/bench/hardware/engine_20261209_0800_6ed4702_spike_gov_off/summary)

| route | label | frames | avg ms | p50 | p95 | p99 | 1% low | 0.1% low | cpu avg | cpu p95 | draws | tris | prog | tex chg | mesh/tex/terr MB | late req | alloc fail | hitches | unsampled avg / p99 / max | unsampled hitches |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| riverwood_approach | HARDWARE | 661 | 39.24 | 33.37 | 70.52 | 111.74 | 132.48 | 161.14 | 22.210 | 61.288 | 1506 | 505296 | 34 | 511 | 26.5/45.4/2.7 | 4 | 0 | 105 | 36.71 / 70.78 / 71.86 | 83 |
| riverwood_bridge_idle | HARDWARE | 901 | 34.50 | 33.37 | 33.41 | 101.04 | 101.11 | 101.20 | 13.513 | 14.213 | 1140 | 470751 | 36 | 632 | 26.5/46.4/2.7 | 0 | 0 | 30 | 32.22 / 33.42 / 45.63 | 0 |
| riverwood_interior | HARDWARE | 661 | 33.57 | 33.37 | 33.41 | 83.39 | 84.19 | 85.90 | 4.548 | 5.942 | 269 | 58311 | 19 | 129 | 24.6/52.0/2.7 | 0 | 0 | 22 | 31.88 / 33.41 / 33.92 | 0 |
| riverwood_walk | HARDWARE | 421 | 35.11 | 33.37 | 50.05 | 103.61 | 104.40 | 105.24 | 13.533 | 17.757 | 1149 | 441172 | 27 | 497 | 23.7/52.0/2.7 | 0 | 0 | 23 | 32.92 / 50.08 / 50.09 | 10 |
| riverwood_whiterun_flythrough | HARDWARE | 811 | 36.43 | 33.37 | 50.08 | 108.65 | 119.02 | 141.24 | 16.904 | 27.436 | 1444 | 412416 | 84 | 620 | 28.4/52.1/4.3 | 0 | 0 | 52 | 34.11 / 50.09 / 68.66 | 25 |
| whiterun_plains_vista | HARDWARE | 601 | 34.01 | 33.37 | 33.41 | 95.07 | 95.41 | 96.11 | 8.758 | 9.889 | 736 | 380347 | 33 | 524 | 24.0/52.0/4.3 | 0 | 0 | 21 | 31.96 / 33.41 / 50.05 | 1 |

Unsampled = without the GPU timing sample frames (gfx_gpu_timing drains the GPU: ~130 ms each on HARDWARE). Use the unsampled columns for frame pacing on runs with GPU timing on.

HOST = mock GPU on the dev Mac (CPU zones/counters only). EMULATOR = Vita3K (correctness/counters only). PREDICTED = hwsim, provisional. Only HARDWARE rows are Vita performance.
