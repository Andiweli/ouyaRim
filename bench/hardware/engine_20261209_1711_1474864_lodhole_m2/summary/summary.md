# Benchmark summary (/Users/jwalr/OpenSK-Vita/bench/hardware/engine_20261209_1711_1474864_lodhole_m2/summary)

| route | label | frames | avg ms | p50 | p95 | p99 | 1% low | 0.1% low | cpu avg | cpu p95 | draws | tris | prog | tex chg | mesh/tex/terr MB | late req | alloc fail | hitches | unsampled avg / p99 / max | unsampled hitches |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| riverwood_approach | HARDWARE | 661 | 33.37 | 33.37 | 33.41 | 33.43 | 33.56 | 33.87 | 15.222 | 21.244 | 868 | 501309 | 205 | 562 | 39.0/46.8/2.7 | 7 | 0 | 0 | 33.37 / 33.43 / 33.87 | 0 |
| riverwood_bridge_idle | HARDWARE | 901 | 33.37 | 33.37 | 33.40 | 33.43 | 34.36 | 41.72 | 12.993 | 13.866 | 877 | 502036 | 195 | 716 | 35.2/47.7/2.7 | 0 | 0 | 0 | 33.37 / 33.43 / 41.72 | 0 |
| riverwood_interior | HARDWARE | 661 | 33.37 | 33.37 | 33.40 | 33.42 | 33.57 | 33.96 | 4.794 | 6.201 | 263 | 59996 | 33 | 150 | 17.9/52.1/2.7 | 0 | 0 | 0 | 33.37 / 33.42 / 33.96 | 0 |
| riverwood_walk | HARDWARE | 421 | 33.37 | 33.37 | 33.40 | 33.41 | 33.53 | 33.94 | 12.842 | 17.656 | 757 | 453617 | 176 | 557 | 35.8/49.2/2.7 | 0 | 0 | 0 | 33.37 / 33.41 / 33.94 | 0 |
| riverwood_whiterun_flythrough | HARDWARE | 811 | 33.37 | 33.37 | 33.41 | 33.43 | 33.61 | 33.96 | 14.790 | 20.037 | 869 | 443918 | 241 | 657 | 36.8/51.6/4.3 | 4 | 0 | 0 | 33.37 / 33.43 / 33.96 | 0 |
| whiterun_city | HARDWARE | 721 | 33.83 | 33.37 | 33.41 | 66.71 | 75.08 | 83.45 | 13.607 | 18.590 | 810 | 474828 | 162 | 490 | 41.1/43.7/0.4 | 0 | 0 | 8 | 33.83 / 66.71 / 83.45 | 8 |
| whiterun_plains_vista | HARDWARE | 601 | 33.37 | 33.37 | 33.40 | 33.41 | 33.55 | 33.89 | 8.802 | 10.044 | 622 | 436766 | 106 | 567 | 27.2/31.5/3.6 | 0 | 0 | 0 | 33.37 / 33.41 / 33.89 | 0 |

Unsampled = without the GPU timing sample frames (gfx_gpu_timing drains the GPU: ~130 ms each on HARDWARE). Use the unsampled columns for frame pacing on runs with GPU timing on.

HOST = mock GPU on the dev Mac (CPU zones/counters only). EMULATOR = Vita3K (correctness/counters only). PREDICTED = hwsim, provisional. Only HARDWARE rows are Vita performance.
