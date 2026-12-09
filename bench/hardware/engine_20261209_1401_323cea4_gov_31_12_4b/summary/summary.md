# Benchmark summary (/Users/jwalr/OpenSK-Vita/bench/hardware/engine_20261209_1401_323cea4_gov_31_12_4b/summary)

| route | label | frames | avg ms | p50 | p95 | p99 | 1% low | 0.1% low | cpu avg | cpu p95 | draws | tris | prog | tex chg | mesh/tex/terr MB | late req | alloc fail | hitches | unsampled avg / p99 / max | unsampled hitches |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| riverwood_approach | HARDWARE | 661 | 34.82 | 33.37 | 39.72 | 104.31 | 107.00 | 108.12 | 16.000 | 21.433 | 772 | 470199 | 182 | 523 | 31.8/49.2/2.7 | 11 | 0 | 23 | 32.48 / 40.76 / 50.05 | 1 |
| riverwood_bridge_idle | HARDWARE | 901 | 34.50 | 33.37 | 39.57 | 99.38 | 99.44 | 99.56 | 13.270 | 14.176 | 738 | 447163 | 170 | 686 | 31.8/49.8/2.7 | 0 | 0 | 30 | 32.27 / 39.74 / 47.15 | 0 |
| riverwood_interior | HARDWARE | 661 | 33.80 | 33.37 | 33.42 | 88.07 | 88.47 | 88.92 | 5.087 | 6.503 | 251 | 57339 | 30 | 134 | 21.9/52.0/2.7 | 0 | 0 | 22 | 32.00 / 33.43 / 33.92 | 0 |
| riverwood_walk | HARDWARE | 421 | 34.36 | 33.37 | 37.41 | 98.91 | 100.20 | 101.97 | 13.060 | 16.745 | 658 | 412382 | 147 | 537 | 31.0/52.0/2.7 | 0 | 0 | 14 | 32.20 / 40.73 / 47.37 | 0 |
| riverwood_whiterun_flythrough | HARDWARE | 811 | 34.83 | 33.37 | 50.00 | 101.43 | 104.10 | 109.75 | 14.769 | 20.026 | 762 | 405736 | 211 | 623 | 31.0/53.7/4.3 | 1 | 0 | 32 | 32.63 / 50.03 / 50.09 | 5 |
| whiterun_plains_vista | HARDWARE | 601 | 34.34 | 33.37 | 47.58 | 97.85 | 98.20 | 98.67 | 9.163 | 10.331 | 598 | 445431 | 90 | 556 | 28.6/51.8/4.3 | 0 | 0 | 21 | 32.18 / 49.58 / 50.06 | 1 |

Unsampled = without the GPU timing sample frames (gfx_gpu_timing drains the GPU: ~130 ms each on HARDWARE). Use the unsampled columns for frame pacing on runs with GPU timing on.

HOST = mock GPU on the dev Mac (CPU zones/counters only). EMULATOR = Vita3K (correctness/counters only). PREDICTED = hwsim, provisional. Only HARDWARE rows are Vita performance.
