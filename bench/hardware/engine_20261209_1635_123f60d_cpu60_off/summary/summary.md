# Benchmark summary (/Users/jwalr/OpenSK-Vita/bench/hardware/engine_20261209_1635_123f60d_cpu60_off/summary)

| route | label | frames | avg ms | p50 | p95 | p99 | 1% low | 0.1% low | cpu avg | cpu p95 | draws | tris | prog | tex chg | mesh/tex/terr MB | late req | alloc fail | hitches | unsampled avg / p99 / max | unsampled hitches |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| riverwood_approach | HARDWARE | 661 | 33.37 | 33.37 | 33.41 | 33.42 | 33.57 | 33.91 | 17.345 | 23.673 | 868 | 486763 | 204 | 558 | 37.8/47.6/2.7 | 7 | 0 | 0 | 33.37 / 33.42 / 33.91 | 0 |
| riverwood_bridge_idle | HARDWARE | 901 | 33.37 | 33.37 | 33.40 | 33.42 | 34.37 | 41.76 | 14.724 | 15.541 | 860 | 478723 | 193 | 712 | 34.1/48.7/2.7 | 0 | 0 | 0 | 33.37 / 33.42 / 41.76 | 0 |
| riverwood_interior | HARDWARE | 661 | 33.37 | 33.37 | 33.40 | 33.41 | 33.54 | 33.85 | 5.125 | 6.516 | 263 | 60028 | 33 | 150 | 17.9/52.0/2.7 | 0 | 0 | 0 | 33.37 / 33.41 / 33.85 | 0 |
| riverwood_walk | HARDWARE | 421 | 33.37 | 33.37 | 33.40 | 33.41 | 33.51 | 33.90 | 14.489 | 20.183 | 757 | 450234 | 174 | 554 | 34.9/50.3/2.7 | 0 | 0 | 0 | 33.37 / 33.41 / 33.90 | 0 |
| riverwood_whiterun_flythrough | HARDWARE | 811 | 33.37 | 33.37 | 33.41 | 33.42 | 33.60 | 33.95 | 16.632 | 22.173 | 866 | 423042 | 241 | 658 | 35.5/52.0/4.3 | 5 | 0 | 0 | 33.37 / 33.42 / 33.95 | 0 |
| whiterun_city | HARDWARE | 721 | 33.37 | 33.37 | 33.41 | 33.42 | 34.14 | 38.68 | 15.103 | 21.144 | 808 | 457985 | 164 | 492 | 40.2/44.7/0.4 | 0 | 0 | 0 | 33.37 / 33.42 / 38.68 | 0 |
| whiterun_plains_vista | HARDWARE | 601 | 33.37 | 33.37 | 33.40 | 33.41 | 33.56 | 33.92 | 9.557 | 10.843 | 619 | 418341 | 98 | 571 | 26.6/31.5/3.6 | 0 | 0 | 0 | 33.37 / 33.41 / 33.92 | 0 |

Unsampled = without the GPU timing sample frames (gfx_gpu_timing drains the GPU: ~130 ms each on HARDWARE). Use the unsampled columns for frame pacing on runs with GPU timing on.

HOST = mock GPU on the dev Mac (CPU zones/counters only). EMULATOR = Vita3K (correctness/counters only). PREDICTED = hwsim, provisional. Only HARDWARE rows are Vita performance.
