# Benchmark summary (/Users/jwalr/OpenSK-Vita/bench/hardware/engine_20261209_1706_1474864_lodhole_m0/summary)

| route | label | frames | avg ms | p50 | p95 | p99 | 1% low | 0.1% low | cpu avg | cpu p95 | draws | tris | prog | tex chg | mesh/tex/terr MB | late req | alloc fail | hitches | unsampled avg / p99 / max | unsampled hitches |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| riverwood_approach | HARDWARE | 661 | 33.37 | 33.37 | 33.41 | 33.43 | 33.57 | 33.91 | 15.184 | 21.429 | 867 | 486143 | 207 | 560 | 37.8/47.6/2.7 | 7 | 0 | 0 | 33.37 / 33.43 / 33.91 | 0 |
| riverwood_bridge_idle | HARDWARE | 901 | 33.37 | 33.37 | 33.40 | 33.41 | 34.35 | 41.88 | 13.021 | 13.894 | 867 | 478003 | 200 | 710 | 34.1/48.7/2.7 | 0 | 0 | 0 | 33.37 / 33.41 / 41.88 | 0 |
| riverwood_interior | HARDWARE | 661 | 33.37 | 33.37 | 33.40 | 33.43 | 33.56 | 33.91 | 4.715 | 6.016 | 263 | 60099 | 33 | 150 | 17.7/52.2/2.7 | 0 | 0 | 0 | 33.37 / 33.43 / 33.91 | 0 |
| riverwood_walk | HARDWARE | 421 | 33.37 | 33.37 | 33.40 | 33.41 | 33.51 | 33.88 | 12.895 | 18.166 | 755 | 449251 | 175 | 558 | 34.9/50.3/2.7 | 0 | 0 | 0 | 33.37 / 33.41 / 33.88 | 0 |
| riverwood_whiterun_flythrough | HARDWARE | 811 | 33.37 | 33.37 | 33.41 | 33.43 | 33.60 | 33.92 | 14.812 | 19.865 | 864 | 423720 | 243 | 659 | 35.5/52.0/4.3 | 5 | 0 | 0 | 33.37 / 33.43 / 33.92 | 0 |
| whiterun_city | HARDWARE | 721 | 33.37 | 33.37 | 33.41 | 33.43 | 34.16 | 38.73 | 13.395 | 18.730 | 808 | 457356 | 166 | 491 | 40.2/44.7/0.4 | 0 | 0 | 0 | 33.37 / 33.43 / 38.73 | 0 |
| whiterun_plains_vista | HARDWARE | 601 | 33.37 | 33.37 | 33.40 | 33.41 | 33.55 | 33.93 | 8.802 | 9.998 | 620 | 417890 | 102 | 571 | 26.6/31.2/3.6 | 0 | 0 | 0 | 33.37 / 33.41 / 33.93 | 0 |

Unsampled = without the GPU timing sample frames (gfx_gpu_timing drains the GPU: ~130 ms each on HARDWARE). Use the unsampled columns for frame pacing on runs with GPU timing on.

HOST = mock GPU on the dev Mac (CPU zones/counters only). EMULATOR = Vita3K (correctness/counters only). PREDICTED = hwsim, provisional. Only HARDWARE rows are Vita performance.
