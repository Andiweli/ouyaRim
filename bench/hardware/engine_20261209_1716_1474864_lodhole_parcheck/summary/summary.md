# Benchmark summary (/Users/jwalr/OpenSK-Vita/bench/hardware/engine_20261209_1716_1474864_lodhole_parcheck/summary)

| route | label | frames | avg ms | p50 | p95 | p99 | 1% low | 0.1% low | cpu avg | cpu p95 | draws | tris | prog | tex chg | mesh/tex/terr MB | late req | alloc fail | hitches | unsampled avg / p99 / max | unsampled hitches |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| riverwood_approach | HARDWARE | 661 | 36.97 | 33.37 | 50.05 | 118.47 | 122.89 | 127.42 | 23.649 | 32.112 | 867 | 502482 | 207 | 568 | 39.0/46.7/2.7 | 4 | 0 | 39 | 34.30 / 50.08 / 50.10 | 24 |
| riverwood_bridge_idle | HARDWARE | 901 | 35.05 | 33.37 | 33.43 | 108.44 | 108.55 | 108.78 | 20.383 | 21.266 | 873 | 503187 | 199 | 726 | 35.2/47.6/2.7 | 0 | 0 | 30 | 32.54 / 33.69 / 41.65 | 0 |
| riverwood_interior | HARDWARE | 661 | 33.80 | 33.37 | 33.41 | 85.76 | 86.33 | 86.86 | 6.129 | 8.229 | 263 | 59946 | 33 | 150 | 17.9/52.0/2.7 | 0 | 0 | 22 | 32.05 / 33.42 / 33.91 | 0 |
| riverwood_walk | HARDWARE | 421 | 34.75 | 33.37 | 33.42 | 107.00 | 108.30 | 110.18 | 19.795 | 27.316 | 756 | 453893 | 176 | 561 | 35.8/49.2/2.7 | 0 | 0 | 14 | 32.38 / 33.45 / 37.42 | 0 |
| riverwood_whiterun_flythrough | HARDWARE | 811 | 36.71 | 33.37 | 50.06 | 114.40 | 125.58 | 133.94 | 22.373 | 28.863 | 868 | 442547 | 242 | 666 | 36.8/51.6/4.3 | 0 | 0 | 47 | 34.14 / 50.08 / 66.73 | 27 |
| whiterun_city | HARDWARE | 721 | 35.68 | 33.37 | 46.33 | 112.25 | 116.85 | 125.28 | 19.300 | 26.061 | 811 | 474585 | 167 | 496 | 41.1/43.8/0.4 | 0 | 0 | 33 | 33.20 / 66.73 / 83.42 | 9 |
| whiterun_plains_vista | HARDWARE | 601 | 34.39 | 33.37 | 38.07 | 99.77 | 100.62 | 101.02 | 12.843 | 14.579 | 622 | 436766 | 112 | 583 | 27.2/31.5/3.6 | 0 | 0 | 20 | 32.19 / 41.38 / 46.56 | 0 |

Unsampled = without the GPU timing sample frames (gfx_gpu_timing drains the GPU: ~130 ms each on HARDWARE). Use the unsampled columns for frame pacing on runs with GPU timing on.

HOST = mock GPU on the dev Mac (CPU zones/counters only). EMULATOR = Vita3K (correctness/counters only). PREDICTED = hwsim, provisional. Only HARDWARE rows are Vita performance.
