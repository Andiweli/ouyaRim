# Benchmark summary (/Users/jwalr/OpenSK-Vita/bench/hardware/engine_20261208_1834_e7f9d51_r2_coal_off/summary)

| route | label | frames | avg ms | p50 | p95 | p99 | 1% low | 0.1% low | cpu avg | cpu p95 | draws | tris | prog | tex chg | mesh/tex/terr MB | late req | alloc fail | hitches | unsampled avg / p99 / max | unsampled hitches |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| riverwood_approach | HARDWARE | 661 | 44.93 | 38.66 | 68.18 | 137.32 | 154.72 | 183.77 | 23.649 | 62.763 | 1563 | 560761 | 37 | 520 | 26.7/46.7/2.7 | 2 | 0 | 135 | 42.20 / 69.53 / 83.42 | 138 |
| riverwood_bridge_idle | HARDWARE | 901 | 39.44 | 33.37 | 51.55 | 132.75 | 132.85 | 132.96 | 16.241 | 19.662 | 1794 | 651007 | 44 | 696 | 26.7/47.7/2.7 | 0 | 0 | 109 | 36.31 / 51.70 / 52.19 | 88 |
| riverwood_interior | HARDWARE | 661 | 33.70 | 33.37 | 33.40 | 84.44 | 84.84 | 85.43 | 4.267 | 5.477 | 269 | 65286 | 19 | 129 | 21.3/52.0/2.7 | 0 | 0 | 22 | 31.98 / 33.41 / 33.86 | 0 |
| riverwood_walk | HARDWARE | 421 | 37.80 | 33.37 | 50.08 | 105.71 | 121.34 | 136.61 | 11.592 | 15.701 | 1146 | 478586 | 26 | 498 | 23.6/52.0/2.7 | 0 | 0 | 39 | 35.45 / 50.09 / 66.73 | 29 |
| riverwood_whiterun_flythrough | HARDWARE | 811 | 37.71 | 33.37 | 50.09 | 114.40 | 127.08 | 140.10 | 17.156 | 38.790 | 1490 | 471484 | 87 | 627 | 27.9/52.0/4.3 | 0 | 0 | 54 | 35.25 / 50.67 / 81.25 | 30 |
| whiterun_plains_vista | HARDWARE | 601 | 42.03 | 33.40 | 60.04 | 135.98 | 138.65 | 140.40 | 23.543 | 51.853 | 1736 | 487811 | 46 | 653 | 23.6/52.0/4.3 | 0 | 0 | 170 | 39.42 / 66.73 / 66.77 | 164 |

Unsampled = without the GPU timing sample frames (gfx_gpu_timing drains the GPU: ~130 ms each on HARDWARE). Use the unsampled columns for frame pacing on runs with GPU timing on.

HOST = mock GPU on the dev Mac (CPU zones/counters only). EMULATOR = Vita3K (correctness/counters only). PREDICTED = hwsim, provisional. Only HARDWARE rows are Vita performance.
