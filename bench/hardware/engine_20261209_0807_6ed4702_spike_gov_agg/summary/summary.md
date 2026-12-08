# Benchmark summary (/Users/jwalr/OpenSK-Vita/bench/hardware/engine_20261209_0807_6ed4702_spike_gov_agg/summary)

| route | label | frames | avg ms | p50 | p95 | p99 | 1% low | 0.1% low | cpu avg | cpu p95 | draws | tris | prog | tex chg | mesh/tex/terr MB | late req | alloc fail | hitches | unsampled avg / p99 / max | unsampled hitches |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| riverwood_approach | HARDWARE | 661 | 34.76 | 33.37 | 35.07 | 105.33 | 108.68 | 110.39 | 15.478 | 21.229 | 1215 | 453008 | 34 | 478 | 26.5/45.1/2.7 | 7 | 0 | 23 | 32.38 / 42.15 / 50.09 | 1 |
| riverwood_bridge_idle | HARDWARE | 901 | 34.50 | 33.37 | 33.41 | 101.07 | 101.14 | 101.21 | 13.719 | 14.321 | 1140 | 468437 | 36 | 632 | 26.5/46.1/2.7 | 0 | 0 | 30 | 32.22 / 33.41 / 45.67 | 0 |
| riverwood_interior | HARDWARE | 661 | 33.57 | 33.37 | 33.40 | 83.57 | 84.18 | 84.86 | 4.599 | 6.046 | 269 | 58307 | 19 | 129 | 24.6/52.0/2.7 | 0 | 0 | 22 | 31.88 / 33.40 / 33.87 | 0 |
| riverwood_walk | HARDWARE | 421 | 34.40 | 33.37 | 33.88 | 100.02 | 102.00 | 103.62 | 13.137 | 16.913 | 1007 | 413452 | 27 | 492 | 23.7/52.0/2.7 | 0 | 0 | 15 | 32.23 / 39.87 / 50.05 | 1 |
| riverwood_whiterun_flythrough | HARDWARE | 811 | 34.66 | 33.37 | 45.76 | 101.35 | 103.70 | 108.83 | 15.257 | 20.380 | 1246 | 361820 | 84 | 598 | 28.4/52.2/4.3 | 0 | 0 | 32 | 32.48 / 50.05 / 50.05 | 5 |
| whiterun_plains_vista | HARDWARE | 601 | 34.03 | 33.37 | 33.41 | 94.94 | 95.46 | 95.97 | 8.843 | 9.988 | 736 | 380347 | 33 | 525 | 24.0/51.8/4.3 | 0 | 0 | 20 | 32.00 / 33.90 / 50.04 | 0 |

Unsampled = without the GPU timing sample frames (gfx_gpu_timing drains the GPU: ~130 ms each on HARDWARE). Use the unsampled columns for frame pacing on runs with GPU timing on.

HOST = mock GPU on the dev Mac (CPU zones/counters only). EMULATOR = Vita3K (correctness/counters only). PREDICTED = hwsim, provisional. Only HARDWARE rows are Vita performance.
