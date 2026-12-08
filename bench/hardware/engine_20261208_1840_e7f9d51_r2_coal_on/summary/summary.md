# Benchmark summary (/Users/jwalr/OpenSK-Vita/bench/hardware/engine_20261208_1840_e7f9d51_r2_coal_on/summary)

| route | label | frames | avg ms | p50 | p95 | p99 | 1% low | 0.1% low | cpu avg | cpu p95 | draws | tris | prog | tex chg | mesh/tex/terr MB | late req | alloc fail | hitches | unsampled avg / p99 / max | unsampled hitches |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| riverwood_approach | HARDWARE | 661 | 45.18 | 40.02 | 69.91 | 128.41 | 151.62 | 182.85 | 23.494 | 59.293 | 1564 | 560993 | 37 | 517 | 26.7/46.7/2.7 | 2 | 0 | 97 | 42.47 / 72.63 / 83.46 | 130 |
| riverwood_bridge_idle | HARDWARE | 901 | 39.51 | 33.37 | 50.73 | 116.50 | 118.31 | 133.31 | 16.511 | 20.195 | 1794 | 651360 | 44 | 703 | 26.7/47.7/2.7 | 0 | 0 | 113 | 36.85 / 50.91 / 58.14 | 95 |
| riverwood_interior | HARDWARE | 661 | 33.74 | 33.37 | 33.40 | 84.33 | 85.02 | 86.86 | 4.303 | 5.456 | 269 | 65365 | 19 | 129 | 21.1/52.0/2.7 | 0 | 0 | 22 | 32.03 / 33.40 / 33.86 | 0 |
| riverwood_walk | HARDWARE | 421 | 38.36 | 33.37 | 50.09 | 108.57 | 122.57 | 152.39 | 11.704 | 15.922 | 1146 | 478443 | 26 | 498 | 23.6/52.0/2.7 | 0 | 0 | 49 | 36.02 / 66.73 / 66.76 | 35 |
| riverwood_whiterun_flythrough | HARDWARE | 811 | 37.73 | 33.37 | 50.09 | 116.69 | 127.15 | 138.79 | 17.204 | 38.660 | 1490 | 471416 | 87 | 628 | 27.9/52.0/4.3 | 5 | 0 | 59 | 35.28 / 54.07 / 72.61 | 33 |
| whiterun_plains_vista | HARDWARE | 601 | 42.44 | 33.40 | 53.85 | 129.39 | 136.68 | 140.74 | 23.260 | 51.656 | 1736 | 487811 | 46 | 652 | 24.4/52.0/4.3 | 0 | 0 | 163 | 39.85 / 59.03 / 66.73 | 143 |

Unsampled = without the GPU timing sample frames (gfx_gpu_timing drains the GPU: ~130 ms each on HARDWARE). Use the unsampled columns for frame pacing on runs with GPU timing on.

HOST = mock GPU on the dev Mac (CPU zones/counters only). EMULATOR = Vita3K (correctness/counters only). PREDICTED = hwsim, provisional. Only HARDWARE rows are Vita performance.
