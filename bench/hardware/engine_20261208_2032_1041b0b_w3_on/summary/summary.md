# Benchmark summary (/Users/jwalr/OpenSK-Vita/bench/hardware/engine_20261208_2032_1041b0b_w3_on/summary)

| route | label | frames | avg ms | p50 | p95 | p99 | 1% low | 0.1% low | cpu avg | cpu p95 | draws | tris | prog | tex chg | mesh/tex/terr MB | late req | alloc fail | hitches | unsampled avg / p99 / max | unsampled hitches |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| riverwood_approach | HARDWARE | 661 | 42.60 | 33.38 | 67.49 | 134.31 | 154.07 | 183.01 | 21.954 | 58.865 | 1506 | 551211 | 35 | 511 | 26.5/45.4/2.7 | 6 | 0 | 147 | 39.90 / 71.10 / 74.20 | 126 |
| riverwood_bridge_idle | HARDWARE | 901 | 37.76 | 33.37 | 50.08 | 118.14 | 118.64 | 118.86 | 11.653 | 12.250 | 1140 | 499571 | 36 | 642 | 26.5/46.4/2.7 | 0 | 0 | 75 | 35.36 / 50.08 / 58.37 | 45 |
| riverwood_interior | HARDWARE | 661 | 33.70 | 33.37 | 33.41 | 84.20 | 84.75 | 85.71 | 4.359 | 5.592 | 269 | 65347 | 19 | 129 | 24.6/52.0/2.7 | 0 | 0 | 22 | 31.98 / 33.41 / 33.85 | 0 |
| riverwood_walk | HARDWARE | 421 | 38.04 | 33.37 | 50.09 | 104.86 | 112.34 | 122.23 | 11.734 | 15.898 | 1146 | 478722 | 26 | 496 | 23.7/52.0/2.7 | 0 | 0 | 41 | 35.82 / 66.73 / 66.77 | 31 |
| riverwood_whiterun_flythrough | HARDWARE | 811 | 37.58 | 33.37 | 50.09 | 114.05 | 126.29 | 141.02 | 15.863 | 37.135 | 1444 | 462678 | 85 | 619 | 28.4/52.0/4.3 | 0 | 0 | 59 | 35.15 / 55.91 / 91.92 | 32 |
| whiterun_plains_vista | HARDWARE | 601 | 34.20 | 33.37 | 33.87 | 96.11 | 96.61 | 97.23 | 7.698 | 8.673 | 736 | 396205 | 34 | 526 | 24.9/51.8/4.3 | 0 | 0 | 26 | 32.13 / 50.05 / 50.08 | 6 |

Unsampled = without the GPU timing sample frames (gfx_gpu_timing drains the GPU: ~130 ms each on HARDWARE). Use the unsampled columns for frame pacing on runs with GPU timing on.

HOST = mock GPU on the dev Mac (CPU zones/counters only). EMULATOR = Vita3K (correctness/counters only). PREDICTED = hwsim, provisional. Only HARDWARE rows are Vita performance.
