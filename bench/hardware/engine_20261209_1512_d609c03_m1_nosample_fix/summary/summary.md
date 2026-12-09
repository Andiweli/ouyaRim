# Benchmark summary (/Users/jwalr/OpenSK-Vita/bench/hardware/engine_20261209_1512_d609c03_m1_nosample_fix/summary)

| route | label | frames | avg ms | p50 | p95 | p99 | 1% low | 0.1% low | cpu avg | cpu p95 | draws | tris | prog | tex chg | mesh/tex/terr MB | late req | alloc fail | hitches | unsampled avg / p99 / max | unsampled hitches |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| riverwood_approach | HARDWARE | 661 | 33.37 | 33.37 | 33.41 | 33.44 | 33.57 | 33.90 | 16.546 | 22.213 | 807 | 439726 | 193 | 542 | 37.4/47.6/2.7 | 11 | 0 | 0 | 33.37 / 33.44 / 33.90 | 0 |
| riverwood_bridge_idle | HARDWARE | 901 | 33.37 | 33.37 | 33.40 | 33.41 | 34.34 | 41.70 | 13.972 | 14.767 | 836 | 472549 | 186 | 700 | 34.1/48.8/2.7 | 0 | 0 | 0 | 33.37 / 33.41 / 41.70 | 0 |
| riverwood_interior | HARDWARE | 661 | 33.37 | 33.37 | 33.40 | 33.41 | 33.55 | 33.96 | 5.109 | 6.596 | 259 | 58372 | 32 | 145 | 17.9/52.2/2.7 | 0 | 0 | 0 | 33.37 / 33.41 / 33.96 | 0 |
| riverwood_walk | HARDWARE | 421 | 33.37 | 33.37 | 33.40 | 33.42 | 33.51 | 33.83 | 13.519 | 18.543 | 717 | 429645 | 153 | 546 | 34.9/50.3/2.7 | 0 | 0 | 0 | 33.37 / 33.42 / 33.83 | 0 |
| riverwood_whiterun_flythrough | HARDWARE | 811 | 33.37 | 33.37 | 33.40 | 33.42 | 34.14 | 38.67 | 15.325 | 20.251 | 810 | 383028 | 222 | 642 | 35.5/52.0/4.3 | 5 | 0 | 0 | 33.37 / 33.42 / 38.67 | 0 |
| whiterun_city | HARDWARE | 721 | 33.37 | 33.37 | 33.41 | 33.42 | 33.54 | 33.90 | 14.778 | 20.424 | 769 | 437040 | 151 | 465 | 39.9/44.4/0.4 | 0 | 0 | 0 | 33.37 / 33.42 / 33.90 | 0 |
| whiterun_plains_vista | HARDWARE | 601 | 33.37 | 33.37 | 33.40 | 33.41 | 33.55 | 33.93 | 9.351 | 10.637 | 624 | 408288 | 106 | 570 | 26.6/31.5/3.6 | 0 | 0 | 0 | 33.37 / 33.41 / 33.93 | 0 |

Unsampled = without the GPU timing sample frames (gfx_gpu_timing drains the GPU: ~130 ms each on HARDWARE). Use the unsampled columns for frame pacing on runs with GPU timing on.

HOST = mock GPU on the dev Mac (CPU zones/counters only). EMULATOR = Vita3K (correctness/counters only). PREDICTED = hwsim, provisional. Only HARDWARE rows are Vita performance.
