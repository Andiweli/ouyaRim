# Benchmark summary (/Users/jwalr/OpenSK-Vita/bench/hardware/engine_20261208_1923_8f2e4cd_p5_off/summary)

| route | label | frames | avg ms | p50 | p95 | p99 | 1% low | 0.1% low | cpu avg | cpu p95 | draws | tris | prog | tex chg | mesh/tex/terr MB | late req | alloc fail | hitches | unsampled avg / p99 / max | unsampled hitches |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| riverwood_approach | HARDWARE | 661 | 45.23 | 36.12 | 69.84 | 125.32 | 151.07 | 166.18 | 23.922 | 59.547 | 1565 | 560247 | 37 | 516 | 26.7/46.7/2.7 | 0 | 0 | 158 | 42.51 / 83.41 / 88.06 | 140 |
| riverwood_bridge_idle | HARDWARE | 901 | 39.51 | 33.37 | 50.08 | 116.85 | 120.27 | 133.59 | 16.871 | 20.517 | 1794 | 651992 | 44 | 691 | 26.7/47.7/2.7 | 0 | 0 | 90 | 36.82 / 50.09 / 50.52 | 69 |
| riverwood_interior | HARDWARE | 661 | 33.72 | 33.37 | 33.41 | 84.27 | 85.05 | 86.69 | 4.374 | 5.516 | 269 | 65204 | 19 | 129 | 21.1/52.0/2.7 | 0 | 0 | 22 | 32.01 / 33.41 / 33.88 | 0 |
| riverwood_walk | HARDWARE | 421 | 38.32 | 33.37 | 50.08 | 109.33 | 119.47 | 136.18 | 11.956 | 16.808 | 1146 | 477687 | 26 | 495 | 23.6/52.0/2.7 | 0 | 0 | 46 | 36.02 / 66.69 / 66.73 | 32 |
| riverwood_whiterun_flythrough | HARDWARE | 811 | 37.56 | 33.37 | 50.09 | 113.00 | 123.04 | 139.08 | 17.509 | 38.734 | 1490 | 471633 | 88 | 628 | 27.9/52.0/4.3 | 1 | 0 | 55 | 35.15 / 50.54 / 66.74 | 28 |
| whiterun_plains_vista | HARDWARE | 601 | 42.25 | 33.40 | 53.78 | 133.33 | 137.42 | 140.58 | 23.294 | 50.966 | 1736 | 487811 | 46 | 651 | 24.3/52.0/4.3 | 0 | 0 | 136 | 39.64 / 59.66 / 66.73 | 116 |

Unsampled = without the GPU timing sample frames (gfx_gpu_timing drains the GPU: ~130 ms each on HARDWARE). Use the unsampled columns for frame pacing on runs with GPU timing on.

HOST = mock GPU on the dev Mac (CPU zones/counters only). EMULATOR = Vita3K (correctness/counters only). PREDICTED = hwsim, provisional. Only HARDWARE rows are Vita performance.
